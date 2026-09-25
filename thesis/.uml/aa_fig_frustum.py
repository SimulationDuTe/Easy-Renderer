# -*- coding: utf-8 -*-
"""fig_frustum.png -- 视锥六平面与 AABB 剔除（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_frustum.png"
W, H = 1560.0, 900.0


def box3(f, ox, oy, a, b, c, fill=None, width=LW):
    """等轴测长方体：ox, oy 为前下角，a 宽、b 深、c 高。"""
    P = [(ox, oy), (ox + a, oy), (ox + a + b * 0.5, oy - b * 0.42),
         (ox + b * 0.5, oy - b * 0.42)]
    top = [(x, y - c) for (x, y) in P]
    f.poly(P, fill=fill, outline=BLACK, width=width)
    f.poly([P[0], P[1], top[1], top[0]], fill=fill, outline=BLACK, width=width)
    f.poly([P[1], P[2], top[2], top[1]], fill=fill, outline=BLACK, width=width)
    f.poly(top, fill=fill, outline=BLACK, width=width)
    return P, top


def draw(f, S):
    f.ctext(W / 2, 38, "视锥体六平面与 AABB 剔除", 26, bold=True)
    f.ctext(W / 2, 74, "把 AABB 代入六个平面方程，只要有一个平面判定「完全在外」"
                       "即可剔除", 16, color=GREY)

    # ---------------- 左：视锥 ----------------
    f.panel(70, 110, 860, 660, title="视锥体（Frustum）六个平面", tsize=17)
    ex, ey = 140.0, 400.0
    nx, ny = 360.0, 320.0
    fx, fy = 660.0, 240.0
    hn, vn = 52.0, 36.0
    hf, vf = 170.0, 110.0
    npts = [(nx - hn, ny - vn), (nx + hn, ny - vn), (nx + hn, ny + vn),
            (nx - hn, ny + vn)]
    fpts = [(fx - hf, fy - vf), (fx + hf, fy - vf), (fx + hf, fy + vf),
            (fx - hf, fy + vf)]
    f.poly(npts, fill=TINT, outline=BLACK, width=LW)
    f.poly(fpts, fill=None, outline=BLACK, width=LW)
    for i in range(4):
        f.line([npts[i], fpts[i]], width=LW_THIN)
        f.line([(ex, ey), fpts[i]], width=LW_THIN, dash=(4, 5))
    f.dot(ex, ey, 5)
    f.text(ex - 12, ey + 14, "相机", 15, anchor="rm")
    f.text(nx, ny - vn - 10, "近平面 near", 14.5, anchor="mb")
    f.text(fx, fy + vf + 12, "远平面 far", 14.5, anchor="mt")
    f.text(ex + 40, ey - 6, "左 / 右平面", 14, color=GREY, anchor="lm")
    f.text(fx - 30, fy + vf + 44, "上 / 下平面", 14, color=GREY, anchor="mt")
    f.text(110, 630, "六个平面：左、右、上、下、近、远；由 VP 矩阵反推得到",
           14.5, color=GREY)

    # ---------------- 右：AABB 判定 ----------------
    f.panel(900, 110, W - 70, 660, title="AABB 与平面判定", tsize=17)
    box3(f, 980, 470, 110, 64, 78, fill=TINT)
    f.text(1035, 512, "AABB", 15, anchor="mm")
    f.text(950, 560, "① 完全在视锥内 → 保留并进入绘制队列", 14.5)
    box3(f, 1260, 250, 66, 38, 46, fill=None)
    f.line([(1230, 180), (1230, 620)], width=LW_THIN, dash=(5, 5), fill=LIGHT)
    f.text(1246, 300, "② 完全落在某个平面外侧", 14.5)
    f.text(1246, 328, "→ 直接剔除，不进入顶点变换", 14.5)
    f.text(950, 596, "③ 跨越平面边界 → 保守保留（可能误留，但不会漏画）",
           14.5)

    # ---------------- 底部 ----------------
    gy0, gy1 = 700.0, 840.0
    f.rect(70, gy0, W - 70, gy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, gy0 + 30, "平面剔除测试（p-vertex / n-vertex）", 18,
            bold=True)
    f.line([(70, gy0 + 52), (W - 70, gy0 + 52)], width=LW_THIN)
    f.ctext(W / 2, gy0 + 84, "对每个平面 (n, d)：dist = n · p_vertex + d；"
                             "若任意 dist < 0 则该 AABB 完全在平面外侧 → 剔除",
            17)
    f.ctext(W / 2, gy0 + 116, "p_vertex 为 AABB 在该平面法线方向上最远的顶点；"
                              "六个平面全部通过才判定为可见", 15.5, color=GREY)


render(W, H, draw, OUT)
