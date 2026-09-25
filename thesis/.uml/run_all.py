# -*- coding: utf-8 -*-
r"""一次性重新生成全部 7 张 UML 图。

    python run_all.py

输出覆盖 thesis\figures\ 下的 7 个 PNG, 只涉及:
    fig_pipeline.png  fig_flow_geom.png   fig_flow_raster.png
    fig_flow_texture.png  fig_flow_shader.png
    fig_flow_cull.png     fig_flow_parallel.png
不会触碰 figures 目录中的其它图片。
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fig1_pipeline          # noqa: E402
import fig2_flow_geom         # noqa: E402
import fig3_flow_raster       # noqa: E402
import fig4_flow_texture      # noqa: E402
import fig5_flow_shader       # noqa: E402
import fig6_flow_cull         # noqa: E402
import fig7_flow_parallel     # noqa: E402
from uml_kit import render_fit   # noqa: E402

MODS = [fig1_pipeline, fig2_flow_geom, fig3_flow_raster, fig4_flow_texture,
        fig5_flow_shader, fig6_flow_cull, fig7_flow_parallel]

if __name__ == "__main__":
    for m in MODS:
        render_fit(m.build, os.path.abspath(m.OUT))
