/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "prog.h"
#include <string.h>

static void power(prog_t *p, bool on) { if (p->power) p->power(p->power_ctx, on); }

bool prog_init(prog_t *p, const kst_driver_t *drv, void (*pw)(void *, bool), void *ctx)
{
    memset(p, 0, sizeof(*p));
    p->drv = *drv;
    p->power = pw;
    p->power_ctx = ctx;
    p->tick = drv->now_us(drv->ctx);
    power(p, false);
    return kst_session_init(&p->ses, drv);
}

static void finish(prog_t *p, kst_ses_t r)
{
    p->done = p->op;
    p->op = OP_NONE;
    p->result = r;
}

static void fail_connect(prog_t *p, kst_ses_t r)
{
    power(p, false);
    p->state = PS_IDLE;
    finish(p, r);
}

void prog_connect(prog_t *p)
{
    if (p->state != PS_IDLE) return;
    (void)kst_session_init(&p->ses, &p->drv);
    p->op = OP_CONNECT;
    p->done = OP_NONE;
    p->wrote = false;
    p->t0 = p->ms;
    if (p->use_switch) {
        power(p, false);
        p->state = PS_OFF;
    } else {
        power(p, true);
        p->state = PS_ENTER;
        (void)kst_session_enter(&p->ses);
    }
}

static bool start(prog_t *p, prog_op_t op, kst_ses_t r)
{
    p->op = op;
    if (r == KST_SES_BUSY) { p->state = PS_WORK; return true; }
    finish(p, r);
    return false;
}

bool prog_write(prog_t *p, const kst_image_t *target)
{
    if (p->state != PS_READY) return false;
    return start(p, OP_WRITE, kst_session_edit(&p->ses, target, 0));
}

bool prog_restore(prog_t *p, bool unchecked)
{
    if (p->state != PS_READY) return false;
    return start(p, OP_RESTORE, kst_session_restore(&p->ses, unchecked));
}

bool prog_verify(prog_t *p)
{
    if (p->state != PS_READY) return false;
    const kst_image_t img = p->ses.image;
    return start(p, OP_VERIFY, kst_session_verify(&p->ses, &img));
}

void prog_abort(prog_t *p)
{
    if (p->op != OP_CONNECT) return;
    if (p->state == PS_OFF || p->state == PS_SETTLE) fail_connect(p, KST_SES_ERR_ABORTED);
    else kst_session_abort(&p->ses);
}

void prog_disconnect(prog_t *p)
{
    if (p->state != PS_READY) return;
    power(p, false);
    kst_session_power_cycled(&p->ses);
    p->state = PS_IDLE;
}

bool prog_take(prog_t *p, prog_op_t *op, kst_ses_t *result)
{
    if (p->done == OP_NONE) return false;
    *op = p->done;
    *result = p->result;
    p->done = OP_NONE;
    return true;
}

void prog_step(prog_t *p)
{
    const uint32_t now = p->drv.now_us(p->drv.ctx), d = (now - p->tick) / 1000u;
    kst_ses_t r;

    p->ms += d;
    p->tick += d * 1000u;
    switch (p->state) {
    case PS_IDLE: case PS_READY:
        return;
    case PS_OFF:
        if (p->ms - p->t0 >= PROG_OFF_MS) { power(p, true); p->t0 = p->ms; p->state = PS_SETTLE; }
        return;
    case PS_SETTLE:
        if (p->ms - p->t0 >= PROG_SETTLE_MS) { p->state = PS_ENTER; (void)kst_session_enter(&p->ses); }
        return;
    default: break;
    }
    r = kst_session_step(&p->ses);
    if (r == KST_SES_BUSY) return;

    if (p->state == PS_ENTER) {
        if (r == KST_SES_OK) { p->state = PS_READ; (void)kst_session_read_all(&p->ses); return; }
        /* Von Hand: weiter versuchen, bis das Servo steckt und antwortet. */
        if (r == KST_SES_ERR_NO_SERVO && !p->use_switch && p->ms - p->t0 < PROG_PLUG_MS) {
            (void)kst_session_enter(&p->ses);
            return;
        }
        fail_connect(p, r);
    } else if (p->state == PS_READ) {
        if (r == KST_SES_OK) { p->state = PS_READY; finish(p, r); return; }
        /* Wackelkontakt beim Einstecken: zurück zum Einstieg. */
        if ((r == KST_SES_ERR_NO_SERVO || r == KST_SES_ERR_READ) && !p->use_switch
            && p->ms - p->t0 < PROG_PLUG_MS) {
            (void)kst_session_init(&p->ses, &p->drv);
            p->state = PS_ENTER;
            (void)kst_session_enter(&p->ses);
            return;
        }
        fail_connect(p, r);
    } else {
        if (p->ses.wrote_regs != 0u) p->wrote = true;
        p->state = PS_READY;
        finish(p, r);
    }
}
