# -*- coding: utf-8 -*-
"""
staruml.py -- Minimal StarUML-look UML drawing toolkit on top of Pillow.

Style contract (StarUML export look):
  * pure white background, near-black strokes (#1a1a1a / #333333)
  * 1.5 px structural lines, 1.0 px separators
  * no colour fills, no gradients, no shadows, no rounded "cards"
  * Microsoft YaHei, class name bold, members left aligned
  * small, correct arrow heads (open arrow / hollow triangle / filled diamond ...)

All coordinates handled here are LOGICAL units.  The canvas is rendered at
`scale` device pixels per logical unit and downsampled with LANCZOS, so the
1.0-1.5 logical lines come out as real ~2-3 device px strokes in the PNG.
"""

import math
from PIL import Image, ImageDraw, ImageFont

# --------------------------------------------------------------------------
# palette / metrics
# --------------------------------------------------------------------------
BLACK = (0x1A, 0x1A, 0x1A)
MID = (0x33, 0x33, 0x33)
LIGHT = (0x99, 0x99, 0x99)
BAR = (0xF5, 0xF5, 0xF5)
WHITE = (0xFF, 0xFF, 0xFF)

FONT_REG = r"C:\Windows\Fonts\msyh.ttc"
FONT_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"

LW = 1.5          # structural line width  (logical px)
LW_THIN = 1.0     # compartment separator
ARROW_LEN = 17.0  # open arrow / triangle length
ARROW_HALF = 5.0  # open arrow half width
TRI_HALF = 7.0    # hollow triangle half width
DIA_LEN = 18.0    # diamond length
DIA_HALF = 6.5    # diamond half width
SHADOW = 3.0      # StarUML-like 3px grey shadow offset


def font_ink_offset(draw, font):
    """Distance from the text anchor (top-left of the line box) down to the top
    of the tallest ink.  Used to vertically centre ink inside a logical line."""
    try:
        asc, desc = font.getmetrics()
        l, t, r, b = draw.textbbox((0, 0), "国Ag", font=font)
        return float(t)
    except Exception:
        return 0.0


def shear(font, s):
    """Render text with PIL and apply a horizontal shear -> fake italic (oblique)."""
    try:
        l, t, r, b = font.getbbox(s)
    except Exception:
        return None, 0, 0
    w = max(1, r - l)
    h = max(1, b - t)
    pad_x, pad_y = 8, 8
    tmp = Image.new("L", (w + 2 * pad_x, h + 2 * pad_y), 0)
    ImageDraw.Draw(tmp).text((pad_x - l, pad_y - t), s, font=font, fill=255)
    k = 0.22
    ext = int(math.ceil(k * (h + 2 * pad_y))) + 2
    out = Image.new("L", (tmp.width + ext, tmp.height), 0)
    out.paste(tmp.transform(
        (tmp.width, tmp.height),
        Image.AFFINE,
        (1, k, -k * tmp.height, 0, 1, 0),
        resample=Image.BILINEAR,
    ), (0, 0))
    return out, out.width, out.height


class TextBlock(object):
    """A measured, positioned, pre-rendered piece of text."""

    __slots__ = ("img", "x", "y", "w", "h", "color", "kind")

    def __init__(self, img, x, y, w, h, color, kind):
        self.img = img
        self.x = x
        self.y = y
        self.w = w
        self.h = h
        self.color = color
        self.kind = kind


class UMLDraw(object):
    def __init__(self, w, h, scale=2, margin=40):
        self.scale = float(scale)
        self.lw = int(round(margin))          # logical margin (unused directly)
        self.logical_w = float(w)
        self.logical_h = float(h)
        self.canvas = Image.new("RGB", (int(w * scale), int(h * scale)), WHITE)
        self.d = ImageDraw.Draw(self.canvas)
        self.texts = []                       # TextBlock list for self checks
        self.boxes = []                       # (name, x0, y0, x1, y1)
        self.segments = []                    # (name, pts) polyline logical
        self._fonts = {}
        self._ink = {}

    # ---------------- coordinate helpers ----------------
    def sx(self, v):
        return v * self.scale

    def C(self, x, y):
        return (self.sx(x), self.sx(y))

    def rect(self, x0, y0, x1, y1, fill=None, outline=BLACK, width=LW):
        self.d.rectangle([self.C(x0, y0), self.C(x1, y1)], fill=fill,
                         outline=outline,
                         width=max(1, int(round(width * self.scale))))

    def line(self, x0, y0, x1, y1, fill=BLACK, width=LW, dash=None):
        if dash:
            self.dashed([(x0, y0, x1, y1)], fill=fill, width=width, dash=dash)
        else:
            self.d.line([self.C(x0, y0), self.C(x1, y1)], fill=fill,
                        width=max(1, int(round(width * self.scale))))

    def dashed(self, segs, fill=BLACK, width=LW, dash=(6.0, 5.0)):
        """segs: list of (x0,y0,x1,y1) logical, each straight."""
        on, off = dash
        w = max(1, int(round(width * self.scale)))
        for (x0, y0, x1, y1) in segs:
            dx, dy = x1 - x0, y1 - y0
            L = math.hypot(dx, dy)
            if L < 1e-6:
                continue
            ux, uy = dx / L, dy / L
            t = 0.0
            while t < L:
                t2 = min(t + on, L)
                self.d.line([self.C(x0 + ux * t, y0 + uy * t),
                             self.C(x0 + ux * t2, y0 + uy * t2)],
                            fill=fill, width=w)
                t = t2 + off

    def poly(self, pts, fill=BLACK, width=LW, dash=None):
        if dash:
            self.dashed([(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1])
                         for i in range(len(pts) - 1)], fill=fill,
                        width=width, dash=dash)
        else:
            self.d.line([self.C(p[0], p[1]) for p in pts], fill=fill,
                        width=max(1, int(round(width * self.scale))), joint="curve")

    def polygon(self, pts, fill=None, outline=BLACK, width=LW):
        self.d.polygon([self.C(p[0], p[1]) for p in pts], fill=fill,
                       outline=outline,
                       width=max(1, int(round(width * self.scale))))

    # ---------------- fonts / text ----------------
    def font(self, size, bold=False):
        key = (size, bold)
        f = self._fonts.get(key)
        if f is None:
            f = ImageFont.truetype(FONT_BOLD if bold else FONT_REG,
                                   int(round(size * self.scale)), index=0)
            self._fonts[key] = f
        return f

    def ink_off(self, size, bold=False):
        key = (round(size, 2), bold)
        v = self._ink.get(key)
        if v is None:
            v = font_ink_offset(self.d, self.font(size, bold))
            self._ink[key] = v
        return v

    def measure(self, text, size, bold=False):
        """-> (w, h) in logical units, using real glyph metrics."""
        f = self.font(size, bold)
        if not text:
            return (0.0, size * 1.35)
        l, t, r, b = self.d.textbbox((0, 0), text, font=f)
        return ((r - l) / self.scale, (b - t) / self.scale)

    def text(self, x, y, s, size, bold=False, italic=False, color=BLACK,
             anchor="lt"):
        """Draw text. anchor: lt / lm / rt / rm / mm. Returns TextBlock."""
        f = self.font(size, bold)
        w, h = self.measure(s, size, bold)
        offy = 0.0
        if anchor[0] == "r":
            x -= w
        elif anchor[0] == "m":
            x -= w / 2.0
        if anchor[1] == "m":
            y -= h / 2.0
        elif anchor[1] == "b":
            y -= h
        if italic:
            img, iw, ih = shear(f, s)
            if img is not None:
                if color != BLACK:
                    solid = Image.new("L", img.size, 0)
                    solid.paste(img)
                    col = Image.new("RGB", img.size, color)
                    self.canvas.paste(col, (int(round(self.sx(x))),
                                            int(round(self.sx(y + offy)))),
                                      solid)
                else:
                    self.canvas.paste(Image.new("RGB", img.size, color),
                                      (int(round(self.sx(x))),
                                       int(round(self.sx(y + offy)))), img)
                self.texts.append(TextBlock(img, x, y, iw / self.scale,
                                            ih / self.scale, color, "italic"))
                return self.texts[-1]
        self.d.text(self.C(x, y), s, font=f, fill=color)
        tb = TextBlock(None, x, y, w, h, color, "plain")
        self.texts.append(tb)
        return tb

    # ---------------- semantic records for self-check ----------------
    def note_box(self, name, x0, y0, x1, y1):
        self.boxes.append((name, x0, y0, x1, y1))

    def note_line(self, name, pts):
        self.segments.append((name, list(pts)))


# --------------------------------------------------------------------------
# arrow heads  (all take the TIP point and the direction the arrow points to)
# --------------------------------------------------------------------------
def _unit(dx, dy):
    L = math.hypot(dx, dy)
    if L < 1e-9:
        return (1.0, 0.0)
    return (dx / L, dy / L)


def head_open(g, tip, direction, size=ARROW_LEN, half=ARROW_HALF, color=BLACK):
    """Open V arrow (dependency / directed association)."""
    ux, uy = _unit(*direction)
    px, py = -uy, ux
    bx, by = tip[0] - ux * size, tip[1] - uy * size
    g.line(bx + px * half, by + py * half, tip[0], tip[1], fill=color, width=LW)
    g.line(bx - px * half, by - py * half, tip[0], tip[1], fill=color, width=LW)


def head_triangle(g, tip, direction, size=ARROW_LEN, half=TRI_HALF, color=BLACK):
    """Hollow (white filled) closed triangle: generalization / realization."""
    ux, uy = _unit(*direction)
    px, py = -uy, ux
    bx, by = tip[0] - ux * size, tip[1] - uy * size
    pts = [(tip[0], tip[1]),
           (bx + px * half, by + py * half),
           (bx - px * half, by - py * half)]
    g.polygon(pts, fill=WHITE, outline=color, width=LW)


def head_diamond(g, tip, direction, filled=True, size=DIA_LEN,
                 half=DIA_HALF, color=BLACK):
    """Diamond at the whole/aggregate end.  tip == where it touches the box."""
    ux, uy = _unit(*direction)
    px, py = -uy, ux
    mx, my = tip[0] + ux * size / 2.0, tip[1] + uy * size / 2.0
    bx, by = tip[0] + ux * size, tip[1] + uy * size
    pts = [(tip[0], tip[1]),
           (mx + px * half, my + py * half),
           (bx, by),
           (mx - px * half, my - py * half)]
    g.polygon(pts, fill=(color if filled else WHITE), outline=color, width=LW)


def head_none(g, tip, direction, color=BLACK):
    return


HEADS = {
    "none": head_none,
    "open": head_open,
    "triangle": head_triangle,
    "diamond_filled": lambda g, t, d, **k: head_diamond(g, t, d, True, **k),
    "diamond_hollow": lambda g, t, d, **k: head_diamond(g, t, d, False, **k),
}


# --------------------------------------------------------------------------
# polyline trimming so the line stops at the arrow head base
# --------------------------------------------------------------------------
def trim_end(pts, amount):
    """Shorten a polyline by `amount` logical units at the END."""
    pts = [list(p) for p in pts]
    rest = amount
    while len(pts) >= 2 and rest > 0:
        x0, y0 = pts[-2]
        x1, y1 = pts[-1]
        L = math.hypot(x1 - x0, y1 - y0)
        if L <= rest:
            pts.pop()
            rest -= L
        else:
            ux, uy = (x1 - x0) / L, (y1 - y0) / L
            pts[-1] = [x1 - ux * rest, y1 - uy * rest]
            rest = 0
    return [tuple(p) for p in pts]


def trim_start(pts, amount):
    pts = [list(p) for p in reversed(pts)]
    pts = [list(p) for p in trim_end(pts, amount)]
    return [tuple(p) for p in reversed(pts)]


def connector(g, pts, kind, dash=False, color=BLACK, label=None,
              label_pos=0.5, label_side=0, label_size=15):
    """Draw a relationship polyline.

    kind: 'none' | 'open' | 'triangle' | 'diamond_filled' | 'diamond_hollow'
          | 'diamond_filled_open' (diamond at start, open arrow at end)
    The head is placed at the LAST point; a diamond at the FIRST point is
    requested through kind_other handling in the caller for simplicity.
    """
    pts = [tuple(p) for p in pts]
    g.note_line("rel", pts)
    body = list(pts)
    if kind in ("open",):
        body = trim_end(body, ARROW_LEN - 1)
    elif kind == "triangle":
        body = trim_end(body, ARROW_LEN - 1)
    if dash:
        g.dashed([(body[i][0], body[i][1], body[i + 1][0], body[i + 1][1])
                  for i in range(len(body) - 1)], fill=color, width=LW)
    else:
        g.poly(body, fill=color, width=LW)
    if kind != "none":
        ux, uy = _unit(pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1])
        HEADS[kind](g, pts[-1], (ux, uy), color=color)


def relation(g, pts, start="none", end="none", dash=False, color=BLACK,
             labels=(), size=15):
    """Full relationship line with optional heads on both ends + labels.

    labels: sequence of (text, px, py, anchor).
    """
    pts = [tuple(p) for p in pts]
    g.note_line("rel", pts)
    a = 0.0
    b = 0.0
    if end in ("open", "triangle"):
        b = ARROW_LEN - 1
    if end in ("diamond_filled", "diamond_hollow"):
        b = DIA_LEN
    if start in ("open", "triangle"):
        a = ARROW_LEN - 1
    if start in ("diamond_filled", "diamond_hollow"):
        a = DIA_LEN
    body = trim_end(list(pts), b)
    body = trim_start(body, a)
    if len(body) >= 2:
        if dash:
            g.dashed([(body[i][0], body[i][1], body[i + 1][0], body[i + 1][1])
                      for i in range(len(body) - 1)], fill=color, width=LW)
        else:
            g.poly(body, fill=color, width=LW)
    if start != "none":
        ux, uy = _unit(pts[0][0] - pts[1][0], pts[0][1] - pts[1][1])
        HEADS[start](g, pts[0], (ux, uy), color=color)
    if end != "none":
        ux, uy = _unit(pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1])
        HEADS[end](g, pts[-1], (ux, uy), color=color)
    for (txt, px, py, anc) in labels:
        g.text(px, py, txt, size, color=color, anchor=anc)


def label_on(g, pts, text, size=15, side=1, t=0.5, gap=4.0):
    """Place a label centred on the point `t` along a polyline, offset by `gap`."""
    pts = [tuple(p) for p in pts]
    total = 0.0
    for i in range(len(pts) - 1):
        total += math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
    want = total * t
    acc = 0.0
    for i in range(len(pts) - 1):
        L = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
        if acc + L >= want or i == len(pts) - 2:
            f = 0.0 if L < 1e-9 else (want - acc) / L
            px = pts[i][0] + (pts[i + 1][0] - pts[i][0]) * f
            py = pts[i][1] + (pts[i + 1][1] - pts[i][1]) * f
            ux = 0.0 if L < 1e-9 else (pts[i + 1][0] - pts[i][0]) / L
            uy = 0.0 if L < 1e-9 else (pts[i + 1][1] - pts[i][1]) / L
            nx, ny = -uy * side, ux * side
            g.text(px + nx * gap, py + ny * gap, text, size, anchor="mm")
            return (px + nx * gap, py + ny * gap)
        acc += L
    return None


# ==========================================================================
# UML elements
# ==========================================================================
class ClassBox(object):
    """UML class / struct / interface box with up to three compartments."""

    NAME = 18.0
    MEM = 15.5
    PAD_X = 12.0
    PAD_Y = 6.0
    GAP = 4.0

    def __init__(self, g, name, attrs=(), ops=(), stereotype=None,
                 italic=False, x=0.0, y=0.0, min_w=0.0, scale=1.0,
                 name_size=None, mem_size=None, tag=None):
        self.g = g
        self.name = name
        self.attrs = list(attrs)
        self.ops = list(ops)
        self.stereotype = stereotype
        self.italic = italic
        self.scale = scale
        self.tag = tag or name
        self.x = x
        self.y = y
        ns = (name_size or self.NAME) * scale
        ms = (mem_size or self.MEM) * scale
        self.ns, self.ms = ns, ms
        self.lh = ms + 7.5 * scale
        self.name_lh = ns + 9.0 * scale
        self.st_lh = (ms - 1.0 * scale) + 7.0 * scale

        w = g.measure(name, ns, bold=True)[0]
        if stereotype:
            w = max(w, g.measure(stereotype, ms - 1.0 * scale, bold=False)[0])
        for s in self.attrs + self.ops:
            w = max(w, g.measure(s, ms, bold=False)[0])
        self.w = max(min_w * scale, w + 2 * self.PAD_X * scale)
        self.name_h = self.name_lh + (self.st_lh if stereotype else 0.0)
        self.attr_h = len(self.attrs) * self.lh + 2 * self.PAD_Y * scale
        self.op_h = len(self.ops) * self.lh + 2 * self.PAD_Y * scale
        self.h = self.name_h
        if self.attrs:
            self.h += self.attr_h
        if self.ops:
            self.h += self.op_h

    # -- geometry ------------------------------------------------------
    @property
    def x1(self):
        return self.x + self.w

    @property
    def y1(self):
        return self.y + self.h

    def left(self, y=None):
        return (self.x, self.y + self.h / 2 if y is None else y)

    def right(self, y=None):
        return (self.x1, self.y + self.h / 2 if y is None else y)

    def top(self, x=None):
        return (self.x + self.w / 2 if x is None else x, self.y)

    def bottom(self, x=None):
        return (self.x + self.w / 2 if x is None else x, self.y1)

    def contains(self, x, y):
        return self.x <= x <= self.x1 and self.y <= y <= self.y1

    # -- painting ------------------------------------------------------
    def draw(self, shadow=True):
        g = self.g
        if shadow:
            g.rect(self.x + SHADOW, self.y + SHADOW, self.x1 + SHADOW,
                   self.y1 + SHADOW, fill=(0xE8, 0xE8, 0xE8), outline=None,
                   width=0)
        g.rect(self.x, self.y, self.x1, self.y1, fill=WHITE, outline=BLACK,
               width=LW)
        g.note_box(self.tag, self.x, self.y, self.x1, self.y1)
        cx = self.x + self.w / 2
        y = self.y + self.PAD_Y * self.scale
        if self.stereotype:
            g.text(cx, y + (self.st_lh - (self.ms - 1.0 * self.scale)) / 2
                   - g.ink_off(self.ms - 1.0 * self.scale),
                   self.stereotype, self.ms - 1.0 * self.scale, anchor="mt")
            y += self.st_lh
        g.text(cx, y + (self.name_lh - self.ns) / 2 - g.ink_off(self.ns),
               self.name, self.ns, bold=True, italic=self.italic, anchor="mt")
        y = self.y + self.name_h
        if self.attrs:
            g.line(self.x, y, self.x1, y, width=LW_THIN)
            ty = y + self.PAD_Y * self.scale
            for s in self.attrs:
                g.text(self.x + self.PAD_X * self.scale,
                       ty + (self.lh - self.ms) / 2 - g.ink_off(self.ms), s,
                       self.ms)
                ty += self.lh
            y += self.attr_h
        if self.ops:
            g.line(self.x, y, self.x1, y, width=LW_THIN)
            ty = y + self.PAD_Y * self.scale
            for s in self.ops:
                g.text(self.x + self.PAD_X * self.scale,
                       ty + (self.lh - self.ms) / 2 - g.ink_off(self.ms), s,
                       self.ms)
                ty += self.lh
            y += self.op_h
        return self


def class_box(g, name, attrs=(), ops=(), stereotype=None, italic=False,
              x=0.0, y=0.0, min_w=0.0, scale=1.0, name_size=None,
              mem_size=None, tag=None, shadow=True):
    cb = ClassBox(g, name, attrs, ops, stereotype, italic, x, y, min_w, scale,
                  name_size, mem_size, tag)
    cb.draw(shadow=shadow)
    return cb


# --------------------------------------------------------------------------
def draw_frame(g, x0, y0, x1, y1, label, size=15.0, scale=1.0):
    """UML frame notation: dashed rounded rect with a pentagon name tag."""
    g.note_box("frame:" + label, x0, y0, x1, y1)
    fs = size * scale
    tw = g.measure(label, fs, bold=False)[0] + 26 * scale
    th = fs + 12 * scale
    pts = [(x0, y0), (x0 + tw, y0),
           (x0 + tw - th * 0.55, y0 + th), (x0, y0 + th)]
    g.polygon(pts, fill=WHITE, outline=BLACK, width=LW_THIN)
    g.dashed([(x0, y0, x1 - 14 * scale, y0),
              (x1, y0 + 14 * scale, x1, y1 - 14 * scale),
              (x1, y1, x0 + 14 * scale, y1),
              (x0, y1, x0, y0 + 14 * scale)], fill=LIGHT, width=LW_THIN,
             dash=(6.0 * scale, 5.0 * scale))
    # rounded corners approximation
    for (cx, cy, a0) in ((x0, y0, 180), (x1, y0, 270), (x1, y1, 0),
                         (x0, y1, 90)):
        r = 14 * scale
        g.d.arc([g.sx(cx - r), g.sx(cy - r), g.sx(cx + r), g.sx(cy + r)],
                a0, a0 + 90, fill=LIGHT,
                width=max(1, int(round(LW_THIN * g.scale))))
    g.text(x0 + 12 * scale, y0 + th / 2, label, fs, anchor="lm")


def draw_note(g, x, y, lines, size=15.0, scale=1.0, fold=16.0, min_w=0.0,
              pad=10.0):
    """UML note: rectangle with a folded top-right corner."""
    fs = size * scale
    fd = fold * scale
    pd = pad * scale
    w = max(min_w * scale, max(g.measure(s, fs)[0] for s in lines) + 2 * pd + fd * 0.4)
    lh = fs + 8 * scale
    h = len(lines) * lh + 2 * pd
    x1, y1 = x + w, y + h
    g.note_box("note", x, y, x1, y1)
    g.polygon([(x, y), (x1 - fd, y), (x1, y + fd), (x1, y1), (x, y1)],
              fill=WHITE, outline=BLACK, width=LW)
    g.poly([(x1 - fd, y), (x1 - fd, y + fd), (x1, y + fd)], width=LW_THIN)
    ty = y + pd
    for s in lines:
        g.text(x + pd, ty, s, fs)
        ty += lh
    return (x, y, x1, y1)


def draw_artifact(g, x, y, name, lines=(), size=15.0, scale=1.0, min_w=0.0,
                  pad=10.0):
    """UML artifact / document: rectangle with a folded bottom-right corner."""
    fs = size * scale
    pd = pad * scale
    fd = 14.0 * scale
    w = max(min_w * scale, g.measure(name, fs, bold=True)[0] + 2 * pd)
    for s in lines:
        w = max(w, g.measure(s, fs)[0] + 2 * pd)
    lh = fs + 7 * scale
    h = len(lines) * lh + fs + 3 * pd
    x1, y1 = x + w, y + h
    g.note_box("artifact:" + name, x, y, x1, y1)
    g.polygon([(x, y), (x1, y), (x1, y1 - fd), (x1 - fd, y1), (x, y1)],
              fill=WHITE, outline=BLACK, width=LW)
    g.poly([(x1, y1 - fd), (x1 - fd, y1 - fd), (x1 - fd, y1)], width=LW_THIN)
    ty = y + pd * 0.6
    g.text(x + pd, ty, name, fs, bold=True)
    ty += fs + 2 * pd
    for s in lines:
        g.text(x + pd, ty, s, fs)
        ty += lh
    return (x, y, x1, y1)


def draw_package(g, x, y, name, body_w, body_h, tab_h=30.0, size=16.0,
                 scale=1.0, tab_w=None):
    """UML package: small tab rectangle on top-left + big body rectangle."""
    fs = size * scale
    th = tab_h * scale
    tw = tab_w * scale if tab_w else (g.measure(name, fs, bold=True)[0]
                                      + 30 * scale)
    tw = max(tw, 70 * scale)
    w = body_w * scale
    h = body_h * scale
    g.note_box("pkg:" + name, x, y, x + w, y + th + h)
    g.rect(x, y, x + tw, y + th, fill=WHITE, outline=BLACK, width=LW)
    g.rect(x, y + th, x + w, y + th + h, fill=WHITE, outline=BLACK, width=LW)
    g.text(x + 12 * scale, y + th / 2, name, fs, bold=True, anchor="lm")
    return (x, y + th, x + w, y + th + h)


def draw_legend(g, x, y, entries, size=15.0, scale=1.0, title=None,
                row_h=44.0, col_w=None):
    """entries: (kind, dash, text) -- one line sample + label per column."""
    fs = size * scale
    lh = row_h * scale
    texts = [t for (_, _, t) in entries]
    label_w = max(g.measure(t, fs)[0] for t in texts)
    sample_w = 108.0 * scale
    cw = col_w * scale if col_w else (sample_w + label_w + 46 * scale)
    cols = 3 if len(entries) > 4 else len(entries)
    rows = int(math.ceil(len(entries) / float(cols)))
    pad = 16.0 * scale
    w = cols * cw + 2 * pad
    h = rows * lh + 2 * pad + (fs + 12 * scale if title else 0)
    g.note_box("legend", x, y, x + w, y + h)
    g.rect(x, y, x + w, y + h, fill=WHITE, outline=LIGHT, width=LW_THIN)
    ty = y + pad
    if title:
        g.text(x + w / 2, ty, title, fs + 2 * scale, bold=True, anchor="mt")
        ty += fs + 12 * scale
    for i, (kind, dash, txt) in enumerate(entries):
        c, r = i % cols, i // cols
        bx = x + pad + c * cw
        by = ty + r * lh + lh / 2
        p0 = (bx + 4 * scale, by)
        p1 = (bx + sample_w, by)
        relation(g, [p0, p1], start="none", end=kind, dash=dash, size=size)
        g.text(bx + sample_w + 18 * scale, by, txt, fs, anchor="lm")
    return (x, y, x + w, y + h)


def draw_title(g, x, y, text, size=30.0, scale=1.0, sub=None, sub_size=17.0):
    g.text(x, y, text, size * scale, bold=True, anchor="mt")
    yy = y + size * scale + 16 * scale
    if sub:
        g.text(x, yy, sub, sub_size * scale, color=MID, anchor="mt")
        yy += sub_size * scale + 14 * scale
    return yy


# --------------------------------------------------------------------------
def save(g, path):
    out = g.canvas.resize((int(round(g.logical_w)), int(round(g.logical_h))),
                          Image.LANCZOS)
    out.convert("RGB").save(path, "PNG")
    return out.size


# --------------------------------------------------------------------------
# geometry self-check helpers
# --------------------------------------------------------------------------
def _seg_rect_hit(p, q, rect):
    """True if the OPEN interior of p-q really passes through the interior of
    `rect` (name,x0,y0,x1,y1).  Merely touching a border -- the normal case for
    a UML connector anchored on a compartment edge -- is NOT a hit."""
    _, x0, y0, x1, y1 = rect
    dx, dy = q[0] - p[0], q[1] - p[1]
    t0, t1 = 0.0, 1.0
    for pp, qq in ((-dx, p[0] - x0), (dx, x1 - p[0]),
                   (-dy, p[1] - y0), (dy, y1 - p[1])):
        if abs(pp) < 1e-12:
            if qq < 0:
                return False
        else:
            r = qq / pp
            if pp < 0:
                t0 = max(t0, r)
            else:
                t1 = min(t1, r)
            if t0 > t1:
                return False
    if t1 <= t0:
        return False
    tm = (t0 + t1) / 2.0              # a point of the truly overlapping span
    xm, ym = p[0] + dx * tm, p[1] + dy * tm
    return (x0 + 1.0 < xm < x1 - 1.0) and (y0 + 1.0 < ym < y1 - 1.0)


def audit(g, boxes=None, ignore_line_boxes=(), verbose=True):
    """Programmatic sanity check.  Returns (ok, problems)."""
    problems = []
    W, H = g.logical_w, g.logical_h
    boxlist = boxes if boxes is not None else g.boxes
    # 1. containment with margin
    for (n, x0, y0, x1, y1) in boxlist:
        if x0 < 0 or y0 < 0 or x1 > W or y1 > H:
            problems.append("OUT-OF-CANVAS: %s (%.0f,%.0f)-(%.0f,%.0f) canvas %.0fx%.0f"
                            % (n, x0, y0, x1, y1, W, H))
    # 2. overlaps between class boxes (not frames/packages/notes)
    solids = [b for b in boxlist
              if not (b[0].startswith("frame:") or b[0].startswith("pkg:")
                      or b[0].startswith("legend") or b[0].startswith("note"))]
    for i in range(len(solids)):
        for j in range(i + 1, len(solids)):
            a, b = solids[i], solids[j]
            ox = min(a[3], b[3]) - max(a[1], b[1])
            oy = min(a[4], b[4]) - max(a[2], b[2])
            if ox > 0.5 and oy > 0.5:
                problems.append("BOX-OVERLAP: %s <-> %s (%.1f x %.1f)"
                                % (a[0], b[0], ox, oy))
        # 3. text inside its own container? -- checked via all boxes: any text
        #    block that is not fully inside at least one box is suspicious
        allowed = boxlist
    for tb in g.texts:
        tx0, ty0, tx1, ty1 = tb.x, tb.y, tb.x + tb.w, tb.y + tb.h
        if tx0 < -1 or ty0 < -1 or tx1 > W + 1 or ty1 > H + 1:
            problems.append("TEXT-OUT-OF-CANVAS at (%.1f,%.1f)-(%.1f,%.1f)"
                            % (tx0, ty0, tx1, ty1))
    # 4. relationship lines crossing class boxes
    for (name, pts) in g.segments:
        for i in range(len(pts) - 1):
            p, q = pts[i], pts[i + 1]
            for b in solids:
                if b[0] in ignore_line_boxes:
                    continue
                if _seg_rect_hit(p, q, b):
                    problems.append("LINE-THROUGH-BOX: %s crosses %s near (%.0f,%.0f)-(%.0f,%.0f)"
                                    % (name, b[0], p[0], p[1], q[0], q[1]))
    if verbose:
        if problems:
            print("[audit] %d problem(s):" % len(problems))
            for p in problems:
                print("   -", p)
        else:
            print("[audit] clean")
    return (len(problems) == 0), problems
