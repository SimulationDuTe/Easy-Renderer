# -*- coding: utf-8 -*-
"""fig_mip.png -- Mipmap 金字塔与三线性插值（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_mip.png"
W, H = 1560.0, 960.0


def draw(f, S):
    f.ctext(W / 2, 38, "Mipmap 金字塔与三线性插值", 26, bold=True)
    f.ctext(W / 2, 74, "每级边长减半，采样时先选层（双线性）再在相邻两层间线性插值",
            16, color=GREY)

    # ---------------- 左：金字塔 ----------------
    f.panel(70, 110, 840, 700, title="Mipmap 金字塔（tiling 32 × 32）", tsize=17)
    x0, y0 = 120.0, 190.0
    sizes = [192, 160, 128, 96, 64, 32]
    for i, sz in enumerate(sizes):
        lv = i
        xx = x0 + i * 34
        yy = y0 + i * 34
        f.rect(xx, yy, xx + sz, yy + sz, fill=(TINT if i % 2 == 0 else None),
               outline=BLACK, width=LW if i in (0, len(sizes) - 1) else LW_THIN)
        f.text(xx + sz + 12, yy + sz / 2, "level %d  %d × %d" % (lv, sz, sz),
               14.5, anchor="lm")
    f.text(x0, y0 + 6 * 34 + 232, "level 0 为原始贴图，逐级 1/4 纹素总量；"
                                  "总显存开销 ≈ 原图的 4/3", 15, color=GREY)

    # ---------------- 右：LOD 与三线性 ----------------
    f.panel(870, 110, W - 70, 690, title="LOD 选择与三线性插值", tsize=17)
    cx, cy = 1050.0, 330.0
    f.rect(cx - 90, cy - 90, cx + 90, cy + 90, fill=None, outline=BLACK,
           width=LW)
    f.line([(cx - 90, cy), (cx + 90, cy)], width=LW_THIN, dash=(4, 4))
    f.line([(cx, cy - 90), (cx, cy + 90)], width=LW_THIN, dash=(4, 4))
    f.rect(cx - 26, cy - 26, cx + 26, cy + 26, fill=TINT, outline=BLACK,
           width=LW)
    f.text(cx, cy + 108, "像素足迹 2 × 2 纹素", 14.5, anchor="mt")
    f.text(cx, cy - 108, "level L（双线性采样）", 14.5, anchor="mb")
    f.arrow(cx + 130, cy - 90, cx + 130, cy + 90, size=13, half=5)
    f.text(cx + 146, cy, "level L + 1", 14.5, anchor="lm")
    f.arrow(cx + 300, cy - 90, cx + 300, cy + 90, size=13, half=5)
    f.text(cx + 316, cy, "level L + 2", 14.5, anchor="lm")
    f.text(920, 520, "三线性 = 两层各做一次双线性，再按小数 LOD 混合：",
           15, color=GREY)
    f.text(920, 552, "c = lerp(bilinear(L), bilinear(L+1), frac(λ))", 16.5)
    f.text(920, 596, "wrap 环绕：坐标对 1.0 取模后再采样，保证 32 × 32 "
                     "tiling 无缝", 14.5, color=GREY)
    f.text(920, 626, "远处像素足迹变大 → λ 变大 → 取更粗的层，"
                     "避免摩尔纹与闪烁", 14.5, color=GREY)

    # ---------------- 底部：λ 计算公式 ----------------
    gy0, gy1 = 740.0, 900.0
    f.rect(70, gy0, W - 70, gy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, gy0 + 32, "LOD 计算", 18, bold=True)
    f.line([(70, gy0 + 54), (W - 70, gy0 + 54)], width=LW_THIN)
    f.ctext(W / 2, gy0 + 86, "λ = log2( max( |∂u/∂x|, |∂v/∂x|, "
                             "|∂u/∂y|, |∂v/∂y| ) × 纹理边长 )", 17.5)
    f.ctext(W / 2, gy0 + 122, "L = floor(λ)   frac = λ − L   "
                              "纹理坐标 (u, v) 为该像素中心", 16, color=GREY)


render(W, H, draw, OUT)
