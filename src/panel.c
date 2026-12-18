/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "panel.h"

#include <string.h>
#include "board.h"
#include "driver/i2c_master.h"
#include "driver/pulse_cnt.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "knob.h"

static const char *TAG = "panel";
static esp_lcd_panel_handle_t s_lcd;
static uint16_t *s_canvas;
static i2c_master_bus_handle_t s_i2c;
static i2c_master_dev_handle_t s_gt;
static esp_err_t sync_init(void);
static void sync_learn(void);
static int s_tw = GFX_W, s_th = GFX_H;

static esp_err_t i2c_dev(uint16_t addr, uint32_t hz, i2c_master_dev_handle_t *out)
{
    const i2c_device_config_t c = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = hz};
    return i2c_master_bus_add_device(s_i2c, &c, out);
}

#if HAS_CH422G
/* Portbaustein: EXIO1 Touch-Reset, 2 Licht, 3 LCD-Reset, 4 SD-CS (Low = aktiv), 5 USB/CAN. */
static esp_err_t expander(void)
{
    static i2c_master_dev_handle_t set, io;
    const uint8_t mode = 0x01, reset = 0x00, run = (1u << 1) | (1u << 2) | (1u << 3);
    ESP_RETURN_ON_ERROR(i2c_dev(0x24, 400000, &set), TAG, "ch422g");
    ESP_RETURN_ON_ERROR(i2c_dev(0x38, 400000, &io), TAG, "ch422g");
    ESP_RETURN_ON_ERROR(i2c_master_transmit(set, &mode, 1, 100), TAG, "ch422g");
    ESP_RETURN_ON_ERROR(i2c_master_transmit(io, &reset, 1, 100), TAG, "ch422g");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(i2c_master_transmit(io, &run, 1, 100), TAG, "ch422g");
    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
}
#endif

static esp_err_t gt_read(uint16_t reg, uint8_t *buf, size_t n)
{
    const uint8_t a[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_master_transmit_receive(s_gt, a, 2, buf, n, 50);
}

static esp_err_t touch_init(void)
{
    const uint16_t addr[2] = {0x5D, 0x14};
    if (PIN_TOUCH_RST >= 0) {
        const gpio_config_t c = {.pin_bit_mask = 1ULL << (PIN_TOUCH_RST & 63), .mode = GPIO_MODE_OUTPUT};
        ESP_RETURN_ON_ERROR(gpio_config(&c), TAG, "touch rst");
        gpio_set_level((gpio_num_t)PIN_TOUCH_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level((gpio_num_t)PIN_TOUCH_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    for (int i = 0; i < 2; ++i) {
        uint8_t r[4];
        if (i2c_master_probe(s_i2c, addr[i], 100) != ESP_OK) continue;
        ESP_RETURN_ON_ERROR(i2c_dev(addr[i], 400000, &s_gt), TAG, "gt911");
        /* Manche Lieferungen melden 480 x 272 statt 800 x 480: umrechnen. */
        if (gt_read(0x8048, r, 4) == ESP_OK) {
            const int w = r[0] | (r[1] << 8), h = r[2] | (r[3] << 8);
            if (w >= 200 && w <= 2000 && h >= 200 && h <= 2000) { s_tw = w; s_th = h; }
        }
        ESP_LOGI(TAG, "Touch 0x%02x, %d x %d", addr[i], s_tw, s_th);
        return ESP_OK;
    }
    ESP_LOGE(TAG, "kein Touch-Baustein gefunden");
    return ESP_ERR_NOT_FOUND;
}

bool panel_touch(int *x, int *y)
{
    static bool down;
    static int lx, ly;
    static int64_t seen;
    uint8_t st = 0, p[8];
    const uint8_t ack[3] = {0x81, 0x4E, 0};

    if (s_gt && gt_read(0x814E, &st, 1) == ESP_OK && (st & 0x80)) {
        const int n = st & 15;
        if (n == 0) down = false;
        else if (n <= 5 && gt_read(0x814F, p, sizeof(p)) == ESP_OK) {
            lx = (p[1] | (p[2] << 8)) * GFX_W / s_tw;
            ly = (p[3] | (p[4] << 8)) * GFX_H / s_th;
            down = true;
        }
        seen = esp_timer_get_time();
        (void)i2c_master_transmit(s_gt, ack, sizeof(ack), 50);
    } else if (down && esp_timer_get_time() - seen > 200000) {
        down = false;                         /* keine Meldung mehr: nie hängen bleiben */
    }
    *x = lx;
    *y = ly;
    return down;
}

#if defined(ENCODER_DIREKT)
/* Einfacher Drehgeber mit Taster (EC11, KY-040), Kontakte nach GND. Gezählt wird
 * in der Hardware, auch während das Bild gezeichnet wird. Verkehrte Drehrichtung:
 * die Drähte an CLK und DT tauschen. */
static pcnt_unit_handle_t s_pcnt;

static esp_err_t knob_open(void)
{
    const gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_KNOB_A) | (1ULL << PIN_KNOB_B) | (1ULL << PIN_KNOB_SW),
        .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    const pcnt_unit_config_t uc = {.low_limit = -30000, .high_limit = 30000};
    const pcnt_glitch_filter_config_t fc = {.max_glitch_ns = 10000};
    const pcnt_chan_config_t ac = {.edge_gpio_num = PIN_KNOB_A, .level_gpio_num = PIN_KNOB_B};
    const pcnt_chan_config_t bc = {.edge_gpio_num = PIN_KNOB_B, .level_gpio_num = PIN_KNOB_A};
    pcnt_unit_handle_t u;
    pcnt_channel_handle_t a, b;

    ESP_RETURN_ON_ERROR(pcnt_new_unit(&uc, &u), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_unit_set_glitch_filter(u, &fc), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_new_channel(u, &ac, &a), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_new_channel(u, &bc, &b), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_channel_set_edge_action(a, PCNT_CHANNEL_EDGE_ACTION_DECREASE,
                                                     PCNT_CHANNEL_EDGE_ACTION_INCREASE), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_channel_set_level_action(a, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                                      PCNT_CHANNEL_LEVEL_ACTION_INVERSE), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_channel_set_edge_action(b, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                                     PCNT_CHANNEL_EDGE_ACTION_DECREASE), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_channel_set_level_action(b, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                                      PCNT_CHANNEL_LEVEL_ACTION_INVERSE), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "pcnt");     /* zuletzt: Pull-ups sicher an */
    ESP_RETURN_ON_ERROR(pcnt_unit_enable(u), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_unit_clear_count(u), TAG, "pcnt");
    ESP_RETURN_ON_ERROR(pcnt_unit_start(u), TAG, "pcnt");
    s_pcnt = u;
    return ESP_OK;
}

static void knob_init(void)
{
    if (knob_open() != ESP_OK) ESP_LOGE(TAG, "Drehgeber: Zähler nicht verfügbar");
}

int panel_knob(bool *pressed)
{
    static knob_t k;
    int count = 0;
    *pressed = false;
    if (!s_pcnt || pcnt_unit_get_count(s_pcnt, &count) != ESP_OK) return 0;
    const bool rest = gpio_get_level((gpio_num_t)PIN_KNOB_A) && gpio_get_level((gpio_num_t)PIN_KNOB_B);
    const int steps = knob_steps(&k, count, rest);
    if (rest && (count > 15000 || count < -15000)) {        /* weit vor der Zählergrenze */
        (void)pcnt_unit_clear_count(s_pcnt);
        k.ref = 0;
    }
    *pressed = knob_button(&k, gpio_get_level((gpio_num_t)PIN_KNOB_SW) == 0);
    return steps;
}
#else
/*
 * Drehgeber: Adafruit 4991 oder 5880 ("I2C QT Rotary Encoder", seesaw) an SDA
 * und SCL des Touch-Bausteins. Der Baustein zählt selbst, es geht keine Raste
 * verloren. Registeradressen aus Adafruit_seesaw.h.
 */
#define KNOB_ADDR  0x36
#define KNOB_SIGN  (-1)                       /* verkehrte Drehrichtung: auf 1 ändern */
static i2c_master_dev_handle_t s_knob;

static void knob_init(void)
{
    static const uint8_t setup[3][6] = {      /* Taster an Pin 24: Eingang mit Pull-up */
        {0x01, 0x03, 0x01, 0, 0, 0}, {0x01, 0x0B, 0x01, 0, 0, 0}, {0x01, 0x05, 0x01, 0, 0, 0}};
    const uint8_t who[2] = {0x00, 0x01};
    uint8_t id = 0;
    /* Auf den Waveshare-Boards belegt der CH422G die Adresse 0x36 mit. */
    if (HAS_CH422G || i2c_master_probe(s_i2c, KNOB_ADDR, 100) != ESP_OK) return;
    if (i2c_dev(KNOB_ADDR, 100000, &s_knob) != ESP_OK) { s_knob = NULL; return; }
    bool ok = i2c_master_transmit(s_knob, who, 2, 50) == ESP_OK;
    vTaskDelay(pdMS_TO_TICKS(2));
    ok = ok && i2c_master_receive(s_knob, &id, 1, 50) == ESP_OK
         && (id == 0x55 || (id >= 0x84 && id <= 0x89));
    for (int i = 0; ok && i < 3; ++i) {
        ok = i2c_master_transmit(s_knob, setup[i], 6, 50) == ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    ESP_LOGI(TAG, "Drehgeber: %s (Kennung 0x%02x)", ok ? "gefunden" : "unbekannt", id);
    if (!ok) { (void)i2c_master_bus_rm_device(s_knob); s_knob = NULL; }
}

/* Je Aufruf die Antwort der letzten Anfrage lesen und die nächste stellen: der
 * Baustein braucht dazwischen etwas Zeit, und so wartet niemand darauf. */
int panel_knob(bool *pressed)
{
    static const uint8_t ask[2][2] = {{0x11, 0x30}, {0x01, 0x04}};   /* Stellung, Pins */
    static int pending = -1, errors;
    static bool down, known;
    static int32_t last;
    int steps = 0;
    uint8_t b[4];

    *pressed = false;
    if (!s_knob) return 0;
    bool ok = true;
    if (pending >= 0) {
        ok = i2c_master_receive(s_knob, b, sizeof(b), 20) == ESP_OK;
        if (ok) {
            const uint32_t v = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
            if (pending == 0) {
                if (known) steps = KNOB_SIGN * (int)(int32_t)(v - (uint32_t)last);
                last = (int32_t)v;
                known = true;
            } else {
                down = (v & (1u << 24)) == 0u;
            }
        }
    }
    const int nx = pending == 0 ? 1 : 0;
    ok = i2c_master_transmit(s_knob, ask[nx], 2, 20) == ESP_OK && ok;
    pending = ok ? nx : -1;
    errors = ok ? 0 : errors + 1;
    if (errors >= 20) {                       /* abgezogen: den Touch nicht ausbremsen */
        ESP_LOGW(TAG, "Drehgeber antwortet nicht mehr");
        (void)i2c_master_bus_rm_device(s_knob);
        s_knob = NULL;
        return 0;
    }
    *pressed = down;
    return steps;
}

#endif

esp_err_t panel_init(uint16_t **canvas)
{
    const i2c_master_bus_config_t bus = {
        .i2c_port = I2C_NUM_0, .sda_io_num = (gpio_num_t)PIN_SDA, .scl_io_num = (gpio_num_t)PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
    const esp_lcd_rgb_panel_config_t cfg = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings = {.pclk_hz = LCD_PCLK_HZ, .h_res = GFX_W, .v_res = GFX_H,
                    .hsync_pulse_width = LCD_HPW, .hsync_back_porch = LCD_HBP, .hsync_front_porch = LCD_HFP,
                    .vsync_pulse_width = LCD_VPW, .vsync_back_porch = LCD_VBP, .vsync_front_porch = LCD_VFP,
                    .flags.pclk_active_neg = 1},
        .data_width = 16, .bits_per_pixel = 16, .num_fbs = 1,
        .bounce_buffer_size_px = 10 * GFX_W,
        .hsync_gpio_num = LCD_HSYNC, .vsync_gpio_num = LCD_VSYNC, .de_gpio_num = LCD_DE,
        .pclk_gpio_num = LCD_PCLK, .disp_gpio_num = -1, .data_gpio_nums = LCD_DATA,
        .flags.fb_in_psram = 1};

    if (PIN_BACKLIGHT >= 0) {
        const gpio_config_t c = {.pin_bit_mask = 1ULL << (PIN_BACKLIGHT & 63), .mode = GPIO_MODE_OUTPUT};
        ESP_RETURN_ON_ERROR(gpio_config(&c), TAG, "Licht");
        gpio_set_level((gpio_num_t)PIN_BACKLIGHT, 0);
    }
    s_canvas = heap_caps_aligned_calloc(64, GFX_W * GFX_H, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_canvas, ESP_ERR_NO_MEM, TAG, "PSRAM fehlt");
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus, &s_i2c), TAG, "i2c");
#if HAS_CH422G
    ESP_RETURN_ON_ERROR(expander(), TAG, "Portbaustein");
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&cfg, &s_lcd), TAG, "lcd");
    ESP_RETURN_ON_ERROR(sync_init(), TAG, "lcd cb");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_lcd), TAG, "lcd reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_lcd), TAG, "lcd init");
    sync_learn();
    *canvas = s_canvas;
    const esp_err_t touch = touch_init();
    knob_init();
    return touch;
}

void panel_flush(void)
{
    int x0, y0, x1, y1;
    if (gfx_take_dirty(&x0, &y0, &x1, &y1))
        (void)esp_lcd_panel_draw_bitmap(s_lcd, 0, y0, GFX_W, y1, s_canvas + y0 * GFX_W);
}

void panel_backlight(void)
{
    if (PIN_BACKLIGHT >= 0) gpio_set_level((gpio_num_t)PIN_BACKLIGHT, 1);
}

/*
 * Bildlage. Der Treiber füllt zwei Zwischenpuffer zu je 10 Zeilen im Interrupt
 * nach. Geht dabei ein Interrupt verloren (Schreiben in den internen Flash) oder
 * kommt einer zu viel (Neustart der Ausgabe mitten in einem Bild), steht das Bild
 * danach dauerhaft um 10 Zeilen versetzt, und der Treiber merkt es nicht.
 *
 * Messbar ist es an der Zeit vom Nachladen des letzten Blocks bis zum Bildwechsel:
 * je Block Versatz ändert sie sich um 10 Zeilen. Der Sollwert wird beim Start
 * gemessen, bevor etwas stören kann.
 */
#define LINE_NS   ((int)((int64_t)(GFX_W + LCD_HFP + LCD_HPW + LCD_HBP) * 1000000000 / LCD_PCLK_HZ))
#define SLIP_US   (5 * LINE_NS / 1000)        /* halber Block */
static volatile uint32_t s_wrap_us, s_gap_us, s_frames;
static uint32_t s_gap_ref;
static TaskHandle_t s_sync_task;

static bool on_wrap(esp_lcd_panel_handle_t p, const esp_lcd_rgb_panel_event_data_t *e, void *ctx)
{
    (void)p; (void)e; (void)ctx;
    s_wrap_us = (uint32_t)esp_timer_get_time();
    return false;
}

static bool on_vsync(esp_lcd_panel_handle_t p, const esp_lcd_rgb_panel_event_data_t *e, void *ctx)
{
    (void)p; (void)e; (void)ctx;
    s_gap_us = (uint32_t)esp_timer_get_time() - s_wrap_us;
    s_frames = s_frames + 1;
    return false;
}

/* Der Neustart läuft auf dem Kern der Display-Interrupts: dort kann keiner
 * gleichzeitig mit ihm laufen. Vom anderen Kern aus war genau das der Fehler. */
static void sync_task(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        (void)esp_lcd_panel_init(s_lcd);
    }
}

static esp_err_t sync_init(void)
{
    const esp_lcd_rgb_panel_event_callbacks_t cb = {.on_vsync = on_vsync, .on_frame_buf_complete = on_wrap};
    return esp_lcd_rgb_panel_register_event_callbacks(s_lcd, &cb, NULL);
}

/* Sollwert: Median aus neun Bildern. */
static void sync_learn(void)
{
    uint32_t v[9], seen = s_frames + 2;       /* die ersten beiden Bilder auslassen */
    int n = 0;
    for (int ms = 0; ms < 1500 && n < 9; ++ms) {
        vTaskDelay(pdMS_TO_TICKS(1));
        if ((int32_t)(s_frames - seen) <= 0) continue;
        seen = s_frames;
        const uint32_t g = s_gap_us;
        int i = n++;
        for (; i > 0 && v[i - 1] > g; --i) v[i] = v[i - 1];
        v[i] = g;
    }
    s_gap_ref = n == 9 ? v[4] : 0;
    ESP_LOGI(TAG, "Bildlage: Sollwert %u us, Zeile %d ns", (unsigned)s_gap_ref, LINE_NS);
    if (xTaskCreatePinnedToCore(sync_task, "lcdsync", 3072, NULL, 18, &s_sync_task, 0) != pdPASS) s_sync_task = NULL;
}

void panel_resync(void) { if (s_sync_task) xTaskNotifyGive(s_sync_task); }

void panel_watch(void)
{
    static uint32_t seen;
    static int bad, pause, tries;
    if (!s_gap_ref || s_frames == seen) return;
    seen = s_frames;
    if (pause > 0) { pause--; return; }
    const int d = (int)(s_gap_us - s_gap_ref);
    if (d <= SLIP_US && d >= -SLIP_US) { bad = 0; tries = 0; return; }
    if (++bad < 4) return;
    bad = 0;
    if (tries >= 10) return;                  /* nicht endlos flackern */
    tries++;
    pause = 3;
    ESP_LOGW(TAG, "Bild versetzt (%d us), Neustart %d", d, tries);
    panel_resync();
}
