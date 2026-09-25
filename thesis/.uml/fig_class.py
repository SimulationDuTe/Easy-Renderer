# -*- coding: utf-8 -*-
"""fig_class.png -- EasyRenderer core class diagram (strict UML / StarUML look)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_class.png"

# ---------------------------------------------------------------- canvas ----
W, H = 3480.0, 2980.0
SC = 1.0
g = UMLDraw(W, H, scale=2)

draw_title(g, W / 2, 54, "EasyRenderer 系统核心类图", size=31, scale=SC,
           sub="CPU 软渲染器：应用与子系统管理 · 渲染核心 · 着色器体系 · 场景与数据 · 数学与资源支撑",
           sub_size=17)

# ====================================================== 组：场景与数据 =====
draw_frame(g, 140, 200, 1680, 1160, "场景与数据", scale=SC)
scene = ClassBox(g, "Scene", [
    "+ models : vector<Model>",
    "+ camera : Camera",
    "+ lights : vector<BaseLight>",
    "+ Load(path : string) : bool",
    "+ UpDate() : void"], x=190, y=260, min_w=300, scale=SC, tag="Scene")
model = ClassBox(g, "Model", [
    "+ mesh : Mesh",
    "+ tex : unique_ptr<texture>",
    "+ normalTex / roughTex / metalTex : texture*",
    "+ box : AABox",
    "+ transform : TransformParameters",
    "+ Load(path : string) : bool",
    "+ UpdateModelMatrix() : void"], x=620, y=260, min_w=340, scale=SC,
    tag="Model")
aabox = ClassBox(g, "AABox  «struct»", [
    "+ Min : Vec3",
    "+ Max : Vec3"], x=1050, y=260, min_w=220, scale=SC, tag="AABox")
light = ClassBox(g, "BaseLight", [
    "+ position / color : Vec3",
    "+ type : char",
    "+ radius / angularSpeed : float",
    "+ Direction() : Vec3"], x=1420, y=260, min_w=250, scale=SC,
    tag="BaseLight")
cam = ClassBox(g, "Camera", [
    "- target / position : Vec3",
    "- yaw / pitch / distance / fov : float",
    "- freeMode : bool",
    "+ Orbit(dYaw, dPitch) : void",
    "+ Zoom(factor) : void",
    "+ GetViewMatrix() : Matrix4"], x=1050, y=900, min_w=300, scale=SC,
    tag="Camera")
mesh = ClassBox(g, "Mesh", [
    "+ vertices : vector<Vec3>",
    "+ Textures : vector<Vec3>",
    "+ Normals : vector<Vec3>",
    "+ Faces : vector<Face>",
    "+ tangents / bitangents : vector<Vec3>",
    "+ BuildTangentSpace() : void"], x=190, y=680, min_w=360, scale=SC,
    tag="Mesh")
face = ClassBox(g, "Face  «struct»", [
    "+ v : int[3]",
    "+ vt : int[3]",
    "+ vn : int[3]"], x=620, y=680, min_w=250, scale=SC, tag="Face")
for cb in (scene, model, aabox, light, cam, mesh, face):
    cb.draw()

# ================================================== 组：数学与资源支撑 =====
draw_frame(g, 140, 1240, 1680, 1760, "数学与资源支撑", scale=SC)
vec3 = ClassBox(g, "Vec3", [
    "+ x / y / z / w : float",
    "+ dot(o : Vec3) : float",
    "+ cross(o : Vec3) : Vec3",
    "+ normalized() : Vec3",
    "+ PerspectiveDivision() : void"], x=190, y=1300, min_w=300, scale=SC,
    tag="Vec3")
mat4 = ClassBox(g, "Matrix4", [
    "+ matrix : float[4][4]",
    "+ perspective(fov, aspect, n, f) : Matrix4 {static}",
    "+ LookAt(eye, target, up) : Matrix4 {static}",
    "+ TransFormDir(v : Vec3) : Vec3"], x=620, y=1300, min_w=340, scale=SC,
    tag="Matrix4")
tex = ClassBox(g, "texture", [
    "- width / height : int",
    "- mips : vector<MipLevel>",
    "+ Load(path : string) : bool",
    "+ sample(u, v) : Vec3",
    "+ sampleMip(u, v, lod) : Vec3"], x=1050, y=1300, min_w=310, scale=SC,
    tag="texture")
frus = ClassBox(g, "Frustum", [
    "+ planes : Plane[6]",
    "+ build(m : Matrix4&) : void",
    "+ cull(b : AABox&) : bool"], x=620, y=1560, min_w=250, scale=SC,
    tag="Frustum")
plane = ClassBox(g, "Plane  «struct»", [
    "+ normal : Vec3",
    "+ d : float"], x=1050, y=1560, min_w=220, scale=SC, tag="Plane")
for cb in (vec3, mat4, tex, frus, plane):
    cb.draw()

# ============================================= 组：应用与子系统管理 ========
draw_frame(g, 140, 1840, 1680, 2880, "应用与子系统管理", scale=SC)
engine = ClassBox(g, "Engine", [
    "- display : DisplayManager",
    "- input : InputManager",
    "- sceneManager : SceneManager",
    "- renderManager : RenderManager",
    "- lastTicks : Uint64",
    "+ StartUp(w : int, h : int) : bool",
    "+ Run() : void"], x=190, y=1900, min_w=330, scale=SC, tag="Engine")
sceneM = ClassBox(g, "SceneManager", [
    "- scenes : vector<Scene>",
    "- nameToIndex : map<string, size_t>",
    "- currentIndex : size_t",
    "+ AddScene(name, cfg) : size_t",
    "+ SwitchToIndex(i : size_t) : bool",
    "+ GetCurrent() : Scene*"], x=190, y=2220, min_w=310, scale=SC,
    tag="SceneManager")
renderM = ClassBox(g, "RenderManager", [
    "- renderer : EasyRenderer",
    "- w / h : int",
    "+ StartUp(w : int, h : int) : bool",
    "+ Render(s : Scene&, w, h, fmt) : void"], x=640, y=2350, min_w=330,
    scale=SC, tag="RenderManager")
dispM = ClassBox(g, "DisplayManager", [
    "- window : SDL_Window*",
    "- renderer : SDL_Renderer*",
    "- texture : SDL_Texture*",
    "- width / height : int",
    "+ StartUp(w, h) : bool",
    "+ Present(fb : ColorBuffer&) : void",
    "+ ShowSplash(text : string) : void"], x=1090, y=1900, min_w=330,
    scale=SC, tag="DisplayManager")
inputM = ClassBox(g, "InputManager", [
    "- dragging : bool",
    "- keyW / keyA / keyS / keyD : bool",
    "+ Poll() : InputState"], x=1090, y=2350, min_w=300, scale=SC,
    tag="InputManager")
for cb in (engine, sceneM, renderM, dispM, inputM):
    cb.draw()

# ====================================================== 组：渲染核心 =======
draw_frame(g, 1770, 200, 3230, 1100, "渲染核心", scale=SC)
easyR = ClassBox(g, "EasyRenderer", [
    "- frameBuffer : unique_ptr<ColorBuffer>",
    "- zBuffer : unique_ptr<DepthBuffer>",
    "- shader : PBRShader",
    "- camera : Camera",
    "+ StartUp(w : int, h : int) : bool",
    "+ BeginFrame(cam : Camera&, lights, w, h, fmt) : void",
    "+ DrawModel(m : Model&, w, h, fmt) : void"], x=1820, y=260,
    min_w=470, scale=SC, tag="EasyRenderer")
buf = ClassBox(g, "Buffer<T>  «template»", [
    "- mWidth / mHeight : int",
    "- mData : vector<T>",
    "+ operator()(x, y) : T&",
    "+ clear(v : T) : void"], x=2400, y=260, min_w=330, scale=SC,
    tag="Buffer")
rast = ClassBox(g, "Rasterizer  «utility»", [
    "+ Edge(A : Vec3, B : Vec3, P : Vec3) : float {static}",
    "+ DrawTriangleBand(fb, zb, fmt, v, invW, shader, yStart, yEnd) : void {static}"],
    x=1820, y=880, min_w=380, scale=SC, tag="Rasterizer")
faceOut = ClassBox(g, "FaceOutput  «struct»", [
    "+ visible : bool",
    "+ clip : Vec3[3]",
    "+ invW : float[3]",
    "+ uv : Vec3[3]",
    "+ lightDir : Vec3[3][4]",
    "+ atten : float[3][4]",
    "+ viewDir : Vec3[3]",
    "+ mipLevel : float"], x=2400, y=880, min_w=280, scale=SC,
    tag="FaceOutput")
for cb in (easyR, buf, rast, faceOut):
    cb.draw()

# ==================================================== 组：着色器体系 =======
draw_frame(g, 1770, 1160, 3400, 2820, "着色器继承体系", scale=SC)
shader = ClassBox(g, "Shader", [
    "+ Vertex(pos, normal, uv, tangent, index) : Vec3 {abstract}",
    "+ Fragment(u : float, v : float) : Vec3 {abstract}"],
    stereotype="«interface»", italic=True, x=1820, y=1215, min_w=480,
    scale=SC, tag="Shader")
pbr = ClassBox(g, "PBRShader", [
    "- viewProj : Matrix4",
    "- albedoT / normalT / roughT / metalT / aoT : texture*",
    "- lights : const BaseLight*",
    "- numLights : int",
    "- cameraPos : Vec3",
    "- mipLevel : float",
    "- enableNormalMap / enableAO / enableGamma : bool",
    "+ DistributionGGX(NdotH, roughness) : float {static}",
    "+ GeometrySmith(NdotV, NdotL, roughness) : float {static}",
    "+ FresnelSchlick(cosTheta, F0) : Vec3 {static}",
    "+ Vertex(pos, normal, uv, tangent, index) : Vec3",
    "+ Fragment(u : float, v : float) : Vec3"], x=2360, y=1215,
    min_w=500, scale=SC, tag="PBRShader")
specs = [("FlatShader", ["- color : Vec3"]),
         ("GouraudShader", ["- lightDir : Vec3"]),
         ("PhongShader", ["- camPos : Vec3"]),
         ("TextureShader", ["- albedoT : texture*"]),
         ("NormalMapShader", ["- normalT : texture*"])]
subs = []
_sx = [1860, 2340, 2820, 1860, 2340]
_sy = [2130, 2130, 2130, 2520, 2520]
for i, (nm, at) in enumerate(specs):
    subs.append(ClassBox(g, nm, at, x=_sx[i], y=_sy[i], min_w=280, scale=SC,
                         tag=nm))
for cb in [shader, pbr] + subs:
    cb.draw()

# ============================================================== 图例 =======
draw_legend(g, 700, 2790, [
    ("triangle", False, "泛化 (Generalization)：实线 + 空心三角"),
    ("triangle", True, "实现 (Realization)：虚线 + 空心三角"),
    ("diamond_filled", False, "组合 (Composition)：实线 + 实心菱形"),
    ("diamond_hollow", False, "聚合 (Aggregation)：实线 + 空心菱形"),
    ("open", False, "依赖：虚线 + 开放箭头   关联：实线 + 多重性"),
    ("none", False, "构造型：«interface» / «struct» / «utility» / «template»"),
], size=15.5, scale=SC, title="图例 (Legend)", row_h=46)

# ============================================================ 关系线 =======
SZ = 15

# --- Engine ◆— DisplayManager / InputManager / SceneManager / RenderManager
relation(g, [(280, 2126), (280, 2175)], start="diamond_filled", end="none")
g.text(294, 2150, "1", SZ, anchor="lm")
relation(g, [(210, 2126), (210, 2175)], start="diamond_filled", end="none")
g.text(224, 2163, "1", SZ, anchor="lm")
relation(g, [(385, 2126), (385, 2215), (785, 2215), (785, 2350)],
         start="diamond_filled", end="none")
g.text(403, 2207, "1", SZ, anchor="lb")
relation(g, [(745, 2126), (745, 2315)], start="diamond_filled", end="none")
g.text(760, 2230, "1", SZ, anchor="lm")
relation(g, [(900, 2126), (900, 2315)], start="diamond_filled", end="none")
g.text(915, 2230, "1", SZ, anchor="lm")

# --- SceneManager ..> Scene ------------------------------------------------
relation(g, [(240, 2397), (240, 2420), (95, 2420), (95, 440), (168, 440)],
         end="open", dash=True)
g.text(200, 2432, "«use»", SZ, anchor="lb")

# --- RenderManager ◆— EasyRenderer -----------------------------------------
relation(g, [(768, 2481), (768, 2570), (1625, 2570), (1625, 540),
             (1798, 540)], start="diamond_filled", end="open")
g.text(786, 2592, "1", SZ, anchor="lb")

# --- EasyRenderer ◆— Buffer / FaceOutput（frameBuffer / zBuffer） ----------
relation(g, [(2130, 540), (2130, 556)], start="diamond_filled", end="open")
g.text(2144, 552, "1", SZ, anchor="lm")
relation(g, [(2180, 540), (2180, 556)], start="diamond_filled", end="open")
g.text(2194, 552, "1", SZ, anchor="lm")
relation(g, [(2050, 460), (2050, 490), (1705, 490), (1705, 860), (2408, 860)],
         start="none", end="diamond_filled")
g.text(1723, 700, "0..*", SZ, anchor="lm")
g.text(1735, 726, "每帧重建", SZ, anchor="lm")
relation(g, [(2270, 540), (2270, 570), (2620, 570), (2620, 858)],
         start="none", end="diamond_filled")

# --- EasyRenderer ..> Rasterizer / Frustum ---------------------------------
relation(g, [(2440, 540), (2440, 600), (1802, 600), (1802, 860)],
         end="open", dash=True)
g.text(1814, 940, "«use» 分带光栅化", SZ, anchor="lb")
relation(g, [(2560, 540), (2560, 860), (3465, 860), (3465, 1140),
             (1645, 1140), (1645, 1720), (900, 1720), (900, 1660)],
         end="open", dash=True)
g.text(3440, 1150, "«use» 视锥剔除", SZ, anchor="rb")

# --- Scene ◆— Model / BaseLight / Camera ----------------------------------
relation(g, [(330, 414), (330, 460)], start="diamond_filled", end="none")
g.text(344, 430, "1", SZ, anchor="lm")
relation(g, [(470, 414), (470, 490), (1400, 490), (1400, 240), (1420, 240)],
         start="diamond_filled", end="none")
g.text(502, 484, "1..4", SZ, anchor="lb")
relation(g, [(600, 414), (600, 1080), (1150, 1080), (1150, 1077)],
         start="diamond_filled", end="none")
g.text(418, 864, "1", SZ, anchor="lb")

# --- Model ◆— Mesh / AABox / texture --------------------------------------
relation(g, [(700, 460), (700, 510), (150, 510), (150, 840), (168, 840)],
         start="diamond_filled", end="none")
g.text(172, 528, "1", SZ, anchor="lb")
relation(g, [(700, 260), (700, 215), (1150, 215), (1150, 260)],
         start="diamond_filled", end="none")
g.text(718, 205, "1", SZ, anchor="lb")
relation(g, [(560, 460), (560, 1085), (1280, 1085), (1280, 1100),
             (1490, 1100), (1490, 1298)], start="diamond_filled", end="none")
g.text(778, 1092, "0..5", SZ, anchor="lb")

# --- Mesh ◆— Face ---------------------------------------------------------
relation(g, [(300, 857), (300, 910), (1000, 910), (1000, 660)],
         start="diamond_filled", end="none")
g.text(318, 902, "0..*", SZ, anchor="lb")

# --- Face ..> Mesh（索引引用） --------------------------------------------
relation(g, [(300, 857), (300, 1000), (700, 1000), (700, 788)],
         end="open", dash=True)
g.text(716, 994, "索引引用：v / vt / vn 指向 Mesh 的索引数组", SZ,
       anchor="lb")

# --- Frustum ◆— Plane -----------------------------------------------------
relation(g, [(870, 1614), (920, 1614), (920, 1735), (1370, 1735),
             (1370, 1600)], start="diamond_filled", end="none")
g.text(938, 1727, "6", SZ, anchor="lb")

# --- 着色器泛化：总线 + 空心三角 ------------------------------------------
BUS1 = 2420.0
BUS2 = 2660.0
TRUNK = 1810.0
relation(g, [(1860, 2192), (1860, BUS1), (TRUNK, BUS1)], end="none")
relation(g, [(2340, 2192), (2340, BUS1), (TRUNK, BUS1)], end="none")
relation(g, [(2820, 2192), (2820, BUS1)], end="none")
relation(g, [(3180, BUS1), (TRUNK, BUS1)], end="none")
relation(g, [(2000, 2192), (2000, BUS1 + 30)], end="triangle")
relation(g, [(2480, 2192), (2480, BUS1 + 30)], end="triangle")
relation(g, [(2960, 2192), (2960, BUS1 + 30)], end="triangle")
relation(g, [(1860, 2582), (1860, BUS2), (TRUNK, BUS2)], end="none")
relation(g, [(2340, 2582), (2340, BUS2)], end="none")
relation(g, [(3380, BUS2), (2340, BUS2)], end="none")
relation(g, [(2350, 2582), (2350, BUS2 + 30)], end="triangle")
relation(g, [(2950, 2582), (2950, BUS2 + 30)], end="triangle")
# 主干：全部泛化汇成一条总线，再引到基类
relation(g, [(TRUNK, BUS2), (TRUNK, BUS1)], end="none")
relation(g, [(TRUNK, 1560), (2320, 1560), (2320, 1533)], end="triangle")

# =============================================================== 输出 =====
ok, probs = audit(g)
size = save(g, OUT)
print("saved", OUT, size, "OK" if ok else "HAS PROBLEMS")
