# -*- coding: utf-8 -*-
"""fig_normaltangent.png -- 切线空间 TBN 与法线贴图（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_normaltangent.png"
W, H = 1600.0, 960.0


def draw(f, S):
    f.ctext(W / 2, 38, "切线空间 TBN 与法线贴图", 26, bold=True)
    f.ctext(W / 2, 74, "由 UV 与位置差求出切线 T 与副切线 B，连同法线 N 构成"
                       "切线空间基", 16, color=GREY)

    # ---------------- 左：TBN 基 ----------------
    f.panel(70, 110, 700, 620, title="顶点处的 TBN 基", tsize=17)
    ox, oy = 390.0, 470.0
    f.line([(ox - 180, oy + 60), (ox + 160, oy + 60)], width=LW_THIN)
    f.dot(ox, oy, 5.5)
    f.arrow(ox, oy, ox, oy - 210, size=14, half=5)
    f.text(ox - 14, oy - 224, "N  法线", 15.5, anchor="rm")
    f.arrow(ox, oy, ox + 150, oy - 66, size=14, half=5)
    f.text(ox + 162, oy - 72, "T  切线（沿 +u）", 15.5, anchor="lm")
    f.arrow(ox, oy, ox - 150, oy - 100, size=14, half=5)
    f.text(ox - 158, oy - 112, "B  副切线（沿 +v）", 15.5, anchor="rm")
    f.arc(ox, oy, 84, 196, 250, fill=GREY)
    f.text(ox - 96, oy - 122, "", 14)
    f.text(92, 578, "法线贴图的 (r, g, b) = 切线空间法线：r → T、g → B、b → N",
           14.5, color=GREY)

    # ---------------- 右：UV 三角形推导 ----------------
    f.panel(740, 110, W - 70, 620, title="由 UV 三角形推导切线", tsize=17)
    p0 = (860.0, 480.0)
    p1 = (1140.0, 400.0)
    p2 = (1000.0, 220.0)
    f.poly([p0, p1, p2], fill=TINT, outline=BLACK, width=LW)
    for p, name, dx, dy in ((p0, "v0", -14, 14), (p1, "v1", 14, 8),
                            (p2, "v2", 0, -16)):
        f.dot(p[0], p[1], 4.5)
        f.text(p[0] + dx, p[1] + dy, name, 15, anchor="mm")
    f.text(870, 508, "(u0, v0)", 14, color=GREY)
    f.text(1120, 428, "(u1, v1)", 14, color=GREY)
    f.text(1010, 196, "(u2, v2)", 14, color=GREY)
    f.text(1440, 200, "ΔU1 = u1 − u0", 14.5, anchor="lm")
    f.text(1440, 230, "ΔV1 = v1 − v0", 14.5, anchor="lm")
    f.text(1440, 260, "ΔU2 = u2 − u0", 14.5, anchor="lm")
    f.text(1440, 290, "ΔV2 = v2 − v0", 14.5, anchor="lm")
    f.line([(1200, 200), (1428, 200)], width=LW_THIN, fill=LIGHT)
    f.text(1440, 340, "E1 = P1 − P0", 14.5, anchor="lm")
    f.text(1440, 370, "E2 = P2 − P0", 14.5, anchor="lm")
    f.ctext(1030, 548, "r = 1 / (ΔU1·ΔV2 − ΔU2·ΔV1)", 15)
    f.text(790, 580, "T = (E1·ΔV2 − E2·ΔV1) · r", 14.5)
    f.text(790, 604, "B = (E2·ΔU1 − E1·ΔU2) · r", 14.5)

    # ---------------- 底部 ----------------
    gy0, gy1 = 660.0, 840.0
    f.rect(70, gy0, W - 70, gy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, gy0 + 30, "切线空间基与法线贴图采样", 18, bold=True)
    f.line([(70, gy0 + 52), (W - 70, gy0 + 52)], width=LW_THIN)
    f.ctext(W / 2, gy0 + 84,
            "n_world = normalize( T·n_t.x + B·n_t.y + N·n_t.z )", 17.5)
    f.ctext(W / 2, gy0 + 120,
            "n_t = 2 · texture(normalT, uv).rgb − 1；tangentW 记录 handedness，"
            "B = cross(N, T) · tangentW", 15.5, color=GREY)


render(W, H, draw, OUT)
