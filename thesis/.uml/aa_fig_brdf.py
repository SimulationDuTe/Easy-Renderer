# -*- coding: utf-8 -*-
"""fig_brdf.png -- Cook-Torrance BRDF 的 D / G / F 三项（白底黑线风格）。"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aa_lib import *   # noqa

OUT = r"F:\CodingFolder\MySoftwareRenderer\thesis\figures\fig_brdf.png"
W, H = 1620.0, 1000.0


def zigzag(f, x0, y, n, span, amp):
    pts = [(x0, y)]
    for k in range(n):
        x = x0 + span * (k + 0.5)
        pts.append((x, y - amp))
        pts.append((x + span * 0.5, y))
    f.line(pts, width=LW_THIN)
    return pts


def draw(f, S):
    f.ctext(W / 2, 38, "Cook-Torrance BRDF：镜面项的 D · G · F", 26, bold=True)
    f.ctext(W / 2, 74, "微表面模型把宏观反射拆成法线分布 D、几何遮蔽 G、"
                       "菲涅尔 F 三项", 16, color=GREY)

    p1x0, p1x1 = 70.0, 550.0
    p2x0, p2x1 = 570.0, 1050.0
    p3x0, p3x1 = 1070.0, W - 70.0
    y0, y1 = 110.0, 560.0

    # ---------- D：法线分布 ----------
    f.panel(p1x0, y0, p1x1, y1, title="D：法线分布 GGX", tsize=17)
    f.line([(p1x0 + 30, y0 + 66), (p1x1 - 30, y0 + 66)], width=LW)
    f.text(p1x0 + 30, y0 + 72, "宏观表面", 14, color=GREY)
    f.arrow((p1x0 + p1x1) / 2, y0 + 84, (p1x0 + p1x1) / 2, y0 + 112,
            size=12, half=4.5)
    f.text(p1x0 + 30, y0 + 118, "微表面（凹凸不平的小镜面）", 14, color=GREY)
    pts = zigzag(f, p1x0 + 30, y0 + 196, 7, 60, 42)
    for k in (1, 3, 5):
        i = k * 2
        x, y = pts[i]
        f.arrow(x, y, x - 12, y - 34, size=11, half=4)
    f.text(p1x0 + 32, y0 + 214, "每个小面有自己的法线", 14, color=GREY)
    for i, (label, spread) in enumerate([("α 小（粗糙度低）", 16),
                                         ("α 大（粗糙度高）", 46)]):
        cx = p1x0 + 130 + i * 220
        by = y0 + 350
        f.dot(cx, by, 4)
        f.poly([(cx - spread, by), (cx + spread, by), (cx, by - 108)],
               fill=TINT, outline=None)
        f.line([(cx - spread, by), (cx, by - 108), (cx + spread, by)],
               width=LW)
        f.ctext(cx, by + 22, label, 14)
    f.ctext((p1x0 + p1x1) / 2, y0 + 406, "粗糙度越小 → 法线越集中 → 高光越集中",
            14, color=GREY)
    f.ctext((p1x0 + p1x1) / 2, y0 + 436, "D = α² / (π · [(N·H)²(α² − 1) + 1]²)",
            14.5)

    # ---------- G：几何遮蔽 ----------
    f.panel(p2x0, y0, p2x1, y1, title="G：几何遮蔽 Smith-Schlick-GGX", tsize=17)
    zigzag(f, p2x0 + 40, y0 + 190, 5, 82, 50)
    f.arrow(p2x0 + 70, y0 + 96, p2x0 + 240, y0 + 164, size=13, half=5)
    f.text(p2x0 + 34, y0 + 82, "入射光被相邻微面遮挡（shadowing）", 14,
           color=GREY)
    f.arrow(p2x0 + 250, y0 + 250, p2x0 + 244, y0 + 176, size=12, half=4.5)
    f.arrow(p2x0 + 250, y0 + 250, p2x0 + 250, y0 + 300, size=13, half=5)
    f.text(p2x0 + 34, y0 + 316, "反射光被相邻微面遮挡（masking）", 14,
           color=GREY)
    f.ctext((p2x0 + p2x1) / 2, y0 + 368, "G = G1(N·V) · G1(N·L)", 16.5)
    f.ctext((p2x0 + p2x1) / 2, y0 + 400,
            "G1(x) = x / (x(1 − k) + k)      k = (roughness + 1)² / 8", 14.5,
            color=GREY)

    # ---------- F：菲涅尔 ----------
    f.panel(p3x0, y0, p3x1, y1, title="F：菲涅尔（Fresnel）", tsize=17)
    base = y0 + 380
    f.line([(p3x0 + 26, base), (p3x1 - 26, base)], width=LW)
    f.arrow(p3x0 + 180, base, p3x0 + 180, base - 230, size=13, half=5)
    f.text(p3x0 + 180, base - 244, "N", 15, anchor="mm")
    for dx, dy in ((-118, -66), (-66, -168), (44, -212)):
        f.arrow(p3x0 + 180, base, p3x0 + 180 + dx, base + dy, size=12, half=4.5)
    for i, (ang, fv) in enumerate([("θ ≈ 0°（近正入射）", "F ≈ F0 = 0.04"),
                                   ("θ = 60°", "F ≈ 0.07"),
                                   ("θ = 85°（掠射）", "F ≈ 0.65")]):
        f.text(p3x0 + 30, y0 + 56 + i * 34, ang, 14.5)
        f.text(p3x1 - 30, y0 + 56 + i * 34, fv, 14.5, anchor="rt")
    f.ctext((p3x0 + p3x1) / 2, y0 + 406,
            "掠射时反射趋近于 1；金属取 albedo 作为 F0", 14, color=GREY)

    # ---------- 底部：总公式 ----------
    gy0, gy1 = 600.0, 910.0
    f.rect(70, gy0, W - 70, gy1, fill=None, outline=BLACK, width=LW)
    f.ctext(W / 2, gy0 + 34, "f_spec = D · G · F / (4 · N·V · N·L)", 20,
            bold=True)
    f.line([(70, gy0 + 62), (W - 70, gy0 + 62)], width=LW_THIN)
    for i, s in enumerate([
            "α = roughness²          k = (roughness + 1)² / 8",
            "D = α² / (π · [(N·H)²(α² − 1) + 1]²)",
            "G = G1(N·V) · G1(N·L)         G1(x) = x / (x(1 − k) + k)",
            "F = F0 + (1 − F0)(1 − H·V)⁵"]):
        f.ctext(W / 2, gy0 + 104 + i * 48, s, 17.5)
    f.text(96, gy0 + 62 + 30, "", 15)


render(W, H, draw, OUT)
