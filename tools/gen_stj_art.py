#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stjerna FM's own pictures, all made here from shapes and from Inter Tight (assets/fonts, SIL OFL 1.1).

  tools/gen_stj_art.py build/gen/stj_art.h     the start screen's star and the icons, for the firmware
  star_svg()                                   the same star as an SVG, for the installer page

The star: five arms of the letters S, S, P around the middle of a 240 x 240 screen. In the firmware each pixel is an
ink (yellow, orange, dark orange, caption) and how much of it covers the blue, 0..15; the blue behind is a radial
gradient that the firmware works out itself. Run lengths, one byte each:
  00nnnnnn  n + 1 pixels of blue      01nnnnnn  n + 1 pixels full of the ink
  10nnaaaa  n + 1 pixels covered a    110000ii  the ink is i from here
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONT = Path(__file__).resolve().parent.parent / "assets/fonts/InterTight[wght].ttf"
W = 240
CX, CY, SCALE = 120, 114, 0.94                            # the star's middle and size
ARM = (("S", 58, -17, "#ffe838"), ("S", 38, -62, "#ffbe20"), ("P", 23, -93, "#ff8c12"))   # letter, size, baseline
CAPTION = ("Stjerna FM", 120, 226, 15, 1.0, "#b9d2ff")


def _font(px, weight):
    f = ImageFont.truetype(str(FONT), px)
    f.set_variation_by_axes([weight])
    return f


def star_layers():
    """per ink a 240 x 240 list of coverage 0..15"""
    k = 6                                                 # drawn 6 x larger, then averaged
    out = []
    for ch, size, base, _ in ARM:
        arm = Image.new("L", (W * k, W * k), 0)
        ImageDraw.Draw(arm).text((CX * k, (CY + base * SCALE) * k), ch, 255, _font(round(size * SCALE * k), 900), "ms")
        ink = Image.new("L", (W * k, W * k), 0)
        for i in range(5):
            r = arm.rotate(-72 * i, Image.BICUBIC, center=(CX * k, CY * k))
            ink.paste(255, (0, 0), r)
        out.append(ink)
    text, cx, base, size, track, _ = CAPTION
    f = _font(size * k, 500)
    cap = Image.new("L", (W * k, W * k), 0)
    x = cx * k - (sum(f.getlength(c) for c in text) + track * k * len(text)) / 2
    for c in text:
        ImageDraw.Draw(cap).text((x, base * k), c, 255, f, "ls")
        x += f.getlength(c) + track * k
    out.append(cap)
    return [[(v * 15 + 127) // 255 for v in im.resize((W, W), Image.BOX).tobytes()] for im in out]


def star_rle():
    lay = star_layers()
    px = []
    for i in range(W * W):
        a, ink = max((la[i], n) for n, la in enumerate(lay))
        px.append((ink if a else 0, a))
    out, cur, i = bytearray(), -1, 0
    while i < len(px):
        ink, a = px[i]
        n = 1
        while i + n < len(px) and px[i + n] == px[i]:
            n += 1
        i += n
        if a and ink != cur:
            out.append(0xC0 | ink)
            cur = ink
        top = 4 if 0 < a < 15 else 64
        while n:
            m = min(n, top)
            out.append(m - 1 if not a else 0x40 | (m - 1) if a == 15 else 0x80 | (m - 1) << 4 | a)
            n -= m
    return bytes(out)


# ---- icons, 32 x 32, drawn on a 32 x 32 grid 16 x larger
def _icon(draw):
    k = 16
    im = Image.new("L", (32 * k, 32 * k), 0)
    d = ImageDraw.Draw(im)

    class G:
        def ell(self, x0, y0, x1, y1, v=255): d.ellipse([x0 * k, y0 * k, x1 * k, y1 * k], fill=v)
        def poly(self, p, v=255): d.polygon([(x * k, y * k) for x, y in p], fill=v)
        def rr(self, x0, y0, x1, y1, r, v=255): d.rounded_rectangle([x0 * k, y0 * k, x1 * k, y1 * k], r * k, fill=v)
        def line(self, p, w, v=255):
            d.line([(x * k, y * k) for x, y in p], fill=v, width=round(w * k), joint="curve")
            for x, y in p:
                self.ell(x - w / 2, y - w / 2, x + w / 2, y + w / 2, v)
        def arc(self, cx, cy, r, a0, a1, w, v=255):
            self.line([(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
                       for a in range(a0, a1 + 1, 4)], w, v)
    draw(G())
    return [(v * 15 + 127) // 255 for v in im.resize((32, 32), Image.BOX).tobytes()]


def drum(g):                                              # a drum and two sticks
    g.ell(3, 19, 29, 30); g.rr(3, 15, 29, 25, 0)
    g.ell(3, 9.5, 29, 20.5, 0); g.ell(4, 10.5, 28, 19.5)
    g.line([(3, 2.5), (14, 14)], 5, 0); g.line([(29, 2.5), (18, 14)], 5, 0)
    g.line([(3, 2.5), (14, 14)], 2.4); g.line([(29, 2.5), (18, 14)], 2.4)
    for x in (9, 16, 23):
        g.line([(x, 22.5), (x, 27)], 1.6, 0)


def speaker(g):                                           # a big loudspeaker: low notes
    g.rr(5, 1, 27, 31, 4)
    g.ell(8, 11, 24, 27, 0); g.ell(10, 13, 22, 25); g.ell(13.5, 16.5, 18.5, 21.5, 0)
    g.ell(13, 3.6, 19, 9.6, 0); g.ell(14.7, 5.3, 17.3, 7.9)


def guitar(g):                                            # an electric guitar
    g.line([(14, 18), (27, 5)], 3.2); g.poly([(25, 3), (28, 1), (31, 4), (29, 7)]); 
    g.ell(2, 17, 15, 30); g.ell(8, 11.5, 19.5, 23)
    g.line([(5, 19), (8, 14)], 4); g.line([(14, 25), (19, 23)], 4)
    g.line([(7, 22), (10, 25)], 1.8, 0); g.line([(11.5, 17.5), (14.5, 20.5)], 1.8, 0)


def note(g):                                              # two notes: the tune
    g.ell(2, 21, 13, 30); g.ell(18, 18, 29, 27)
    g.line([(11.6, 25), (11.6, 6)], 2.8); g.line([(27.6, 22), (27.6, 3)], 2.8)
    g.poly([(10.2, 5), (29, 1.4), (29, 8.4), (10.2, 12)])


def star(g):
    p = []
    for i in range(10):
        r, a = (15 if i % 2 == 0 else 6.6), math.radians(i * 36 - 90)
        p.append((16 + r * math.cos(a), 17 + r * math.sin(a)))
    g.poly(p)


def metronome(g):                                         # tempo
    g.poly([(11, 2), (21, 2), (28, 30), (4, 30)]); g.poly([(13, 5), (19, 5), (22.6, 21), (9.4, 21)], 0)
    g.line([(16, 21), (25, 5)], 2.4); g.ell(20, 7, 25.4, 12.4)


ICONS = (("BEAT", drum), ("BASS", speaker), ("CHORD", guitar), ("LEAD", note), ("STAR", star), ("TEMPO", metronome))


def c_bytes(name, b):
    rows = [", ".join(str(x) for x in b[i:i + 32]) for i in range(0, len(b), 32)]
    return f"static const uint8_t {name}[{len(b)}] = {{\n" + ",\n".join(rows) + "};\n"


def star_svg(size, fill=None):
    """the star's five arms as SVG groups <g class="ray" id="rayN">, no background; paths, so no font is needed"""
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.ttLib import TTFont
    from fontTools.varLib.instancer import instantiateVariableFont
    f = instantiateVariableFont(TTFont(FONT), {"wght": 900})
    gs, upm, arm = f.getGlyphSet(), f["head"].unitsPerEm, []
    for ch, px, base, col in ARM:
        g = f.getBestCmap()[ord(ch)]
        pen = SVGPathPen(gs, lambda v: f"{v:.0f}")
        gs[g].draw(pen)
        s = px / upm
        arm.append(f'<path fill="{fill or col}" transform="translate({-gs[g].width * s / 2:.2f} {base}) '
                   f'scale({s:.5f} {-s:.5f})" d="{pen.getCommands()}"/>')
    one = "".join(arm)
    rays = "".join(f'<g class="ray" id="ray{i}" transform="rotate({i * 72})">{one}</g>' for i in range(5))
    return f'<svg id="star" viewBox="-108 -114 216 206" width="{size}" role="img" aria-label="Stjerna FM">{rays}</svg>'


def main(out):
    rle = star_rle()
    t = ["/* generated by tools/gen_stj_art.py */", "#pragma once", "#include <stdint.h>", c_bytes("STJ_STAR", rle)]
    data = bytearray()
    for i, (n, fn) in enumerate(ICONS):
        a = _icon(fn)
        data += bytes(a[j] << 4 | a[j + 1] for j in range(0, len(a), 2))
        t.append(f"#define SI_{n} {i}u")
    t.append(c_bytes("STJ_ICON", bytes(data)))
    Path(out).write_text("\n".join(t))
    print(f"stj_art: star {len(rle)} B, {len(ICONS)} icons {len(data)} B")


if __name__ == "__main__":
    main(sys.argv[1])
