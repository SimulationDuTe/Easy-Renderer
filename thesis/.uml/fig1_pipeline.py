# -*- coding: utf-8 -*-
"""图3-1 渲染管线流程图 (GB 1526 / ISO 5807 流程图记法)

长链路折成两列, 用连接符 (小圆圈 1) 衔接; 处理框右侧灰字标注负责模块。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uml_kit import *  # noqa

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "figures",
                   "fig_pipeline.png")

STEPS = [
    ("顶点数据（Mesh，来自 .obj）", "Mesh.h"),
    ("顶点变换（Model→世界→视图→投影）", "Shader::Vertex"),
    ("透视除法（÷w，得 NDC）", "Vec3::PerspectiveDivision"),
    ("视口变换（NDC→屏幕像素）", "EasyRenderer.h"),
    ("背面剔除（N·V ≤ 0 丢弃）", None),
    ("视锥剔除（AABB 对 6 个平面）", "Frustum.h"),
    ("三角形装配（每 3 个顶点一个 Face）", None),
    ("光栅化（包围盒 + 边函数 + 重心坐标）", "Rasterizer::DrawTriangleBand"),
    ("深度测试（反向 Z，z > 深度缓冲）", None),
    ("透视校正插值（(A/w) 与 (1/w)）", None),
    ("片段着色（PBR：D·G·F + Lambert）", "PBRShader::Fragment"),
    ("帧缓冲写入（ColorBuffer）", "Buffer.h"),
    ("呈现（SDL_RenderTexture）", "DisplayManager::Present"),
]

BOXW = 236.0      # 处理框文字最大宽度
LABW = 206.0      # 模块名最大宽度
PADX = 26.0
CGAP = 84.0       # 两列间距
CD = 54.0         # 连接符直径
CUT = 7           # 左列放前 7 个步骤


def build(c, g):
    bx = {t: wrap_text(c, t, FS, BOXW) for t, _ in STEPS}
    lb = {m: wrap_text(c, m, FS_S, LABW) for _, m in STEPS if m}
    BW = max(c.block(v, FS)[0] for v in bx.values()) + 2 * PADX
    LWID = max(c.block(v, FS_S)[0] for v in lb.values())
    XL = 0.0
    XR = BW + 18.0 + LWID + CGAP

    def put(x, top, t, m):
        lines = bx[t]
        h = max(c.block(lines, FS)[1] + 2 * 16.0, 72.0)
        b = process(c, x, top + h / 2.0, lines, w=BW, h=h)
        if m:
            c.text_lines(b.x1 + 18.0, b.cy, lb[m], size=FS_S, fill=GRAY,
                         align="left")
        return b

    # -------- 左列 --------
    prev = capsule(c, XL, 34.0, "开始")
    y = prev.y1 + g
    for t, m in STEPS[:CUT]:
        b = put(XL, y, t, m)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
    k1 = connector(c, XL, y + CD / 2.0, "1", d=CD)
    c.connect([prev.bottom(), k1.top()])

    # -------- 右列 --------
    k2 = connector(c, XR, CD / 2.0, "1", d=CD)
    y = k2.y1 + g
    prev = k2
    for t, m in STEPS[CUT:]:
        b = put(XR, y, t, m)
        c.connect([prev.bottom(), b.top()])
        prev = b
        y = b.y1 + g
    e = capsule(c, XR, y + 34.0, "结束")
    c.connect([prev.bottom(), e.top()])


if __name__ == "__main__":
    render_fit(build, os.path.abspath(OUT))
