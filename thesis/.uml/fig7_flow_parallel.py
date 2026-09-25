# -*- coding: utf-8 -*-
"""图4-7 两阶段并行 (UML 活动图: 分叉/汇合 + 分区 + 对象节点)

两列都按"上一个节点底部 + g"顺序排布 (节点高度不等, 不能用固定步长);
右列节点与左列的第 0/2/4/6/8 个节点同高, 便于对象节点水平对接。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_parallel.png")

S1 = [
    "阶段1：按三角形并行顶点变换",
    "取 Face 三个顶点的 position / normal / uv / tangent",
    "模型空间 → 世界空间",
    "背面剔除",
    "调用顶点着色器",
    "记录 invW = 1/w",
    "透视除法 + 视口变换",
    "计算该三角形 mip LOD",
    "写入 FaceOutput[fi]",
]
S2 = [
    "阶段2：按屏幕条带并行光栅化",
    "条带 s 的行区间 [s·h/N, (s+1)·h/N)",
    "遍历全部 FaceOutput",
    "跳过不可见三角形",
    "DrawTriangleBand 只写本带像素",
]
TOP = "omp_get_max_threads() 决定并行粒度"
OBJ = "FaceOutput 数组（每三角形一份）"
NOTE1 = "每线程只写自己的槽位，无数据竞争"
NOTE2 = "条带互不重叠，帧缓冲与深度缓冲无写入竞争"

MAXW = 380.0
PADX = 26.0
PPAD = 14.0          # 分区外扩
PADY = 17.0


def build(c, g):
    wr1 = {t: wrap_text(c, t, FS, MAXW) for t in S1}
    wr2 = {t: wrap_text(c, t, FS, MAXW) for t in S2}
    WL = max(c.block(v, FS)[0] for v in wr1.values()) + 2 * PADX
    WR = max(c.block(v, FS)[0] for v in wr2.values()) + 2 * PADX
    hwl, hwr = WL / 2.0, WR / 2.0
    objLines = wrap_text(c, OBJ, FS, 200.0)
    OW = c.block(objLines, FS)[0] + 2 * 22.0
    topLines = wrap_text(c, TOP, FS, 620.0)
    WTOP = c.block(topLines, FS)[0] + 2 * 30.0
    n1 = wrap_text(c, NOTE1, FS_N, 250.0)
    n2 = wrap_text(c, NOTE2, FS_N, 310.0)
    N1W = c.block(n1, FS_N)[0] + 32.0
    N2W = c.block(n2, FS_N)[0] + 32.0

    def hgt(lines):
        return max(c.block(lines, FS)[1] + 2 * PADY, 74.0)

    XC = 0.0
    XL = XC - (hwl + PPAD + 26.0 + OW / 2.0)
    XR = XC + (OW / 2.0 + 26.0 + PPAD + hwr)
    plx0, plx1 = XL - hwl - PPAD, XL + hwl + PPAD
    prx0, prx1 = XR - hwr - PPAD, XR + hwr + PPAD

    init = initial(c, XC, 0.0)
    top = action(c, XC, init.y1 + 48.0 + hgt(topLines) / 2.0, topLines, w=WTOP)
    c.connect([init.bottom(), top.top()])
    fork = bar_h(c, XC, top.y1 + 50.0, XR - XL)
    c.connect([top.bottom(), (XC, fork.y0)])

    ptop = fork.y1 + 40.0

    # ---------------- 阶段1 (顺序排布) ----------------
    y = ptop + 64.0
    b1 = []
    for t in S1:
        h = hgt(wr1[t])
        b = action(c, XL, y + h / 2.0, wr1[t], w=WL, h=h)
        b1.append(b)
        y = b.y1 + g
    c.connect([(XL, fork.y1), b1[0].top()])
    for a, b in zip(b1, b1[1:]):
        c.connect([a.bottom(), b.top()])

    # ---------------- 阶段2 (与左列第 0/2/4/6/8 个节点同高) ----------------
    b2 = []
    for j, t in enumerate(S2):
        h = hgt(wr2[t])
        cy = b1[2 * j].cy if 2 * j < len(b1) else b1[-1].cy + (2 * j - len(b1) + 1) * (g + 60.0)
        b2.append(action(c, XR, cy, wr2[t], w=WR, h=h))
    c.connect([(XR, fork.y1), b2[0].top()])
    for a, b in zip(b2, b2[1:]):
        c.connect([a.bottom(), b.top()])

    pbot = max(b1[-1].y1, b2[-1].y1) + 34.0
    partition(c, plx0, ptop, plx1, pbot, "阶段1")
    partition(c, prx0, ptop, prx1, pbot, "阶段2")

    # ---------------- 对象节点 ----------------
    obj = object_node(c, XC, b2[2].cy, objLines, w=OW)
    write, read = b1[8], b2[2]
    c.connect([write.right(), (XC, write.cy), obj.bottom()])
    c.connect([obj.right(), read.left()])
    c.guard((write.x1 + XC) / 2.0, write.cy - 26.0, "写入")
    c.guard((obj.x1 + read.x0) / 2.0, read.cy - 26.0, "只读")

    # ---------------- 汇合 ----------------
    join = bar_h(c, XC, pbot + 48.0, XR - XL)
    c.connect([b1[8].bottom(), (XL, join.y0)])
    c.connect([b2[4].bottom(), (XR, join.y0)])
    fa = action(c, XC, join.y1 + 48.0 + 37.0, "一帧绘制完成")
    c.connect([(XC, join.y1), fa.top()])
    fin = final_node(c, XC, fa.y1 + 48.0 + 19.0)
    c.connect([fa.bottom(), fin.top()])

    # ---------------- 旁注 ----------------
    nbx = XL - 12.0
    nb1 = note(c, nbx, fa.cy, n1, w=N1W)
    c.connect([nb1.top(), (nbx, pbot)], arrow=False, dash=(11.0, 8.0), width=2.2)
    nbx2 = XR + 34.0
    nb2 = note(c, nbx2, fa.cy, n2, w=N2W)
    c.connect([nb2.top(), (nbx2, pbot)], arrow=False, dash=(11.0, 8.0), width=2.2)


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
