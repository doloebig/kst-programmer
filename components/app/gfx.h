/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Kleine Zeichenbibliothek auf einem RGB565-Bildspeicher, 800 x 480. */
#ifndef GFX_INCLUDED
#define GFX_INCLUDED
#include <stdbool.h>
#include <stdint.h>

#define GFX_W 800
#define GFX_H 480
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

typedef struct { uint16_t code; uint32_t off; uint8_t w, h; int16_t x, y; uint16_t adv; } glyph_t;
typedef struct { const glyph_t *g; const uint8_t *d; uint16_t n; uint16_t asc, line, cap_y, cap_h; } font_t;
extern const font_t font_s, font_m, font_l, font_x;

typedef enum { AL_LEFT, AL_CENTER, AL_RIGHT } align_t;

void gfx_init(uint16_t *canvas);
void gfx_rect(int x, int y, int w, int h, uint16_t c);
void gfx_round(int x, int y, int w, int h, int r, uint16_t c);
int  gfx_width(const font_t *f, const char *utf8);
/* Text, dessen Ziffernhöhe bei y beginnt; gibt die Breite zurück. */
int  gfx_text(const font_t *f, int x, int y, align_t al, uint16_t fg, const char *utf8);
/* Dasselbe mit Breitengrenze: nimmt die erste Schrift, die passt. */
int  gfx_fit(const font_t *big, const font_t *small, int x, int cy, int max_w, align_t al,
             uint16_t fg, const char *utf8);
/* Umbruch an Leerzeichen; gibt die Zahl der Zeilen zurück. */
int  gfx_wrap(const font_t *f, int x, int y, int max_w, int pitch, align_t al, uint16_t fg,
              const char *utf8);
/* Geänderter Bereich seit dem letzten Aufruf; false: nichts geändert. */
bool gfx_take_dirty(int *x0, int *y0, int *x1, int *y1);
/* Zähler für die Tests: Text außerhalb des Bildes oder breiter als erlaubt. */
extern unsigned gfx_errors;
#endif
