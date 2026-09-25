# EasyRenderer

一个用 C++17 从零写的软件渲染器。不调用 OpenGL、DirectX、Vulkan，三角形光栅化、着色、深度测试全部在 CPU 上完成，最后通过 SDL3 把帧缓冲显示到窗口。


## 功能

- 三角形光栅化：边函数 + 重心坐标 + z-buffer（反向 Z，1 为近、0 为远）
- 透视校正插值（1/w）
- 着色器：Flat、Gouraud、Phong、纹理、法线贴图、PBR
- PBR：Cook-Torrance 镜面 + Lambert 漫反射，金属度/粗糙度工作流
- 多光源：方向光，支持固定、环绕、变色三种动画类型
- 纹理：双线性采样、wrap 环绕、32x32 tiling、mipmap 三线性采样
- 颜色：sRGB/线性转换，Gamma 校正
- 法线贴图：TBN 切线空间，AO 环境光遮蔽
- 剔除：背面剔除、AABB 视锥剔除
- 性能：OpenMP 多线程（顶点变换一次 + 分带光栅化），多光源循环 SIMD
- 架构：Engine / SceneManager / RenderManager / EasyRenderer 分层，场景配置文件加载
- 交互：环绕相机、自由相机（WASD）、FOV 调节、场景切换、全屏
- UI：ImGui 面板，可调场景、FOV、光照方向颜色，开关法线贴图/AO/Gamma/Mipmap，显示 FPS

## 构建

需要 Windows + Visual Studio 2022 + CMake 3.16 以上。SDL3 和 stb_image 已经放在 vendored 目录，不需要额外安装依赖。

```bash
cmake -S . -B build
cmake --build build --config Release
```

生成的程序在 `build/Release/EasyRenderer.exe`。构建时会把 `scenes/` 和 `resources/` 拷贝到 exe 旁边，运行时会从这里加载模型、贴图和启动图。

## 操作

| 操作 | 按键 |
| --- | --- |
| 旋转视角 | 鼠标右键拖拽 |
| 缩放 | 滚轮 |
| FOV | Q / E 或面板滑条 |
| 环绕/自由模式 | F |
| 自由模式移动 | W / A / S / D |
| 场景切换 | 1 / 2 / 3 / 4 / 5 或面板下拉框 |
| 全屏 | F11 或面板按钮 |
| 退出 | ESC 或面板按钮 |

启动时会先显示一个圆角 logo 遮罩，场景加载完自动进入全屏。

## 场景

- 场景 1：firehydrant + diablo
- 场景 2：cerberus
- 场景 3：chest
- 场景 4：多模型同屏（teapot x2、cerberus、firehydrant、chest）
- 场景 5：statue 高模（约 42 万三角形，压力测试）

场景由 `scenes/sceneN.txt` 描述，一行一个模型，格式为：

```
mesh=...;albedo=...;normal=...;rough=...;metal=...;ao=...;x=..;y=..;z=..;rotx=..;roty=..;rotz=..;scale=..;speed=..
```

## 截图

截图放在 `docs/screenshots/`。

主界面：

![主界面](docs/screenshots/02_main_fullscreen .png)

场景：

| 场景 1 | 场景 2 | 场景 3 |
| --- | --- | --- |
| ![scene1](docs/screenshots/03_scene1.png) | ![scene2](docs/screenshots/04_scene2_cerberus.png) | ![scene3](docs/screenshots/05_scene3_chest.png) |

| 场景 4 多茶壶 | 场景 5 雕像 |
| --- | --- |
| ![scene4](docs/screenshots/20_five teapot.png) | ![scene5](docs/screenshots/07_scene5_statue.png) |

犹他茶壶多材质（场景 4，可在面板里切换材质）：

| marble | metal | granite |
| --- | --- | --- |
| ![marble](docs/screenshots/21_marble.png) | ![metal](docs/screenshots/22_metal .png) | ![granite](docs/screenshots/23_granite.png) |

| gold | azulejos | lapis |
| --- | --- | --- |
| ![gold](docs/screenshots/24_gold.png) | ![azulejos](docs/screenshots/25_azulejos.png) | ![lapis](docs/screenshots/26_lapis.png) |

法线贴图对比：

| 开启 | 关闭 |
| --- | --- |
| ![normal on](docs/screenshots/08_normalmap_on.png) | ![normal off](docs/screenshots/09_normalmap_off.png) |

Gamma 对比：

| 开启 | 关闭 |
| --- | --- |
| ![gamma on](docs/screenshots/12_gamma_on.png) | ![gamma off](docs/screenshots/13_gamma_off.png) |

AO、Mipmap、FOV、自由相机和 FPS 面板的截图也在 `docs/screenshots/` 里。

## 目录结构

```
include/                 头文件，除 OBJLoader 和 stb_image 外基本是 header-only
src/                     入口 main.cpp、OBJLoader.cpp、stb_image.cpp
scenes/                  OBJ 模型、贴图、场景配置 txt
resources/               应用图标、启动 logo、Windows 资源文件
vendored/                SDL3 子模块、stb_image、Dear ImGui
docs/screenshots/        截图
```

主要模块：

| 文件 | 职责 |
| --- | --- |
| Engine.h | 初始化子系统，主循环编排 |
| DisplayManager.h | SDL 窗口、纹理呈现、全屏、splash |
| InputManager.h | 输入事件转成高层意图 |
| SceneManager.h / Scene.h | 场景加载与切换 |
| RenderManager.h | 渲染队列 |
| EasyRenderer.h | 顶点变换和分带光栅化 |
| Rasterizer.h | 三角形光栅化、深度测试、透视校正 |
| Shader.h | 各着色器，PBRShader 是主力 |
| texture.h | 贴图加载、tiling、mipmap、采样 |
| Camera.h | 环绕/自由双模式相机 |

## 已知问题与后续方向

- 没有逐像素的 mipmap 导数，LOD 按三角形估算，远处偶尔仍有轻微走样
- 多光源 SIMD 目前是 AoS 布局，光源数很多时可以改成 SoA
- 只有方向光和点光源，没有阴影(future work:加入CPU射线求交阴影)
- 相机移动速度还没有按帧时间归一化
- 路径追踪尚未开始，适合作为后续工作

## 参考

- Angelo1211/SoftwareRenderer：https://github.com/Angelo1211/SoftwareRenderer
- LearnOpenGL：https://learnopengl.com/
- Scratchapixel：https://www.scratchapixel.com/
- Dear ImGui：https://github.com/ocornut/imgui
- stb_image：https://github.com/nothings/stb

模型和贴图来自 SoftwareRenderer 仓库以及网上下载。
