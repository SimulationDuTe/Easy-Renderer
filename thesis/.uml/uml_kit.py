# -*- coding: utf-8 -*-
"""StarUML 风格 UML 图 / GB1526 流程图 绘制工具 (Pillow)。

排版原则 (v2, 为论文插图可读性调优):
  * 节点字号相对画布尽量大: 所有"固定"留白 (内边距/间距/通道偏移/页边) 都取得很小,
    使 图宽/字号 之比 B <= ~36, 即插入论文按可用宽度缩放后仍有足够字高。
  * 长文本按列宽自动折行 (wrap_text), 把列压窄、把节点加高, 而不是把图拉宽。
  * 3 倍超采样 + LANCZOS 缩小 -> 线条/文字抗锯齿, 观感接近 StarUML 导出位图。
  * 两趟布局: 第一趟 virtual 只量尺寸并累计包围盒, 第二趟按算出的画布真正绘制。
  * 纯白底 + 深灰近黑线条, 无彩色/渐变/阴影。
"""

import math
import os

from PIL import Image, ImageDraw, ImageFont

MSYH = r"C:\Windows\Fonts\msyh.ttc"
MSYHBD = r"C:\Windows\Fonts\msyhbd.ttc"

INK = (26, 26, 26)
INK2 = (51, 51, 51)
GRAY = (110, 110, 110)
WHITE = (255, 255, 255)

SS = 3            # 超采样倍数
LW = 3.0          # 主线宽
R_ACT = 16.0      # 动作节点圆角半径
ARROW = 20.0      # 开放 V 箭头长
MARGIN = 34.0     # 四周留白

FS = 26.0         # 节点正文字号
FS_D = 22.0       # 判定菱形内文字
FS_L = 21.0       # 连线标签 / 监护条件
FS_S = 19.0       # 旁注小字 (模块名等)
FS_N = 20.0       # 注释框

LINE_GAP = 7.0    # 节点内多行行距


# --------------------------------------------------------------------------
# 折行: 中文逐字可断, 西文按词
# --------------------------------------------------------------------------
def _breakable(ch):
    o = ord(ch)
    return (0x3000 <= o <= 0x303F or 0x4E00 <= o <= 0x9FFF or
            0xFF00 <= o <= 0xFFEF or ch == ":" or
            o in (0x2014, 0x2018, 0x2019, 0x201C,
                  0x201D, 0x2026, 0x00B7, 0x2192,
                  0x2190, 0x00D7, 0x00F7, 0x2212))


def _tokens(s):
    out, buf = [], ""
    for ch in s:
        if ch == " ":
            if buf:
                out.append(buf)
                buf = ""
            out.append(" ")
        elif _breakable(ch):
            if buf:
                out.append(buf)
                buf = ""
            out.append(ch)
        else:
            buf += ch
    if buf:
        out.append(buf)
    return out


# 不能出现在行首 / 行尾的字符 (避免出现孤立的 "）" 之类)
_NO_START = "）〕】》」』”’、。，；：！？…·%℃"
_NO_END = "（〔【《「『“‘"


def _units(s):
    """切成不可再分的排版单元: 闭合标点黏到前一元 (避免行首出现孤立的 "）")。"""
    toks = _tokens(s)
    merged = []
    for t in toks:
        if merged and t and t[0] in _NO_START:
            merged[-1] += t
        else:
            merged.append(t)
    return merged


def _wrap(c, text, size, max_w, bold):
    lines, cur = [], ""
    for t in _units(text):
        cand = cur + t
        if cur and c.measure(cand, size, bold)[0] > max_w:
            lines.append(cur.rstrip())
            cur = "" if t == " " else t
        else:
            cur = cand
    if cur.strip():
        lines.append(cur.rstrip())
    # 行尾不留起始括号: 把 "（" 推到下一行
    for i in range(len(lines) - 1):
        while lines[i] and lines[i][-1] in _NO_END:
            ch = lines[i][-1]
            lines[i] = lines[i][:-1].rstrip()
            lines[i + 1] = ch + lines[i + 1]
    return [l for l in lines if l] or [text]


def wrap_text(c, text, size, max_w, bold=False):
    """按 max_w 折行; 再自动收窄到"仍保持同样行数"的最小宽度, 使各行长度均衡,
    避免出现末行只剩一两个字的孤字。"""
    if c.measure(text, size, bold)[0] <= max_w:
        return [text]
    lines = _wrap(c, text, size, max_w, bold)
    n = len(lines)
    if n > 1:
        lo, hi = max_w * 0.45, max_w
        for _ in range(14):
            mid = (lo + hi) / 2.0
            if len(_wrap(c, text, size, mid, bold)) <= n:
                hi = mid
            else:
                lo = mid
        lines = _wrap(c, text, size, hi, bold)
    return lines


# --------------------------------------------------------------------------
# 基础几何
# --------------------------------------------------------------------------
class Box(object):
    __slots__ = ("cx", "cy", "w", "h")

    def __init__(self, cx, cy, w, h):
        self.cx = float(cx)
        self.cy = float(cy)
        self.w = float(w)
        self.h = float(h)

    @property
    def x0(self):
        return self.cx - self.w / 2.0

    @property
    def x1(self):
        return self.cx + self.w / 2.0

    @property
    def y0(self):
        return self.cy - self.h / 2.0

    @property
    def y1(self):
        return self.cy + self.h / 2.0

    def top(self, dx=0.0):
        return (self.cx + dx, self.y0)

    def bottom(self, dx=0.0):
        return (self.cx + dx, self.y1)

    def left(self, dy=0.0):
        return (self.x0, self.cy + dy)

    def right(self, dy=0.0):
        return (self.x1, self.cy + dy)

    def __repr__(self):
        return "Box(%.1f,%.1f,%.1f,%.1f)" % (self.cx, self.cy, self.w, self.h)


def _dash_segments(pts, dash):
    on, off = dash
    out, cur = [], []
    drawing, remain = True, on
    for i in range(len(pts) - 1):
        x0, y0 = pts[i]
        x1, y1 = pts[i + 1]
        seg = math.hypot(x1 - x0, y1 - y0)
        if seg <= 1e-9:
            continue
        ux, uy = (x1 - x0) / seg, (y1 - y0) / seg
        t, guard = 0.0, 0
        while t < seg - 1e-9 and guard < 20000:
            guard += 1
            step = min(remain, seg - t)
            if drawing:
                if not cur:
                    cur = [(x0 + ux * t, y0 + uy * t)]
                cur.append((x0 + ux * (t + step), y0 + uy * (t + step)))
            t += step
            remain -= step
            if remain <= 1e-9:
                if drawing and cur:
                    out.append(cur)
                    cur = []
                drawing = not drawing
                remain = on if drawing else off
    if cur:
        out.append(cur)
    return out


def round_rect_path(x0, y0, x1, y1, r, n=10):
    r = max(0.0, min(r, (x1 - x0) / 2.0, (y1 - y0) / 2.0))
    pts = []

    def arc(cx, cy, a0, a1):
        for i in range(n + 1):
            a = math.radians(a0 + (a1 - a0) * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))

    pts.append((x0 + r, y0))
    pts.append((x1 - r, y0))
    if r > 0:
        arc(x1 - r, y0 + r, -90, 0)
    pts.append((x1, y1 - r))
    if r > 0:
        arc(x1 - r, y1 - r, 0, 90)
    pts.append((x0 + r, y1))
    if r > 0:
        arc(x0 + r, y1 - r, 90, 180)
    pts.append((x0, y0 + r))
    if r > 0:
        arc(x0 + r, y0 + r, 180, 270)
    pts.append((x0 + r, y0))
    return pts


# --------------------------------------------------------------------------
# 画布
# --------------------------------------------------------------------------
class Canvas(object):
    def __init__(self, w=8, h=8, virtual=False, offset=(0.0, 0.0)):
        self.virtual = virtual
        self.ox, self.oy = float(offset[0]), float(offset[1])
        self._fonts = {}
        self.bb = None
        if virtual:
            self.W = self.H = 0
            self.img = Image.new("L", (2, 2), 255)
            self.d = ImageDraw.Draw(self.img)
        else:
            self.W = int(round(w))
            self.H = int(round(h))
            self.img = Image.new("RGB", (self.W * SS, self.H * SS), WHITE)
            self.d = ImageDraw.Draw(self.img)

    def F(self, size, bold=False):
        k = (round(float(size), 2), bool(bold))
        f = self._fonts.get(k)
        if f is None:
            f = ImageFont.truetype(MSYHBD if bold else MSYH,
                                   max(1, int(round(size * SS))))
            self._fonts[k] = f
        return f

    def measure(self, s, size, bold=False):
        f = self.F(size, bold)
        b = self.d.textbbox((0, 0), s, font=f)
        return (b[2] - b[0]) / float(SS), (b[3] - b[1]) / float(SS), b

    def linebox(self, size):
        """字体行高 (ascent+descent): 论文里衡量"字高"通常用这个。"""
        a, d = self.F(size).getmetrics()
        return (a + d) / float(SS)

    def block(self, lines, size, bold=False, gap=LINE_GAP):
        if isinstance(lines, str):
            lines = [lines]
        ws, hs = [], []
        for l in lines:
            w, h, _ = self.measure(l, size, bold)
            ws.append(w)
            hs.append(h)
        if not ws:
            return 0.0, 0.0, []
        return max(ws), sum(hs) + gap * (len(hs) - 1), hs

    def _bb(self, x0, y0, x1, y1):
        if self.bb is None:
            self.bb = [x0, y0, x1, y1]
        else:
            b = self.bb
            if x0 < b[0]:
                b[0] = x0
            if y0 < b[1]:
                b[1] = y0
            if x1 > b[2]:
                b[2] = x1
            if y1 > b[3]:
                b[3] = y1

    def _p(self, x, y):
        return ((x + self.ox) * SS, (y + self.oy) * SS)

    def _wid(self, width):
        return max(1, int(round(width * SS)))

    # ---- 文字 -------------------------------------------------------------
    def _place(self, x, y, s, size, bold, align):
        f = self.F(size, bold)
        b = self.d.textbbox((0, 0), s, font=f)
        tw, th = (b[2] - b[0]) / float(SS), (b[3] - b[1]) / float(SS)
        if align == "center":
            ix, iy = x - tw / 2.0, y - th / 2.0
        elif align == "left":
            ix, iy = x, y - th / 2.0
        elif align == "right":
            ix, iy = x - tw, y - th / 2.0
        elif align == "lt":
            ix, iy = x, y
        elif align == "ct":
            ix, iy = x - tw / 2.0, y
        else:
            raise ValueError(align)
        return f, b, tw, th, ix, iy

    def text(self, x, y, s, size=FS, fill=INK, bold=False, align="center"):
        f, b, tw, th, ix, iy = self._place(x, y, s, size, bold, align)
        self._bb(ix, iy, ix + tw, iy + th)
        if self.virtual:
            return tw, th
        self.d.text(self._p(ix - b[0] / float(SS), iy - b[1] / float(SS)),
                    s, font=f, fill=fill)
        return tw, th

    def text_lines(self, cx, cy, lines, size=FS, fill=INK, bold=False,
                   gap=LINE_GAP, align="center"):
        if isinstance(lines, str):
            lines = [lines]
        _, total, hs = self.block(lines, size, bold, gap)
        y = cy - total / 2.0
        for l, hh in zip(lines, hs):
            self.text(cx, y + hh / 2.0, l, size=size, fill=fill, bold=bold,
                      align="center" if align == "center" else "left")
            y += hh + gap
        return total

    def label(self, x, y, s, size=FS_L, fill=INK, bold=False, align="center",
              bg=True, pad=5.0):
        f, b, tw, th, ix, iy = self._place(x, y, s, size, bold, align)
        if bg:
            self.rect(ix - pad, iy - pad, ix + tw + pad, iy + th + pad,
                      fill=WHITE, outline=None)
        self.text(x, y, s, size=size, fill=fill, bold=bold, align=align)
        return tw, th

    # ---- 图元 -------------------------------------------------------------
    def poly(self, pts, fill=INK, width=LW, dash=None, close=False):
        pts = [(float(a), float(b)) for a, b in pts]
        if close:
            pts = pts + [pts[0]]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        e = width / 2.0 + 1.0
        self._bb(min(xs) - e, min(ys) - e, max(xs) + e, max(ys) + e)
        if self.virtual:
            return
        for s in (_dash_segments(pts, dash) if dash else [pts]):
            if len(s) < 2:
                continue
            self.d.line([self._p(px, py) for px, py in s], fill=fill,
                        width=self._wid(width), joint="curve")

    def line(self, p, q, fill=INK, width=LW, dash=None):
        self.poly([p, q], fill=fill, width=width, dash=dash)

    def rect(self, x0, y0, x1, y1, fill=WHITE, outline=INK, width=LW, r=0.0):
        self._bb(x0, y0, x1, y1)
        if self.virtual:
            return
        if r > 0:
            self.d.rounded_rectangle([self._p(x0, y0), self._p(x1, y1)],
                                     radius=r * SS, fill=fill, outline=outline,
                                     width=self._wid(width))
        else:
            self.d.rectangle([self._p(x0, y0), self._p(x1, y1)],
                             fill=fill, outline=outline, width=self._wid(width))

    def rrect(self, x0, y0, x1, y1, r=R_ACT, fill=WHITE, outline=INK,
              width=LW, dash=None):
        if dash:
            self.poly(round_rect_path(x0, y0, x1, y1, r), fill=outline,
                      width=width, dash=dash)
            return
        self.rect(x0, y0, x1, y1, fill=fill, outline=outline, width=width, r=r)

    def ellipse(self, cx, cy, rx, ry, fill=WHITE, outline=INK, width=LW):
        self._bb(cx - rx, cy - ry, cx + rx, cy + ry)
        if self.virtual:
            return
        self.d.ellipse([self._p(cx - rx, cy - ry), self._p(cx + rx, cy + ry)],
                       fill=fill, outline=outline, width=self._wid(width))

    def polygon(self, pts, fill=WHITE, outline=INK, width=LW):
        pts = [(float(a), float(b)) for a, b in pts]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        e = width / 2.0 + 1.0
        self._bb(min(xs) - e, min(ys) - e, max(xs) + e, max(ys) + e)
        if self.virtual:
            return
        self.d.polygon([self._p(px, py) for px, py in pts], fill=fill)
        if outline is not None:
            self.d.line([self._p(px, py) for px, py in pts + [pts[0]]],
                        fill=outline, width=self._wid(width), joint="curve")

    # ---- 连线 -------------------------------------------------------------
    def arrow_head(self, tip, frm, color=INK, width=LW, length=ARROW, ang=24.0):
        dx, dy = tip[0] - frm[0], tip[1] - frm[1]
        L = math.hypot(dx, dy)
        if L < 1e-6:
            return
        ux, uy = dx / L, dy / L
        for s in (1.0, -1.0):
            a = math.radians(ang * s)
            rx = ux * math.cos(a) - uy * math.sin(a)
            ry = ux * math.sin(a) + uy * math.cos(a)
            self.line(tip, (tip[0] - rx * length, tip[1] - ry * length),
                      fill=color, width=width)

    def connect(self, pts, arrow=True, color=INK, width=LW, dash=None,
                arrow_len=ARROW, arrow_ang=24.0):
        pts = [(float(a), float(b)) for a, b in pts]
        assert len(pts) >= 2
        self.poly(pts, fill=color, width=width, dash=dash)
        if arrow:
            self.arrow_head(pts[-1], pts[-2], color=color, width=width,
                            length=arrow_len, ang=arrow_ang)

    def guard(self, x, y, s, size=FS_L, align="center", bold=False):
        return self.label(x, y, s, size=size, fill=INK, bold=bold, align=align,
                          bg=True, pad=4.0)

    def save(self, path, margin=MARGIN, bg=WHITE):
        assert not self.virtual
        x0, y0, x1, y1 = self.bb
        px0 = max(0, int(math.floor((x0 - margin + self.ox) * SS)))
        py0 = max(0, int(math.floor((y0 - margin + self.oy) * SS)))
        px1 = min(self.img.width, int(math.ceil((x1 + margin + self.ox) * SS)))
        py1 = min(self.img.height, int(math.ceil((y1 + margin + self.oy) * SS)))
        out = self.img.crop((px0, py0, px1, py1))
        out = out.resize((out.width // SS, out.height // SS), Image.LANCZOS)
        d = os.path.dirname(path)
        if d and not os.path.isdir(d):
            os.makedirs(d)
        out.save(path, "PNG")
        return out.size


def render(build, out_path, margin=MARGIN, fs=FS, verbose=True):
    c1 = Canvas(virtual=True)
    build(c1)
    x0, y0, x1, y1 = c1.bb
    W = (x1 - x0) + 2 * margin
    H = (y1 - y0) + 2 * margin
    c2 = Canvas(W, H, virtual=False, offset=(margin - x0, margin - y0))
    build(c2)
    size = c2.save(out_path, margin=margin)
    if verbose:
        _report(out_path, c1, size, fs)
    return size


def _report(out_path, c1, size, fs):
    linebox = c1.linebox(fs)
    ink = c1.measure("国", fs)[1]
    w, h = size
    print("saved %-22s %4dx%-5d  w/h=%.3f  14h/w=%4.1fcm  "
          "字高%dpx=%.2fmm(14cm)  行高%.2f%%"
          % (os.path.basename(out_path), w, h, w / float(h),
             14.0 * h / w, round(fs), fs / float(w) * 140.0,
             100.0 * linebox / w))


def solve_gap(build, target=0.72, g_lo=30.0, g_hi=132.0, margin=MARGIN):
    """量两趟解出使 宽/高 = target 的纵向间距 g, 返回 (g, W, H)。"""
    def meas(g):
        c = Canvas(virtual=True)
        build(c, g)
        x0, y0, x1, y1 = c.bb
        return (x1 - x0) + 2 * margin, (y1 - y0) + 2 * margin

    w1, h1 = meas(g_lo)
    w2, h2 = meas(g_hi)
    w = (w1 + w2) / 2.0
    k = (h2 - h1) / (g_hi - g_lo)
    g = g_lo if k <= 1e-6 else g_lo + ((w / target) - h1) / k
    g = max(g_lo, min(g_hi, g))
    c = Canvas(virtual=True)
    build(c, g)
    x0, y0, x1, y1 = c.bb
    return g, (x1 - x0) + 2 * margin, (y1 - y0) + 2 * margin


def render_fit(build, out_path, target=0.72, g_lo=30.0, g_hi=132.0, fs=FS,
               margin=MARGIN, verbose=True):
    g, W, H = solve_gap(build, target, g_lo, g_hi, margin)
    c1 = Canvas(virtual=True)
    build(c1, g)
    x0, y0, x1, y1 = c1.bb
    c2 = Canvas(W, H, virtual=False, offset=(margin - x0, margin - y0))
    build(c2, g)
    size = c2.save(out_path, margin=margin)
    if verbose:
        _report(out_path, c1, size, fs)
        print("        gap g=%.1f" % g)
    return size


# --------------------------------------------------------------------------
# 节点
# --------------------------------------------------------------------------
def initial(c, cx, cy, d=28.0):
    c.ellipse(cx, cy, d / 2.0, d / 2.0, fill=INK, outline=None)
    return Box(cx, cy, d, d)


def final_node(c, cx, cy, d=38.0):
    c.ellipse(cx, cy, d / 2.0, d / 2.0, fill=WHITE, outline=INK, width=2.6)
    c.ellipse(cx, cy, d / 4.3, d / 4.3, fill=INK, outline=None)
    return Box(cx, cy, d, d)


def action(c, cx, cy, lines, size=FS, padx=24.0, pady=16.0, w=None, h=None,
           r=R_ACT, minh=70.0):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    W = w if w else max(tw + 2 * padx, 150.0)
    H = h if h else max(th + 2 * pady, minh)
    c.rrect(cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0, r=r,
            fill=WHITE, outline=INK, width=LW)
    c.text_lines(cx, cy, lines, size=size, fill=INK)
    return Box(cx, cy, W, H)


def process(c, cx, cy, lines, size=FS, padx=28.0, pady=18.0, w=None, h=None):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    W = w if w else max(tw + 2 * padx, 170.0)
    H = h if h else max(th + 2 * pady, 72.0)
    c.rect(cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0,
           fill=WHITE, outline=INK, width=LW, r=0.0)
    c.text_lines(cx, cy, lines, size=size, fill=INK)
    return Box(cx, cy, W, H)


def capsule(c, cx, cy, lines, size=FS, padx=40.0, pady=15.0, h=None):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    H = h if h else max(th + 2 * pady, 66.0)
    W = max(tw + 2 * padx, H + 40.0)
    c.rrect(cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0, r=H / 2.0,
            fill=WHITE, outline=INK, width=LW)
    c.text_lines(cx, cy, lines, size=size, fill=INK)
    return Box(cx, cy, W, H)


def parallelogram(c, cx, cy, lines, size=FS, padx=44.0, pady=18.0, slant=26.0,
                  w=None, h=None):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    W = w if w else max(tw + 2 * padx, 190.0)
    H = h if h else max(th + 2 * pady, 72.0)
    x0, y0, x1, y1 = cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0
    c.polygon([(x0 + slant, y0), (x1, y0), (x1 - slant, y1), (x0, y1)],
              fill=WHITE, outline=INK, width=LW)
    c.text_lines(cx, cy, lines, size=size, fill=INK)
    return Box(cx, cy, W, H)


def decision_size(c, lines=(), size=FS_D):
    if isinstance(lines, str):
        lines = [lines]
    if lines:
        tw, th, _ = c.block(lines, size, gap=5.0)
    else:
        tw = th = 0.0
    a = tw / 2.0 + 22.0
    b = th / 2.0 + 20.0
    if tw > 0:
        k = ((tw / 2.0) / a + (th / 2.0) / b) / 0.82
        if k > 1.0:
            a *= k
            b *= k
    a = max(a, 62.0)
    b = max(b, 42.0)
    return 2.0 * a, 2.0 * b


def decision(c, cx, cy, lines=(), size=FS_D):
    dw, dh = decision_size(c, lines, size)
    a, b = dw / 2.0, dh / 2.0
    c.polygon([(cx, cy - b), (cx + a, cy), (cx, cy + b), (cx - a, cy)],
              fill=WHITE, outline=INK, width=LW)
    if lines:
        c.text_lines(cx, cy, lines, size=size, fill=INK, gap=5.0)
    return Box(cx, cy, dw, dh)


def bar_h(c, cx, cy, length, thick=12.0):
    c.rect(cx - length / 2.0, cy - thick / 2.0, cx + length / 2.0, cy + thick / 2.0,
           fill=INK, outline=None)
    return Box(cx, cy, length, thick)


def bar_v(c, cx, cy, length, thick=12.0):
    c.rect(cx - thick / 2.0, cy - length / 2.0, cx + thick / 2.0, cy + length / 2.0,
           fill=INK, outline=None)
    return Box(cx, cy, thick, length)


def object_node(c, cx, cy, lines, size=FS, padx=20.0, pady=18.0, w=None,
                underline=True):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    W = w if w else max(tw + 2 * padx, 170.0)
    H = max(th + 2 * pady, 72.0)
    c.rect(cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0,
           fill=WHITE, outline=INK, width=LW, r=0.0)
    c.text_lines(cx, cy, lines, size=size, fill=INK)
    if underline:
        _, total, hs = c.block(lines, size)
        y = cy - total / 2.0 + hs[0]
        c.line((cx - tw / 2.0, y + 2.0), (cx + tw / 2.0, y + 2.0), width=2.2)
    return Box(cx, cy, W, H)


def note(c, cx, cy, lines, size=FS_N, padx=16.0, pady=14.0, fold=22.0, w=None):
    if isinstance(lines, str):
        lines = [lines]
    tw, th, _ = c.block(lines, size)
    W = w if w else max(tw + 2 * padx, 130.0)
    H = max(th + 2 * pady, 58.0)
    x0, y0, x1, y1 = cx - W / 2.0, cy - H / 2.0, cx + W / 2.0, cy + H / 2.0
    c.polygon([(x0, y0), (x1 - fold, y0), (x1, y0 + fold), (x1, y1), (x0, y1)],
              fill=WHITE, outline=INK, width=LW)
    c.line((x1 - fold, y0), (x1 - fold, y0 + fold), width=2.4)
    c.line((x1 - fold, y0 + fold), (x1, y0 + fold), width=2.4)
    c.text_lines(cx, cy + 1.0, lines, size=size, fill=INK)
    return Box(cx, cy, W, H)


def partition(c, x0, y0, x1, y1, title, size=FS_S, dash=(14.0, 9.0), r=14.0):
    c.rrect(x0, y0, x1, y1, r=r, fill=None, outline=INK, width=2.4, dash=dash)
    tw, th, _ = c.block(title, size)
    lw = tw + 34.0
    lh = th + 22.0
    pts = [(x0, y0), (x0 + lw, y0), (x0 + lw + lh / 2.0, y0 + lh / 2.0),
           (x0 + lw, y0 + lh), (x0, y0 + lh)]
    c.polygon(pts, fill=WHITE, outline=INK, width=2.4)
    c.text(x0 + 17.0, y0 + lh / 2.0, title, size=size, fill=INK, align="left")
    return Box((x0 + x1) / 2.0, (y0 + y1) / 2.0, x1 - x0, y1 - y0)


def connector(c, cx, cy, label, d=46.0, size=FS_L):
    """流程图/活动图连接符 (小圆 + 编号)。"""
    c.ellipse(cx, cy, d / 2.0, d / 2.0, fill=WHITE, outline=INK, width=LW)
    c.text(cx, cy, label, size=size, fill=INK)
    return Box(cx, cy, d, d)
