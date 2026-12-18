#!/usr/bin/env python3
"""Erzeugt components/app/fonts_gen.c (4 Bit Graustufen) aus DejaVu Sans Condensed Bold."""
import sys
from PIL import Image, ImageDraw, ImageFont
TTF = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
ALL = [chr(c) for c in range(32, 127)] + list("äöüÄÖÜßµ°·–−→±%")
VAL = list(" 0123456789,.-−+x%µsAEINUSORMLVT°")
BIG = list("0123456789,−x ")
SETS = [("font_s", 44, ALL), ("font_m", 58, ALL), ("font_l", 92, VAL), ("font_x", 190, BIG)]
out = ['/* Automatisch erzeugt von tools/gen_fonts.py aus DejaVu Sans Condensed Bold.',
       ' * Schriftlizenz: siehe components/app/FONT-LIZENZ.txt */', '#include "gfx.h"', '']
for name, px, chars in SETS:
    f = ImageFont.truetype(TTF, px)
    asc, desc = f.getmetrics()
    data, gl = bytearray(), []
    for ch in sorted(set(chars)):
        x0, y0, x1, y1 = f.getbbox(ch)
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(data)
        if w and h:
            im = Image.new("L", (w, h), 0)
            ImageDraw.Draw(im).text((-x0, -y0), ch, font=f, fill=255)
            p = im.tobytes()
            for y in range(h):
                row = [(p[y * w + x] + 8) // 17 for x in range(w)]
                if w & 1: row.append(0)
                data += bytes((row[i] << 4) | row[i + 1] for i in range(0, len(row), 2))
        gl.append((ord(ch), off, w, h, x0, y0, round(f.getlength(ch))))
    out.append(f"static const uint8_t {name}_d[{len(data)}] = {{")
    for i in range(0, len(data), 32):
        out.append("".join(f"{b}," for b in data[i:i + 32]))
    out.append("};")
    out.append(f"static const glyph_t {name}_g[{len(gl)}] = {{")
    out += ["{%d,%d,%d,%d,%d,%d,%d}," % (c, o, w, h, x, y, a) for c, o, w, h, x, y, a in gl]
    cb = f.getbbox("0")
    out.append("};")
    out.append(f"const font_t {name} = {{{name}_g, {name}_d, {len(gl)}, {asc}, {asc + desc}, {cb[1]}, {cb[3] - cb[1]}}};\n")
open("components/app/fonts_gen.c", "w").write("\n".join(out))
