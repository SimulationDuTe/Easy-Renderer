# -*- coding: utf-8 -*-
"""图4-2 几何处理 (UML 活动图)

长链路折成两列, 用连接符 1 衔接; 判定分支的 [否]/[是] 左右分列。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_geom.png")

MAIN = [
    "读取场景配置 txt",
    "Scene::Load 逐行解析 key=value",
    "Model::Load",
    "OBJLoader::loadOBJ 解析 v / vt / vn / f",
]
AFTER = [
    "Mesh 构建三个属性数组与面列表",
    "BuildTangentSpace 计算切线 T、副切线 B、手性 ±1",
    "Gram-Schmidt 正交化并归一化",
    "BuildAABB 计算局部包围盒",
    "UpdateModelMatrix 合成 T·Rz·Ry·Rx·S",
    "MVP 变换写入 FaceOutput",
]
LBR = "面法线累加平均兜底"
RBR = "直接用 OBJ 法线"
COND = "顶点法线数量与顶点数一致？"

MAXW = 300.0
PADX = 26.0
CD = 54.0
CGAP = 78.0


def build(c, g):
    wr = {t: wrap_text(c, t, FS, MAXW) for t in MAIN + AFTER + [LBR, RBR]}
    W = max(c.block(v, FS)[0] for v in wr.values()) + 2 * PADX
    cond = wrap_text(c, COND, FS_D, 165.0)
    dw, dh = decision_size(c, cond)
    off = dw / 2.0 + 46.0
    BWL = c.block(wr[LBR], FS)[0] + 2 * 28.0
    BWR = c.block(wr[RBR], FS)[0] + 2 * 28.0
    half = off + max(BWL, BWR) / 2.0
    XL = 0.0
    XR = half + CGAP + W / 2.0

    def hgt(lines):
        return max(c.block(lines, FS)[1] + 2 * 16.0, 72.0)

    # ---------------- 左列: 读入 + 法线判定 ----------------
    y = 0.0
    prev = initial(c, XL, y)
    y = prev.y1 + g
    for t in MAIN:
        h = hgt(wr[t])
        b = action(c, XL, y + h / 2.0, wr[t], w=W, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g

    d = decision(c, XL, y + dh / 2.0, cond)
    c.connect([prev.bottom(), d.top()])
    by = d.cy + dh / 2.0 + 62.0 + hgt(wr[LBR]) / 2.0
    lb = action(c, XL - off, by, wr[LBR], w=BWL)
    rb = action(c, XL + off, by, wr[RBR], w=BWR)
    c.connect([d.left(), (XL - off, d.cy), lb.top()])
    c.connect([d.right(), (XL + off, d.cy), rb.top()])
    c.guard((d.x0 + XL - off) / 2.0, d.cy - 26.0, "[否]")
    c.guard((d.x1 + XL + off) / 2.0, d.cy - 26.0, "[是]")

    mw, mh = decision_size(c, ())
    my = max(lb.y1, rb.y1) + 58.0 + mh / 2.0
    m = decision(c, XL, my, ())
    c.connect([lb.bottom(), (XL - off, m.cy), m.left()])
    c.connect([rb.bottom(), (XL + off, m.cy), m.right()])
    k1 = connector(c, XL, m.y1 + g + CD / 2.0, "1", d=CD)
    c.connect([m.bottom(), k1.top()])

    # ---------------- 右列: 属性构建 + 切线空间 ----------------
    k2 = connector(c, XR, CD / 2.0, "1", d=CD)
    y = k2.y1 + g
    prev = k2
    for t in AFTER:
        h = hgt(wr[t])
        b = action(c, XR, y + h / 2.0, wr[t], w=W, h=h)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
    fin = final_node(c, XR, y + 19.0)
    c.connect([prev.bottom(), fin.top()])


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
