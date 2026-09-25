# -*- coding: utf-8 -*-
"""图4-5 着色阶段 (UML 活动图, 分叉/汇合包裹逐光源循环)

长链路折成两列, 用连接符 1 衔接; 下段含分叉/汇合粗线与逐光源循环。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_flow_shader.png")

PRE = [
    "顶点着色：世界坐标 → Gram-Schmidt 得 T、B、N",
    "把光源方向 L 与视线方向 V 变换到切线空间",
    "写入 varying（每顶点 × 每光源）",
    "三角插值（透视校正）",
    "sRGB → 线性（仅 albedo）",
    "法线贴图 → 切线空间法线 N 并归一化",
    "F0 = mix(0.04, albedo, metallic)",
]
LOOP = [
    "H = (L+V)/|L+V|、NdotL",
    "菲涅尔 F、GGX 法线分布 D、Smith 几何项 G",
    "specular = F·D·G / (4·N·V·N·L)",
    "kD = (1−F)(1−metallic)",
    "radiance = (kD·albedo/π + specular)·NdotL·光色·衰减",
]
POST = [
    "Σ radiance 求和",
    "+ albedo · 环境光强度 · AO",
    "线性 → sRGB（Gamma 开关）",
]
COND = "还有下一个光源？"

MAXW = 420.0
PADX = 26.0
CD = 54.0
CGAP = 96.0
BARL = 250.0


def build(c, g):
    wr = {t: wrap_text(c, t, FS, MAXW) for t in PRE + LOOP + POST}
    W = max(c.block(v, FS)[0] for v in wr.values()) + 2 * PADX
    hw = W / 2.0
    cond = wrap_text(c, COND, FS_D, 220.0)
    dh = decision_size(c, cond)[1]
    CHX = hw + 60.0                     # 循环回边通道
    XL = 0.0
    XR = hw + CHX + CGAP

    def hgt(cc, lines):
        return max(cc.block(lines, FS)[1] + 2 * 16.0, 72.0)

    # -------- 左列生成器 (ga 为列内纵向间距) --------
    def colA(cc, ga):
        prev = initial(cc, XL, 14.0)
        y = prev.y1 + ga
        for t in PRE:
            h = hgt(cc, wr[t])
            b = action(cc, XL, y + h / 2.0, wr[t], w=W, h=h)
            cc.connect([prev.bottom(), b.top()])
            prev = b
            y = b.y1 + ga
        k = connector(cc, XL, y + CD / 2.0, "1", d=CD)
        cc.connect([prev.bottom(), k.top()])
        return k.y1

    # -------- 右列生成器 --------
    def colB(cc):
        prev = connector(cc, XR, CD / 2.0, "1", d=CD)
        y = prev.y1 + g
        fork = bar_h(cc, XR, y + 6.0, BARL)
        cc.connect([prev.bottom(), (XR, fork.y0)])
        cc.text(fork.x0 - 22.0, fork.cy, "MAX_LIGHTS = 4", size=FS_L, fill=GRAY,
                align="right")
        y = fork.y1 + g
        first = None
        for t in LOOP:
            h = hgt(cc, wr[t])
            b = action(cc, XR, y + h / 2.0, wr[t], w=W, h=h)
            cc.connect([(XR, fork.y1) if first is None else prev.bottom(),
                        b.top()])
            prev = b
            first = first or b
            y = b.y1 + g
        d = decision(cc, XR, y + dh / 2.0, cond)
        cc.connect([prev.bottom(), d.top()])
        cc.connect([d.right(), (XR + CHX, d.cy), (XR + CHX, first.cy),
                    first.right()])
        cc.guard((d.x1 + XR + CHX) / 2.0, d.cy - 26.0, "[是]")
        cc.guard(XR + 24.0, d.y1 + 36.0, "[否]", align="left")

        join = bar_h(cc, XR, d.y1 + g + 6.0, BARL)
        cc.connect([d.bottom(), (XR, join.y0)])
        cc.text(join.x0 - 22.0, join.cy, "#pragma omp simd", size=FS_L,
                fill=GRAY, align="right")
        y = join.y1 + g
        prev = None
        for t in POST:
            h = hgt(cc, wr[t])
            b = action(cc, XR, y + h / 2.0, wr[t], w=W, h=h)
            cc.connect([(XR, join.y1) if prev is None else prev.bottom(),
                        b.top()])
            prev = b
            y = b.y1 + g
        fin = final_node(cc, XR, y + 19.0)
        cc.connect([prev.bottom(), fin.top()])
        return fin.y1

    # 先试算: 左列拉伸到与右列等高, 避免底部留大片空白
    cs = Canvas(virtual=True)
    cs.scratch = True
    a0 = colA(cs, 0.0)
    bbot = colB(cs)
    ga = max(30.0, (bbot - a0) / float(len(PRE) + 1))
    colA(c, ga)
    colB(c)


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
