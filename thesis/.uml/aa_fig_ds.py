# -*- coding: utf-8 -*-
"""fig_ds.png -- 数据结构关系图（索引引用链），严格 UML 类图记法。

独立脚本（与并行协作会话的文件隔离）。
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_ds.png"

W, H = 2020.0, 1700.0
SC = 1.0
g = UMLDraw(W, H, scale=2)

draw_title(g, W / 2, 46, "EasyRenderer 数据结构关系图", size=30, scale=SC,
           sub="Scene → Model → Mesh → Face 的索引引用链，以及逐三角形中间缓冲 FaceOutput",
           sub_size=17)

SZ = 15.5

scene = ClassBox(g, "Scene", [
    "+ models : vector<Model>",
    "+ camera : Camera",
    "+ lights : vector<BaseLight>",
    "+ Load(path : string) : bool",
    "+ UpDate() : void"], x=110, y=190, min_w=300, scale=SC, tag="Scene")
model = ClassBox(g, "Model", [
    "+ mesh : Mesh",
    "+ tex : unique_ptr<texture>",
    "+ normalTex / roughTex / metalTex : texture*",
    "+ box : AABox",
    "+ transform : TransformParameters",
    "+ Load(path : string) : bool",
    "+ UpdateModelMatrix() : void"], x=110, y=470, min_w=350, scale=SC,
    tag="Model")
texture = ClassBox(g, "texture", [
    "- width / height : int",
    "- mips : vector<MipLevel>",
    "+ Load(path : string) : bool",
    "+ sample(u, v) : Vec3",
    "+ sampleMip(u, v, lod) : Vec3"], x=1240, y=470, min_w=310, scale=SC,
    tag="texture")
mesh = ClassBox(g, "Mesh", [
    "+ vertices : vector<Vec3>",
    "+ Textures : vector<Vec3>",
    "+ Normals : vector<Vec3>",
    "+ Faces : vector<Face>",
    "+ tangents / bitangents : vector<Vec3>",
    "+ tangentW : vector<float>",
    "+ BuildTangentSpace() : void"], x=110, y=790, min_w=380, scale=SC,
    tag="Mesh")
face = ClassBox(g, "Face  «struct»", [
    "+ v : int[3]",
    "+ vt : int[3]",
    "+ vn : int[3]"], x=1240, y=790, min_w=270, scale=SC, tag="Face")
aabox = ClassBox(g, "AABox  «struct»", [
    "+ Min : Vec3",
    "+ Max : Vec3"], x=660, y=190, min_w=230, scale=SC, tag="AABox")
fout = ClassBox(g, "FaceOutput  «struct»", [
    "+ visible : bool",
    "+ clip : Vec3[3]",
    "+ invW : float[3]",
    "+ uv : Vec3[3]",
    "+ lightDir : Vec3[3][4]",
    "+ atten : float[3][4]",
    "+ viewDir : Vec3[3]",
    "+ mipLevel : float"], x=660, y=1140, min_w=300, scale=SC,
    tag="FaceOutput")
easy = ClassBox(g, "EasyRenderer", [
    "- frameBuffer / zBuffer : Buffer*",
    "- shader : PBRShader",
    "+ DrawModel(m : Model&, w, h, fmt) : void"], x=110, y=1160,
    min_w=380, scale=SC, tag="EasyRenderer")
for cb in (scene, model, texture, mesh, face, aabox, easy, fout):
    cb.draw()

# ---------------------------------------------------------------- 注释 -----
draw_note(g, 1100, 150, [
    "Face 用 -1 表示该角缺少 UV 或法线，",
    "解析时以 0 号元素顶替；",
    "v / vt / vn 三个数组长度恒等于 3。"], size=15.5, scale=SC)
draw_note(g, 1180, 1160, [
    "FaceOutput 每个三角形 408 字节：",
    "8 项成员按 3 个角展开，",
    "lightDir / atten 为 3×4 数组。"], size=15.5, scale=SC)
draw_note(g, 620, 1470, [
    "阶段 1（顶点变换）逐三角形写入 FaceOutput，阶段 2（分带光栅化 / 着色）只读，",
    "数组长度 = 三角形数量，FaceOutput 是渲染管线中最大的中间缓冲。"],
    size=15.5, scale=SC)

# ---------------------------------------------------------------- 关系 -----
# Scene ◆— Model
relation(g, [(170, 356), (170, 470)], start="diamond_filled", end="none")
g.text(184, 400, "1..*", SZ, anchor="lm")
# Model ◆— Mesh
relation(g, [(230, 674), (230, 790)], start="diamond_filled", end="none")
g.text(244, 724, "1", SZ, anchor="lm")
# Model ◆— texture（0..5）
relation(g, [(350, 674), (350, 740), (1700, 740), (1700, 590), (1550, 590)],
         start="diamond_filled", end="none")
g.text(364, 732, "0..5", SZ, anchor="lb")
# Model ◆— AABox
relation(g, [(560, 470), (560, 330), (760, 330), (760, 345)],
         start="diamond_filled", end="none")
g.text(574, 400, "1", SZ, anchor="lm")
# Mesh ◆— Face（0..*）
relation(g, [(490, 920), (525, 920), (525, 1080), (1340, 1080), (1340, 950)],
         start="diamond_filled", end="none")
g.text(508, 912, "0..*", SZ, anchor="lb")
# Face ..> Mesh  索引引用
relation(g, [(1240, 900), (1120, 900), (1120, 1120), (500, 1120), (500, 1077)],
         end="open", dash=True)
g.text(1132, 892, "索引引用 v / vt / vn", SZ, anchor="lb")
g.text(1146, 970, "v    → vertices : vector<Vec3>", SZ, anchor="lm")
g.text(1146, 1010, "vt  → Textures : vector<Vec3>", SZ, anchor="lm")
g.text(1146, 1050, "vn  → Normals  : vector<Vec3>", SZ, anchor="lm")
# EasyRenderer ..> FaceOutput
relation(g, [(490, 1280), (590, 1280), (590, 1430), (820, 1430), (820, 1379)],
         end="open", dash=True)
g.text(606, 1400, "阶段 1 逐三角形生成", SZ, anchor="lb")

# ------------------------------------------------------------- 输出 --------
ok, probs = audit(g)
size = save(g, OUT)
print("saved", OUT, size, "OK" if ok else "HAS PROBLEMS")
