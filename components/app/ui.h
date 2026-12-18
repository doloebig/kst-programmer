/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#ifndef UI_H
#define UI_H
#include "prog.h"
void ui_init(prog_t *p);
void ui_touch(bool down, int x, int y);   /* zyklisch, auch ohne Berührung */
/* Drehgeber, zyklisch: Rasten seit dem letzten Aufruf (rechts = +), Knopf gedrückt.
 * Wirkt nur im Einstellbild; Drücken ist dort ÜBERNEHMEN. Nach ui_step() aufrufen. */
void ui_knob(int steps, bool pressed);
void ui_step(uint32_t ms);                /* zyklisch; ms: laufende Uhr */
const char *ui_screen(void);              /* Name des Bildes, für Tests */
bool ui_press_id(int id, int *x, int *y); /* Mitte einer Taste, für Tests */
enum {
    B_NONE, B_CONNECT, B_MENU, B_PREV, B_NEXT, B_WRITE, B_BACK, B_OK, B_HOLD, B_MORE,
    B_M2, B_M1, B_P1, B_P2, B_SET0, B_SET1, B_RESTORE, B_SAVE, B_LOAD, B_VERIFY, B_DISCARD,
    B_LEAVE, B_SWITCH, B_YES, B_NO, B_TILE0 = 40, B_FILE0 = 50
};
#endif
