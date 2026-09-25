# -*- coding: utf-8 -*-
"""fig_band.png -- 分带光栅化与边函数（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_band.png"
W, H = 1580.0, 940.0


def draw(f, S):
    f.ctext(W / 2, 38, "分带光栅化：边函数、包围盒与并行分带", 26, bold=True)
    f.ctext(W / 2, 74, "先用边函数求出重心坐标，再按 y 方向切成若干条带并行处理",
            16, color=GREY)

    # ---------------- 左：三角形与条带 ----------------
    f.panel(70, 110, 800, 676, title="三角形包围盒与水平条带", tsize=17)
    A = (150.0, 610.0)
    B = (330.0, 190.0)
    C = (700.0, 560.0)
    f.poly([A, B, C], fill=TINT, outline=BLACK, width=LW)
    f.rect(150, 190, 700, 610, fill=None, outline=GREY, width=LW_THIN)
    f.text(154, 176, "包围盒 bbox", 14, color=GREY, anchor="lb")
    # 条带分割线
    for k in range(1, 6):
        y = 190 + k * 70
        f.line([(144, y), (706, y)], width=LW_THIN, dash=(5, 5), fill=GREY)
    f.text(708, 400, "Band 0 / 1 / 2 …", 14, color=GREY, anchor="lm")
    for p, name, dx, dy in ((A, "v0", -14, 10), (B, "v1", -16, 4),
                            (C, "v2", 12, 10)):
        f.dot(p[0], p[1], 4.5)
        f.text(p[0] + dx, p[1] + dy, name, 15, anchor="mm")
    # 边函数
    f.text(150, 622, "E(A, B, P) = (B.x − A.x)(P.y − A.y) − (B.y − A.y)(P.x − A.x)",
           15)
    f.text(150, 650, "三条边函数同号（全 ≥ 0 或全 ≤ 0）→ P 在三角形内部",
           15, color=GREY)

    # ---------------- 右：条带并行 ----------------
    f.panel(830, 110, W - 70, 668, title="分带并行执行", tsize=17)
    bx0, by0 = 900.0, 210.0
    f.rect(bx0, by0, bx0 + 150, 390, fill=None, outline=BLACK, width=LW)
    f.ctext(bx0 + 75, by0 + 16, "屏幕缓冲", 15, bold=True)
    bands = 6
    for k in range(bands):
        y0 = by0 + 40 + k * 56
        f.rect(bx0 + 12, y0, bx0 + 138, y0 + 46, fill=(TINT if k % 2 == 0 else None),
               outline=BLACK, width=LW_THIN)
        f.text(bx0 + 16, y0 + 23, "band %d" % k, 13.5, anchor="lm")
    for k in range(bands):
        y = by0 + 40 + k * 56 + 23
        f.arrow(bx0 + 160, y, bx0 + 300, y, size=11, half=4)
        f.text(bx0 + 310, y, "线程 %d：yStart / yEnd 只覆盖本带" % k, 14,
               anchor="lm")
    f.text(900, 604, "每个条带共享顶点属性与边函数初值，逐行增量更新 e0/e1/e2，"
                     "避免重复计算", 14, color=GREY)
    f.text(900, 632, "带划分保证线程间无重叠写入，深度缓冲无需加锁",
           14, color=GREY)

    # ---------------- 底部：透视校正 ----------------
    gy0, gy1 = 740.0, 880.0
    f.rect(70, gy0, W - 70, gy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, gy0 + 30, "重心坐标与透视校正", 18, bold=True)
    f.line([(70, gy0 + 52), (W - 70, gy0 + 52)], width=LW_THIN)
    f.ctext(W / 2, gy0 + 84, "w0 = e0 / area,  w1 = e1 / area,  "
                             "w2 = e2 / area,  w0 + w1 + w2 = 1", 17)
    f.ctext(W / 2, gy0 + 116, "透视校正插值：attr = (Σ wi · ai / wi_inv) / "
                              "(Σ wi / wi_inv)，wi_inv 为顶点 1/w", 15.5, color=GREY)


render(W, H, draw, OUT)
