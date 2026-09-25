# -*- coding: utf-8 -*-
"""图4-4 纹理系统 (UML 活动图, 分叉/汇合两条并行通路 + 注释框)"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_texture.png")

LOAD = [
    "PNG 文件",
    "stb_image 解码为 RGBA",
    "垂直翻转（v=0 在底部）",
    "生成 mip0 并按 32×32 tile 重排",
]
LOOP_ACT = "2×2 盒式滤波降采样"
LOOP_END = "得到完整 mip 链"
COND = "长宽已到 1×1？"

SAMPLE = [
    "UV 坐标",
    "wrap：u = u − floor(u)",
    "乘以本级尺寸得纹素坐标",
    "取四个邻近纹素",
    "双线性插值",
    "按 LOD 取相邻两级",
    "按小数部分混合（三线性）",
    "返回颜色",
]
NOTE = "mipLevel = 0.5 · log2(texelArea / screenArea)，由几何处理阶段逐三角形算好"

MAXW = 300.0
MAXW_LOOP = 150.0
PADX = 26.0


def build(c, g):
    wrL = {t: wrap_text(c, t, FS, MAXW) for t in LOAD + [LOOP_ACT, LOOP_END]}
    wrL[LOOP_ACT] = wrap_text(c, LOOP_ACT, FS, MAXW_LOOP)
    wrR = {t: wrap_text(c, t, FS, MAXW) for t in SAMPLE}
    WL = max(c.block(v, FS)[0] for v in wrL.values()) + 2 * PADX
    WR = max(c.block(v, FS)[0] for v in wrR.values()) + 2 * PADX
    hwl, hwr = WL / 2.0, WR / 2.0
    cond = wrap_text(c, COND, FS_D, 130.0)
    dw, dh = decision_size(c, cond)
    noteLines = wrap_text(c, NOTE, FS_N, 210.0)
    NW = c.block(noteLines, FS_N)[0] + 32.0

    def hgt(lines):
        return max(c.block(lines, FS)[1] + 2 * 17.0, 74.0)

    lp_w = c.block(wrL[LOOP_ACT], FS)[0] + 2 * 24.0
    loop_dx = dw / 2.0 + 44.0 + lp_w / 2.0
    LRE = lp_w / 2.0 + loop_dx + 40.0            # 左通路向右伸出的回边通道
    XL = 0.0
    ncx = hwl + 28.0 + NW / 2.0                  # 注释框尽量靠左放
    XR = max(LRE, ncx + NW / 2.0) + 34.0 + hwr
    XC = (XL + XR) / 2.0

    init = initial(c, XC, 0.0)
    fy = init.y1 + 52.0
    fork = bar_h(c, XC, fy, XR - XL)
    c.connect([init.bottom(), (XC, fork.y0)])

    # ---------------- 左通路: 加载 ----------------
    y = fork.y1 + g
    prev = None
    for t in LOAD:
        h = hgt(wrL[t])
        b = action(c, XL, y + h / 2.0, wrL[t], w=WL, h=h)
        c.connect([(XL, fork.y1) if prev is None else prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
    load_last = prev

    d = decision(c, XL, y + dh / 2.0, cond)
    c.connect([prev.bottom(), d.top()])

    lp = action(c, XL + loop_dx, d.cy, wrL[LOOP_ACT], w=lp_w)
    c.connect([d.right(), lp.left()])
    c.guard((d.x1 + lp.x0) / 2.0, d.cy - 24.0, "[否]")
    chx = lp.x1 + 40.0
    c.connect([lp.right(), (chx, d.cy), (chx, load_last.cy), load_last.right()])

    he = hgt(wrL[LOOP_END])
    end_l = action(c, XL, d.y1 + g + he / 2.0, wrL[LOOP_END], w=WL, h=he)
    c.connect([d.bottom(), end_l.top()])
    c.guard(22.0, (d.y1 + end_l.y0) / 2.0, "[是]", align="left")

    # ---------------- 右通路: 采样 ----------------
    prev = None
    y = fork.y1 + g
    lod = None
    for t in SAMPLE:
        h = hgt(wrR[t])
        b = action(c, XR, y + h / 2.0, wrR[t], w=WR, h=h)
        c.connect([(XR, fork.y1) if prev is None else prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
        if t == "按 LOD 取相邻两级":
            lod = b
    end_r = prev

    # ---------------- 汇合 ----------------
    jy = max(end_l.y1, end_r.y1) + 46.0
    join = bar_h(c, XC, jy, XR - XL)
    c.connect([end_l.bottom(), (XL, join.y0)])
    c.connect([end_r.bottom(), (XR, join.y0)])
    fin = final_node(c, XC, join.y1 + 62.0)
    c.connect([(XC, join.y1), fin.top()])

    # ---------------- 注释框 (两条通路之间, 回边通道下方) ----------------
    nh = c.block(noteLines, FS_N)[1] + 2 * 14.0
    ny = lp.y1 + 36.0 + nh / 2.0
    nb = note(c, ncx, ny, noteLines, w=NW)
    mx = (nb.x1 + lod.x0) / 2.0
    c.connect([nb.right(), (mx, nb.cy), (mx, lod.cy), lod.left()], arrow=False,
              dash=(11.0, 8.0), width=2.2)


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
