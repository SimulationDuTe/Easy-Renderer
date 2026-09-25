# -*- coding: utf-8 -*-
"""Geometry probe: exec the layout part of fig_class.py and dump coordinates."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

src = open(os.path.join(HERE, "fig_class.py"), encoding="utf-8").read()
src = src.split("# ============================================================== 图例")[0]
src = "import sys\nsys.path.insert(0, r'%s')\n" % HERE + src
src = src.replace("__file__", "'%s'" % os.path.join(HERE, "fig_class.py").replace("\\", "/"))
src = src.replace("draw_title", "_disabled_title")
ns = {"_disabled_title": lambda *a, **k: None}
exec(compile(src, "fig_class_layout", "exec"), ns)

keys = ["scene", "model", "mesh", "face", "aabox", "light", "cam", "vec3",
        "mat4", "tex", "frus", "plane", "engine", "sceneM", "renderM",
        "dispM", "inputM", "easyR", "rast", "faceOut", "buf", "shader", "pbr"]
for k in keys:
    b = ns[k]
    print("%-12s x %6.0f-%6.0f  y %6.0f-%6.0f" % (k, b.x, b.x1, b.y, b.y1))
print("SUBS")
for b in ns["subs"]:
    print("  %-16s x %6.0f-%6.0f y %6.0f-%6.0f" % (b.name, b.x, b.x1, b.y, b.y1))
print("done")
