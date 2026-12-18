/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/*
 * Ablauf mit einem Servo: Strom schalten oder auf das Einstecken warten,
 * Programmiermodus, Auslesen, Schreiben, Zurückspielen, Trennen.
 * Baut auf kst_session.h auf; wird zyklisch mit prog_step() bedient.
 */
#ifndef PROG_H
#define PROG_H
#include "kst_session.h"

#define PROG_OFF_MS      1000u   /* Strom aus, wie in rcbench */
#define PROG_SETTLE_MS   1000u   /* Servostart bis zum Sync, wie in rcbench */
#define PROG_PLUG_MS    60000u   /* Wartezeit auf das Einstecken von Hand */

typedef enum { PS_IDLE, PS_OFF, PS_SETTLE, PS_ENTER, PS_READ, PS_READY, PS_WORK } prog_state_t;
typedef enum { OP_NONE, OP_CONNECT, OP_WRITE, OP_RESTORE, OP_VERIFY } prog_op_t;

typedef struct {
    kst_driver_t drv;
    void (*power)(void *ctx, bool on);   /* Schalter für den Servostrom */
    void *power_ctx;
    bool use_switch;                     /* false: Servo von Hand einstecken */
    kst_session_t ses;
    prog_state_t state;
    prog_op_t op;                        /* laufender Vorgang */
    prog_op_t done;                      /* beendeter Vorgang, bis prog_take() */
    kst_ses_t result;
    uint32_t t0, tick, ms;               /* Zeit in ms aus now_us() */
    const bool *line_bad;                /* optional: eigenes Signal gestört */
    bool has_switch;                     /* Das Board hat einen Pin für den Schalter */
    bool wrote;                          /* seit dem Verbinden wurde geschrieben */
} prog_t;

bool prog_init(prog_t *p, const kst_driver_t *drv, void (*power)(void *, bool), void *ctx);
void prog_step(prog_t *p);
void prog_connect(prog_t *p);
bool prog_write(prog_t *p, const kst_image_t *target);
bool prog_restore(prog_t *p, bool unchecked);
bool prog_verify(prog_t *p);
void prog_abort(prog_t *p);              /* nur beim Verbinden wirksam */
void prog_disconnect(prog_t *p);
/* Ein beendeter Vorgang, genau einmal. */
bool prog_take(prog_t *p, prog_op_t *op, kst_ses_t *result);
#endif
