# -*- coding: utf-8 -*-
"""fig_mvp.png -- MVP 变换与坐标空间流水线（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_mvp.png"
W, H = 1760.0, 900.0


def cube(f, x, y, a, h, fill=TINT):
    """等轴测立方体：(x, y) 为前下角基准，a 为水平半宽，h 为竖直高。"""
    P = {
        "fbl": (x, y), "fbr": (x + a, y), "ftl": (x, y - h), "ftr": (x + a, y - h),
        "bbl": (x + a * 0.5, y + a * 0.42), "bbr": (x + a * 1.5, y + a * 0.42),
        "btl": (x + a * 0.5, y + a * 0.42 - h),
        "btr": (x + a * 1.5, y + a * 0.42 - h),
    }
    f.poly([P["fbl"], P["fbr"], P["ftr"], P["ftl"]], fill=fill)
    f.poly([P["ftl"], P["ftr"], P["btr"], P["btl"]], fill=fill)
    f.poly([P["fbr"], P["ftr"], P["btr"], P["bbr"]], fill=fill)
    f.line([P["fbl"], P["bbl"], P["bbr"], P["fbr"]], width=LW_THIN)
    f.line([P["bbl"], P["btl"]], width=LW_THIN)
    f.line([P["bbr"], P["btr"]], width=LW_THIN)
    f.line([P["btl"], P["btr"]], width=LW_THIN)
    return P


def draw(f, S):
    f.ctext(W / 2, 40, "MVP 变换：从局部空间到屏幕空间", 26, bold=True)
    f.ctext(W / 2, 76, "Model · View · Projection 三个矩阵依次作用，"
                       "最后做透视除法与视口变换", 16, color=GREY)

    stages = [
        ("局部空间", "Model 矩阵", "模型自身坐标系", "(x, y, z)"),
        ("世界空间", "View / LookAt", "物体统一到", "全局世界坐标"),
        ("相机空间", "Projection", "相机位于原点", "看向 −z"),
        ("裁剪空间", "÷ w 透视除法", "齐次坐标", "(x, y, z, w)"),
        ("NDC", "视口变换", "x, y, z ∈ [−1, 1]", "归一化设备坐标"),
        ("屏幕空间", "", "(0, 0) 在左上角", "y 轴向下"),
    ]
    bw, gap = 250.0, 40.0
    x0 = 70.0
    ytop, ybot = 130.0, 470.0
    for i, (name, op, s1, s2) in enumerate(stages):
        x = x0 + i * (bw + gap)
        f.rect(x, ytop, x + bw, ybot, fill=None, outline=BLACK, width=LW)
        f.ctext(x + bw / 2, ytop + 26, name, 19, bold=True)
        f.line([(x, ytop + 46), (x + bw, ytop + 46)], width=LW_THIN)
        cx, cy = x + bw / 2, (ytop + ybot) / 2 + 20
        if i == 0:
            cube(f, cx - 46, cy + 10, 34, 46)
        elif i == 1:
            f.axis3(cx - 46, cy + 46, cx - 46, cy - 30, cx + 34, cy + 24,
                    cx - 78, cy + 18, "y", "x", "z", size=14)
            cube(f, cx + 4, cy + 26, 15, 20)
            cube(f, cx + 6, cy + 50, 11, 15)
        elif i == 2:
            f.arrow(cx - 56, cy + 44, cx - 56, cy - 34, size=13)
            f.arrow(cx - 56, cy + 44, cx + 40, cy + 44, size=13)
            f.line([(cx - 56, cy + 44), (cx + 52, cy - 26)], width=LW_THIN,
                   dash=(5, 5))
            f.line([(cx - 56, cy + 44), (cx + 52, cy + 44)], width=LW_THIN,
                   dash=(5, 5))
            f.text(cx - 52, cy - 40, "y", 14, anchor="lm")
            f.text(cx + 46, cy + 44, "−z", 14, anchor="lm")
            f.text(cx - 62, cy + 52, "原点", 14, anchor="mt")
        elif i == 3:
            f.ctext(cx, cy - 18, "(x, y, z, w)", 18)
            f.ctext(cx, cy + 26, "w ≠ 1", 18, bold=True)
            f.ctext(cx, cy + 62, "把 −z 塞进 w", 15, color=GREY)
        elif i == 4:
            cube(f, cx - 58, cy + 20, 26, 34, fill=None)
            f.text(cx - 84, cy + 44, "−1", 15, anchor="mm")
            f.text(cx + 26, cy + 32, "+1", 15, anchor="mm")
        else:
            f.rect(cx - 52, cy - 34, cx + 52, cy + 34, fill=None,
                   outline=BLACK, width=LW_THIN)
            for k in range(1, 4):
                f.line([(cx - 52 + k * 26, cy - 34), (cx - 52 + k * 26, cy + 34)],
                       width=LW_THIN, dash=(3, 4))
                f.line([(cx - 52, cy - 34 + k * 17), (cx + 52, cy - 34 + k * 17)],
                       width=LW_THIN, dash=(3, 4))
            f.rect(cx - 26, cy - 17, cx, cy + 17, fill=None, outline=BLACK,
                   width=LW)
            f.arrow(cx - 52, cy - 48, cx + 58, cy - 48, size=12)
            f.text(cx + 62, cy - 48, "x", 14, anchor="lm")
            f.arrow(cx - 62, cy - 34, cx - 62, cy + 42, size=12)
            f.text(cx - 62, cy + 50, "y", 14, anchor="mt")
        f.ctext(x + bw / 2, ybot - 40, s1, 15, color=GREY)
        f.ctext(x + bw / 2, ybot - 20, s2, 15, color=GREY)
        if i < len(stages) - 1:
            ax, bx = x + bw + 4, x + bw + gap - 4
            f.arrow(ax, (ytop + ybot) / 2, bx, (ytop + ybot) / 2, size=13)
            if op:
                f.ctext((ax + bx) / 2, ytop - 30, op, 15.5, bold=True)

    fy0, fy1 = 520.0, 800.0
    f.rect(70, fy0, W - 70, fy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, fy0 + 32, "视口变换（Viewport Transform）", 19, bold=True)
    f.line([(70, fy0 + 56), (W - 70, fy0 + 56)], width=LW_THIN)
    for i, s in enumerate([
            "p_clip = P · V · M · p_local",
            "p_ndc  = p_clip.xyz / p_clip.w",
            "x_screen = (x_ndc + 1) × 0.5 × W",
            "y_screen = (1 − y_ndc) × 0.5 × H",
            "z_depth  = (z_ndc + 1) × 0.5"]):
        f.ctext(W / 2, fy0 + 92 + i * 34, s, 17.5)
    f.text(96, fy1 - 26, "W、H 为视口宽高（像素）；NDC 中 y 向上、屏幕中 y 向下，"
                         "故第二式取 (1 − y_ndc)", 15, color=GREY)


render(W, H, draw, OUT)
