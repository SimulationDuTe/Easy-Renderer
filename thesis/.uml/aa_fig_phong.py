# -*- coding: utf-8 -*-
"""fig_phong.png -- Blinn-Phong 光照模型（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_phong.png"
W, H = 1360.0, 900.0


def draw(f, S):
    f.ctext(W / 2, 38, "Blinn-Phong 光照模型", 26, bold=True)
    f.ctext(W / 2, 72, "漫反射看 N·L，镜面高光看 N·H；H 是 L 与 V 的角平分向量",
            16, color=GREY)

    px, py = 420.0, 620.0
    sy = 668.0
    f.panel(70, 110, W - 70, 700)
    f.line([(140, sy), (710, sy)], width=LW)
    for k in range(19):
        x = 146 + k * 32
        f.line([(x, sy), (x - 12, sy + 16)], width=LW_THIN, fill=LIGHT)
    f.text(140, sy + 26, "表面（切平面）", 15, color=GREY, anchor="lm")
    f.dot(px, py, 5)
    f.text(px + 8, py + 22, "P", 16, anchor="mm")

    def vec(dx, dy, col=None):
        f.arrow(px, py, px + dx, py + dy, size=14, half=5)
        return (px + dx, py + dy)

    N = vec(0, -240)
    L = vec(214, -168)
    V = vec(-214, -168)
    Hh = vec(64, -240)
    f.text(N[0] - 16, N[1] - 6, "N", 16, anchor="rm")
    f.text(Hh[0] + 14, Hh[1] - 10, "H", 16, anchor="lm")
    f.text(L[0] + 14, L[1] - 6, "L（指向光源）", 16, anchor="lm")
    f.text(V[0] - 14, V[1] - 6, "V（指向相机）", 16, anchor="rm")
    f.line([L, Hh], width=LW_THIN, dash=(5, 5))
    f.line([V, Hh], width=LW_THIN, dash=(5, 5))
    R = vec(430, -300)
    f.text(R[0] + 14, R[1] + 8, "R", 16, anchor="lm")
    f.line([L, (px + 430, py - 300)], width=LW_THIN, dash=(4, 4))
    f.line([(px - 18, py - 34), (px + 2, py - 52), (px + 20, py - 30)],
           width=LW_THIN, fill=GREY)
    f.arc(px, py, 118, 226, 314, fill=GREY)
    f.text(px - 34, py - 300, "H 平分 L 与 V 的夹角", 15, color=GREY,
           anchor="mm")

    y0, y1 = 726.0, 872.0
    f.rect(70, y0, W - 70, y1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, y0 + 26, "着色方程", 18, bold=True)
    f.line([(70, y0 + 44), (W - 70, y0 + 44)], width=LW_THIN)
    for i, (a, b) in enumerate([
            ("环境光：", "I_a = k_a"),
            ("漫反射：", "I_d = k_d · max(0, N·L)"),
            ("镜面高光：", "I_s = k_s · max(0, N·H)^shininess")]):
        yy = y0 + 62 + i * 30
        f.text(120, yy, a, 16.5, bold=True)
        f.text(300, yy, b, 17)
    f.text(120, y1 + 6, "H = (L + V) / |L + V|；H 与 N 越接近，进入眼睛的镜面反射越强", 15, color=GREY)


render(W, H, draw, OUT)
