# -*- coding: utf-8 -*-
"""
aa_lib.py -- drawing helpers for the algorithm figures.

Same visual contract as staruml.py: pure white background, #1a1a1a strokes,
1.5 px structural lines, Microsoft YaHei, no colour fills / gradients /
shadows.  Only flat grey fills (face tints) are allowed, and they are used
sparingly to separate a plane from the background.

Usage pattern (2x supersampling + LANCZOS downsample):

    def draw(d, S):
        d.text(100, 50, "标题", 24, bold=True, anchor="mt")
        ...
    render(1500, 770, draw, OUT)
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import (Image, ImageDraw, ImageFont, BLACK, MID, LIGHT, BAR,
                     WHITE, FONT_REG, FONT_BOLD, LW, LW_THIN,
                     head_open, head_triangle, head_diamond, shear)

TINT = (0xF2, 0xF2, 0xF2)      # flat light grey face tint
GREY = (0x66, 0x66, 0x66)


class Fig(object):
    def __init__(self, w, h, S):
        self.w, self.h, self.S = w, h, S
        self.img = Image.new("RGB", (int(w * S), int(h * S)), WHITE)
        self.d = ImageDraw.Draw(self.img)
        self._fonts = {}
        self._ink = {}

    # ---------------- geometry ----------------
    def p(self, *a):
        if len(a) == 1:
            x, y = a[0]
        else:
            x, y = a
        return (x * self.S, y * self.S)

    def px(self, v):
        return max(1, int(round(v * self.S)))

    # ---------------- primitives ----------------
    def line(self, *args, **kw):
        """line(pts, ...) or line(x0, y0, x1, y1, ...) -- both forms are
        accepted so staruml.py's arrow-head helpers can drive this class."""
        width = kw.pop("width", LW)
        fill = kw.pop("fill", BLACK)
        dash = kw.pop("dash", None)
        if len(args) == 4 and all(isinstance(v, (int, float)) for v in args):
            pts = [(args[0], args[1]), (args[2], args[3])]
        elif len(args) == 1:
            pts = args[0]
        else:
            pts = list(args)
        if not pts:
            return
        if len(pts) >= 2 and not isinstance(pts[0], (list, tuple)):
            pts = [pts]
        w = self.px(width)
        if dash:
            on, off = dash
            for i in range(len(pts) - 1):
                x0, y0 = pts[i]
                x1, y1 = pts[i + 1]
                L = math.hypot(x1 - x0, y1 - y0)
                if L < 1e-9:
                    continue
                ux, uy = (x1 - x0) / L, (y1 - y0) / L
                t = 0.0
                while t < L:
                    t2 = min(t + on, L)
                    self.d.line([self.p(x0 + ux * t, y0 + uy * t),
                                 self.p(x0 + ux * t2, y0 + uy * t2)],
                                fill=fill, width=w)
                    t = t2 + off
        else:
            self.d.line([self.p(q) for q in pts], fill=fill, width=w,
                        joint="curve")

    def arrow(self, x0, y0, x1, y1, width=LW, fill=BLACK, size=14.0,
              half=5.0, heads=1, dash=None):
        """Straight arrow; heads=1 -> at end, 2 -> both ends, -1 -> at start."""
        ux, uy = x1 - x0, y1 - y0
        L = math.hypot(ux, uy) or 1.0
        ux, uy = ux / L, uy / L
        a = (x0, y0)
        b = (x1, y1)
        if heads in (1, 2):
            b = (x1 - ux * (size - 2), y1 - uy * (size - 2))
        if heads in (-1, 2):
            a = (x0 + ux * (size - 2), y0 + uy * (size - 2))
        self.line([a, b], width=width, fill=fill, dash=dash)
        if heads in (1, 2):
            head_open(self, (x1, y1), (ux, uy), size=size, half=half,
                      color=fill)
        if heads in (-1, 2):
            head_open(self, (x0, y0), (-ux, -uy), size=size, half=half,
                      color=fill)

    def hollow_arrow(self, x0, y0, x1, y1, size=15.0, half=7.0, width=LW):
        ux, uy = x1 - x0, y1 - y0
        L = math.hypot(ux, uy) or 1.0
        ux, uy = ux / L, uy / L
        self.line([(x0, y0), (x1 - ux * (size - 2), y1 - uy * (size - 2))],
                  width=width)
        head_triangle(self, (x1, y1), (ux, uy), size=size, half=half)

    def rect(self, x0, y0, x1, y1, fill=None, outline=BLACK, width=LW,
             radius=0):
        if radius > 0:
            self.d.rounded_rectangle(
                [self.p(x0, y0), self.p(x1, y1)], radius=radius * self.S,
                fill=fill, outline=outline, width=self.px(width))
        else:
            self.d.rectangle([self.p(x0, y0), self.p(x1, y1)], fill=fill,
                             outline=outline, width=self.px(width))

    def poly(self, pts, fill=None, outline=BLACK, width=LW):
        self.d.polygon([self.p(q) for q in pts], fill=fill, outline=outline,
                       width=self.px(width))

    def dot(self, x, y, r=4.0, fill=BLACK, outline=None):
        self.d.ellipse([self.p(x - r, y - r), self.p(x + r, y + r)], fill=fill,
                       outline=outline, width=self.px(LW_THIN))

    def circle(self, x, y, r, outline=BLACK, width=LW_THIN, fill=None):
        self.d.ellipse([self.p(x - r, y - r), self.p(x + r, y + r)], fill=fill,
                       outline=outline, width=self.px(width))

    def arc(self, x, y, r, a0, a1, fill=GREY, width=LW_THIN):
        self.d.arc([self.p(x - r, y - r), self.p(x + r, y + r)], a0, a1,
                   fill=fill, width=self.px(width))

    # ---------------- text ----------------
    def font(self, size, bold=False, mono=False):
        key = (round(size, 1), bold, mono)
        f = self._fonts.get(key)
        if f is None:
            path = FONT_BOLD if bold else FONT_REG
            f = ImageFont.truetype(path, int(round(size * self.S)), index=0)
            self._fonts[key] = f
        return f

    def measure(self, s, size, bold=False, mono=False):
        f = self.font(size, bold, mono)
        l, t, r, b = self.d.textbbox((0, 0), s, font=f)
        return ((r - l) / self.S, (b - t) / self.S, t / self.S)

    def text(self, x, y, s, size=15.5, bold=False, italic=False, color=BLACK,
             anchor="lt", mono=False):
        f = self.font(size, bold, mono)
        tw, th, off = self.measure(s, size, bold, mono)
        if anchor[0] == "r":
            x -= tw
        elif anchor[0] == "m":
            x -= tw / 2.0
        if anchor[1] == "m":
            y -= th / 2.0
        elif anchor[1] == "b":
            y -= th
        if italic:
            img, iw, ih = shear(f, s)
            if img is not None:
                self.img.paste(Image.new("RGB", img.size, color),
                               (int(round(x * self.S)), int(round(y * self.S))),
                               img)
                return (x, y, iw / self.S, ih / self.S)
        self.d.text(self.p(x, y - off), s, font=f, fill=color)
        return (x, y, tw, th)

    def ctext(self, x, y, s, size=15.5, bold=False, color=BLACK, mono=False):
        return self.text(x, y, s, size, bold=bold, color=color, anchor="mm",
                         mono=mono)

    def wrap_center(self, cx, y, s, size, max_w, bold=False, lh=None):
        """Greedy wrap of a (CJK-friendly) string, centred on cx."""
        lh = lh or size + 7
        lines = []
        cur = ""
        for ch in s:
            if self.measure(cur + ch, size, bold)[0] > max_w and cur:
                lines.append(cur)
                cur = ch
            else:
                cur += ch
        if cur:
            lines.append(cur)
        for i, ln in enumerate(lines):
            self.ctext(cx, y + i * lh, ln, size, bold=bold)
        return y + len(lines) * lh

    # ---------------- composites ----------------
    def panel(self, x0, y0, x1, y1, title=None, tsize=17.5, fill=None,
              radius=0, tw=LW):
        self.rect(x0, y0, x1, y1, fill=fill, outline=BLACK, width=tw,
                  radius=radius)
        if title:
            self.ctext((x0 + x1) / 2, y0 + 15 + tsize / 2, title, tsize,
                       bold=True)

    def axis3(self, ox, oy, ax, ay, bx, by, cx, cy, la, lb, lc, size=15):
        self.arrow(ox, oy, ax, ay, size=12, half=4.5)
        self.arrow(ox, oy, bx, by, size=12, half=4.5)
        self.arrow(ox, oy, cx, cy, size=12, half=4.5)
        self.text(ax, ay, la, size, anchor="lm")
        self.text(bx, by, lb, size, anchor="lm")
        self.text(cx, cy, lc, size, anchor="mm")

    def note(self, x0, y0, x1, y1, lines, size=15, lh=None, pad=12):
        self.panel(x0, y0, x1, y1, fill=BAR)
        lh = lh or size + 8
        y = y0 + pad
        for s in lines:
            self.text(x0 + pad, y, s, size)
            y += lh


def render(w, h, draw_fn, out, S=2):
    f = Fig(w, h, S)
    draw_fn(f, S)
    img = f.img.resize((int(round(w)), int(round(h))), Image.LANCZOS)
    img.convert("RGB").save(out, "PNG")
    print("saved", out, img.size)
    return img.size
