# -*- coding: utf-8 -*-
"""全图自动体检: 记录所有节点框, 检查
   1) 节点两两不重叠 (分区框作为容器不参与);
   2) 每个节点内的文字块高度/宽度确实装得下;
   3) 节点框内文字不被边框压住。
"""
import importlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uml_kit as K  # noqa

SOLID = ("action", "process", "capsule", "decision", "note", "object_node",
         "connector", "initial", "final_node", "parallelogram")

FIGS = [
    ("fig1_pipeline", 0.72, 30.0, 132.0),
    ("fig2_flow_geom", 0.72, 30.0, 132.0),
    ("fig3_flow_raster", 0.72, 30.0, 132.0),
    ("fig4_flow_texture", 0.72, 30.0, 132.0),
    ("fig5_flow_shader", 0.72, 30.0, 132.0),
    ("fig6_flow_cull", 0.72, 30.0, 132.0),
    ("fig7_flow_parallel", 0.72, 30.0, 132.0),
]


def run(modname, target, glo, ghi):
    mod = importlib.import_module(modname)
    rec = []

    def mk(name):
        f = getattr(K, name)

        def inner(*a, **kw):
            b = f(*a, **kw)
            if getattr(a[0], "scratch", False):
                return b
            lines = kw.get("lines")
            if lines is None and len(a) > 3:
                lines = a[3]
            rec.append((name, b, lines))
            return b
        return inner

    saved = {}
    for n in SOLID:
        saved[n] = getattr(mod, n)
        fn = mk(n)
        setattr(mod, n, fn)
        setattr(K, n, fn)
    try:
        g, W, H = K.solve_gap(mod.build, target, glo, ghi)
        rec.clear()                       # 丢掉解算过程的临时记录
        c = K.Canvas(virtual=True)
        mod.build(c, g)
    finally:
        for n, f in saved.items():
            setattr(mod, n, f)
            setattr(K, n, f)

    boxes = [(n, b, ln) for (n, b, ln) in rec]
    bad = []
    # 1) 两两重叠
    for i in range(len(boxes)):
        ni, bi, _ = boxes[i]
        for j in range(i + 1, len(boxes)):
            nj, bj, _ = boxes[j]
            ox = min(bi.x1, bj.x1) - max(bi.x0, bj.x0)
            oy = min(bi.y1, bj.y1) - max(bi.y0, bj.y0)
            if ox > 2.0 and oy > 2.0:
                bad.append("重叠: %s%s 与 %s%s 重叠 %.0fx%.0f"
                           % (ni, tuple(round(v) for v in (bi.cx, bi.cy, bi.w, bi.h)),
                              nj, tuple(round(v) for v in (bj.cx, bj.cy, bj.w, bj.h)),
                              ox, oy))
    # 2) 节点内文字装不下
    for n, b, lines in boxes:
        if not lines or n in ("initial", "final_node", "connector"):
            continue
        if isinstance(lines, str):
            lines = [lines]
        size = K.FS_N if n == "note" else K.FS
        tw, th, _ = c.block(lines, size)
        if b.w < tw + 2.0 or b.h < th + 2.0:
            bad.append("文字超框: %s %s 框%.0fx%.0f 文字%.0fx%.0f"
                       % (n, lines[0][:18], b.w, b.h, tw, th))
    print("%-20s %4dx%-5d w/h=%.3f 节点%d个  问题%d"
          % (modname, W, H, W / float(H), len(boxes), len(bad)))
    for s in bad:
        print("    x", s)
    return len(bad)


if __name__ == "__main__":
    tot = 0
    for mn, t, a, b in FIGS:
        tot += run(mn, t, a, b)
    print("总问题数 =", tot)
