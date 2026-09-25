# -*- coding: utf-8 -*-
"""准备 SIMD 对照所需的头文件副本。

做法：把 ../../include 整份复制到 ./.nosimd/include，并删掉 Shader.h 中
唯一的一行 `#pragma omp simd`。其余内容与编译选项完全不变，
因此 bench.exe 与 bench_nosimd.exe 的差异只有“是否显式要求向量化”这一项。
"""
import io
import os
import re
import shutil

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
DST = os.path.join(HERE, ".nosimd")

INC_SRC = os.path.join(ROOT, "include")
INC_DST = os.path.join(DST, "include")
STB_SRC = os.path.join(ROOT, "vendored", "stb_image")
STB_DST = os.path.join(DST, "vendored", "stb_image")


def copy_tree(src, dst):
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    shutil.copytree(src, dst)


def main():
    copy_tree(INC_SRC, INC_DST)
    copy_tree(STB_SRC, STB_DST)

    shader = os.path.join(INC_DST, "Shader.h")
    src = io.open(shader, encoding="utf-8").read()
    n = len(re.findall(r"(?m)^\s*#pragma\s+omp\s+simd\s*$", src))
    out = re.sub(r"(?m)^\s*#pragma\s+omp\s+simd\s*$",
                 "// [SIMD 对照实验] 本行在对照版本中被移除，其余代码与选项完全相同", src)
    io.open(shader, "w", encoding="utf-8", newline="").write(out)

    print("已生成对照头文件：%s" % INC_DST)
    print("移除的向量化指令条数：%d" % n)
    if n != 1:
        print("警告：预期恰好 1 条 #pragma omp simd，请检查 include/Shader.h 是否被改动")


if __name__ == "__main__":
    main()
