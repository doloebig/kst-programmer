/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Bedienung, Ablauf, Dateien und RMT-Umrechnung am simulierten Servo. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "knob.h"
#include "kst_sim.h"
#include "rmtconv.h"
#include "store.h"
#include "ui.h"

static uint16_t fb[GFX_W * GFX_H];
static sim_t sim;
static prog_t prog;
static uint32_t ms;
static unsigned n_checks, n_fail;
static const char *shots;
static bool line_bad;
#define CHECK(c) do { n_checks++; if (!(c)) { n_fail++; printf("FEHLER %s:%d: %s  [Bild %s]\n", __FILE__, __LINE__, #c, ui_screen()); } } while (0)

static void power(void *c, bool on) { (void)c; if (prog.use_switch) sim_power(&sim, on); }

static void run(unsigned n)
{
    while (n--) { sim.now_us += 1000; ms++; prog_step(&prog); ui_step(ms); }
}
static void shot(const char *name)
{
    char p[200];
    run(2);
    CHECK(gfx_errors == 0);
    gfx_errors = 0;
    if (!shots) return;
    snprintf(p, sizeof(p), "%s/%s.ppm", shots, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n%d %d\n255\n", GFX_W, GFX_H);
    for (int i = 0; i < GFX_W * GFX_H; ++i) {
        const uint16_t c = fb[i];
        fputc((c >> 11) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}
static bool tap_for(int id, unsigned hold)
{
    int x, y;
    run(2);
    if (!ui_press_id(id, &x, &y)) return false;
    ui_touch(true, x, y);
    for (unsigned i = 0; i < hold; ++i) { run(1); ui_touch(true, x, y); }
    ui_touch(false, 0, 0);
    run(2);
    return true;
}
static bool tap(int id) { return tap_for(id, 60); }
static bool until(const char *scr, unsigned limit)
{
    while (limit-- && strcmp(ui_screen(), scr) != 0) run(1);
    return strcmp(ui_screen(), scr) == 0;
}
static void boot(const char *dir, bool sw)
{
    sim_init(&sim);
    sim.needs_power_up = true;
    sim.powered = false;
    const kst_driver_t d = sim_driver(&sim);
    store_init(dir);
    (void)store_set_switch(sw);
    prog_init(&prog, &d, power, NULL);
    prog.line_bad = &line_bad;
    prog.has_switch = true;
    ui_init(&prog);
    run(5);
}
static void connect_manual(void)
{
    CHECK(tap(B_CONNECT));
    run(3000);
    CHECK(!strcmp(ui_screen(), "WAIT"));
    sim_power(&sim, true);
    CHECK(until("PAGE", 8000));
}
static uint16_t reg(kst_field_id_t f) { kst_image_t i; memcpy(i.r, sim.reg, 32); return kst_field_get(&i, f); }

static void t_rmt(void)
{
    kst_frame_t f;
    uint32_t w[RC_WORDS_MAX + 40];
    kst_capture_t cap, got;
    kst_reply_t rep;
    srand(1);
    for (int n = 0; n < 4000; ++n) {
        const kst_expect_t ex = (kst_expect_t)(n % 3);
        const unsigned v = (unsigned)rand() & 255u;
        if (ex == KST_EXPECT_SYNC) kst_frame_sync(&f);
        else if (ex == KST_EXPECT_READ) CHECK(kst_frame_read((uint8_t)(rand() & 31), &f));
        else CHECK(kst_frame_write((uint8_t)(1 + rand() % 31), (uint8_t)v, &f));
        const size_t nw = rc_encode(&f, w, RC_WORDS_MAX);
        CHECK(nw > 0);
        /* Zeitsumme bis zur letzten Flanke muss die Framelänge sein. */
        uint32_t sum = 0;
        for (size_t i = 0; i < nw; ++i) sum += (w[i] & 0x7FFF) + ((w[i] >> 16) & 0x7FFF);
        CHECK((sum - RC_TAIL_TICKS) * RC_TICK_NS == kst_frame_duration_ns(&f));
        /* Antwort anhängen, wie der Empfänger sie aufzeichnet. */
        sim_shape_t sh = sim_shape(ex == KST_EXPECT_WRITE ? SIM_WRITE_DELAY_NS : SIM_READ_DELAY_NS);
        sh.half_ns = 25000 + (unsigned)rand() % 1200;
        const uint32_t win = kst_reply_window_ns(ex);
        sim_reply(&cap, win, ex == KST_EXPECT_SYNC ? 2 : 3, ex == KST_EXPECT_SYNC ? 0 : v, &sh);
        size_t h = 2 * nw - 1;                      /* das Schluss-Low ersetzen */
        uint32_t last = 0;
        w[nw - 1] &= 0xFFFFu;
        for (unsigned e = 0; e < cap.n_edges; ++e, ++h) {
            const uint32_t d = cap.edge_ns[e] / RC_TICK_NS - last / RC_TICK_NS;
            last = cap.edge_ns[e];
            if (h & 1) w[h / 2] = (w[h / 2] & 0xFFFF) | (d << 16) | ((uint32_t)!(h & 1) << 31);
            else w[h / 2] = d | (1u << 15);
        }
        if (h & 1) { w[h / 2] &= 0xFFFF; h++; } else { w[h / 2] = 0; h += 2; }
        CHECK(rc_capture(&f, w, h / 2, win, &got) == RC_OK);
        CHECK(kst_reply_decode(&got, ex, &rep) == KST_RX_OK);
        if (ex != KST_EXPECT_SYNC) CHECK(rep.value == v);
        /* nur Echo, kein Servo */
        (void)rc_encode(&f, w, RC_WORDS_MAX);
        w[nw - 1] &= 0xFFFFu;
        CHECK(rc_capture(&f, w, nw, win, &got) == RC_OK && got.n_edges == 0);
        CHECK(kst_reply_decode(&got, ex, &rep) == KST_RX_NO_REPLY);
        /* gestörtes Echo */
        w[0] += 40;
        CHECK(rc_capture(&f, w, nw, win, &got) == RC_BAD_ECHO);
        CHECK(rc_capture(&f, w, 0, win, &got) == RC_NO_ECHO);
    }
}

static void t_ui(const char *dir)
{
    char n[STORE_NAME];
    boot(dir, false);
    shot("01_start");
    CHECK(tap(B_CONNECT)); shot("02_warten");
    CHECK(tap(B_BACK)); CHECK(until("START", 500));
    connect_manual();
    shot("03_mitte_weg");
    const kst_image_t old = prog.ses.image;

    /* Wert einstellen: Mitte + 10,0 us, ohne Rückfrage */
    CHECK(tap(B_TILE0 + 0)); shot("04_einstellen");
    CHECK(tap(B_P2)); CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "PAGE"));
    shot("05_geaendert");
    CHECK(sim.n_writes == 0);
    /* Drehrichtung: braucht eine Bestätigung */
    CHECK(tap(B_TILE0 + 1)); shot("06_umschalten");
    CHECK(tap(B_SET1)); CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "WARN")); shot("07_warnung");
    CHECK(tap(B_OK)); CHECK(!strcmp(ui_screen(), "PAGE"));
    /* Max. Duty: nicht über die harte Grenze */
    CHECK(tap(B_NEXT)); shot("08_puls_tempo"); CHECK(tap(B_NEXT)); shot("09_kraft");
    CHECK(tap(B_TILE0 + 0)); CHECK(tap_for(B_P2, 4000)); shot("10_duty_max");
    CHECK(tap(B_OK)); CHECK(!strcmp(ui_screen(), "WARN")); CHECK(tap(B_BACK));
    CHECK(tap(B_TILE0 + 1)); CHECK(tap(B_M1)); CHECK(tap(B_OK)); shot("11_warn_deadband"); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_NEXT)); shot("12_failsafe"); CHECK(tap(B_NEXT));

    /* Schreiben: kurzer Druck tut nichts, 2 s schreiben */
    CHECK(tap(B_WRITE)); CHECK(!strcmp(ui_screen(), "CONFIRM")); shot("13_schreiben");
    CHECK(tap_for(B_HOLD, 1500)); CHECK(sim.n_writes == 0 && !strcmp(ui_screen(), "CONFIRM"));
    CHECK(tap_for(B_HOLD, 2100)); CHECK(!strcmp(ui_screen(), "BUSY")); shot("14_laeuft");
    CHECK(store_marked(n));
    CHECK(until("MSG", 20000)); shot("15_fertig");
    CHECK(!store_marked(n));
    CHECK(reg(KST_F_REVERSION) == 1 && reg(KST_F_NEUTRAL) != kst_field_get(&old, KST_F_NEUTRAL));
    CHECK(reg(KST_F_DUTY) == kst_field_get(&old, KST_F_DUTY));
    CHECK(sim.n_bad_frames == 0 && sim.n_bad_writes == 0 && sim.n_overlap == 0 && sim.min_gap_us >= 3000);
    CHECK(tap(B_OK));
    /* Backup enthält den alten Stand */
    { kst_file_t f; CHECK(store_load("BAK001.TXT", &f) && !memcmp(&f.image, &old, sizeof(old))); }

    CHECK(tap(B_MENU)); shot("16_menue");
    CHECK(tap(B_SAVE)); shot("17_gespeichert"); CHECK(tap(B_OK));
    CHECK(tap(B_MENU)); CHECK(tap(B_VERIFY)); CHECK(until("MSG", 9000)); CHECK(tap(B_OK));
    CHECK(tap(B_MENU)); CHECK(tap(B_LOAD)); shot("18_dateien");
    CHECK(tap(B_FILE0 + 1));            /* BAK001: alte Werte laden */
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "CONFIRM")); CHECK(tap(B_BACK));
    CHECK(tap(B_MENU)); CHECK(tap(B_LEAVE)); CHECK(!strcmp(ui_screen(), "ASK")); shot("19_frage"); CHECK(tap(B_NO));
    CHECK(tap(B_MENU)); CHECK(tap(B_DISCARD));
    CHECK(tap(B_MENU)); CHECK(tap(B_RESTORE)); CHECK(tap(B_YES)); CHECK(until("MSG", 20000)); CHECK(tap(B_OK));
    CHECK(!memcmp(sim.reg, old.r, 32));
    CHECK(tap(B_MENU)); CHECK(tap(B_LEAVE)); shot("20_getrennt"); CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "START"));
}

/* Jeder Hinweistext passt in vier Zeilen. */
static void t_texts(void)
{
    FILE *f = fopen("components/app/ui.c", "r");
    char l[400];
    int n = 0;
    gfx_errors = 0;
    while (f && fgets(l, sizeof(l), f)) {
        char *a = strstr(l, "{KST_S_");
        if (!a) a = strstr(l, "{KST_H_");
        char *b = a ? strchr(a, '"') : NULL, *e = b ? strrchr(b, '"') : NULL;
        if (!e || e == b) continue;
        *e = 0;
        CHECK(gfx_wrap(&font_m, 400, 110, 770, 72, AL_CENTER, 0, b + 1) <= 4);
        n++;
    }
    if (f) fclose(f);
    CHECK(n == 25 + 22 && gfx_errors == 0);
}

static void t_switch(const char *dir)
{
    boot(dir, true); shot("21_start_schalter");
    CHECK(tap(B_CONNECT)); CHECK(until("PAGE", 9000));
    CHECK(sim.power_ups == 1 && sim.sync_taken_us - sim.power_up_us >= 1000000u);
    CHECK(tap(B_MENU)); CHECK(tap(B_LEAVE)); CHECK(!sim.powered); CHECK(tap(B_OK));
    /* kein Servo */
    sim_init(&sim); sim.powered = false;
    sim_add_fault(&sim, SIM_ANY, -1, 0, 100000, SIM_F_DEAF, 0);
    CHECK(tap(B_CONNECT)); CHECK(until("MSG", 9000)); shot("22_kein_servo"); CHECK(tap(B_OK));
    line_bad = true; CHECK(tap(B_CONNECT)); CHECK(until("MSG", 9000)); shot("22b_leitung"); CHECK(tap(B_OK)); line_bad = false;
    CHECK(!strcmp(ui_screen(), "START"));
}

/* Strom weg mitten im Schreiben: beim nächsten Verbinden bietet das Gerät das Backup an. */
static void t_torn(const char *dir)
{
    char n[STORE_NAME];
    boot(dir, false); connect_manual();
    const kst_image_t old = prog.ses.image;
    CHECK(tap(B_TILE0 + 0)); CHECK(tap(B_M2)); CHECK(tap(B_M2)); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_TILE0 + 2)); CHECK(tap(B_M1)); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_WRITE)); CHECK(tap_for(B_HOLD, 2100));
    while (sim.n_writes < 2) run(1);
    sim_power(&sim, false);
    CHECK(until("MSG", 60000)); shot("23_gestoert");
    CHECK(store_marked(n));
    CHECK(tap(B_RESTORE)); CHECK(until("MSG", 60000)); CHECK(tap(B_OK)); CHECK(!strcmp(ui_screen(), "START"));
    CHECK(memcmp(sim.reg, old.r, 32) != 0);
    CHECK(tap(B_CONNECT)); run(500); sim_power(&sim, true);
    CHECK(until("ASK", 9000)); shot("24_unterbrochen");
    CHECK(tap(B_YES));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "CONFIRM")); CHECK(tap_for(B_HOLD, 2100)); CHECK(until("MSG", 20000)); CHECK(tap(B_OK));
    CHECK(!memcmp(sim.reg, old.r, 32)); CHECK(!store_marked(n));
}

/* Mechanischer Drehgeber: jede Raste zählt einmal, auch mit Prellen und Verlusten. */
static void t_encoder(void)
{
    knob_t k = {0};
    int count = 0, want = 0, got = 0;
    srand(3);
    for (int i = 0; i < 20000; ++i) {
        const int dir = rand() % 2 ? 1 : -1;
        want += dir;
        for (int e = 1; e <= KNOB_EDGES; ++e) {
            count += dir;
            if (rand() % 3 == 0) {                   /* Prellen: zurück und wieder vor */
                got += knob_steps(&k, count - dir, false);
                got += knob_steps(&k, count, false);
            }
            if (rand() % 2) got += knob_steps(&k, count, e == KNOB_EDGES);
        }
        if (rand() % 10 == 0) count -= dir;          /* eine Flanke verloren */
        got += knob_steps(&k, count, true);
        CHECK(got == want);
    }
    /* mehrere Rasten zwischen zwei Abfragen */
    got = knob_steps(&k, count + 12, true); CHECK(got == 3);
    got = knob_steps(&k, count + 12 - 8, false); CHECK(got == -2);
    /* halb gedreht und zurückgefallen: nichts */
    k.ref = 0; CHECK(knob_steps(&k, 2, false) == 0 && knob_steps(&k, 0, true) == 0);
    CHECK(!knob_button(&k, true) && knob_button(&k, true) && knob_button(&k, false) && !knob_button(&k, false));
}

static void click(void) { run(2); ui_knob(0, true); run(40); ui_knob(0, true); ui_knob(0, false); run(2); }
static int32_t shown(kst_field_id_t f)      /* Anzeigewert im Servo nach dem Schreiben */
{
    int32_t v = 0;
    CHECK(kst_field_display(f, reg(f), &v));
    return v;
}
static void write_all(void)
{
    CHECK(tap(B_WRITE)); CHECK(tap_for(B_HOLD, 2100)); CHECK(until("MSG", 20000)); CHECK(tap(B_OK));
}

/* Drehgeber: drehen ändert, drücken übernimmt; sonst nirgends eine Wirkung. */
static void t_knob(const char *dir)
{
    boot(dir, false);
    ui_knob(3, false); click(); CHECK(!strcmp(ui_screen(), "START"));
    connect_manual();
    const int32_t left = shown(KST_F_LEFT_ANGLE), mid = shown(KST_F_NEUTRAL);
    ui_knob(5, false); click(); CHECK(!strcmp(ui_screen(), "PAGE"));

    /* langsam: drei Rasten links = 3 kleiner */
    CHECK(tap(B_TILE0 + 2));
    for (int i = 0; i < 3; ++i) { run(200); ui_knob(-1, false); }
    ui_knob(4, true);                       /* Druck mit Verdrehen: nur übernehmen */
    ui_knob(0, false); run(2);
    while (!strcmp(ui_screen(), "WARN")) {
        click(); CHECK(!strcmp(ui_screen(), "WARN"));   /* Hinweis nur per Touch */
        CHECK(tap(B_OK));
    }
    CHECK(!strcmp(ui_screen(), "PAGE"));
    /* schnell: zwei Rasten kurz nacheinander = 1 + 5 Schritte */
    CHECK(tap(B_TILE0 + 0)); run(200); ui_knob(1, false); run(30); ui_knob(1, false); click();
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    /* Umschalter */
    CHECK(tap(B_TILE0 + 1)); run(200); ui_knob(1, false); run(2); click();
    CHECK(!strcmp(ui_screen(), "WARN")); CHECK(tap(B_OK));
    /* gehaltener Knopf aus dem vorigen Bild übernimmt nichts */
    ui_knob(0, true); CHECK(tap(B_TILE0 + 0)); ui_knob(0, true); run(2); CHECK(!strcmp(ui_screen(), "EDIT"));
    ui_knob(0, false); CHECK(tap(B_BACK));
    /* Schreiben geht nicht über den Knopf */
    CHECK(tap(B_WRITE)); click(); ui_knob(9, false); ui_knob(0, true); run(2500); ui_knob(0, false);
    CHECK(sim.n_writes == 0 && !strcmp(ui_screen(), "CONFIRM")); CHECK(tap(B_BACK));
    write_all();
    CHECK(shown(KST_F_LEFT_ANGLE) == left - 3);
    CHECK(shown(KST_F_NEUTRAL) >= mid + 55 && shown(KST_F_NEUTRAL) <= mid + 65);
    CHECK(reg(KST_F_REVERSION) == 1);
    /* wildes Drehen bleibt in den Grenzen, in jedem Feld */
    for (int pg = 0; pg < 4; ++pg) {
        for (int i = 0; i < 4; ++i) {
            for (int d = -1; d <= 1; d += 2) {
                CHECK(tap(B_TILE0 + i));
                if (!strcmp(ui_screen(), "MSG")) {      /* Tempolimit bei Tempo 0 */
                    CHECK(pg == 1 && i == 2); CHECK(tap(B_OK)); continue;
                }
                for (int k = 0; k < 300; ++k) { run(20); ui_knob(d * (1 + k % 30), false); }
                click();
                while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
                CHECK(!strcmp(ui_screen(), "PAGE"));
            }
            CHECK(tap(B_MENU)); if (!tap(B_DISCARD)) CHECK(tap(B_BACK));
            CHECK(!strcmp(ui_screen(), "PAGE"));
        }
        CHECK(tap(B_NEXT));
    }
    CHECK(gfx_errors == 0);
}

/* Unbekanntes Servo: nur lesen. */
static void t_unknown(const char *dir)
{
    boot(dir, false);
    sim.reg[6] = 0x55;
    CHECK(tap(B_CONNECT)); sim_power(&sim, true); CHECK(until("MSG", 9000)); CHECK(tap(B_OK));
    int x, y; run(2);
    CHECK(!ui_press_id(B_WRITE, &x, &y)); shot("25_nur_lesen");
    CHECK(tap(B_TILE0)); CHECK(!strcmp(ui_screen(), "PAGE"));
}

/* KST DS113MG V6.0, Werte vom 18.12.2026: FS-Position 500 us außerhalb von
 * Puls min. 1000 us, Failsafe AUS. */
static void ds113(void)
{
    kst_image_t i;
    memcpy(i.r, sim.reg, 32);
    static const struct { kst_field_id_t f; int32_t v; } k[] = {
        {KST_F_PULSE_LOWER, 10000}, {KST_F_PULSE_UPPER, 20000}, {KST_F_UNCONT_POS, 5000},
        {KST_F_UNCONT_TIME, 20}, {KST_F_LEFT_ANGLE, 126}, {KST_F_RIGHT_ANGLE, 130}, {KST_F_BOOST, 5000}};
    for (unsigned n = 0; n < sizeof(k) / sizeof(k[0]); ++n) {
        uint16_t raw = 0;
        CHECK(kst_field_raw_from_display(k[n].f, k[n].v, &raw)); CHECK(kst_field_edit(&i, k[n].f, raw));
    }
    CHECK(kst_field_edit(&i, KST_F_ALLOW_UNCONT, 0)); CHECK(kst_field_edit(&i, KST_F_SOFT_START, 0));
    CHECK(kst_field_edit(&i, KST_F_SPD_SEL, 0)); CHECK(kst_field_edit(&i, KST_F_SPD, 0));
    memcpy(sim.reg, i.r, 32);
    CHECK((kst_limits_image(&i) & KST_RULES_HARD) == KST_RULE_BIT(KST_H_UNCONT_POS_SPAN));
}
static void t_ds113(const char *dir)
{
    boot(dir, false); ds113(); connect_manual();
    const kst_image_t old = prog.ses.image;
    CHECK(tap(B_PREV)); CHECK(!strcmp(ui_screen(), "PAGE"));
    /* Failsafe EIN geht nicht, solange die Position falsch ist */
    CHECK(tap(B_TILE0 + 1)); CHECK(!strcmp(ui_screen(), "MSG")); shot("26_failsafe_gesperrt"); CHECK(tap(B_OK));
    /* Softstart allein: schreibt genau dieses Feld */
    CHECK(tap(B_TILE0 + 0)); CHECK(!strcmp(ui_screen(), "EDIT")); CHECK(tap(B_SET1)); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_WRITE)); shot("27_softstart"); CHECK(tap(B_BACK));
    write_all();
    CHECK(reg(KST_F_SOFT_START) == 1 && shown(KST_F_UNCONT_POS) == 5000);
    { kst_image_t t = old; (void)kst_field_edit(&t, KST_F_SOFT_START, 1); CHECK(!memcmp(t.r, sim.reg, 32)); }
    /* Datei mit den alten Werten laden und zurückschreiben */
    CHECK(tap(B_MENU)); CHECK(tap(B_LOAD)); CHECK(tap(B_FILE0));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(!strcmp(ui_screen(), "CONFIRM")); CHECK(tap_for(B_HOLD, 2100)); CHECK(until("MSG", 20000)); CHECK(tap(B_OK));
    CHECK(!memcmp(old.r, sim.reg, 32));
    /* FS-Position: schlägt die Mitte vor, ABBRUCH lässt sie stehen */
    CHECK(tap(B_TILE0 + 2)); CHECK(!strcmp(ui_screen(), "EDIT")); shot("28_fs_position"); CHECK(tap(B_BACK));
    run(2); { int x, y; CHECK(!ui_press_id(B_WRITE, &x, &y)); }
    /* Position und Failsafe zusammen: die Position steht vor dem Einschalten im Servo */
    CHECK(tap(B_TILE0 + 2)); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_TILE0 + 1)); CHECK(!strcmp(ui_screen(), "EDIT")); CHECK(tap(B_SET1)); CHECK(tap(B_OK));
    while (!strcmp(ui_screen(), "WARN")) CHECK(tap(B_OK));
    CHECK(tap(B_WRITE)); CHECK(tap_for(B_HOLD, 2100));
    for (int n = 0; n < 20000 && strcmp(ui_screen(), "MSG"); ++n) {
        run(1);
        CHECK(reg(KST_F_ALLOW_UNCONT) == 0 || (shown(KST_F_UNCONT_POS) > 14900 && shown(KST_F_UNCONT_POS) < 15100));
    }
    CHECK(tap(B_OK)); CHECK(reg(KST_F_ALLOW_UNCONT) == 1);
    /* jetzt ist die alte Datei nicht mehr erlaubt, ALTE WERTE schon */
    CHECK(tap(B_MENU)); CHECK(tap(B_LOAD)); CHECK(tap(B_FILE0)); CHECK(!strcmp(ui_screen(), "MSG")); CHECK(tap(B_OK));
    CHECK(tap(B_MENU)); CHECK(tap(B_RESTORE)); CHECK(tap(B_YES)); CHECK(until("MSG", 20000)); CHECK(tap(B_OK));
    CHECK(!memcmp(old.r, sim.reg, 32));
    /* Gyro-Betrieb: die Meldung nennt den Grund */
    CHECK(tap(B_MENU)); CHECK(tap(B_LEAVE)); CHECK(tap(B_OK)); sim_power(&sim, false);
    { kst_image_t g = old; CHECK(kst_field_edit(&g, KST_F_GYRO, 1)); memcpy(sim.reg, g.r, 32); } connect_manual();
    CHECK(tap(B_TILE0 + 0)); CHECK(!strcmp(ui_screen(), "MSG")); shot("29_gesperrt"); CHECK(tap(B_OK));
    CHECK(sim.n_bad_frames == 0 && sim.n_bad_writes == 0 && gfx_errors == 0);
}

/* Wildes Tippen: keine Schreibzugriffe ohne 2-s-Halten, kein Wert außerhalb der Grenzen. */
static void t_monkey(const char *dir, bool fs_out)
{
    boot(dir, false); if (fs_out) ds113(); connect_manual();
    srand(7);
    for (int i = 0; i < 25000; ++i) {
        int id, bx, by;
        run(2);
        do { id = rand() % 60; } while (!ui_press_id(id, &bx, &by) && strcmp(ui_screen(), "BUSY"));
        if ((id == B_LEAVE || id == B_BACK) && rand() % 4) continue;
        const unsigned h = id == B_HOLD && rand() % 3 ? 2100 : 5 + (unsigned)rand() % 900;
        if (!strcmp(ui_screen(), "START") || !strcmp(ui_screen(), "WAIT")) sim_power(&sim, false), sim_power(&sim, true);
        const unsigned w = sim.n_writes;
        const bool conf = !strcmp(ui_screen(), "CONFIRM");
        ui_knob(rand() % 4 ? 0 : rand() % 41 - 20, rand() % 12 == 0);
        (void)tap_for(id, h);
        if (!strcmp(ui_screen(), "BUSY") && conf) CHECK(h >= 2000);
        (void)w;
        if (strcmp(ui_screen(), "WAIT") && strcmp(ui_screen(), "BUSY")) {
            kst_image_t im; memcpy(im.r, sim.reg, 32);
            kst_rules_t h = kst_limits_image(&im) & KST_RULES_HARD;
            if (fs_out && !kst_field_get(&im, KST_F_ALLOW_UNCONT) && shown(KST_F_UNCONT_POS) == 5000)
                h &= ~KST_RULE_BIT(KST_H_UNCONT_POS_SPAN);
            CHECK(h == 0);
        }
    }
    CHECK(gfx_errors == 0); CHECK(sim.n_bad_frames == 0 && sim.n_bad_writes == 0);
    printf("Zufallstest: %u Schreibframes, %u Verbindungen\n", sim.n_writes, sim.n_syncs);
}

int main(int argc, char **argv)
{
    char d[8][80];
    char root[] = "/tmp/kstXXXXXX";
    if (argc > 1) shots = argv[1];
    if (!mkdtemp(root)) return 2;
    for (int i = 0; i < 8; ++i) snprintf(d[i], sizeof(d[i]), "%s/%d", root, i);
    gfx_init(fb);
    t_rmt(); t_encoder(); t_texts(); t_ui(d[0]); t_switch(d[1]); t_torn(d[2]); t_unknown(d[3]); t_knob(d[5]); t_ds113(d[6]);
    shots = NULL;
    t_monkey(d[4], false); t_monkey(d[7], true);
    printf("%u Prüfungen, %u Fehler\n", n_checks, n_fail);
    return n_fail != 0;
}
