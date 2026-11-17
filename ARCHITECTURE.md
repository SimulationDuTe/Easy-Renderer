# EasyRenderer — 软件渲染器 设计文档

> 一个从零手写的实时 3D 渲染器（毕设项目）。
> 不调用 OpenGL / DirectX / Vulkan：三角形光栅化、深度测试、着色、阴影全部由项目自己的
> C++ 代码在 CPU 上完成，SDL3 只负责窗口、输入和最终帧缓冲的呈现。

---

## 1. 项目概述

| 项 | 内容 |
| --- | --- |
| 定位 | 纯 C++17 软件渲染器，可实时交互 |
| 参考项目 | [SoftwareRenderer (Angelo Ortiz)](https://github.com/Angelo1211/SoftwareRenderer)，MIT 协议 |
| 目标 | 完整实现一条软光栅管线，并用 CPU 光追阴影补上可见性；对性能瓶颈做可复现的测量 |
| 交付形态 | 单个 exe（SDL3 静态链接 + 资源内嵌），`scenes/` 与 `resources/` 打进 exe |

## 2. 技术栈

| 依赖 | 用途 | 引入方式 |
| --- | --- | --- |
| C++17 | 语言 | — |
| CMake (≥3.16) | 构建 | — |
| **SDL3** | 窗口 / 输入 / 纹理呈现 | `vendored/SDL`（git submodule，静态链接） |
| **stb_image** | 图片解码 | `vendored/stb_image`（单头文件，直接提交） |
| Dear ImGui | 调试面板 | `vendored/imgui`（SDL3 + SDLRenderer3 后端） |
| OpenMP | 多线程与 SIMD | MSVC `/openmp:experimental`，GCC `-fopenmp` |
| 编译器 | Windows 用 MSVC 或 MinGW-w64 | 两者都支持 |

## 3. 项目结构

```
EasyRenderer/
├── CMakeLists.txt
├── README.md                  ← 使用说明、构建、场景格式
├── ARCHITECTURE.md            ← 本文档
├── include/                   ← 头文件（除 OBJLoader/stb_image 外 header-only）
│   ├── Vec3 / Matrix4 / Buffer / Gamma / Environment
│   ├── Rasterizer / Shader / BVH / Frustum / texture
│   ├── Mesh / Model / OBJLoader / GltfLoader / Json
│   ├── Camera / Light / Scene / SceneManager
│   ├── EasyRenderer / RenderManager / Engine
│   ├── ModelLibrary / AsyncModelLoader / PathUtil
│   └── DisplayManager / InputManager / Settings / AssetArchive / LoadProgress
├── src/                       ← main.cpp / OBJLoader.cpp / stb_image.cpp
├── tools/                     ← asset_packer.cpp（构建期打包）、render_shot.cpp（离线截图）
├── scenes/                    ← OBJ、贴图、sceneN.txt
├── resources/                 ← 图标、启动 logo、Windows 资源
├── docs/screenshots/          ← 截图
├── thesis/                    ← 成果书、图表源码、基准测试（不属于渲染器本体）
└── vendored/                  ← SDL3 子模块 + stb_image + Dear ImGui
```

## 4. 渲染管线

```
顶点 → MVP → 背面剔除 → 近平面裁剪 → 透视除法 → 视口变换
     → 光栅化（覆盖 + 深度）→ 片元着色（PBR + 阴影射线）→ MSAA resolve → 呈现
```

| # | 阶段 | 对应代码 |
| --- | --- | --- |
| 1 | 顶点数据 / OBJ 解析 / glTF 解析 | `Mesh` / `OBJLoader` / `GltfLoader` |
| 2 | 顶点着色器 | `PBRShader::Vertex()` |
| 3 | 背面剔除 | `EasyRenderer::DrawModel()` |
| 4 | 近平面裁剪 | `EasyRenderer::ClipNearPlane()` |
| 5 | 视锥剔除（模型级） | `Frustum` + `EasyRenderer::IsVisible()` |
| 6 | 透视除法 + 视口变换 | `BuildFace()` |
| 7 | 光栅化 | `Rasterizer::DrawTriangleBand()` |
| 8 | 片元着色 | `PBRShader::Fragment()` |
| 9 | 深度测试 | z-buffer（反向 Z） |
| 10 | 阴影 | `BVH` + `PBRShader::ShadowVisibility()` |
| 11 | MSAA resolve | `MSAABuffer::Resolve()` |
| 12 | 呈现 | `DisplayManager::Present()` |

坐标系：局部 →(Model)→ 世界 →(View)→ 相机 →(Projection)→ 裁剪 →(÷w)→ NDC →(视口)→ 屏幕。

## 5. 已实现的能力

**几何**：OBJ 索引解析、切线空间构建、多模型独立变换、场景文本配置（模型 / 相机 / 光源）。

**光栅化**：Pineda 边函数 + 重心坐标、反向 Z 深度、透视校正插值、条带并行、近平面裁剪。

**着色**：Lambert / Blinn-Phong / Cook-Torrance PBR（GGX + Smith + Schlick，金属度工作流）、
多光源、点光源距离衰减、法线贴图、AO、线性空间与 Gamma、ACES 色调映射 + 曝光。

**环境光**：解析式天光（天顶/地平线/地面 + 太阳），同一函数用于背景天空、漫反射和镜面反射；
镜面按粗糙度做近似预过滤。

**纹理**：双线性、wrap、32×32 tile 重排、mipmap 金字塔与三线性、逐三角形 LOD。

**可见性**：背面剔除、AABB 视锥剔除、CPU 光追阴影（BVH 建在模型空间、any-hit、软阴影）。

**抗锯齿**：MSAA 2×/4×，逐子采样点覆盖与深度，片段着色仍每像素一次。

**性能**：两阶段 OpenMP 并行、多光源循环 SIMD、除法改倒数乘法、sRGB 查表。

**工程**：分层架构、单 exe、资源内嵌与释放缓存、ImGui 面板、基准测试套件、离线截图工具。

**运行时加载**：模型库扫描 `scenes/<组>/` 下的 OBJ 与 glTF，OBJ 按 `_albedo/_normal/_rough/_metal/_ao`
命名约定匹配贴图，glTF 的材质从文件内读取；加载在 worker 线程完成（解析 + 贴图解码 + 切线 + BVH），
主线程只接管建好的 `Scene` 并自动取景。支持文件对话框选任意模型、命令行直接指定模型。

**glTF 2.0**：`include/Json.h` 是一个只有几百行的递归下降 JSON 解析器（畸形输入不抛异常），
`include/GltfLoader.h` 在它之上做 GLB chunk 拆分、accessor 读取、节点 TRS 烘焙、PBR 材质解析。
几个要点：ORM 打包图按规范拆通道（G=粗糙度、B=金属度、R=AO），否则两张图为同一份数据；
多材质模型按材质拆成多个 `Model` 放进同一场景，避免整个房间被套上第一个材质；
镜像变换（世界矩阵行列式为负）要交换三角形绕序，否则背面剔除会把模型剔成透明。

## 6. 关键设计决策

| 决策 | 选择 | 理由 |
| --- | --- | --- |
| 深度约定 | 反向 Z，1 为近、0 为远 | 远处精度更好，与参考项目一致 |
| 阴影 | CPU 射线求交，不用阴影贴图 | 精确、无阴影贴图偏移与走样；代价是每条射线一次 BVH 遍历 |
| BVH 空间 | 模型空间 | 模型每帧自转，世界空间树要逐帧重建；模型空间树只需变换射线 |
| MSAA | 子采样覆盖 + 每像素着色一次 | 边缘平滑，着色成本不随采样数线性增长 |
| 并行 | 两阶段：按三角形顶点变换、按屏幕条带光栅化 | 条带互不重叠，帧缓冲与深度缓冲无锁写入 |
| 近平面裁剪 | 世界空间单平面 Sutherland–Hodgman | 与投影的 near 一致，属性插值直观，避免 w≤0 的翻面 |
| 资源 | 构建期打包进 exe，首次运行释放 | 单文件交付，双击即用 |
| 配置 | 场景完全由 txt 驱动 | 新增展示内容不用改代码 |

## 7. 路线图 / 尚未实现

- [ ] 逐像素 mipmap 导数（dFdx/dFdy）替代按三角形估 LOD
- [ ] 分带前的三角形分箱（binning），去掉每线程全量遍历 `FaceOutput` 的重复读取
- [ ] 真实 HDRI / 预过滤环境贴图（当前是解析式近似）
- [ ] 路径追踪离线模式（复用现有数学与 BVH）
- [ ] GPU compute 对照实现（就业向支线，非本课题目标）

> 已知的结构性瓶颈与测量数据见 `thesis/benchmark/`，论文第 6 章有完整分析。

## 8. 测试与可复现

- `thesis/benchmark/`：不建窗口的基准程序，按场景 / 线程数 / 特性开关测单帧耗时；
  `run_suite.ps1` 一次跑完全部组合并输出结果表。
- `tools/render_shot.cpp`（`-DEASYRENDERER_BUILD_TOOLS=ON`）：离线渲染一帧到 PPM，
  用于改动前后的画面回归和固定分辨率截图。
- 正确性检查以截图对比为主：深度、纹理、PBR、法线贴图、AO、Gamma、剔除、裁剪、交互。
