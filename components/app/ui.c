/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/*
 * Bedienung auf 800 x 480. Grundsatz: lesbar ohne Brille. Kleinste Schrift
 * 44 px (Ziffern knapp 4 mm auf 4,3 Zoll), Werte 92 px (8 mm), der Wert beim
 * Einstellen 190 px (16 mm). Schwarz auf hell.
 */
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "store.h"

#define C_BG    RGB(236, 238, 240)
#define C_CARD  RGB(255, 255, 255)
#define C_INK   RGB(0, 0, 0)
#define C_DIM   RGB(62, 70, 80)
#define C_BLUE  RGB(0, 70, 160)
#define C_CHG   RGB(255, 214, 80)
#define C_GREEN RGB(0, 112, 48)
#define C_RED   RGB(176, 16, 16)
#define C_OFF   RGB(206, 211, 216)
#define C_WHITE RGB(255, 255, 255)

/* --- Einstellbare Felder ---------------------------------------------------- */

typedef enum { K_NUM, K_BOOL, K_STEP } fkind_t;
typedef struct {
    kst_field_id_t id;
    const char *label, *unit;
    fkind_t kind;
    int16_t small, big;             /* Schritte in Anzeigeeinheiten */
    const char *w0, *w1;            /* Wörter für 0 und 1 */
} fdef_t;

#define N_FIELDS 16
#define PER_PAGE 4
static const fdef_t k_f[N_FIELDS] = {
    {KST_F_NEUTRAL, "Mitte", "µs", K_NUM, 10, 100, 0, 0},
    {KST_F_REVERSION, "Drehrichtung", "", K_BOOL, 0, 0, "NORMAL", "REVERS"},
    {KST_F_LEFT_ANGLE, "Winkel links", "", K_NUM, 1, 10, 0, 0},
    {KST_F_RIGHT_ANGLE, "Winkel rechts", "", K_NUM, 1, 10, 0, 0},
    {KST_F_PULSE_LOWER, "Puls min.", "µs", K_NUM, 10, 200, 0, 0},
    {KST_F_PULSE_UPPER, "Puls max.", "µs", K_NUM, 10, 200, 0, 0},
    {KST_F_SPD_SEL, "Tempolimit", "", K_BOOL, 0, 0, "AUS", "EIN"},
    {KST_F_SPD, "Tempo", "%", K_NUM, 10, 100, 0, 0},
    {KST_F_DUTY, "Max. Duty", "%", K_NUM, 1, 10, 0, 0},
    {KST_F_DEAD_BAND, "Dead Band", "µs", K_NUM, 2, 10, 0, 0},
    {KST_F_BOOST, "Boost", "µs", K_NUM, 125, 1000, 0, 0},
    {KST_F_STRETCH, "Stretch", "", K_STEP, 1, 1, 0, 0},
    {KST_F_SOFT_START, "Softstart", "", K_BOOL, 0, 0, "AUS", "EIN"},
    {KST_F_ALLOW_UNCONT, "Failsafe", "", K_BOOL, 0, 0, "AUS", "EIN"},
    {KST_F_UNCONT_POS, "FS-Position", "µs", K_NUM, 10, 200, 0, 0},
    {KST_F_UNCONT_TIME, "FS nach", "s", K_NUM, 1, 10, 0, 0},
};
static const char *const k_page[4] = {"Mitte und Weg", "Puls und Tempo", "Kraft und Regelung",
                                      "Anlauf und Failsafe"};

static const struct { kst_rule_t rule; const char *text; } k_warn[] = {
    {KST_S_DUTY_RAISED, "Mehr Duty: höherer Blockierstrom, das Servo wird heißer."},
    {KST_S_DUTY_BELOW_HALF, "Wenig Duty schwächt das Servo. Es hält das Ruder eventuell nicht."},
    {KST_S_BOOST_RAISED, "Mehr Boost kann Brummen und Erwärmung verursachen."},
    {KST_S_STRETCH_RAISED, "Mehr Stretch kann das Servo zum Schwingen bringen."},
    {KST_S_SOFT_START_OFF, "Ohne Softstart bewegt sich das Servo beim Einschalten ruckartig."},
    {KST_S_SPD_SEL_ON, "Das Servo läuft nur noch mit dem eingestellten Tempo."},
    {KST_S_SPD_SLOW, "Ein sehr langsames Servo kann zum Kontrollverlust führen."},
    {KST_S_DEAD_BAND_NARROWED, "Kleineres Dead Band kann Pendeln und Erwärmung verursachen."},
    {KST_S_DEAD_BAND_BELOW_1US, "Sehr kleines Dead Band: Pendeln und Erwärmung sind wahrscheinlich."},
    {KST_S_ALLOW_UNCONT_ON, "Ohne Signal fährt das Servo auf die Failsafe-Position."},
    {KST_S_UNCONT_POS_FAR, "Die Failsafe-Position liegt weit von der Mitte entfernt."},
    {KST_S_UNCONT_TIME_SHORT, "Schon kurze Aussetzer lösen die Failsafe-Bewegung aus."},
    {KST_S_LOWER_NEAR, "Puls min. liegt nah an der Mitte. Dort bleibt wenig Weg."},
    {KST_S_LOWER_MOVED, "Puls min. stark geändert. Der Weg je Knüppelausschlag ändert sich."},
    {KST_S_UPPER_NEAR, "Puls max. liegt nah an der Mitte. Dort bleibt wenig Weg."},
    {KST_S_UPPER_MOVED, "Puls max. stark geändert. Der Weg je Knüppelausschlag ändert sich."},
    {KST_S_NEUTRAL_MOVED, "Mitte verschoben. Eine Seite kommt näher an den Anschlag."},
    {KST_S_REVERSION_CHANGED, "Drehrichtung geändert. Vor dem Flug alle Ruder prüfen!"},
    {KST_S_LEFT_RAISED, "Mehr Weg links: Am Anschlag kann das Servo durchbrennen."},
    {KST_S_LEFT_SMALL, "Kleiner Winkel links: Voller Knüppel ergibt nur wenig Weg."},
    {KST_S_RIGHT_RAISED, "Mehr Weg rechts: Am Anschlag kann das Servo durchbrennen."},
    {KST_S_RIGHT_SMALL, "Kleiner Winkel rechts: Voller Knüppel ergibt nur wenig Weg."},
    {KST_S_GYRO_CHANGED, "Die Betriebsart Servo/Gyro ändert sich."},
    {KST_S_NARROW_BAND_GAIN, "Kleines Dead Band und mehr Verstärkung: Das Servo kann schwingen."},
    {KST_S_HIGH_DUTY_TRAVEL, "Viel Duty und mehr Weg: Blockieren kann das Servo zerstören."},
};
#define N_WARN (sizeof(k_warn) / sizeof(k_warn[0]))

/* --- Zustand ------------------------------------------------------------------ */

typedef enum { S_START, S_WAIT, S_PAGE, S_EDIT, S_WARN, S_CONFIRM, S_BUSY, S_MSG, S_MENU, S_FILES,
               S_ASK } screen_t;
static const char *const k_names[] = {"START", "WAIT", "PAGE", "EDIT", "WARN", "CONFIRM", "BUSY",
                                      "MSG", "MENU", "FILES", "ASK"};
typedef enum { BT_NORMAL, BT_REPEAT, BT_HOLD } bkind_t;
typedef struct { int16_t x, y, w, h; uint8_t id, kind, on; uint16_t bg, fg; char t[40]; } btn_t;

static prog_t *P;
static screen_t s_scr;
static bool s_redraw;
static uint32_t s_now;
static btn_t s_b[12];
static int s_nb, s_down = -1;
static bool s_touching, s_fired;
static uint32_t s_t_down, s_t_rep;
static int s_hold_px;

static kst_image_t s_draft;          /* geänderte Werte, noch nicht im Servo */
static int s_page, s_edit;
static uint16_t s_val, s_min, s_max; /* Rohwerte im Einstellbild */
static kst_rules_t s_rules;          /* noch zu bestätigende Hinweise */
static kst_image_t s_pending;        /* gilt nach den Hinweisen */
static bool s_pending_load;
static char s_type_note[48];
static int s_cpage;
static char s_files[STORE_MAX][STORE_NAME];
static int s_nfiles, s_fpage;
static char s_title[40], s_text[240];
static uint16_t s_msg_col;
static screen_t s_msg_next;
static enum { ASK_MARK, ASK_DISCARD_LEAVE, ASK_UNCHECKED, ASK_RESTORE } s_ask;
static char s_backup[STORE_NAME];    /* Backup dieser Verbindung */
static char s_mark[STORE_NAME];
static bool s_msg_restore, s_msg_lost;

static void go(screen_t s) { s_scr = s; s_redraw = true; s_down = -1; }

static void msg(const char *title, const char *text, uint16_t col, screen_t next)
{
    snprintf(s_title, sizeof(s_title), "%s", title);
    snprintf(s_text, sizeof(s_text), "%s", text);
    s_msg_col = col;
    s_msg_next = next;
    s_msg_restore = s_msg_lost = false;
    go(S_MSG);
}

/* --- Werte ---------------------------------------------------------------------- */

static bool editable(void) { return P->ses.fingerprint_ok && !P->ses.locked; }

static void fmt(const fdef_t *f, uint16_t raw, char *out, size_t n)
{
    const kst_field_t *k = kst_field(f->id);
    int32_t v = 0;
    if (f->kind == K_BOOL) { snprintf(out, n, "%s", raw ? f->w1 : f->w0); return; }
    if (!kst_field_display(f->id, raw, &v)) { snprintf(out, n, "?"); return; }
    if (k->unit == KST_UNIT_FACTOR) snprintf(out, n, "x%d", (int)v);
    else if (k->unit == KST_UNIT_TENTH_US || k->unit == KST_UNIT_TENTH_S || k->unit == KST_UNIT_TENTH_PERCENT)
        snprintf(out, n, "%d,%d", (int)(v / 10), (int)(v % 10));
    else snprintf(out, n, "%d", (int)v);
}

static int changes(void)
{
    int n = 0;
    for (int i = 0; i < N_FIELDS; ++i)
        if (kst_field_get(&s_draft, k_f[i].id) != kst_field_get(&P->ses.image, k_f[i].id)) n++;
    return n;
}

static kst_rules_t rules_of(const kst_image_t *img)
{
    kst_rules_t r = kst_limits_edit(&P->ses.image, img, 0, NULL);
    /* Harte Regeln gegen den jetzigen Stand, wie beim Schreiben; Hinweise gegen das Backup. */
    if (P->ses.has_backup) r = (r & KST_RULES_HARD) | kst_limits_edit(&P->ses.backup, img, 0, NULL);
    return r;
}

/* Was eine harte Regel verletzt. */
static const struct { uint8_t r; const char *t; } k_hard[] = {
    {KST_H_DUTY_HIGH, "Max. Duty liegt über 98 %."},
    {KST_H_DUTY_LOW, "Max. Duty liegt unter 10 %."},
    {KST_H_DUTY_COPY, "Max. Duty steht im Servo zweimal verschieden."},
    {KST_H_BOOST_HIGH, "Boost liegt über 3000 µs."},
    {KST_H_STRETCH_INDEX, "Stretch hat einen unbekannten Wert."},
    {KST_H_SPD_HIGH, "Tempo liegt über 100 %."},
    {KST_H_SPD_SEL_LOW_SPD, "Das Tempolimit braucht ein Tempo von mindestens 5 %."},
    {KST_H_UNCONT_POS_LOW, "Die FS-Position liegt unter 500 µs."},
    {KST_H_UNCONT_POS_HIGH, "Die FS-Position liegt über 2500 µs."},
    {KST_H_UNCONT_POS_SPAN, "Die FS-Position liegt nicht zwischen Puls min. und Puls max."},
    {KST_H_UNCONT_TIME_LOW, "FS nach liegt unter 0,4 s."},
    {KST_H_UNCONT_TIME_HIGH, "FS nach liegt über 13 s."},
    {KST_H_LOWER_LOW, "Puls min. liegt unter 500 µs."},
    {KST_H_LOWER_MARGIN, "Puls min. liegt zu nah an der Mitte."},
    {KST_H_UPPER_HIGH, "Puls max. liegt über 2500 µs."},
    {KST_H_UPPER_MARGIN, "Puls max. liegt zu nah an der Mitte."},
    {KST_H_SPAN, "Puls min. und Puls max. liegen zu nah beieinander."},
    {KST_H_NEUTRAL_LOW, "Die Mitte liegt unter 1360 µs."},
    {KST_H_NEUTRAL_HIGH, "Die Mitte liegt über 1640 µs."},
    {KST_H_LEFT_ZERO, "Der Winkel links ist 0."},
    {KST_H_RIGHT_ZERO, "Der Winkel rechts ist 0."},
    {KST_H_GYRO_MODE, "Das Servo steht auf Gyro-Betrieb."},
};

static const char *hard_text(kst_rules_t r)
{
    for (unsigned i = 0; i < sizeof(k_hard) / sizeof(k_hard[0]); ++i)
        if (r & KST_RULE_BIT(k_hard[i].r)) return k_hard[i].t;
    return "Dieser Wert ist nicht erlaubt.";
}

static bool allowed(uint16_t raw)
{
    kst_image_t t = s_draft;
    int32_t v;
    return kst_field_edit(&t, k_f[s_edit].id, raw) && kst_field_display(k_f[s_edit].id, raw, &v)
           && (rules_of(&t) & KST_RULES_HARD) == 0u;
}

/* Der erlaubte Bereich rund um den jetzigen Wert. */
static bool range(void)
{
    const kst_field_id_t id = k_f[s_edit].id;
    const uint16_t was = kst_field_get(&s_draft, id), top = kst_field_raw_max(id);
    const bool ok = allowed(was);
    uint16_t cur = was;
    int32_t mid = 0;
    s_val = was;
    if (k_f[s_edit].kind == K_BOOL) { s_min = 0; s_max = 1; return ok ? allowed(!was) : false; }
    if (!ok || !((was > 0u && allowed((uint16_t)(was - 1u))) || (was < top && allowed((uint16_t)(was + 1u))))) {
        /* Der Wert steht allein außerhalb: FS-Position mit der Mitte
         * vorschlagen, sonst den nächsten erlaubten Wert. */
        if (!(id == KST_F_UNCONT_POS && kst_field_display(KST_F_NEUTRAL, kst_field_get(&s_draft, KST_F_NEUTRAL), &mid)
              && kst_field_raw_from_display(id, mid, &cur) && allowed(cur))) {
            unsigned d = 1;
            for (; d <= top; ++d) {
                if (was >= d && allowed((uint16_t)(was - d))) { cur = (uint16_t)(was - d); break; }
                if (was + d <= top && allowed((uint16_t)(was + d))) { cur = (uint16_t)(was + d); break; }
            }
            if (d > top) return false;
        }
        s_val = cur;
    }
    for (s_min = cur; s_min > 0u && allowed((uint16_t)(s_min - 1u)); --s_min) { }
    for (s_max = cur; s_max < top && allowed((uint16_t)(s_max + 1u)); ++s_max) { }
    return true;
}

static void step_value(int dir, bool big)
{
    const fdef_t *f = &k_f[s_edit];
    int32_t v = 0, lo = 0, hi = 0;
    uint16_t raw = s_val;
    (void)kst_field_display(f->id, s_min, &lo);
    (void)kst_field_display(f->id, s_max, &hi);
    const int up = hi >= lo ? dir : -dir;      /* Dead Band läuft im Register rückwärts */
    if (f->kind == K_STEP) {
        if ((dir > 0 && s_val < s_max)) s_val++;
        if ((dir < 0 && s_val > s_min)) s_val--;
        return;
    }
    (void)kst_field_display(f->id, s_val, &v);
    v += dir * (big ? f->big : f->small);
    if (v < (lo < hi ? lo : hi)) v = lo < hi ? lo : hi;
    if (v > (lo < hi ? hi : lo)) v = lo < hi ? hi : lo;
    if (!kst_field_raw_from_display(f->id, v, &raw) || raw == s_val) raw = (uint16_t)(s_val + up);
    if (raw > s_max) raw = raw > 60000u ? s_min : s_max;
    if (raw < s_min) raw = s_min;
    s_val = raw;
}

/* --- Zeichnen ------------------------------------------------------------------- */

static void draw_btn(const btn_t *b, bool pressed)
{
    uint16_t bg = b->on ? b->bg : C_OFF, fg = b->on ? b->fg : C_DIM;
    if (pressed && b->kind != BT_HOLD) { bg = C_INK; fg = C_WHITE; }
    gfx_round(b->x, b->y, b->w, b->h, 12, bg);
    gfx_fit(&font_m, &font_s, b->x + b->w / 2, b->y + b->h / 2, b->w - 12, AL_CENTER, fg, b->t);
}

static void btn(int id, int x, int y, int w, int h, uint16_t bg, uint16_t fg, bkind_t k, bool on,
                const char *t)
{
    btn_t *b = &s_b[s_nb++];
    *b = (btn_t){(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)id, (uint8_t)k, on, bg, fg, {0}};
    snprintf(b->t, sizeof(b->t), "%s", t);
    draw_btn(b, false);
}

static void title(const char *t, const char *right, uint16_t bg)
{
    gfx_rect(0, 0, GFX_W, 70, bg);
    const int w = right ? gfx_width(&font_s, right) + 24 : 0;
    gfx_fit(&font_m, &font_s, 16, 33, GFX_W - 32 - w, AL_LEFT, C_WHITE, t);
    if (right) gfx_text(&font_s, GFX_W - 16, 33 - font_s.cap_h / 2, AL_RIGHT, C_WHITE, right);
}

static void draw_page(void)
{
    char num[32], t[32];
    const int n = changes();
    snprintf(num, sizeof(num), "%d/4", s_page + 1);
    title(k_page[s_page], num, editable() ? C_BLUE : C_RED);
    for (int i = 0; i < PER_PAGE; ++i) {
        const fdef_t *f = &k_f[s_page * PER_PAGE + i];
        const int x = 8 + (i & 1) * 396, y = 74 + (i >> 1) * 162, w = 388, h = 154;
        const uint16_t raw = kst_field_get(&s_draft, f->id);
        const bool chg = raw != kst_field_get(&P->ses.image, f->id);
        char v[16];
        btn_t *b = &s_b[s_nb++];
        memset(b, 0, sizeof(*b));
        b->x = (int16_t)x; b->y = (int16_t)y; b->w = (int16_t)w; b->h = (int16_t)h;
        b->id = (uint8_t)(B_TILE0 + i); b->on = 1; b->kind = BT_NORMAL;
        fmt(f, raw, v, sizeof(v));
        gfx_round(x, y, w, h, 12, chg ? C_CHG : C_CARD);
        gfx_fit(&font_s, &font_s, x + 18, y + 34, w - 36 - (*f->unit ? 70 : 0), AL_LEFT, C_DIM, f->label);
        if (*f->unit) gfx_text(&font_s, x + w - 16, y + 34 - font_s.cap_h / 2, AL_RIGHT, C_DIM, f->unit);
        gfx_fit(&font_l, &font_m, x + 18, y + 103, w - 28, AL_LEFT, C_INK, v);
    }
    btn(B_PREV, 8, 400, 104, 72, C_BLUE, C_WHITE, BT_NORMAL, true, "<");
    btn(B_NEXT, 120, 400, 104, 72, C_BLUE, C_WHITE, BT_NORMAL, true, ">");
    btn(B_MENU, 232, 400, 196, 72, C_DIM, C_WHITE, BT_NORMAL, true, "MENÜ");
    if (!editable()) snprintf(t, sizeof(t), "NUR LESEN");
    else if (n) snprintf(t, sizeof(t), "SCHREIBEN %d", n);
    else snprintf(t, sizeof(t), "SCHREIBEN");
    btn(B_WRITE, 436, 400, 356, 72, C_GREEN, C_WHITE, BT_NORMAL, editable() && n > 0, t);
}

static void draw_edit_value(void)
{
    const fdef_t *f = &k_f[s_edit];
    char v[16];
    fmt(f, s_val, v, sizeof(v));
    gfx_rect(0, 70, GFX_W, 198, C_CARD);
    const int uw = *f->unit ? gfx_width(&font_m, f->unit) + 16 : 0;
    const int w = gfx_width(&font_x, v);
    const int x = (GFX_W - w - uw) / 2;
    gfx_text(&font_x, x, 98, AL_LEFT, C_INK, v);
    if (uw) gfx_text(&font_m, x + w + 16, 98 + font_x.cap_h - font_m.cap_h, AL_LEFT, C_DIM, f->unit);
}

static void draw_edit(void)
{
    const fdef_t *f = &k_f[s_edit];
    char a[16], b[16], t[64];
    fmt(f, kst_field_get(&P->ses.image, f->id), a, sizeof(a));
    snprintf(t, sizeof(t), "bisher %s", a);
    title(f->label, t, C_BLUE);
    if (f->kind == K_BOOL) {
        btn(B_SET0, 8, 120, 388, 200, s_val ? C_CARD : C_GREEN, s_val ? C_INK : C_WHITE, BT_NORMAL,
            allowed(0), f->w0);
        btn(B_SET1, 404, 120, 388, 200, s_val ? C_GREEN : C_CARD, s_val ? C_WHITE : C_INK, BT_NORMAL,
            allowed(1), f->w1);
    } else {
        draw_edit_value();
        fmt(f, s_min, a, sizeof(a));
        fmt(f, s_max, b, sizeof(b));
        if (f->id == KST_F_DEAD_BAND) snprintf(t, sizeof(t), "erlaubt %s bis %s %s", b, a, f->unit);
        else snprintf(t, sizeof(t), "erlaubt %s bis %s %s", a, b, f->unit);
        gfx_text(&font_s, GFX_W / 2, 282, AL_CENTER, C_DIM, t);
        if (f->kind == K_STEP) {
            btn(B_M1, 8, 326, 388, 76, C_DIM, C_WHITE, BT_REPEAT, true, "−");
            btn(B_P1, 404, 326, 388, 76, C_DIM, C_WHITE, BT_REPEAT, true, "+");
        } else {
            const bool tenth = kst_field(f->id)->unit == KST_UNIT_TENTH_US
                || kst_field(f->id)->unit == KST_UNIT_TENTH_S || kst_field(f->id)->unit == KST_UNIT_TENTH_PERCENT;
            static const uint8_t ids[4] = {B_M2, B_M1, B_P1, B_P2};
            for (int i = 0; i < 4; ++i) {
                const int s = (i == 0 || i == 3) ? f->big : f->small;
                const char *sign = i < 2 ? "−" : "+";
                if (tenth && s % 10) snprintf(t, sizeof(t), "%s%d,%d", sign, s / 10, s % 10);
                else snprintf(t, sizeof(t), "%s%d", sign, tenth ? s / 10 : s);
                btn(ids[i], 8 + i * 198, 326, 190, 76, C_DIM, C_WHITE, BT_REPEAT, true, t);
            }
        }
    }
    btn(B_BACK, 8, 410, 388, 64, C_OFF, C_INK, BT_NORMAL, true, "ABBRUCH");
    btn(B_OK, 404, 410, 388, 64, C_GREEN, C_WHITE, BT_NORMAL, true, "ÜBERNEHMEN");
}

static void draw_confirm(void)
{
    int idx[N_FIELDS], n = 0;
    char num[32];
    for (int i = 0; i < N_FIELDS; ++i)
        if (kst_field_get(&s_draft, k_f[i].id) != kst_field_get(&P->ses.image, k_f[i].id)) idx[n++] = i;
    const int pages = (n + 3) / 4;
    snprintf(num, sizeof(num), "%d/%d", s_cpage + 1, pages);
    title("Ins Servo schreiben?", pages > 1 ? num : NULL, C_BLUE);
    for (int r = 0; r < 4 && s_cpage * 4 + r < n; ++r) {
        const fdef_t *f = &k_f[idx[s_cpage * 4 + r]];
        char a[16], b[16], t[48];
        const int y = 74 + r * 78;
        fmt(f, kst_field_get(&P->ses.image, f->id), a, sizeof(a));
        fmt(f, kst_field_get(&s_draft, f->id), b, sizeof(b));
        snprintf(t, sizeof(t), "%s → %s", a, b);
        gfx_round(8, y, 784, 72, 10, C_CARD);
        gfx_text(&font_s, 22, y + 36 - font_s.cap_h / 2, AL_LEFT, C_DIM, f->label);
        gfx_fit(&font_m, &font_s, 780, y + 36, 440, AL_RIGHT, C_INK, t);
    }
    btn(B_BACK, 8, 396, 240, 76, C_OFF, C_INK, BT_NORMAL, true, "ZURÜCK");
    if (s_cpage + 1 < pages) btn(B_MORE, 256, 396, 536, 76, C_BLUE, C_WHITE, BT_NORMAL, true, "WEITER");
    else btn(B_HOLD, 256, 396, 536, 76, C_GREEN, C_WHITE, BT_HOLD, true, "2 s HALTEN");
}

static void draw_start(void)
{
    title("KST-Servo-Programmer", NULL, C_BLUE);
    if (P->use_switch) {
        gfx_wrap(&font_m, 400, 92, 776, 62, AL_CENTER, C_INK, "Ein Servo anstecken,\ndann VERBINDEN.");
    } else {
        gfx_wrap(&font_m, 400, 92, 776, 62, AL_CENTER, C_INK, "Erst VERBINDEN tippen,\ndann Servo anstecken.");
    }
    btn(B_CONNECT, 60, 228, 680, 150, C_GREEN, C_WHITE, BT_NORMAL, true, "VERBINDEN");
    if (P->has_switch) btn(B_SWITCH, 60, 400, 680, 68, C_OFF, C_INK, BT_NORMAL, true,
        P->use_switch ? "Servostrom: Schalter" : "Servostrom: von Hand");
}

static void draw_wait(void)
{
    title("Verbinden", NULL, C_BLUE);
    if (P->state == PS_READ) {
        gfx_wrap(&font_m, 400, 150, 776, 70, AL_CENTER, C_INK, "Servo gefunden.\nWerte werden gelesen ...");
    } else if (P->use_switch) {
        gfx_wrap(&font_m, 400, 150, 776, 70, AL_CENTER, C_INK, "Servostrom wird geschaltet ...");
    } else {
        gfx_wrap(&font_m, 400, 130, 776, 76, AL_CENTER, C_INK, "Servo JETZT anstecken\noder einschalten.");
    }
    btn(B_BACK, 200, 396, 400, 76, C_OFF, C_INK, BT_NORMAL, true, "ABBRUCH");
}

static void draw_menu(void)
{
    title("Menü", NULL, C_BLUE);
    const bool ok = editable();
    static const struct { uint8_t id; const char *t; } m[6] = {
        {B_SAVE, "SPEICHERN"}, {B_LOAD, "LADEN"}, {B_VERIFY, "PRÜFEN"}, {B_RESTORE, "ALTE WERTE"},
        {B_DISCARD, "VERWERFEN"}, {B_LEAVE, "TRENNEN"}};
    for (int i = 0; i < 6; ++i) {
        bool on = true;
        if (m[i].id == B_LOAD) on = ok;
        if (m[i].id == B_DISCARD) on = changes() > 0;
        if (m[i].id == B_RESTORE) on = P->ses.locked || memcmp(&P->ses.image, &P->ses.backup, sizeof(kst_image_t)) != 0;
        btn(m[i].id, 8 + (i & 1) * 396, 78 + (i >> 1) * 104, 388, 96, m[i].id == B_LEAVE ? C_RED : C_BLUE,
            C_WHITE, BT_NORMAL, on, m[i].t);
    }
    btn(B_BACK, 8, 396, 784, 76, C_OFF, C_INK, BT_NORMAL, true, "ZURÜCK");
}

static void draw_files(void)
{
    char num[32];
    const int pages = (s_nfiles + 3) / 4;
    snprintf(num, sizeof(num), "%d/%d", s_fpage + 1, pages ? pages : 1);
    title("Datei laden", num, C_BLUE);
    if (!s_nfiles) gfx_text(&font_m, 400, 200, AL_CENTER, C_INK, "Keine Dateien.");
    for (int r = 0; r < 4 && s_fpage * 4 + r < s_nfiles; ++r) {
        char t[STORE_NAME + 12];
        const char *n = s_files[s_fpage * 4 + r];
        const bool bak = strncmp(n, "BAK", 3) == 0;
        snprintf(t, sizeof(t), "%.*s%s", (int)(strlen(n) - 4), n, bak ? "  (Backup)" : "");
        btn(B_FILE0 + r, 8, 74 + r * 80, 784, 74, C_CARD, C_INK, BT_NORMAL, true, t);
    }
    btn(B_PREV, 8, 400, 180, 72, C_BLUE, C_WHITE, BT_NORMAL, s_fpage > 0, "<");
    btn(B_NEXT, 196, 400, 180, 72, C_BLUE, C_WHITE, BT_NORMAL, s_fpage + 1 < pages, ">");
    btn(B_BACK, 384, 400, 408, 72, C_OFF, C_INK, BT_NORMAL, true, "ZURÜCK");
}

static void draw_warn(void)
{
    const char *t = s_type_note;
    if (!s_type_note[0])
        for (unsigned i = 0; i < N_WARN; ++i) if (s_rules & KST_RULE_BIT(k_warn[i].rule)) { t = k_warn[i].text; break; }
    title("Achtung", s_pending_load ? "Datei" : k_f[s_edit].label, C_RED);
    gfx_wrap(&font_m, 400, 110, 770, 72, AL_CENTER, C_INK, t);
    btn(B_BACK, 8, 396, 388, 76, C_OFF, C_INK, BT_NORMAL, true, "ABBRUCH");
    btn(B_OK, 404, 396, 388, 76, C_RED, C_WHITE, BT_NORMAL, true, "TROTZDEM");
}

static void draw_msg(void)
{
    title(s_title, NULL, s_msg_col);
    gfx_wrap(&font_m, 400, 100, 776, 68, AL_CENTER, C_INK, s_text);
    if (s_msg_restore) btn(B_RESTORE, 8, 396, 784, 76, C_RED, C_WHITE, BT_NORMAL, true, "ALTE WERTE ZURÜCK");
    else btn(B_OK, 200, 396, 400, 76, C_BLUE, C_WHITE, BT_NORMAL, true, "OK");
}

static void draw_ask(void)
{
    const char *t = "", *yes = "JA";
    char b[200];
    switch (s_ask) {
    case ASK_MARK:
        snprintf(b, sizeof(b), "Das letzte Schreiben wurde unterbrochen. Nur beim selben Servo: %.*s laden?",
                 (int)(strlen(s_mark) > 4 ? strlen(s_mark) - 4 : 0), s_mark);
        t = b; yes = "LADEN"; break;
    case ASK_DISCARD_LEAVE: t = "Geänderte Werte sind noch nicht geschrieben. Trotzdem trennen?"; yes = "TRENNEN"; break;
    case ASK_UNCHECKED: t = "Zurückspielen geht nur ohne geprüfte Reihenfolge. Trotzdem?"; break;
    case ASK_RESTORE: t = "Alle Werte von vor dem ersten Schreiben wiederherstellen?"; break;
    }
    title("Frage", NULL, C_BLUE);
    gfx_wrap(&font_m, 400, 100, 770, 70, AL_CENTER, C_INK, t);
    btn(B_NO, 8, 396, 388, 76, C_OFF, C_INK, BT_NORMAL, true, "NEIN");
    btn(B_YES, 404, 396, 388, 76, s_ask == ASK_DISCARD_LEAVE ? C_RED : C_GREEN, C_WHITE, BT_NORMAL, true, yes);
}

static void draw(void)
{
    s_nb = 0;
    gfx_rect(0, 0, GFX_W, GFX_H, C_BG);
    switch (s_scr) {
    case S_START: draw_start(); break;
    case S_WAIT: draw_wait(); break;
    case S_PAGE: draw_page(); break;
    case S_EDIT: draw_edit(); break;
    case S_WARN: draw_warn(); break;
    case S_CONFIRM: draw_confirm(); break;
    case S_BUSY:
        title(s_title, NULL, C_RED);
        gfx_wrap(&font_m, 400, 150, 776, 76, AL_CENTER, C_INK,
                 P->op == OP_VERIFY ? "Bitte warten ..." : "Servo NICHT abziehen!\nStrom NICHT ausschalten!");
        break;
    case S_MSG: draw_msg(); break;
    case S_MENU: draw_menu(); break;
    case S_FILES: draw_files(); break;
    case S_ASK: draw_ask(); break;
    }
}

/* --- Abläufe ---------------------------------------------------------------------- */

static void busy(const char *t) { snprintf(s_title, sizeof(s_title), "%s", t); go(S_BUSY); }

static void next_warning(void)
{
    if (s_type_note[0] || s_rules) { go(S_WARN); return; }
    s_draft = s_pending;
    if (s_pending_load && changes() == 0) {
        msg("Datei geladen", "Das Servo hat diese Werte schon.", C_GREEN, S_PAGE);
    } else if (s_pending_load) {
        s_cpage = 0;
        go(S_CONFIRM);
    } else {
        go(S_PAGE);
    }
}

static void load_file(const char *name)
{
    static kst_file_t file;
    static kst_file_load_t ld;
    if (!store_load(name, &file)) {
        msg("Fehler", "Die Datei ist beschädigt oder keine KST-Servodatei.", C_RED, S_PAGE);
        return;
    }
    if (kst_file_load(&file, &P->ses.image, &P->ses.backup, file.type, &ld) != KST_FILE_LOAD_OK
        || (rules_of(&ld.target) & KST_RULES_HARD) != 0u) {
        msg("Abgelehnt", "Ein Wert der Datei liegt außerhalb der erlaubten Grenzen.", C_RED, S_PAGE);
        return;
    }
    s_type_note[0] = 0;
    if (file.type != KST_TYPE_NONE)
        snprintf(s_type_note, sizeof(s_type_note), "Datei für Servotyp %s. Passt das?", kst_type_name(file.type));
    s_pending = ld.target;
    s_pending_load = true;
    s_rules = ld.rules & ~KST_RULES_HARD;
    next_warning();
}

static void take_edit(void)
{
    const kst_field_id_t id = k_f[s_edit].id;
    kst_image_t base = s_draft;
    if (s_val == kst_field_get(&s_draft, id)) { go(S_PAGE); return; }
    s_pending = s_draft;
    (void)kst_field_edit(&s_pending, id, s_val);
    /* Nur die Hinweise, die dieses Feld auslöst. */
    (void)kst_field_edit(&base, id, kst_field_get(&P->ses.backup, id));
    s_rules = rules_of(&s_pending) & ~KST_RULES_HARD & ~rules_of(&base);
    s_pending_load = false;
    s_type_note[0] = 0;
    next_warning();
}

static void do_write(void)
{
    /* Erst das Backup, dann der Merker, dann das Servo. */
    if (!s_backup[0] && !store_save(&P->ses.backup, true, s_backup)) {
        s_backup[0] = 0;
        msg("Nicht geschrieben", "Das Backup ließ sich nicht speichern. Das Servo ist unverändert.", C_RED, S_PAGE);
        return;
    }
    if (!store_mark(s_backup)) {
        msg("Nicht geschrieben", "Speicher voll oder Karte fehlt. Das Servo ist unverändert.", C_RED, S_PAGE);
        return;
    }
    const kst_image_t t = s_draft;
    busy("Schreiben läuft");
    (void)prog_write(P, &t);
}

static void do_restore(bool unchecked)
{
    busy("Alte Werte zurück");
    (void)prog_restore(P, unchecked);
}

static void leave(void)
{
    const bool w = P->wrote, sw = P->use_switch;
    prog_disconnect(P);
    if (sw) msg("Getrennt", w ? "Servostrom ist aus. Servo abziehen. Neue Werte gelten ab dem nächsten Einschalten."
                             : "Servostrom ist aus. Servo abziehen.", C_GREEN, S_START);
    else msg("Getrennt", w ? "Jetzt Servo abziehen. Neue Werte gelten ab dem nächsten Einschalten."
                           : "Jetzt Servo abziehen.", C_GREEN, S_START);
}

static void connected(void)
{
    static kst_file_t f;
    s_draft = P->ses.image;
    s_page = 0;
    s_backup[0] = 0;
    if (!P->ses.fingerprint_ok) {
        msg("Nur lesen", "Unbekanntes Servo. Werte werden gezeigt, aber nicht geändert.", C_RED, S_PAGE);
        return;
    }
    if (store_marked(s_mark)) {
        if (!store_load(s_mark, &f) || memcmp(&f.image, &P->ses.image, sizeof(f.image)) == 0) store_unmark();
        else { s_ask = ASK_MARK; go(S_ASK); return; }
    }
    go(S_PAGE);
}

static void finished(prog_op_t op, kst_ses_t r)
{
    char t[120];
    if (op == OP_CONNECT) {
        if (r == KST_SES_OK) { connected(); return; }
        if (r == KST_SES_ERR_ABORTED) { go(S_START); return; }
        if (P->line_bad && *P->line_bad) {
            msg("Leitung gestört", "Die Signalleitung hat einen Kurzschluss oder ist falsch angeschlossen.", C_RED, S_START);
            return;
        }
        msg("Kein Servo", P->use_switch
            ? "Keine Antwort. Stecker, Servostrom und Schalter prüfen."
            : "Keine Antwort. Servo abziehen, Kabel prüfen, neu versuchen.", C_RED, S_START);
        return;
    }
    if (op == OP_VERIFY) {
        if (r == KST_SES_OK) msg("Geprüft", "Alle Werte im Servo stimmen.", C_GREEN, S_PAGE);
        else if (r == KST_SES_ERR_VERIFY) { msg("Abweichung", "Das Servo enthält andere Werte als gelesen.", C_RED, S_PAGE); s_msg_lost = true; }
        else { msg("Keine Antwort", "Bitte Servo abziehen und neu verbinden.", C_RED, S_PAGE); s_msg_lost = true; }
        return;
    }
    if (r == KST_SES_OK) {
        const bool all_old = op == OP_RESTORE;
        s_draft = P->ses.image;
        store_unmark();
        snprintf(t, sizeof(t), "%s", all_old ? "Die alten Werte sind wieder im Servo."
                 : "Geschrieben und geprüft. Gilt ab dem nächsten Einschalten des Servos.");
        msg("Fertig", t, C_GREEN, S_PAGE);
        return;
    }
    if (op == OP_RESTORE && r == KST_SES_ERR_UNCONFIRMED) { s_ask = ASK_UNCHECKED; go(S_ASK); return; }
    if (r == KST_SES_ERR_NO_PLAN) {
        store_unmark();
        msg("Nicht geschrieben", P->ses.plan_result == KST_PLAN_ERR_TOO_COMPLEX
            ? "Zu viele Änderungen auf einmal. Bitte in Schritten schreiben."
            : "Für diese Werte gibt es keine sichere Reihenfolge.", C_RED, S_PAGE);
        return;
    }
    if (r == KST_SES_ERR_ROLLED_BACK || r == KST_SES_ERR_WRITE_FAILED) {
        /* Das Servo hält einen gültigen Stand: image. */
        store_unmark();
        msg("Fehler", "Ein Wert ließ sich nicht schreiben. Geänderte Werte sind gelb markiert.", C_RED, S_PAGE);
        return;
    }
    if (P->ses.locked) {
        msg("Schreiben gestört", "Der Inhalt des Servos ist unklar. Bitte die alten Werte zurückspielen.", C_RED, S_PAGE);
        s_msg_restore = op == OP_WRITE;
        if (op == OP_RESTORE) {
            snprintf(s_text, sizeof(s_text), "Zurückspielen misslungen. Neu verbinden, dann Backup %.6s laden.", s_backup);
            s_msg_lost = true;
        }
        return;
    }
    msg("Keine Antwort", "Bitte Servo abziehen und neu verbinden.", C_RED, S_PAGE);
    s_msg_lost = true;
}

static void pressed(int id)
{
    switch (s_scr) {
    case S_START:
        if (id == B_CONNECT) { prog_connect(P); go(S_WAIT); }
        if (id == B_SWITCH) { P->use_switch = !P->use_switch; (void)store_set_switch(P->use_switch); s_redraw = true; }
        break;
    case S_WAIT:
        if (id == B_BACK) prog_abort(P);
        break;
    case S_PAGE:
        if (id == B_PREV) { s_page = (s_page + 3) % 4; s_redraw = true; }
        if (id == B_NEXT) { s_page = (s_page + 1) % 4; s_redraw = true; }
        if (id == B_MENU) go(S_MENU);
        if (id == B_WRITE) { s_cpage = 0; go(S_CONFIRM); }
        if (id >= B_TILE0 && id < B_TILE0 + PER_PAGE && editable()) {
            s_edit = s_page * PER_PAGE + id - B_TILE0;
            if (range()) go(S_EDIT);
            else {
                kst_image_t t = s_draft;
                kst_rules_t r = rules_of(&t) & KST_RULES_HARD;
                if (!r && k_f[s_edit].kind == K_BOOL) {
                    (void)kst_field_edit(&t, k_f[s_edit].id, !kst_field_get(&t, k_f[s_edit].id));
                    r = rules_of(&t) & KST_RULES_HARD;
                }
                msg("Gesperrt", hard_text(r), C_RED, S_PAGE);
            }
        }
        break;
    case S_EDIT:
        if (id == B_M2 || id == B_M1) { step_value(-1, id == B_M2); draw_edit_value(); }
        if (id == B_P1 || id == B_P2) { step_value(1, id == B_P2); draw_edit_value(); }
        if (id == B_SET0 || id == B_SET1) { s_val = id == B_SET1; s_redraw = true; }
        if (id == B_BACK) go(S_PAGE);
        if (id == B_OK) take_edit();
        break;
    case S_WARN:
        if (id == B_BACK) { s_rules = 0; s_type_note[0] = 0; go(S_PAGE); }
        if (id == B_OK) {
            if (s_type_note[0]) { s_type_note[0] = 0; }
            else {
                kst_rules_t done = s_rules;   /* unbekannte Regeln nie hängen lassen */
                for (unsigned i = 0; i < N_WARN; ++i)
                    if (s_rules & KST_RULE_BIT(k_warn[i].rule)) { done = KST_RULE_BIT(k_warn[i].rule); break; }
                s_rules &= ~done;
            }
            next_warning();
        }
        break;
    case S_CONFIRM:
        if (id == B_BACK) go(S_PAGE);
        if (id == B_MORE) { s_cpage++; s_redraw = true; }
        if (id == B_HOLD) do_write();
        break;
    case S_MSG:
        if (id == B_RESTORE) do_restore(false);
        if (id == B_OK) {
            if (s_msg_lost) { prog_disconnect(P); go(S_START); }
            else go(s_msg_next);
        }
        break;
    case S_MENU:
        if (id == B_BACK) go(S_PAGE);
        if (id == B_SAVE) {
            char n[STORE_NAME], t[80];
            const bool ok = store_save(&P->ses.image, false, n);
            snprintf(t, sizeof(t), "Die Werte des Servos sind gespeichert als %.*s", (int)strlen(n) - 4, n);
            if (ok) msg("Gespeichert", t, C_GREEN, S_PAGE);
            else msg("Fehler", "Speichern nicht möglich. Karte prüfen.", C_RED, S_PAGE);
        }
        if (id == B_LOAD) { s_nfiles = store_list(s_files, STORE_MAX); s_fpage = 0; go(S_FILES); }
        if (id == B_VERIFY) { busy("Prüfen"); (void)prog_verify(P); s_redraw = true; }
        if (id == B_RESTORE) { s_ask = ASK_RESTORE; go(S_ASK); }
        if (id == B_DISCARD) { s_draft = P->ses.image; go(S_PAGE); }
        if (id == B_LEAVE) { if (changes()) { s_ask = ASK_DISCARD_LEAVE; go(S_ASK); } else leave(); }
        break;
    case S_FILES:
        if (id == B_BACK) go(S_MENU);
        if (id == B_PREV) { s_fpage--; s_redraw = true; }
        if (id == B_NEXT) { s_fpage++; s_redraw = true; }
        if (id >= B_FILE0 && id < B_FILE0 + 4) load_file(s_files[s_fpage * 4 + id - B_FILE0]);
        break;
    case S_ASK:
        if (id == B_NO) { if (s_ask == ASK_MARK) store_unmark(); go(S_PAGE); }
        if (id == B_YES) {
            if (s_ask == ASK_MARK) load_file(s_mark);
            else if (s_ask == ASK_DISCARD_LEAVE) leave();
            else do_restore(s_ask == ASK_UNCHECKED);
        }
        break;
    case S_BUSY: break;
    }
}

/* --- Takt und Berührung --------------------------------------------------------------- */

void ui_init(prog_t *p)
{
    P = p;
    P->use_switch = P->has_switch && store_get_switch();
    go(S_START);
}

const char *ui_screen(void) { return k_names[s_scr]; }

bool ui_press_id(int id, int *x, int *y)
{
    for (int i = 0; i < s_nb; ++i)
        if (s_b[i].id == id && s_b[i].on) { *x = s_b[i].x + s_b[i].w / 2; *y = s_b[i].y + s_b[i].h / 2; return true; }
    return false;
}

static bool inside(const btn_t *b, int x, int y)
{
    return x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

void ui_touch(bool down, int x, int y)
{
    if (down && !s_touching) {                     /* aufgesetzt */
        s_touching = true;
        s_fired = false;
        s_down = -1;
        if (s_redraw) return;                      /* Bild wechselt gerade */
        for (int i = 0; i < s_nb; ++i) if (s_b[i].on && inside(&s_b[i], x, y)) s_down = i;
        if (s_down < 0) return;
        s_t_down = s_t_rep = s_now;
        s_hold_px = 0;
        if (s_b[s_down].id < B_TILE0) draw_btn(&s_b[s_down], true);
        if (s_b[s_down].kind == BT_REPEAT) { s_t_rep = s_now + 450u; pressed(s_b[s_down].id); }
    } else if (down && s_down >= 0) {              /* gehalten */
        const btn_t b = s_b[s_down];
        if (!inside(&b, x, y)) {                   /* abgerutscht: nichts auslösen */
            if (b.id < B_TILE0) draw_btn(&b, false);
            s_down = -1;
            return;
        }
        if (b.kind == BT_REPEAT && (int32_t)(s_now - s_t_rep) >= 0) {
            s_t_rep = s_now + (s_now - s_t_down > 2200u ? 60u : 130u);
            pressed(b.id);
        }
        if (b.kind == BT_HOLD && !s_fired) {
            const uint32_t t = s_now - s_t_down;
            const int px = (int)(t >= 2000u ? (uint32_t)b.w : t * (uint32_t)b.w / 2000u);
            if (px >= s_hold_px + 12 || t >= 2000u) {
                s_hold_px = px;
                gfx_round(b.x, b.y, b.w, b.h, 12, C_GREEN);
                gfx_round(b.x, b.y, px, b.h, px > 24 ? 12 : 0, C_RED);
                gfx_fit(&font_m, &font_s, b.x + b.w / 2, b.y + b.h / 2, b.w - 12, AL_CENTER, C_WHITE, b.t);
            }
            if (t >= 2000u) { s_fired = true; s_down = -1; pressed(b.id); }
        }
    } else if (!down && s_touching) {              /* losgelassen */
        const int i = s_down;
        s_touching = false;
        s_down = -1;
        if (i < 0 || s_fired) return;
        if (s_b[i].id < B_TILE0) draw_btn(&s_b[i], false);
        if (s_b[i].kind == BT_NORMAL) pressed(s_b[i].id);
    }
}

void ui_knob(int steps, bool down)
{
    static bool was_down;
    static uint32_t t_turn;
    const bool click = down && !was_down;

    was_down = down;
    /* Nur im fertig gezeichneten Einstellbild, und nicht gleichzeitig mit dem Finger.
     * Hinweise bestätigen und Schreiben geht nur über den Touchscreen. */
    if (s_scr != S_EDIT || s_redraw || s_touching) return;
    if (click) { pressed(B_OK); return; }
    if (steps == 0 || down) return;                /* beim Drücken verdreht man leicht */

    const fdef_t *f = &k_f[s_edit];
    if (f->kind == K_BOOL) {
        const uint16_t v = steps > 0;
        if (v != s_val && allowed(v)) { s_val = v; s_redraw = true; }
        return;
    }
    /* Langsam: kleiner Schritt je Raste. Schnell gedreht: fünffach. */
    const bool fast = f->kind == K_NUM && (s_now - t_turn <= 50u || steps > 1 || steps < -1);
    t_turn = s_now;
    int n = steps < 0 ? -steps : steps;
    if (n > 20) n = 20;
    if (fast) n *= 5;
    const uint16_t old = s_val;
    while (n-- > 0) step_value(steps > 0 ? 1 : -1, false);
    if (s_val != old) draw_edit_value();
}

void ui_step(uint32_t ms)
{
    static prog_state_t last;
    prog_op_t op;
    kst_ses_t r;
    s_now = ms;
    if (prog_take(P, &op, &r)) finished(op, r);
    if (s_scr == S_WAIT && P->state != last && (P->state == PS_READ || last == PS_READ)) s_redraw = true;
    last = P->state;
    if (s_redraw) { s_redraw = false; draw(); }
}
