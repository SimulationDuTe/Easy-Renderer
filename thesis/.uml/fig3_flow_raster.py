# -*- coding: utf-8 -*-
"""图4-3 光栅化 (UML 活动图, 多重判定 + 回边)

循环体折成两列: 左列放循环头与前半段, 右列放后半段, 两处用连接符 1 / 2 衔接,
三条回边分别用右侧两条竖直通道回到"遍历条带内像素"。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_raster.png")

TEXTS = [
    "计算三角形屏幕包围盒",
    "与线程条带 [yStart, yEnd) 求交集",
    "遍历条带内像素 (x, y)",
    "计算三个边函数 e0, e1, e2",
    "归一化得重心坐标 w0, w1, w2",
    "插值深度 z = Σ wi·zi",
    "写入深度缓冲",
    "透视校正得 c0, c1, c2",
    "调用 Fragment(c1, c2)",
    "颜色钳制到 0~255",
    "写入帧缓冲",
]
C1, C2, C3 = "交集为空？", "e0, e1, e2 同号？", "z > 深度缓冲？"
C4 = "本带像素遍历完毕？"

MAXW = 300.0
PADX = 26.0
CD = 54.0
CGAP = 80.0
CH = (46.0, 92.0)      # 两条回边的竖直通道
DY = (24.0, -24.0)     # 进入"遍历"右边缘的纵向偏移


def build(c, g):
    wr = {t: wrap_text(c, t, FS, MAXW) for t in TEXTS}
    W = max(c.block(v, FS)[0] for v in wr.values()) + 2 * PADX
    hw = W / 2.0
    conds = {t: wrap_text(c, t, FS_D, 200.0) for t in (C1, C2, C3, C4)}
    dw1, dh1 = decision_size(c, conds[C1])
    dh2 = decision_size(c, conds[C2])[1]
    dh3 = decision_size(c, conds[C3])[1]
    dh4 = decision_size(c, conds[C4])[1]
    XL = 0.0
    XR = hw + CH[1] + CGAP + hw
    fdx = -(hw + 100.0)
    cyc = CD / 2.0

    def hgt(lines):
        return max(c.block(lines, FS)[1] + 2 * 16.0, 72.0)

    # ================= 左列 =================
    y = 0.0
    prev = initial(c, XL, y)
    y = prev.y1 + g

    def act(t):
        nonlocal y, prev
        h = hgt(wr[t])
        b = action(c, XL, y + h / 2.0, wr[t], w=W, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
        return b

    def dia(t, dh):
        nonlocal y, prev
        d = decision(c, XL, y + dh / 2.0, conds[t])
        c.connect([prev.bottom(), d.top()])
        prev = d
        y = d.y1 + g
        return d

    act(TEXTS[0])
    act(TEXTS[1])
    d1 = dia(C1, dh1)
    e1 = final_node(c, XL + fdx, d1.cy + 96.0)
    c.connect([d1.left(), (XL + fdx, d1.cy), e1.top()])
    c.guard((d1.x0 + XL + fdx) / 2.0, d1.cy - 26.0, "[是]")
    c.guard(24.0, d1.y1 + 36.0, "[否]", align="left")

    k2 = connector(c, XL, y + cyc, "2", d=CD)
    c.connect([prev.bottom(), k2.top()])
    prev = k2
    y = k2.y1 + g

    loop = act(TEXTS[2])
    act(TEXTS[3])
    d2 = dia(C2, dh2)
    act(TEXTS[4])
    act(TEXTS[5])
    d3 = dia(C3, dh3)
    for d, i in ((d2, 0), (d3, 1)):
        chx = hw + CH[i]
        c.connect([d.right(), (chx, d.cy), (chx, loop.cy + DY[i]),
                   loop.right(DY[i])])
    c.guard((d2.x1 + hw + CH[0]) / 2.0, d2.cy - 26.0, "[否] 跳过该像素")
    c.guard((d3.x1 + hw + CH[1]) / 2.0, d3.cy - 26.0, "[否]")
    c.guard(24.0, d2.y1 + 36.0, "[是]", align="left")
    c.guard(24.0, d3.y1 + 36.0, "[是]", align="left")

    k1 = connector(c, XL, y + cyc, "1", d=CD)
    c.connect([prev.bottom(), k1.top()])

    # ================= 右列 =================
    k1b = connector(c, XR, cyc, "1", d=CD)
    prev = k1b
    y = k1b.y1 + g
    for t in TEXTS[6:]:
        h = hgt(wr[t])
        b = action(c, XR, y + h / 2.0, wr[t], w=W, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
    d4 = decision(c, XR, y + dh4 / 2.0, conds[C4])
    c.connect([prev.bottom(), d4.top()])
    k2b = connector(c, XR, d4.y1 + g + cyc, "2", d=CD)
    c.connect([d4.right(), (XR + hw + CH[0], d4.cy),
               (XR + hw + CH[0], k2b.cy), k2b.right()])
    c.guard((d4.x1 + XR + hw + CH[0]) / 2.0, d4.cy - 26.0, "[否] 继续下一像素")
    c.guard(XR + 24.0, d4.y1 + 36.0, "[是]", align="left")
    e2 = final_node(c, XR, k2b.y1 + 56.0 + 19.0)
    c.connect([k2b.bottom(), e2.top()])


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
