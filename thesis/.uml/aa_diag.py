# -*- coding: utf-8 -*-
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from staruml import *

g = UMLDraw(1700, 400, scale=2)
names = [("Vec3", ["+ dot / cross / normalized()"]),
         ("Matrix4", ["+ perspective / LookAt {static}"]),
         ("Buffer<T>", ["+ operator()(x, y) : T&"]),
         ("Frustum", ["+ build(m) / cull(b) : bool"]),
         ("Light", ["+ Direction() : Vec3"]),
         ("Gamma", ["+ LinearToSRGB(c) : Vec3"])]
for i, (nm, ops) in enumerate(names):
    cb = ClassBox(g, nm, ops, x=110 + i * 232, y=60, min_w=206, scale=1.0,
                  tag=nm)
    print("%-10s x %.0f..%.0f  w=%.0f  h=%.0f" % (nm, cb.x, cb.x1, cb.w, cb.h))
