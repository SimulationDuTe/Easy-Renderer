# -*- coding: utf-8 -*-
"""fig_architecture.png -- 系统分层架构图（UML 包图记法）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_architecture.png"

W, H = 1720.0, 2060.0
SC = 1.0
g = UMLDraw(W, H, scale=2)

draw_title(g, W / 2, 44, "EasyRenderer 系统分层架构图", size=30, scale=SC,
           sub="上层依赖下层提供的服务，箭头方向为编译期依赖 / 运行时调用方向",
           sub_size=16.5)

SZ = 15.0
FX, FW = 70.0, 1450.0          # 包左边界 / 包体宽度
TAB = 32.0

# ------------------------------------------------------------- 包：应用层 --
draw_package(g, FX, 180, "应用层", FW, 210, tab_h=TAB, size=16.5, scale=SC)
engine = class_box(g, "Engine", [
    "- display / input : Manager",
    "- sceneManager / renderManager",
    "+ StartUp(w : int, h : int) : bool"], x=110, y=248, min_w=420,
    scale=SC, tag="Engine")

# ------------------------------------------------- 包：子系统管理层 ---------
P2 = 520.0
draw_package(g, FX, P2, "子系统管理层", FW, 250, tab_h=TAB, size=16.5, scale=SC)
dispM = class_box(g, "DisplayManager", [
    "+ StartUp(w, h) : bool",
    "+ Present(fb : ColorBuffer&) : void"], x=110, y=P2 + 70,
    min_w=310, scale=SC, tag="DisplayManager")
inputM = class_box(g, "InputManager", [
    "+ Poll() : InputState"], x=478, y=P2 + 70, min_w=260, scale=SC,
    tag="InputManager")
sceneM = class_box(g, "SceneManager", [
    "+ AddScene(name, cfg) : size_t",
    "+ SwitchToIndex(i : size_t) : bool"], x=846, y=P2 + 70, min_w=310,
    scale=SC, tag="SceneManager")
renderM = class_box(g, "RenderManager", [
    "+ Render(s : Scene&, w, h, fmt)",
    "+ GetFramebuffer() : ColorBuffer&"], x=1214, y=P2 + 70, min_w=290,
    scale=SC, tag="RenderManager")

# --------------------------------------------------- 包：渲染核心层 ---------
P3 = 900.0
draw_package(g, FX, P3, "渲染核心层", FW, 520, tab_h=TAB, size=16.5, scale=SC)
easyR = class_box(g, "EasyRenderer", [
    "- frameBuffer / zBuffer : Buffer*",
    "- shader : PBRShader",
    "+ BeginFrame(...) / DrawModel(...)"], x=110, y=P3 + 70, min_w=430,
    scale=SC, tag="EasyRenderer")
rast = class_box(g, "Rasterizer", [
    "+ Edge(A, B, P) : float {static}",
    "+ DrawTriangleBand(...) : void"], x=620, y=P3 + 70, min_w=380,
    scale=SC, tag="Rasterizer")
shader = class_box(g, "Shader", [
    "+ Vertex(...) : Vec3 {abstract}",
    "+ Fragment(u, v) : Vec3 {abstract}"], x=1080, y=P3 + 70, min_w=380,
    scale=SC, tag="Shader")
texture = class_box(g, "texture", [
    "+ Load(path : string) : bool",
    "+ sampleMip(u, v, lod) : Vec3"], x=110, y=P3 + 290, min_w=340,
    scale=SC, tag="texture")
camera = class_box(g, "Camera", [
    "+ Orbit(dYaw, dPitch) : void",
    "+ GetViewMatrix() : Matrix4"], x=620, y=P3 + 290, min_w=340,
    scale=SC, tag="Camera")

# ------------------------------------------- 包：数学与资源支撑层 -----------
P4 = 1540.0
draw_package(g, FX, P4, "数学与资源支撑层", FW, 180, tab_h=TAB, size=16.5,
             scale=SC)
for i, (nm, ops) in enumerate([
        ("Vec3", ["+ dot / cross / normalized()"]),
        ("Matrix4", ["+ perspective / LookAt"]),
        ("Buffer<T>", ["+ operator()(x, y) : T&"]),
        ("Frustum", ["+ build(m) / cull(b) : bool"]),
        ("Light", ["+ Direction() : Vec3"]),
        ("Gamma", ["+ LinearToSRGB(c) : Vec3"])]):
    class_box(g, nm, ops, x=110 + i * 235, y=P4 + 60, min_w=210, scale=SC,
              tag=nm)

# ------------------------------------------------------------- 包：数据层 --
P5 = 1800.0
draw_package(g, FX, P5, "数据层", FW, 180, tab_h=TAB, size=16.5, scale=SC)
draw_artifact(g, 110, P5 + 60, "OBJ 网格文件", ["v / vt / vn / f 索引"],
              size=15, scale=SC, min_w=420)
draw_artifact(g, 570, P5 + 60, "PNG 贴图",
              ["albedo / normal / rough / metal / ao"], size=15, scale=SC,
              min_w=480)
draw_artifact(g, 1090, P5 + 60, "场景配置 txt", ["逐行 key=value"],
              size=15, scale=SC, min_w=380)

# ------------------------------------------------------------ 依赖箭头 -----
def dep(pts, label=None, lx=0, ly=0, anc="lm"):
    relation(g, pts, end="open", dash=True)
    if label:
        g.text(lx, ly, label, SZ, anchor=anc)

dep([(300, 390), (300, 519)], "«import»", 316, 452, "lm")
dep([(300, 802), (300, 899)], "«import»", 316, 848, "lm")
dep([(300, 1454), (300, 1539)], "«import»", 316, 1494, "lm")
dep([(300, 1720), (300, 1799)], "«access»", 316, 1758, "lm")
dep([(1150, 390), (1150, 519)], "«import»", 1166, 452, "lm")
dep([(1300, 802), (1300, 899)], "«import»", 1316, 848, "lm")

# --------------------------------------------------------- 右侧调用方向 ----
arrow_x = 1596.0
g.line(arrow_x, 1900, arrow_x, 250, width=1.5)
head_open(g, (arrow_x, 250), (0, -1))
# 旋转成竖排
tmp = Image.new("L", (int(g.measure("调用 / 依赖方向", 15.5)[0]) + 8,
                      int(15.5 * 2.2)), 0)
ImageDraw.Draw(tmp).text((2, 2), "调用 / 依赖方向", font=g.font(15.5), fill=255)
tmp = tmp.rotate(90, expand=True)
col = Image.new("RGB", tmp.size, MID)
g.canvas.paste(col, (int(g.sx(arrow_x - 22)), int(g.sx(820))), tmp)

ok, probs = audit(g)
size = save(g, OUT)
print("saved", OUT, size, "OK" if ok else "HAS PROBLEMS")
