/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "gfx.h"
#include <stddef.h>
#include <string.h>

static uint16_t *s_fb;
static int s_x0, s_y0, s_x1, s_y1;
unsigned gfx_errors;
#ifdef GFX_DEBUG
#include <stdio.h>
#define BAD(s) (gfx_errors++, printf("passt nicht: %s\n", s))
#else
#define BAD(s) ((void)(s), gfx_errors++)
#endif

static void dirty(int x0, int y0, int x1, int y1)
{
    if (x0 < s_x0) s_x0 = x0;
    if (y0 < s_y0) s_y0 = y0;
    if (x1 > s_x1) s_x1 = x1;
    if (y1 > s_y1) s_y1 = y1;
}

static void clean(void) { s_x0 = GFX_W; s_y0 = GFX_H; s_x1 = 0; s_y1 = 0; }

void gfx_init(uint16_t *canvas) { s_fb = canvas; clean(); }

bool gfx_take_dirty(int *x0, int *y0, int *x1, int *y1)
{
    if (s_x1 <= s_x0 || s_y1 <= s_y0) return false;
    *x0 = s_x0; *y0 = s_y0; *x1 = s_x1; *y1 = s_y1;
    clean();
    return true;
}

static void span(int x0, int x1, int y, uint16_t c)
{
    if (y < 0 || y >= GFX_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > GFX_W) x1 = GFX_W;
    for (uint16_t *p = s_fb + y * GFX_W + x0, *e = s_fb + y * GFX_W + x1; p < e; ++p) *p = c;
}

void gfx_rect(int x, int y, int w, int h, uint16_t c) { gfx_round(x, y, w, h, 0, c); }

void gfx_round(int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; ++j) {
        int dy = j < r ? r - j : (j >= h - r ? j - (h - r) + 1 : 0), in = 0;
        if (dy > 0) {
            while (in < r && (r - in) * (r - in) + dy * dy > r * r + r) in++;
        }
        span(x + in, x + w - in, y + j, c);
    }
    dirty(x < 0 ? 0 : x, y < 0 ? 0 : y, x + w > GFX_W ? GFX_W : x + w, y + h > GFX_H ? GFX_H : y + h);
}

static unsigned next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    if (c >= 0xE0u && p[0] && p[1]) { c = ((c & 15u) << 12) | ((p[0] & 63u) << 6) | (p[1] & 63u); p += 2; }
    else if (c >= 0xC0u && p[0]) { c = ((c & 31u) << 6) | (p[0] & 63u); p++; }
    *s = (const char *)p;
    return c;
}

static const glyph_t *find(const font_t *f, unsigned code)
{
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2;
        if (f->g[m].code == code) return &f->g[m];
        if (f->g[m].code < code) lo = m + 1; else hi = m - 1;
    }
    return NULL;
}

int gfx_width(const font_t *f, const char *s)
{
    int w = 0;
    while (*s) { const glyph_t *g = find(f, next(&s)); if (g) w += g->adv; }
    return w;
}

static bool covers(const font_t *f, const char *s)
{
    while (*s) if (!find(f, next(&s))) return false;
    return true;
}

static uint16_t mix(uint16_t bg, uint16_t fg, unsigned a)
{
    const unsigned b = 15u - a;
    const unsigned r = ((fg >> 11) * a + (bg >> 11) * b) / 15u;
    const unsigned g = (((fg >> 5) & 63u) * a + ((bg >> 5) & 63u) * b) / 15u;
    const unsigned l = ((fg & 31u) * a + (bg & 31u) * b) / 15u;
    return (uint16_t)((r << 11) | (g << 5) | l);
}

int gfx_text(const font_t *f, int x, int y, align_t al, uint16_t fg, const char *s)
{
    const int w = gfx_width(f, s);
    if (al == AL_CENTER) x -= w / 2;
    if (al == AL_RIGHT) x -= w;
    if (x < 0 || x + w > GFX_W || y < 0 || y + f->cap_h > GFX_H) BAD(s);
    y -= f->cap_y;
    while (*s) {
        const glyph_t *g = find(f, next(&s));
        if (!g) { BAD(s); continue; }
        const int stride = (g->w + 1) / 2;
        for (int j = 0; j < g->h; ++j) {
            const int py = y + g->y + j;
            if (py < 0 || py >= GFX_H) continue;
            const uint8_t *row = f->d + g->off + j * stride;
            for (int i = 0; i < g->w; ++i) {
                const unsigned a = (i & 1) ? (row[i / 2] & 15u) : (row[i / 2] >> 4);
                const int px = x + g->x + i;
                if (a && px >= 0 && px < GFX_W) {
                    uint16_t *p = s_fb + py * GFX_W + px;
                    *p = a == 15u ? fg : mix(*p, fg, a);
                }
            }
        }
        if (g->w) {
            const int gx = x + g->x, gy = y + g->y;
            dirty(gx < 0 ? 0 : gx, gy < 0 ? 0 : gy, gx + g->w > GFX_W ? GFX_W : gx + g->w,
                  gy + g->h > GFX_H ? GFX_H : gy + g->h);
        }
        x += g->adv;
    }
    return w;
}

int gfx_fit(const font_t *big, const font_t *small, int x, int cy, int max_w, align_t al,
            uint16_t fg, const char *s)
{
    const font_t *f = covers(big, s) && gfx_width(big, s) <= max_w ? big : small;
    if (gfx_width(f, s) > max_w) BAD(s);
    return gfx_text(f, x, cy - f->cap_h / 2, al, fg, s);
}

int gfx_wrap(const font_t *f, int x, int y, int max_w, int pitch, align_t al, uint16_t fg,
             const char *s)
{
    char line[160];
    int lines = 0;
    while (*s) {
        size_t best = 0, i = 0;
        for (;; ++i) {
            if (s[i] == ' ' || s[i] == '\n' || s[i] == 0) {
                if (i >= sizeof(line)) break;
                memcpy(line, s, i); line[i] = 0;
                if (gfx_width(f, line) > max_w && best) break;
                best = i;
                if (s[i] != ' ') break;
            }
        }
        if (!best && *s != '\n') best = i;
        if (best >= sizeof(line)) best = sizeof(line) - 1;
        memcpy(line, s, best); line[best] = 0;
        if (gfx_width(f, line) > max_w) BAD(line);
        gfx_text(f, x, y + lines * pitch, al, fg, line);
        lines++;
        s += best;
        if (*s) s++;
        if (lines > 4) BAD(line);
    }
    return lines;
}
