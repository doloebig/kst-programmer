/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Mechanischer Drehgeber: Flankenzähler -> Rasten, Entprellen des Tasters. */
#ifndef KNOB_H
#define KNOB_H
#include <stdbool.h>
#define KNOB_EDGES 4                 /* Flanken je Raste (EC11, KY-040) */
typedef struct { int ref; bool raw, down; } knob_t;
/* count: laufender Zähler; rest: beide Kontakte offen, also in der Raste. */
int knob_steps(knob_t *k, int count, bool rest);
/* Taster gilt, wenn zwei Abfragen nacheinander gleich sind. */
bool knob_button(knob_t *k, bool closed);
#endif
