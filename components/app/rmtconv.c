/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "rmtconv.h"
#include <string.h>

size_t rc_encode(const kst_frame_t *frame, uint32_t *words, size_t max)
{
    uint32_t run[2u * RC_WORDS_MAX];
    size_t n = 0;

    /* Der Frame beginnt und endet mit High; Läufe gleicher Pegel zusammenfassen. */
    for (unsigned i = 0; i < frame->n_half; ++i) {
        const bool lvl = kst_frame_level(frame, i);
        if (n > 0u && lvl == ((n & 1u) != 0u)) {
            run[n - 1u] += RC_HALF_TICKS;
        } else {
            if ((n == 0u && !lvl) || n >= 2u * RC_WORDS_MAX) return 0;
            run[n++] = RC_HALF_TICKS;
        }
    }
    if ((n & 1u) == 0u || n / 2u + 1u > max) return 0;
    run[n++] = RC_TAIL_TICKS;
    for (size_t i = 0; i < n; i += 2u) {
        words[i / 2u] = run[i] | (1u << 15) | (run[i + 1u] << 16);
    }
    return n / 2u;
}

rc_result_t rc_capture(const kst_frame_t *frame, const uint32_t *words, size_t n,
                       uint32_t window_ns, kst_capture_t *out)
{
    uint32_t t = 0, i = 0;
    bool level = true;

    memset(out, 0, sizeof(*out));
    out->window_ns = window_ns;
    if (n == 0u) return RC_NO_ECHO;

    /* Echo des eigenen Frames: jede Flanke muss zeitlich passen (3 us). */
    for (unsigned h = 0; h < frame->n_half;) {
        unsigned len = 1;
        while (h + len < frame->n_half && kst_frame_level(frame, h + len) == level) len++;
        if (i >= 2u * n) return RC_BAD_ECHO;
        const uint32_t half = words[i / 2u] >> ((i & 1u) ? 16 : 0);
        const uint32_t dur = (half & 0x7FFFu) * RC_TICK_NS, want = len * KST_HALF_CELL_NS;
        if (((half >> 15) & 1u) != (level ? 1u : 0u) || dur + 3000u < want || dur > want + 3000u) {
            return RC_BAD_ECHO;
        }
        h += len; i++; level = !level;
    }
    /* Ab hier zählt die Zeit seit der letzten Flanke des Frames. */
    for (; i < 2u * n; ++i) {
        const uint32_t dur = (words[i / 2u] >> ((i & 1u) ? 16 : 0)) & 0x7FFFu;
        if (dur == 0u) break;
        t += dur * RC_TICK_NS;
        if (t > window_ns) break;
        if (out->n_edges >= KST_CAP_MAX_EDGES) { out->overflow = 1; break; }
        out->edge_ns[out->n_edges++] = t;
    }
    return RC_OK;
}
