/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "knob.h"

int knob_steps(knob_t *k, int count, bool rest)
{
    const int d = count - k->ref;
    if (rest) {
        /* In der Raste steht die Stellung fest: auf ganze Rasten runden und neu
         * ausrichten, damit sich verlorene Flanken nicht aufsummieren. */
        const int n = (d >= 0 ? d + KNOB_EDGES / 2 - (KNOB_EDGES > 1) : d - KNOB_EDGES / 2 + (KNOB_EDGES > 1)) / KNOB_EDGES;
        k->ref = count;
        return n;
    }
    const int n = d / KNOB_EDGES;
    k->ref += n * KNOB_EDGES;
    return n;
}

bool knob_button(knob_t *k, bool closed)
{
    if (closed == k->raw) k->down = closed;
    k->raw = closed;
    return k->down;
}
