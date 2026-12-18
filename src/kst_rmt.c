/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/*
 * Senden und Empfangen laufen auf demselben Pin. Der Empfänger startet vor dem
 * Sender und zeichnet den eigenen Frame mit auf: so ist dessen letzte Flanke
 * ohne Interrupt-Verzögerung der Nullpunkt der Antwortzeit (rmtconv.c).
 *
 * Der Ausgangstreiber wird 50 us nach der letzten Flanke abgeschaltet, im
 * Interrupt "Senden fertig". Das Servo antwortet frühestens nach 437 us.
 */
#include "kst_rmt.h"

#include <string.h>
#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "driver/rmt_tx.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "hal/gpio_ll.h"
#include "rmtconv.h"

static const char *TAG = "kst_rmt";
#define RES_HZ     (1000000000u / RC_TICK_NS)
#define MEM_WORDS  96                       /* 2 Blöcke zu 48 Wörtern */
#define RX_WORDS   128
#define RX_LATE_US 4000u                    /* kst_session.h lässt 5 ms */

static struct {
    int pin;
    rmt_channel_handle_t tx, rx;
    rmt_encoder_handle_t enc;
    uint32_t out[RC_WORDS_MAX];
    uint32_t in[RX_WORDS];
    volatile size_t n_in;
    volatile bool rx_done;
    bool busy;
    kst_frame_t frame;
    uint32_t window_ns, t0, t_end;
} s;
bool kst_rmt_line_bad;

static uint32_t now_us(void *ctx) { (void)ctx; return (uint32_t)esp_timer_get_time(); }

static bool on_sent(rmt_channel_handle_t ch, const rmt_tx_done_event_data_t *e, void *ctx)
{
    (void)ch; (void)e; (void)ctx;
    gpio_ll_output_disable(&GPIO, (uint32_t)s.pin);      /* Leitung freigeben */
    return false;
}

static bool on_received(rmt_channel_handle_t ch, const rmt_rx_done_event_data_t *e, void *ctx)
{
    (void)ch; (void)ctx;
    s.n_in = e->num_symbols;
    s.rx_done = true;
    return false;
}

static bool line_start(void *ctx, const kst_frame_t *frame, uint32_t window_ns)
{
    (void)ctx;
    const size_t n = rc_encode(frame, s.out, RC_WORDS_MAX);
    if (s.busy || n == 0) return false;

    s.frame = *frame;
    s.window_ns = window_ns;
    s.n_in = 0;
    s.rx_done = false;
    memset(s.in, 0, sizeof(s.in));
    const rmt_receive_config_t rc = {
        .signal_range_min_ns = 200,
        /* Ruhe, nach der die Aufnahme endet: länger als die Pause bis zur Antwort. */
        .signal_range_max_ns = window_ns > 3000000u ? 6400000u : 1600000u,
    };
    if (rmt_receive(s.rx, s.in, sizeof(s.in), &rc) != ESP_OK) return false;
    gpio_ll_output_enable(&GPIO, (uint32_t)s.pin);
    const rmt_transmit_config_t tc = {.loop_count = 0};
    s.t0 = now_us(NULL);
    s.t_end = (kst_frame_duration_ns(frame) + window_ns) / 1000u;
    if (rmt_transmit(s.tx, s.enc, s.out, n * sizeof(s.out[0]), &tc) != ESP_OK) {
        (void)rmt_disable(s.rx);
        (void)rmt_enable(s.rx);
        return false;
    }
    s.busy = true;
    return true;
}

static bool line_poll(void *ctx, kst_capture_t *out)
{
    (void)ctx;
    if (!s.busy) return false;
    const uint32_t dt = now_us(NULL) - s.t0;
    if (dt < s.t_end) return false;
    if (!s.rx_done) {
        if (dt < s.t_end + RX_LATE_US) return false;
        /* Keine einzige Flanke oder Dauergestör: Aufnahme abbrechen. */
        (void)rmt_disable(s.rx);
        (void)rmt_enable(s.rx);
        s.n_in = 0;
    }
    gpio_ll_output_enable(&GPIO, (uint32_t)s.pin);       /* Ruhepegel Low */
    kst_rmt_line_bad = rc_capture(&s.frame, s.in, s.n_in, s.window_ns, out) != RC_OK;
    s.busy = false;
    return true;
}

esp_err_t kst_rmt_open(int pin, kst_driver_t *out)
{
    const rmt_rx_channel_config_t rx = {
        .gpio_num = (gpio_num_t)pin, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = RES_HZ,
        .mem_block_symbols = MEM_WORDS, .intr_priority = 3,
    };
    const rmt_tx_channel_config_t tx = {
        .gpio_num = (gpio_num_t)pin, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = RES_HZ,
        .mem_block_symbols = MEM_WORDS, .trans_queue_depth = 1, .intr_priority = 3,
    };
    const rmt_copy_encoder_config_t ec = {};
    const rmt_tx_event_callbacks_t tcb = {.on_trans_done = on_sent};
    const rmt_rx_event_callbacks_t rcb = {.on_recv_done = on_received};

    s.pin = pin;
    ESP_RETURN_ON_ERROR(rmt_new_rx_channel(&rx, &s.rx), TAG, "rx");
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&tx, &s.tx), TAG, "tx");
    ESP_RETURN_ON_ERROR(rmt_new_copy_encoder(&ec, &s.enc), TAG, "encoder");
    ESP_RETURN_ON_ERROR(rmt_tx_register_event_callbacks(s.tx, &tcb, NULL), TAG, "tx cb");
    ESP_RETURN_ON_ERROR(rmt_rx_register_event_callbacks(s.rx, &rcb, NULL), TAG, "rx cb");
    ESP_RETURN_ON_ERROR(rmt_enable(s.tx), TAG, "tx on");
    ESP_RETURN_ON_ERROR(rmt_enable(s.rx), TAG, "rx on");

    /* Der RMT-Treiber schaltet den Pull-up ein; die Leitung ruht auf Low. Die
     * Freigabe des Ausgangs kommt aus dem GPIO-Register, nicht von der RMT. */
    gpio_pullup_dis((gpio_num_t)pin);
    gpio_pulldown_en((gpio_num_t)pin);
    gpio_ll_input_enable(&GPIO, (uint32_t)pin);
    gpio_ll_set_output_enable_ctrl(&GPIO, (uint8_t)pin, false, false);
    gpio_ll_output_enable(&GPIO, (uint32_t)pin);

    *out = (kst_driver_t){.ctx = NULL, .start = line_start, .poll = line_poll, .now_us = now_us};
    return ESP_OK;
}
