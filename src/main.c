/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* KST-Servo-Programmer: Start, Speicher und Hauptschleife. */
#include <string.h>
#include "board.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "kst_rmt.h"
#include "panel.h"
#include "sdmmc_cmd.h"
#include "store.h"
#include "ui.h"

static const char *TAG = "main";
static prog_t s_prog;
static bool s_internal;                /* Dateien liegen im internen Flash */
static int64_t s_resync_at;

static void servo_power(void *ctx, bool on)
{
    (void)ctx;
    if (PIN_POWER >= 0) gpio_set_level((gpio_num_t)PIN_POWER, on);
}

static void written(void) { if (s_internal) s_resync_at = esp_timer_get_time() + 80000; }

/* SD-Karte, wenn eine steckt; sonst der interne Speicher. */
static void storage(void)
{
#if !defined(ENCODER_DIREKT)              /* sonst hängt der Drehgeber an diesen Pins */
    const esp_vfs_fat_mount_config_t m = {.format_if_mount_failed = false, .max_files = 3,
                                          .allocation_unit_size = 4096};
    const spi_bus_config_t bus = {.mosi_io_num = SD_MOSI, .miso_io_num = SD_MISO, .sclk_io_num = SD_CLK,
                                  .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 4096};
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
    sdmmc_card_t *card;

    host.slot = SPI2_HOST;
    host.max_freq_khz = 10000;
    dev.host_id = SPI2_HOST;
    dev.gpio_cs = (gpio_num_t)SD_CS;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) == ESP_OK
        && esp_vfs_fat_sdspi_mount("/sd", &host, &dev, &m, &card) == ESP_OK) {
        ESP_LOGI(TAG, "Dateien auf SD-Karte");
        store_init("/sd/KST");
        return;
    }
#endif
    const esp_vfs_fat_mount_config_t f = {.format_if_mount_failed = true, .max_files = 3,
                                          .allocation_unit_size = 4096};
    static wl_handle_t wl = WL_INVALID_HANDLE;
    const esp_err_t e = esp_vfs_fat_spiflash_mount_rw_wl("/int", "storage", &f, &wl);
    ESP_LOGI(TAG, "Dateien im internen Speicher: %s", esp_err_to_name(e));
    s_internal = true;
    store_init("/int/KST");
}

static void run(void *arg)
{
    kst_driver_t drv;
    uint32_t next = 0;
    bool lit = false;
    (void)arg;
    ESP_ERROR_CHECK(kst_rmt_open(PIN_SERVO, &drv));
    ESP_ERROR_CHECK(prog_init(&s_prog, &drv, servo_power, NULL) ? ESP_OK : ESP_FAIL);
    s_prog.line_bad = &kst_rmt_line_bad;
    s_prog.has_switch = PIN_POWER >= 0;
    ui_init(&s_prog);
    for (;;) {
        const uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
        prog_step(&s_prog);
        if ((int32_t)(ms - next) >= 0) {
            int x, y;
            next = ms + 15;
            const bool down = panel_touch(&x, &y);
            ui_step(ms);
            ui_touch(down, x, y);
            ui_step(ms);
            bool push;
            const int steps = panel_knob(&push);
            ui_knob(steps, push);
            ui_step(ms);
            panel_flush();
            if (!lit) { lit = true; panel_backlight(); }
            panel_watch();
            if (s_resync_at && esp_timer_get_time() > s_resync_at) { s_resync_at = 0; panel_resync(); }
        }
        vTaskDelay(1);
    }
}

void app_main(void)
{
    uint16_t *canvas = NULL;

    /* Zuerst: Servostrom aus. */
    if (PIN_POWER >= 0) {
        const gpio_config_t c = {.pin_bit_mask = 1ULL << (PIN_POWER & 63), .mode = GPIO_MODE_OUTPUT};
        gpio_set_level((gpio_num_t)PIN_POWER, 0);
        ESP_ERROR_CHECK(gpio_config(&c));
    }
    const esp_err_t e = panel_init(&canvas);
    if (!canvas) { ESP_LOGE(TAG, "Display: %s", esp_err_to_name(e)); return; }
    gfx_init(canvas);
    storage();
    store_written = written;
    written();                           /* das Einbinden kann in den Flash geschrieben haben */
    /* Kern 1 gehört dem Servo: die Display-Interrupts laufen auf Kern 0. */
    xTaskCreatePinnedToCore(run, "kst", 12288, NULL, 10, NULL, 1);
}
