# -*- coding: utf-8 -*-
"""fig_ds.png -- 数据结构关系图（索引引用链），严格 UML 类图记法。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_ds.png"

W, H = 2540.0, 1680.0
SC = 1.0
g = UMLDraw(W, H, scale=2)

draw_title(g, W / 2, 46, "EasyRenderer 数据结构关系图", size=30, scale=SC,
           sub="Scene → Model → Mesh → Face 的索引引用链，以及逐三角形中间缓冲 FaceOutput",
           sub_size=17)

SZ = 15.5
P = dict(scale=SC, min_w=0)

scene = ClassBox(g, "Scene", [
    "+ models : vector<Model>",
    "+ camera : Camera",
    "+ lights : vector<BaseLight>",
    "+ Load(path : string) : bool",
    "+ UpDate() : void"], x=110, y=200, min_w=300, scale=SC, tag="Scene")
model = ClassBox(g, "Model", [
    "+ mesh : Mesh",
    "+ tex : unique_ptr<texture>",
    "+ normalTex / roughTex / metalTex : texture*",
    "+ box : AABox",
    "+ transform : TransformParameters",
    "+ Load(path : string) : bool",
    "+ UpdateModelMatrix() : void"], x=110, y=430, min_w=340, scale=SC,
    tag="Model")
texture = ClassBox(g, "texture", [
    "- width / height : int",
    "- mips : vector<MipLevel>",
    "+ Load(path : string) : bool",
    "+ sample(u, v) : Vec3",
    "+ sampleMip(u, v, lod) : Vec3"], x=940, y=430, min_w=310, scale=SC,
    tag="texture")
mesh = ClassBox(g, "Mesh", [
    "+ vertices : vector<Vec3>",
    "+ Textures : vector<Vec3>",
    "+ Normals : vector<Vec3>",
    "+ Faces : vector<Face>",
    "+ tangents / bitangents : vector<Vec3>",
    "+ tangentW : vector<float>",
    "+ BuildTangentSpace() : void"], x=110, y=780, min_w=370, scale=SC,
    tag="Mesh")
face = ClassBox(g, "Face  «struct»", [
    "+ v : int[3]",
    "+ vt : int[3]",
    "+ vn : int[3]"], x=940, y=780, min_w=270, scale=SC, tag="Face")
easy = ClassBox(g, "EasyRenderer", [
    "- frameBuffer / zBuffer : Buffer*",
    "- shader : PBRShader",
    "+ DrawModel(m : Model&, w, h, fmt) : void"], x=110, y=1260,
    min_w=360, scale=SC, tag="EasyRenderer")
fout = ClassBox(g, "FaceOutput  «struct»", [
    "+ visible : bool",
    "+ clip : Vec3[3]",
    "+ invW : float[3]",
    "+ uv : Vec3[3]",
    "+ lightDir : Vec3[3][4]",
    "+ atten : float[3][4]",
    "+ viewDir : Vec3[3]",
    "+ mipLevel : float"], x=1560, y=1000, min_w=300, scale=SC,
    tag="FaceOutput")
for cb in (scene, model, texture, mesh, face, easy, fout):
    cb.draw()

# ---------------------------------------------------------------- 注释 -----
draw_note(g, 1620, 210, [
    "Face 用 -1 表示该角缺少 UV 或法线，",
    "解析时以 0 号元素顶替；",
    "v / vt / vn 三个数组长度恒等于 3。"], size=15.5, scale=SC)
draw_note(g, 1620, 420, [
    "FaceOutput 每个三角形 408 字节：",
    "8 项成员按 3 角展开，",
    "lightDir / atten 为 3×4 数组。"], size=15.5, scale=SC)
draw_note(g, 950, 1520, [
    "阶段 1（顶点变换）逐三角形写入 FaceOutput，",
    "阶段 2（分带光栅化 / 着色）只读，数组长度 = 三角形数量。"],
    size=15.5, scale=SC)

# ---------------------------------------------------------------- 关系 -----
# Scene ◆— Model
relation(g, [(220, 366), (220, 430)], start="diamond_filled", end="none")
g.text(234, 386, "1..*", SZ, anchor="lm")
# Model ◆— Mesh
relation(g, [(270, 609), (270, 780)], start="diamond_filled", end="none")
g.text(234, 650, "1", SZ, anchor="lm")
# Model ◆— texture  (0..5)
relation(g, [(420, 609), (420, 700), (910, 700), (910, 940)],
         start="diamond_filled", end="none")
g.text(464, 492, "0..5", SZ, anchor="lb")
# Mesh ◆— Face  (0..*)
relation(g, [(480, 1076), (480, 1140), (1120, 1140), (1120, 1046)],
         start="diamond_filled", end="none")
g.text(498, 1132, "0..*", SZ, anchor="lb")
# Face ..> Mesh  索引引用
relation(g, [(940, 866), (880, 866), (880, 1120), (690, 1120)],
         end="open", dash=True)
g.text(700, 1108, "索引引用 v / vt / vn", SZ, anchor="rb")
g.text(892, 940, "v    → vertices", SZ, anchor="lm")
g.text(892, 990, "vt  → Textures", SZ, anchor="lm")
g.text(892, 1040, "vn  → Normals", SZ, anchor="lm")
# EasyRenderer ..> FaceOutput
relation(g, [(470, 1420), (470, 1470), (1420, 1470), (1420, 1020),
             (1560, 1020)], end="open", dash=True)
g.text(490, 1440, "阶段 1 逐三角形生成", SZ, anchor="lb")

# ------------------------------------------------------------- 输出 --------
ok, probs = audit(g)
size = save(g, OUT)
print("saved", OUT, size, "OK" if ok else "HAS PROBLEMS")
