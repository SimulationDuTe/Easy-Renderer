# -*- coding: utf-8 -*-
"""图4-6 剔除 (UML 活动图, 两条并列通路 + 竖向虚线分隔)"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_cull.png")

LEFT = [
    "取模型 AABB",
    "MVP = viewProj · modelMatrix",
    "Frustum::build 提取 6 个平面",
    "取沿法线最远的角点 p",
]
TAIL = "六面全部通过 → 加入可见队列"
CULL = "模型被剔除，不入渲染队列"
D1 = "n·p + d < 0？"
D2 = "还有下一个平面？"

RIGHT = [
    "面法线 N = (P1−P0) × (P2−P0)",
    "视线 V = 相机位置 − P0",
]
D3 = "N·V ≤ 0？"
R_YES, R_NO = "背面剔除", "进入顶点着色"

T_L = "模型级剔除（每帧一次）"
T_R = "三角形级剔除（逐三角形一次）"

MAXW = 340.0
PADX = 26.0


def build(c, g):
    txts = LEFT + [TAIL, CULL] + RIGHT + [R_YES, R_NO]
    wr = {t: wrap_text(c, t, FS, MAXW) for t in txts}
    WL = max(c.block(wr[t], FS)[0] for t in LEFT + [TAIL, CULL]) + 2 * PADX
    WR = max(c.block(wr[t], FS)[0] for t in RIGHT) + 2 * PADX
    hwl, hwr = WL / 2.0, WR / 2.0
    c1 = wrap_text(c, D1, FS_D, 118.0)
    c2 = wrap_text(c, D2, FS_D, 175.0)
    c3 = wrap_text(c, D3, FS_D, 130.0)
    d1h = decision_size(c, c1)[1]
    d2h = decision_size(c, c2)[1]
    d3h = decision_size(c, c3)[1]
    BWL = c.block(wr[CULL], FS)[0] + 2 * 28.0
    BWR = c.block(wr[R_YES], FS)[0] + 2 * 28.0

    def hgt(lines):
        return max(c.block(lines, FS)[1] + 2 * 17.0, 74.0)

    LX, RX = 0.0, hwl + 62.0 + hwr

    # ================= 左通路: 模型级 =================
    y = 0.0
    prev = initial(c, LX, y)
    y = prev.y1
    for t in LEFT:
        h = hgt(wr[t])
        b = action(c, LX, y + g + h / 2.0, wr[t], w=WL, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1
    loop_head = prev

    dd1 = decision(c, LX, y + g + d1h / 2.0, c1)
    c.connect([prev.bottom(), dd1.top()])
    off_l = dd1.w / 2.0 + 42.0
    hc = hgt(wr[CULL])
    cull = action(c, LX - off_l, dd1.cy + d1h / 2.0 + 58.0 + hc / 2.0, wr[CULL],
                  w=BWL, h=hc)
    c.connect([dd1.left(), (LX - off_l, dd1.cy), cull.top()])
    c.guard((dd1.x0 + LX - off_l) / 2.0, dd1.cy - 24.0, "[是]")
    fc = final_node(c, LX - off_l, cull.y1 + 48.0 + 19.0)
    c.connect([cull.bottom(), fc.top()])

    # 判定 2 下移到"模型被剔除"方框之下, 避免与左侧分支重叠
    d2top = max(dd1.y1 + g, cull.y1 + 44.0)
    dd2 = decision(c, LX, d2top + d2h / 2.0, c2)
    c.connect([dd1.bottom(), dd2.top()])
    c.guard(22.0, dd1.y1 + 34.0, "[否]", align="left")
    chx = hwl + 44.0
    c.connect([dd2.right(), (chx, dd2.cy), (chx, loop_head.cy),
               loop_head.right()])
    c.guard((dd2.x1 + chx) / 2.0, dd2.cy - 24.0, "[是]")

    h = hgt(wr[TAIL])
    tail = action(c, LX, dd2.y1 + g + h / 2.0, wr[TAIL], w=WL, h=h)
    c.connect([dd2.bottom(), tail.top()])
    c.guard(22.0, dd2.y1 + 34.0, "[否]", align="left")
    fl = final_node(c, LX, tail.y1 + g + 19.0)
    c.connect([tail.bottom(), fl.top()])
    left_top, left_bot = -14.0, fl.y1 + 19.0

    # ================= 右通路: 三角形级 =================
    GR = 52.0
    y = 0.0
    prev = initial(c, RX, y)
    y = prev.y1
    for t in RIGHT:
        h = hgt(wr[t])
        b = action(c, RX, y + GR + h / 2.0, wr[t], w=WR, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1
    dd3 = decision(c, RX, y + GR + d3h / 2.0, c3)
    c.connect([prev.bottom(), dd3.top()])

    off_r = dd3.w / 2.0 + 52.0
    hy = hgt(wr[R_YES])
    ry = action(c, RX + off_r, dd3.cy + d3h / 2.0 + 58.0 + hy / 2.0, wr[R_YES],
                w=BWR, h=hy)
    c.connect([dd3.right(), (RX + off_r, dd3.cy), ry.top()])
    c.guard((dd3.x1 + RX + off_r) / 2.0, dd3.cy - 24.0, "[是]")

    # [否] 分支下移到"背面剔除"方框之下, 避免两者重叠
    h = hgt(wr[R_NO])
    rn = action(c, RX, ry.y1 + 48.0 + h / 2.0, wr[R_NO], w=WR, h=h)
    c.connect([dd3.bottom(), rn.top()])
    c.guard(RX + 22.0, dd3.y1 + 34.0, "[否]", align="left")
    fn = final_node(c, RX, rn.y1 + 48.0 + 19.0)
    c.connect([rn.bottom(), fn.top()])
    fy = final_node(c, RX + off_r, rn.y1 + 48.0 + 19.0)
    c.connect([ry.bottom(), (RX + off_r, fn.y0), fy.top()])

    # ================= 标题 + 分隔虚线 =================
    ty = left_top - 56.0
    c.text(LX, ty, T_L, size=FS_L, fill=INK)
    c.text_lines(RX, ty, wrap_text(c, T_R, FS_L, 320.0), size=FS_L, fill=INK)
    r_leftmost = min(RX - hwr, RX + off_r - BWR / 2.0)
    sep = (chx + r_leftmost) / 2.0
    c.line((sep, ty - 40.0), (sep, left_bot + 46.0), width=2.2, dash=(14.0, 9.0))


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
