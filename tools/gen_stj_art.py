#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stjerna FM's own pictures, all made here from shapes and from Inter Tight (assets/fonts, SIL OFL 1.1).

  tools/gen_stj_art.py build/gen/stj_art.h     the start screen's star and the icons, for the firmware
  star_ray()                                   one arm of the same star as SVG, for the installer page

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


def again(g):                                             # back to the start: an arrow that turns round
    g.arc(16.5, 17, 10.5, -140, 150, 4)
    g.poly([(1.5, 11.5), (14.5, 13.5), (6.5, 2.5)])


# the stairs of the ARP button
def steps(g, h, w=5.4):                                   # columns h (0..5 steps high) from the left
    for i, v in enumerate(h):
        x = 16 - len(h) * w / 2 + i * w
        g.rr(x, 29 - v * 5.2, x + w + .1, 30, 0)


def stairs_up(g): steps(g, (1, 2, 3, 4, 5))
def stairs_down(g): steps(g, (5, 4, 3, 2, 1))
def stairs_wave(g): steps(g, (1, 3, 5, 3, 1))
def stairs_skip(g): steps(g, (1, 3, 2, 4, 3, 5), 5)


def dice(g):
    g.rr(3, 3, 29, 29, 6)
    for x, y in ((10, 10), (22, 10), (16, 16), (10, 22), (22, 22)):
        g.ell(x - 2.6, y - 2.6, x + 2.6, y + 2.6, 0)


def house(g):                                             # a small room
    g.poly([(16, 3), (30, 16), (2, 16)]); g.rr(6, 14, 26, 29, 1); g.rr(13, 19, 19, 29.5, 0, 0)


def stars(g):                                             # out in space
    for x, y, r in ((12, 18, 11), (25, 7, 6.5), (26, 26, 4.5)):
        g.poly([(x + (r if i % 2 == 0 else r * .3) * math.cos(math.radians(i * 45 - 90)),
                 y + (r if i % 2 == 0 else r * .3) * math.sin(math.radians(i * 45 - 90))) for i in range(8)])


# EDIT: the beat's three instruments
def kick(g):                                              # the big drum, from the front
    g.line([(6, 26), (3, 30.5)], 2.2); g.line([(26, 26), (29, 30.5)], 2.2)
    g.ell(2.5, 2, 29.5, 29); g.ell(5.5, 5, 26.5, 26, 0); g.ell(11, 10.5, 21, 20.5)


def snare(g):                                             # a flat drum on its stand
    g.line([(16, 18), (8, 30)], 2.2); g.line([(16, 18), (24, 30)], 2.2)
    g.ell(2, 13, 30, 23); g.rr(2, 9, 30, 18, 0); g.ell(2, 4, 30, 14, 0); g.ell(3, 5, 29, 13)
    for x in (8, 16, 24):
        g.line([(x, 15.5), (x, 19)], 1.4, 0)


def hihat(g):                                             # two cymbals on a stand
    g.line([(16, 1.5), (16, 30)], 2); g.line([(16, 24), (9, 30.5)], 2); g.line([(16, 24), (23, 30.5)], 2)
    g.poly([(1, 11), (12, 7), (20, 7), (31, 11)]); g.poly([(1, 14), (31, 14), (20, 18), (12, 18)])


def disk(g):                                              # SAVE
    g.rr(3, 3, 29, 29, 3); g.poly([(24, 2), (30, 2), (30, 8)], 0)
    g.rr(9, 2, 21, 11, 1, 0); g.rr(15.5, 3.5, 18.5, 9.5, 0); g.rr(7.5, 16, 24.5, 29.5, 1, 0)
    for y in (18.6, 23):
        g.rr(10, y, 22, y + 2, 0)


def robot(g):                                             # GLO: it plays by itself
    g.line([(16, 2.5), (16, 8)], 2); g.ell(13.6, .6, 18.4, 5.4)
    g.rr(4, 8, 28, 28, 5); g.rr(.8, 14, 3, 22, 1); g.rr(29, 14, 31.2, 22, 1)
    g.ell(8.5, 12.5, 14, 18, 0); g.ell(18, 12.5, 23.5, 18, 0); g.rr(10, 21.5, 22, 24, 1, 0)


def question(g):                                          # HELP
    g.ell(1.5, 1.5, 30.5, 30.5)
    g.arc(16, 12, 5, -170, 60, 3.4, 0); g.line([(18.4, 16.2), (16, 18.6), (16, 20)], 3.4, 0); g.ell(13.9, 22.6, 18.1, 26.8, 0)


# the moods
def bolt(g):                                              # Big Rock
    g.poly([(19, 1), (5, 18), (14.5, 18), (11, 31), (27, 12.5), (17.5, 12.5)])


def raincloud(g):                                         # Dark
    g.ell(2, 8, 15, 20); g.ell(9, 2, 24, 18); g.ell(18, 8, 30, 20); g.rr(7, 12, 25, 20, 2)
    for x in (9, 17, 25):
        g.line([(x, 23.5), (x - 2.5, 29)], 2.4)


def faster(g):                                            # Fast
    for x in (1, 11, 21):
        g.poly([(x, 5), (x + 4, 5), (x + 10, 16), (x + 4, 27), (x, 27), (x + 6, 16)])


def spiral(g):                                            # Weird
    g.line([(16 + (1 + a / 85) * math.cos(math.radians(a)), 16 + (1 + a / 85) * math.sin(math.radians(a)))
            for a in range(0, 1040, 8)], 2.5)


def weight(g):                                            # Heavy
    g.ell(9.5, 1, 22.5, 14); g.ell(13, 4.5, 19, 10.5, 0)
    g.poly([(7.5, 10.5), (24.5, 10.5), (30.5, 30), (1.5, 30)])


def shades(g):                                            # Blues
    g.rr(1, 9, 31, 12.5, 1); g.rr(2, 9, 14.6, 23, 5); g.rr(17.4, 9, 30, 23, 5)
    g.line([(5.5, 18), (9.5, 13.5)], 1.6, 0); g.line([(21, 18), (25, 13.5)], 1.6, 0)


def moon(g):                                              # Night
    g.ell(3, 3, 29, 29); g.ell(11, -1, 33, 21, 0)
    g.poly([(23, 5), (24.6, 9.4), (29, 11), (24.6, 12.6), (23, 17), (21.4, 12.6), (17, 11), (21.4, 9.4)])


def balloon(g):                                           # Party
    g.ell(6, 1, 26, 23); g.poly([(16, 21), (20, 26), (12, 26)])
    g.line([(16, 26), (14.5, 28.5), (17, 31)], 1.7)
    g.arc(16, 11.5, 6, 195, 260, 1.9, 0)


def garage(g):                                            # Garage
    g.poly([(16, 1), (31, 12), (31, 15), (1, 15), (1, 12)]); g.rr(4, 12, 28, 30, 0)
    for y in (16, 20, 24):
        g.rr(8, y, 24, y + 2.4, 0, 0)
    g.rr(8, 28, 24, 30.2, 0, 0)


def wave(g):                                              # Surf
    g.ell(3, 3, 29, 29); g.ell(11, 8, 28, 25, 0); g.poly([(17, 0), (32, 0), (32, 22), (21, 9)], 0)
    g.ell(16, 6, 24, 13); g.rr(3, 16, 11.5, 29, 0); g.rr(1, 25, 31, 30, 2)


def disco(g):                                             # Funk
    g.line([(16, 0), (16, 6)], 1.8); g.ell(4, 5.5, 28, 29.5)
    for y in (11.5, 17.5, 23.5):
        g.rr(3, y - .7, 29, y + .7, 0, 0)
    for w in (3.6, 9):
        g.line([(16 + w * math.sin(a / 10), 17.5 - 12 * math.cos(a / 10)) for a in range(0, 32)], 1.4, 0)
        g.line([(16 - w * math.sin(a / 10), 17.5 - 12 * math.cos(a / 10)) for a in range(0, 32)], 1.4, 0)


def planet(g):                                            # Space
    p = [(15.5 * math.cos(math.radians(a)), 4.6 * math.sin(math.radians(a))) for a in range(0, 361, 5)]
    r = [(16 + x * .92 + y * .39, 16 - x * .39 + y * .92) for x, y in p]
    g.line(r, 2.4); g.ell(7.5, 7.5, 24.5, 24.5)
    g.line(r[1:36], 5.4, 0); g.line(r[0:37], 2.4)


def afro(g):                                              # Funk
    for a in range(0, 360, 30): g.ell(16 + 9.5 * math.cos(math.radians(a)) - 5, 12.5 + 8 * math.sin(math.radians(a)) - 4.4, 16 + 9.5 * math.cos(math.radians(a)) + 5, 12.5 + 8 * math.sin(math.radians(a)) + 4.4)
    g.ell(5, 3, 27, 23); g.ell(8.2, 9.5, 23.8, 31, 0); g.ell(9.8, 10.5, 22.2, 30)
    g.rr(9.8, 15, 15.4, 19.6, 2, 0); g.rr(16.6, 15, 22.2, 19.6, 2, 0); g.rr(12, 15, 20, 16.4, 0, 0); g.arc(16, 22.5, 3.4, 20, 160, 1.4, 0)
# ---- drafts: the 15 new moods, the two marks
def cocktailball(g):                                      # Mirrorball
    g.ell(5, 9, 27, 31); g.line([(16, 0), (16, 9)], 1.8)
    for y in (15, 20, 25): g.rr(4, y - .7, 28, y + .7, 0, 0)
    for x in (11, 16, 21): g.rr(x - .7, 9, x + .7, 31, 0, 0)
    for x, y in ((3.5, 6), (28.5, 6)):
        g.poly([(x, y - 5), (x + 1.2, y - 1.2), (x + 3.5, y), (x + 1.2, y + 1.2), (x, y + 5), (x - 1.2, y + 1.2), (x - 3.5, y), (x - 1.2, y - 1.2)])
def factory(g):                                           # Warehouse
    g.poly([(2, 30), (2, 14), (10, 8), (10, 14), (18, 8), (18, 14), (24, 9.5), (24, 1), (29.5, 1), (29.5, 30)])
    for x in (6, 13, 20): g.rr(x, 19, x + 4.5, 24, 0, 0)
def chili(g):                                             # Hot Salsa
    g.poly([(18, 8), (29, 9), (28.5, 17), (23, 24), (14, 29), (3, 30), (2.5, 28), (10, 25), (16, 19)])
    g.ell(17, 5.5, 29.5, 16); g.line([(24, 7), (24.5, 3.5), (28, 1.8)], 2.6)
    g.line([(25.6, 12), (24.6, 16.5), (21, 21)], 1.6, 0)
def hammock(g):                                           # Hammock: between two palms
    for a, b in ((5, 1), (27, -1)):
        g.line([(a, 30), (a + b, 9)], 2.6)
        for dx, dy in ((-5, 3), (5, 3), (-4, -3), (4, -3)): g.line([(a + b, 8), (a + b + dx * .9, 7 + dy)], 2.2)
    g.poly([(6 + (20 * i / 12), 16 + 9 * (1 - ((i - 6) / 6) ** 2)) for i in range(13)] + [(26, 15), (6, 15)])
    g.poly([(8 + (16 * i / 12), 14.5 + 5.5 * (1 - ((i - 6) / 6) ** 2)) for i in range(13)] + [(24, 12), (8, 12)], 0)
def heart(g):                                             # Velvet
    g.ell(2, 4, 17, 19); g.ell(15, 4, 30, 19); g.poly([(3.6, 15.5), (16, 9), (28.4, 15.5), (16, 30)])
def martini(g):                                           # Smoky Bar
    g.poly([(2, 5), (30, 5), (16, 20)]); g.poly([(8.5, 8), (23.5, 8), (21, 10.6), (11, 10.6)], 0)
    g.line([(16, 18), (16, 28)], 2.4); g.rr(8, 27.4, 24, 30.4, 1); g.line([(18, 12), (26, 1.5)], 1.6); g.ell(14, 10.5, 19, 15.5, 0)
def cloud(g):                                             # Cloud Nine
    g.ell(1, 13, 15, 27); g.ell(7, 5, 24, 22); g.ell(17, 11, 31, 27); g.rr(7, 15, 25, 27, 2)
def cowboy(g):                                            # Dusty Road: a hat
    g.poly([(8, 20), (10, 7), (14, 5), (16, 7), (18, 5), (22, 7), (24, 20)]); g.rr(8, 16, 24, 18.4, 0, 0)
    g.poly([(1, 15), (6, 20), (16, 22), (26, 20), (31, 15), (29, 23), (22, 27), (10, 27), (3, 23)])
def megaphone(g):                                         # Loud Kids
    g.poly([(3, 12), (9, 12), (22, 4), (22, 26), (9, 19), (3, 19)]); g.poly([(6, 20), (11, 21), (13, 29), (8, 29)])
    g.arc(21, 15, 8, -45, 45, 2.4)
def joystick(g):                                          # High Score
    g.ell(11.5, 1, 20.5, 10); g.line([(16, 8), (16, 21)], 3)
    g.rr(10, 17.5, 22, 22, 2); g.rr(3, 20.5, 29, 30.5, 3); g.ell(21, 23, 26, 28, 0)
def clapper(g):                                           # Big Screen
    g.rr(3, 13, 29, 29, 2); g.poly([(2.5, 8), (28, 1.5), (29.4, 6.6), (4, 12.6)])
    for x in (8, 15, 22): g.poly([(x, 6.2 - (x - 8) * .25), (x + 3, 5.4 - (x - 8) * .25), (x + 6, 10 - (x - 8) * .25), (x + 3, 10.8 - (x - 8) * .25)], 0)
def zzz(g):                                               # Sleepyhead
    for x, y, s, w in ((2, 14, 14, 3.4), (15, 5, 9, 2.8), (24.5, 1.8, 5.5, 2.2)):
        g.line([(x + 1.5, y + 1), (x + s, y + 1), (x + 1.5, y + s), (x + s, y + s)], w)
def flame(g):                                             # Full Throttle
    g.poly([(17, 0), (20, 7), (26, 13), (28, 20), (25, 27), (19, 31), (12, 31), (6, 27), (4, 20), (7, 13), (10, 16), (13, 9)])
    g.poly([(17, 15), (21, 22), (20, 27), (16, 29), (12, 27), (11.5, 22), (15, 21)], 0)
def skate(g):                                             # No Brakes: a skateboard
    g.line([(2, 11), (6, 16), (26, 16), (30, 11)], 3.6)
    for x in (9, 23): g.ell(x - 4, 19, x + 4, 27); g.ell(x - 1.4, 21.6, x + 1.4, 24.4, 0)
def thunder(g):                                           # Cold Thunder
    g.ell(1, 7, 14, 19); g.ell(7, 1, 23, 17); g.ell(17, 6, 31, 19); g.rr(6, 11, 25, 19, 2)
    g.poly([(18, 14), (10, 23), (15, 23), (12, 32), (23, 20.5), (17.5, 20.5), (21, 14)], 0)
    g.poly([(17.6, 16), (11.4, 22.4), (16.2, 22.4), (13, 31.5), (21.5, 21.4), (16.4, 21.4), (19.6, 16)])
def noentry(g):
    g.ell(4, 4, 28, 28); g.rr(8.5, 13.6, 23.5, 18.4, .6, 0)
def noentry_bar(g): g.rr(8.5, 13.6, 23.5, 18.4, .6)

def cassette(g):                                          # ENV: the tape stops
    g.rr(1, 6, 31, 27, 3); g.rr(5, 10, 27, 20, 2, 0)
    for x in (11, 21): g.ell(x - 4, 11, x + 4, 19); g.ell(x - 1.5, 13.5, x + 1.5, 16.5, 0)
    g.poly([(9, 27), (11, 22.5), (21, 22.5), (23, 27)], 0)
def arrow_up(g):                                          # LFO: the band goes higher
    g.poly([(16, 2), (28, 15), (20.5, 15), (20.5, 30), (11.5, 30), (11.5, 15), (4, 15)])
def wiggle(g):                                            # GLO: the wobble
    for y in (9, 22): g.line([(2 + 28 * i / 40, y + 4 * math.sin(i / 40 * 4 * math.pi)) for i in range(41)], 4)

ICONS = (("BEAT", drum), ("BASS", speaker), ("CHORD", guitar), ("LEAD", note), ("STAR", star), ("TEMPO", metronome),
         ("AGAIN", again), ("UP", stairs_up), ("DOWN", stairs_down), ("WAVE", stairs_wave), ("SKIP", stairs_skip),
         ("DICE", dice), ("ROOM", house), ("STARS", stars), ("KICK", kick), ("SNARE", snare), ("HIHAT", hihat),
         ("DISK", disk), ("ROBOT", robot), ("HELP", question), ("MOOD", bolt), ("DARK", raincloud), ("FAST", faster), ("WEIRD", spiral), ("HEAVY", weight),
         ("BLUES", shades), ("NIGHT", moon), ("PARTY", balloon), ("GARAGE", garage), ("SURF", wave), ("FUNK", afro),
         ("SPACE", planet), ("M12", cocktailball), ("M13", factory), ("M14", chili), ("M15", hammock), ("M16", heart), ("M17", martini), ("M18", cloud), ("M19", cowboy), ("M20", megaphone), ("M21", joystick), ("M22", clapper), ("M23", zzz), ("M24", flame), ("M25", skate), ("M26", thunder), ("NO", noentry), ("NOBAR", noentry_bar), ("TAPE", cassette), ("HIGHER", arrow_up), ("WOBBLE", wiggle))                               # (UP ..: ARP_UP ..; from MOOD on: the moods in STJ_MOOD's order)


def c_bytes(name, b):
    rows = [", ".join(str(x) for x in b[i:i + 32]) for i in range(0, len(b), 32)]
    return f"static const uint8_t {name}[{len(b)}] = {{\n" + ",\n".join(rows) + "};\n"


def star_ray():
    """one arm of the star as SVG paths (no font needed to show it), the middle of the star at 0, 0"""
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.ttLib import TTFont
    from fontTools.varLib.instancer import instantiateVariableFont
    f = instantiateVariableFont(TTFont(FONT), {"wght": 900})
    gs, upm, out = f.getGlyphSet(), f["head"].unitsPerEm, []
    for ch, px, base, col in ARM:
        g = f.getBestCmap()[ord(ch)]
        pen = SVGPathPen(gs, lambda v: f"{v:.0f}")
        gs[g].draw(pen)
        s = px / upm
        out.append(f'<path fill="{col}" transform="translate({-gs[g].width * s / 2:.2f} {base}) '
                   f'scale({s:.5f} {-s:.5f})" d="{pen.getCommands()}"/>')
    return "".join(out)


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
