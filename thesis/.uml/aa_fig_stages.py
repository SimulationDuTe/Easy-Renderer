# -*- coding: utf-8 -*-
"""fig_stages.png -- 渲染管线阶段划分图（UML 包图记法）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_stages.png"

W, H = 2160.0, 1940.0
SC = 1.0
g = UMLDraw(W, H, scale=2)

draw_title(g, W / 2, 44, "EasyRenderer 渲染管线阶段划分图", size=30, scale=SC,
           sub="根包 EasyRenderer 渲染管线 划分为六个处理阶段，各阶段包含若干关键处理步骤",
           sub_size=16.5)

# --------------------------------------------------------- 根包（管道）----
ROOT_X, ROOT_Y, ROOT_W, ROOT_H = 70, 160, 1900, 1620
TAB = 34.0
g.note_box("pkg:root", ROOT_X, ROOT_Y, ROOT_X + ROOT_W, ROOT_Y + TAB + ROOT_H)
g.rect(ROOT_X, ROOT_Y, ROOT_X + 340, ROOT_Y + TAB, fill=WHITE, outline=BLACK,
       width=LW)
g.rect(ROOT_X, ROOT_Y + TAB, ROOT_X + ROOT_W, ROOT_Y + TAB + ROOT_H,
       fill=WHITE, outline=BLACK, width=LW)
g.text(ROOT_X + 14, ROOT_Y + TAB / 2, "EasyRenderer 渲染管线", 17, bold=True,
       anchor="lm")

STAGES = [
    ("几何处理", ["OBJ 解析", "顶点变换", "切线空间构建", "AABB 计算"], 2),
    ("光栅化", ["包围盒裁剪", "边函数与重心坐标", "深度测试", "透视校正"], 2),
    ("着色", ["Blinn-Phong", "Cook-Torrance PBR", "多光源", "Gamma 校正"], 3),
    ("纹理", ["双线性采样", "wrap 环绕模式", "32 × 32 tiling", "Mipmap 三线性"], 3),
    ("剔除", ["背面剔除", "AABB 视锥剔除", "可见模型队列"], 3),
    ("性能优化", ["顶点变换并行", "分带光栅化并行", "多光源 SIMD", "缓存友好布局"], 3),
]

PW, GAP = 640.0, 40.0
COLX = [ROOT_X + 100, ROOT_X + 100 + PW + GAP, ROOT_X + 100 + 2 * (PW + GAP)]
ROWY = [ROOT_Y + TAB + 60, 0, 0]
ROWY[1] = ROWY[0] + 350 + 40
ROWY[2] = ROWY[1] + 490 + 40
ROWH = {2: 350.0, 3: 490.0}

for i, (name, items, rows) in enumerate(STAGES):
    c, r = i % 2, i // 2
    px, py = COLX[c], ROWY[r]
    bw = PW
    bh = ROWH[rows]
    body = draw_package(g, px, py, name, bw, bh, tab_h=32.0, size=16.5,
                        scale=SC, tab_w=200.0)
    bw2, bx0, by0 = (body[2] - body[0]), body[0], body[1]
    n = len(items)
    cols = 2 if n <= 4 else 3
    iw = (bw2 - 2 * 14 - (cols - 1) * 12) / cols
    for k, it in enumerate(items):
        cc, rr = k % cols, k // cols
        ix = bx0 + 14 + cc * (iw + 12)
        iy = by0 + 40 + rr * 195
        g.note_box("item:" + it, ix, iy, ix + iw, iy + 130)
        g.rect(ix, iy, ix + iw, iy + 130, fill=WHITE, outline=BLACK,
               width=LW_THIN)
        g.text(ix + iw / 2, iy + 65, it, 15.5, anchor="mm")

ok, probs = audit(g)
size = save(g, OUT)
print("saved", OUT, size, "OK" if ok else "HAS PROBLEMS")
