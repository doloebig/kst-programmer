/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/*
 * Umrechnung zwischen KST-Frames und den Pegelzeiten der RMT-Einheit des
 * ESP32-S3. Ohne Hardwarezugriff, damit es am PC testbar ist.
 *
 * Ein Tick sind 200 ns: die Halbzelle von 25,40 us sind genau 127 Ticks.
 * Der Empfänger läuft auf demselben Pin mit und zeichnet den eigenen Frame
 * samt Antwort auf. Dessen letzte Flanke ist der Nullpunkt der Antwortzeit.
 */
#ifndef RMTCONV_H
#define RMTCONV_H
#include <stddef.h>
#include "kst_wire.h"

#define RC_TICK_NS     200u
#define RC_HALF_TICKS  (KST_HALF_CELL_NS / RC_TICK_NS)
#define RC_TAIL_TICKS  (KST_RELEASE_NS / RC_TICK_NS)
#define RC_WORDS_MAX   72u

typedef enum { RC_OK = 0, RC_NO_ECHO, RC_BAD_ECHO } rc_result_t;

/* RMT-Wort: Bits 0-14 Dauer 0, 15 Pegel 0, 16-30 Dauer 1, 31 Pegel 1. */
size_t rc_encode(const kst_frame_t *frame, uint32_t *words, size_t max);

/* Aufgezeichnete Wörter -> Antwortfenster für kst_reply_decode(). */
rc_result_t rc_capture(const kst_frame_t *frame, const uint32_t *words, size_t n,
                       uint32_t window_ns, kst_capture_t *out);
#endif
