# EasyRenderer

一个用 C++17 从零写的软件渲染器。不调用 OpenGL、DirectX、Vulkan，三角形光栅化、着色、深度测试全部在 CPU 上完成，最后通过 SDL3 把帧缓冲显示到窗口。


## 项目意义

这个项目不是为了比 GPU 更快，而是把渲染管线的黑盒变成可单步、可断言、可对照的白盒。

- **学习**：能看到顶点变换、裁剪、透视校正、top-left 覆盖规则、MSAA、PBR 每个 term、mip LOD、阴影可见度的每一步计算。
- **架构**：用 RHI + 双后端（GL 风格 / Vulkan 语义）训练现代引擎的分层方式，理解显式资源、管线烘焙、描述符与同步各自解决什么问题。
- **工程**：中间数组复用、AoS→SoA、逐字节 A/B 验证，是可复现的性能工程样本。
- **现实用途**：黄金参考实现、无 GPU 的 CI 回归、离线预览、确定性渲染（Mesa lavapipe 就是 CPU 上的 Vulkan 驱动）。

边界同样明确：它不会提升 GPU 性能调优能力，也不做 ICD/CTS，因此只称为“Vulkan 语义子集”。软件 CPU 版的详细定位与里程碑见 [设计与规划](docs/软件CPU-Vulkan双后端设计与规划.md)。


## 功能

- 三角形光栅化：边函数 + 重心坐标 + z-buffer（反向 Z，1 为近、0 为远）
- 透视校正插值（1/w）
- 着色器：Flat、Gouraud、Phong、纹理、法线贴图、PBR
- PBR：Cook-Torrance 镜面 + Lambert 漫反射，金属度/粗糙度工作流
- 多光源：方向光（固定 / 环绕 / 变色）与点光源，最多 4 盏参与着色
- 纹理：双线性采样、wrap 环绕、32x32 tiling、mipmap 三线性采样
- 颜色：sRGB/线性转换，Gamma 校正（查表）、ACES 色调映射、曝光
- 环境光：程序化天光（天顶/地平线/地面渐变 + 太阳），同时用于漫反射、镜面反射和背景天空
- 法线贴图：TBN 切线空间，AO 环境光遮蔽
- 剔除：背面剔除、AABB 视锥剔除
- 裁剪：世界空间近平面裁剪，相机贴近或进入模型内部不出现翻面/破面
- 抗锯齿：MSAA 2x/4x，逐子采样点覆盖 + 深度测试，片段着色每像素仍只跑一次
- 阴影：CPU 射线求交 + BVH 加速，支持软阴影（光源圆盘采样）；BVH 建在模型空间，模型自转不用重建
- 性能：OpenMP 多线程（顶点变换一次 + 分带光栅化），多光源循环 SIMD
- 架构：Engine / SceneManager / RenderManager / EasyRenderer 分层，场景配置文件加载
- 场景配置：模型、相机与光源全部写在 `scenes/sceneN.txt` 里，代码只保留缺省值
- 交互：环绕相机、自由相机（WASD）、FOV 调节、场景切换、显示模式与灵敏度设置
- 启动：加载进度条。按资源计权体积推进（`.obj` 计 3 份：解析 / 切线 / BVH），
  且 OBJ 解析与 BVH 构建**内部**也上报进度，所以 42 万面的场景不会让进度条卡住不动
- UI：ImGui 面板，可调场景、FOV、光照方向颜色，开关法线贴图/AO/Gamma/Mipmap，显示 FPS
- 运行时加载：`Model Library` 面板扫描 `scenes/` 下按文件夹放好的 OBJ，按命名约定自动配齐五张 PBR 贴图；
  也能从文件对话框挑任意 `.obj`，或 `EasyRenderer.exe model.obj` 直接加载。加载在工作线程里做，窗口不卡
- glTF 2.0：`.glb` / `.gltf` 直接可加载，几何、节点层级、PBR 材质贴图全从文件里读；
  ORM 打包贴图会按规范拆成粗糙度（G 通道）和金属度（B 通道）两张；多材质模型按材质拆成多个 Model

## 构建

### 方式一：MinGW-w64（推荐，产出零依赖单 exe）

需要一个 x86_64 的 MinGW-w64 工具链（MSYS2 的 `mingw-w64-x86_64-gcc`、w64devkit 或 Qt 自带的都行），以及 CMake 3.16 以上。SDL3、Dear ImGui、stb_image 都在 `vendored/` 里，不需要额外装依赖。

```bash
cmake -S . -B build-mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-mingw -j
```

产物是 `build-mingw/EasyRenderer.exe`，**不依赖任何 DLL**：MinGW 运行库、OpenMP 的 libgomp、libwinpthread 都用 `-static` 静态链入。

也可以换 Ninja：`-G Ninja` 并把 `mingw32-make` 换成 `ninja`。

### 方式二：MSVC（开发调试用）

需要 Visual Studio 2022 + CMake 3.16 以上。

```bash
cmake -S . -B build
cmake --build build --config Release
```

产物在 `build/Release/EasyRenderer.exe`。注意 MSVC 的 OpenMP 运行时是 `vcomp140.dll`，微软没有提供静态版本，所以 MSVC 构建**不是**严格单文件；要单文件请走方式一。

### 资源内嵌与首次启动

`scenes/`（模型、贴图、场景配置）和 `resources/`（图标、启动 logo）会在构建时由 `tools/asset_packer.cpp` 打成一个 `assets.pak`，附加到 exe 末尾，所以**不需要**把它们和 exe 放在一起，exe 拷到哪都能跑。

打包时会做两件事来压体积：

- **按内容去重**：字节完全相同的文件只存一份，多条目录项指向同一段数据（场景之间重复引用的贴图因此只占一份体积）。
- **按目录排除**：`CMakeLists.txt` 里的 `ASSET_EXCLUDES` 列出的目录不打进 exe。默认排除 `multipleMesh`——那是参考项目留下的旧格式资源，`scene1~5` 都不加载，只有 `thesis/benchmark/` 的脚本在用（那些脚本直接读仓库里的 `scenes/`，不经过 exe）。需要它时把名字从 `ASSET_EXCLUDES` 里删掉即可。

首次启动会把内嵌资源释放到 `%LOCALAPPDATA%\EasyRenderer\assets`（几百 MB，视资源总量而定，需要几秒），之后每次启动校验内容哈希后直接复用，不再重复释放。想强制重新释放，删掉这个目录即可。释放位置按 `%LOCALAPPDATA%` → `%TEMP%` → exe 同目录的顺序依次尝试，前一个不可写就自动换下一个；全部失败会在 exe 同目录留下 `EasyRenderer.log` 说明原因。

> 构建脚本每次都会在 exe 末尾贴一次载荷；`asset_packer attach` 是幂等的，载荷没变时会自动跳过，所以日常增量构建不会变慢。pak 的格式版本或排除列表变化时会自动重打。

### 验证产物

```bash
objdump -p build-mingw/EasyRenderer.exe | findstr "DLL Name"
```

理想结果只剩 `KERNEL32.dll`、`USER32.dll`、`GDI32.dll`、`SHELL32.dll`、`ole32.dll` 这类系统库。看到 `libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`libwinpthread-1.dll` 或 `libgomp-1.dll` 就说明静态链接没生效。

单文件是否生效，看 exe 末尾有没有载荷（正常情况 exe 会比链接产物大出整个资源体积）：

```bash
dir build-mingw\EasyRenderer.exe
```

### 可选：离线截图工具

改渲染代码后想确认画面没坏，可以构建一个不建窗口的小工具，直接把一帧渲染成图片：

```bash
cmake -S . -B build-tools -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DEASYRENDERER_BUILD_TOOLS=ON
cmake --build build-tools -j
./build-tools/render_shot.exe scenes/scene1.txt shot.ppm --w 1200 --h 720
```

它会顺带打印平均单帧耗时。常用参数：`--msaa 1|2|4`、`--no-env`、`--no-sky`、
`--no-tonemap`、`--no-shadows`、`--exposure 0.8`、`--env-intensity 0.3`，
以及 `--cam x,y,z --look 0,0,-1`（自由相机，用来测近平面裁剪/穿模）。

这个目标默认关闭，不影响正常构建，也不参与资源打包。

## 操作

| 操作 | 按键 |
| --- | --- |
| 设置面板（显示模式 / 灵敏度 / 抗锯齿 / 阴影） | ESC 开关 |
| 渲染选项（环境光 / 天空 / 色调映射 / 曝光） | 右上角 Render Options 面板 |
| 旋转视角 | 鼠标右键拖拽 |
| 缩放 | 滚轮 |
| FOV | Q / E 或面板滑条 |
| 环绕/自由模式 | F |
| 自由模式移动 | W / A / S / D |
| 场景切换 | 1 / 2 / 3 / 4 / 5 或面板下拉框 |
| 运行时加载模型 | Scene 面板的 `Model Library...`（详见「运行时加载模型」） |
| 全屏 / 窗口 快速切换 | F11 |
| 退出 | 设置面板里的 Exit，或窗口模式下关窗口 / Alt+F4 |

启动时会先显示一个圆角 logo 遮罩，场景加载完按设置里的显示模式进入画面。

### 显示模式与灵敏度

按 **ESC** 打开居中的设置浮层，可以改三件事：

- **显示模式**：`Fullscreen`（桌面全屏，铺满显示器但不切分辨率）、`Borderless`（无边框窗口，同样铺满）、`Window`（1200x720 居中的普通窗口）。
  注意 SDL3 的"全屏"默认就是桌面无边框全屏，所以前两种外观几乎一样，区别只在于窗口带不带 fullscreen 标记。
- **灵敏度**：鼠标环绕、滚轮缩放步长、自由相机移动速度、Q/E 调 FOV 的步长。
- 设置存在工作目录下的 `settings.ini`（单文件运行时即 `%LOCALAPPDATA%\EasyRenderer\assets\settings.ini`），下次启动沿用，也可以直接手改。

> 帧缓冲固定 1200x720，呈现时会拉伸铺满窗口。所以把窗口拉大是**放大**画面，不会更清晰。

### 抗锯齿（MSAA）

设置浮层里可以切 `Off / 2x / 4x`。实现在 `include/Buffer.h` 的 `MSAABuffer` 和 `include/Rasterizer.h`：

- 每个像素有 N 个子采样点（2x 用一条对角，4x 用 2x2 有序网格），**每个子采样点各有一套颜色和深度平面**。
  深度必须逐子采样点保存 —— 否则"近的三角形只盖住像素的一部分"就留不下来，MSAA 会退化成整像素开关。
- 光栅化时按子采样点做覆盖测试和深度测试（便宜），**片段着色器每个像素仍然只跑一次**（贵），
  然后把这一次着色结果写进所有通过测试的子采样点。这是 MSAA 比 SSAA 便宜的原因。
- 着色用的重心坐标取**被覆盖子采样点的质心**（centroid sampling），而不是固定用像素中心：
  像素中心有可能落在三角形外面，那样插值属性就是外推的，边缘会出现杂色。
- 呈现前做 resolve：把 N 个子采样点按 8 位通道平均。档位只有 2 和 4，用移位代替除法。
- `Off` 时刻意沿用原来"在整数像素位置取样"的行为，输出与加 MSAA 之前逐像素一致，方便做对比截图。

> 面板上的 `Frame: xx ms` 就是现成的性能数据：同一个场景切 `Off / 2x / 4x` 各看一次，就是"MSAA 开销"的实测曲线。
> 注意 MSAA 只抗几何边缘（以及互相遮挡处的锯齿），三角形内部的纹理走样要靠 mipmap 的 LOD，两者是互补的。


### 阴影（CPU 射线求交）

设置浮层里的 `Shadows` 一节可以开关、调射线数、半影宽度和投影光源数量；
常驻的 `Render Options` 面板里也有一个 `Shadows` 开关（和另外四个渲染开关放在一起），
两边绑的是同一个字段，随便在哪边切都一样。实现在 `include/BVH.h` 和 `include/Shader.h`：

- **光栅化 + CPU 光追阴影**：可见性不靠阴影贴图，而是从着色点朝光源发一条射线，
  在场景里做 any-hit 求交（命中即返回，不需要最近命中）。
- **BVH 建在模型空间**，不是世界空间。模型每帧都在自转（`angularSpeed`），
  世界空间的 BVH 就得每帧重建；建在模型空间后，只要把射线乘上模型矩阵的
  **仿射逆矩阵**变换进去即可，一次构建长期有效。见 `Matrix4::InverseAffine()`。
- 变换射线方向时**刻意不归一化**：这样参数 t 仍是世界空间的尺度，可以直接拿
  世界空间的距离当 `tMax` 用。
- 射线起点沿**几何法线**外移一点点（`kShadowOffset`）防自交。几何法线由三角形三个
  世界顶点的叉乘得到并统一翻向观察者 —— 不翻的话偏移会钻进模型内部，打到背面而自遮挡。
- **点光源的 tMax 是到光源的距离**，比光源更远的物体不挡光，否则会凭空多出阴影。
- **软阴影**：把光源当作有角半径的圆盘，在垂直于光方向的平面上按**黄金角螺旋**抖动
  方向（确定性、低差异，静态画面不会噪点乱跳）。射线数越多半影越平滑。
- 背对光源的片元直接跳过射线（`N·L <= 0`），省掉大约一半的射线。
- 阴影计算放在 SIMD 循环**之外**：那段有分支、循环和 BVH 遍历，塞进去会破坏
  多光源循环的向量化。先算好 `visibility[]` 数组，再让 SIMD 循环直接读取相乘。

> 成本是**按像素**算的，与 MSAA 档位无关 —— 4x MSAA 下着色仍然每像素一次，所以
> 阴影不会因为开抗锯齿而变贵 4 倍，两者正好互补。
> 场景 5（42 万面）是阴影的压力测试点，观察面板上的 `Frame: xx ms`。


### 近平面裁剪

相机推得太近时，三角形会跨过近平面：一部分在相机前方，一部分在背后。若直接做透视除法，
背后顶点的 `w <= 0`，会被除到屏幕另一侧，表现为整片模型翻面、闪烁或糊满屏幕。
`EasyRenderer::ClipNearPlane()` 在世界空间用 Sutherland–Hodgman 只裁近平面，
把跨平面的三角形切成三边或四边，再按扇形拆成 1～2 个三角形；
法线、切线、UV 一起插值，所以裁剪边缘不会出现纹理或光照断裂。

拆分出的第二个三角形通常很少，放进按线程分开的“溢出桶”（每线程一个 `std::vector`），
只在真的发生裁剪时占内存，不影响 42 万面场景的常驻开销。

### 色调映射与环境光

这两项解决的是“PBR 只靠直接光会发灰、金属没有环境反射会发黑”的问题：

- `Environment`（`include/Environment.h`）用天顶、地平线、地面三个颜色加一个太阳，
  拼出解析式的天空。同一个函数既用于片元着色（漫反射按法线取色、镜面按反射方向取色），
  也用于背景填充，所以背景里的天空和模型受到的间接光是同一套东西。
- 镜面反射按粗糙度往环境平均值混合，粗糙表面不会照出锐利的天空边缘。
- 片元最后统一走 `EncodeOutput()`：曝光 → ACES 色调映射 → Gamma。ACES 把高光平滑压回
  0～1，不再像直接 clamp 那样把金属高光切成死白。

右侧 `Render Options` 面板可以实时开关 `Environment` / `Sky` / `Tonemap (ACES)`，
并调 `Exposure` 与 `Env Intensity`。把 `Environment`、`Tonemap` 关掉，就是改动前的直接光画面，
方便做对比截图。

> 代价：1200×720、4× MSAA 下天空背景大约多 4～5 ms；填充是并行的，Gamma 编码改成查表，
> 不再逐像素调 `powf`。

## 场景

- 场景 1：firehydrant + diablo
- 场景 2：cerberus
- 场景 3：chest
- 场景 4：五只茶壶五种材质（marble / metal1 / granite / gold / azulejos，面板可切换）
- 场景 5：statue 高模（约 42 万三角形，压力测试）

场景由 `scenes/sceneN.txt` 描述，一行一个对象，分号分隔 `key=value`。以 `#` 开头是注释。

模型行：

```
mesh=...;albedo=...;normal=...;rough=...;metal=...;ao=...;x=..;y=..;z=..;rotx=..;roty=..;rotz=..;scale=..;speed=..
```

相机行（可省略，省略时沿用代码里的默认值 `target=0,0,0;dist=5;yaw=0;pitch=0;fov=60`）：

```
camera target=0,0,0;dist=5;yaw=0;pitch=0;fov=60
```

- `target`：环绕模式看向的点；`dist`：相机到目标的距离
- `yaw` / `pitch`：水平和俯仰角，单位是**度**
- `free=1` 切到自由相机，可再用 `pos=x,y,z` 给初始位置

光源行（可重复，最多 4 盏参与着色）：

```
light type=o;color=1,1,1
light type=p;pos=0,1.5,-2;color=1,0.9,0.7
```

- `type`：`f` 固定方向光 / `o` 环绕 / `c` 变色 / `p` 点光源
- `pos`：方向光的朝向或点光源的位置；`color`：RGB，0～1，用逗号分隔
- `radius` / `speed`：环绕半径与角速度（可选）

> 省略 `light` 行时，会自动补三盏默认灯（白色环绕主光、偏红变色补光、暖色点光源），
> 所以老的场景文件不改也能跑。

## 运行时加载模型

不用改代码、也不用重编译就能换模型。Scene 面板里点 **Model Library...** 打开模型库：

- 列表是扫描 `scenes/` 得到的模型文件（`.obj` / `.glb` / `.gltf`），按 `scenes/<组>/` 分好组；
  每行显示组名、找到的贴图数量、文件大小和文件名。双击某一行，或选中后点 `Load Selected` 就加载。
- `Maps` 列是自动匹配到的贴图数量（`5/5` = albedo / normal / rough / metal / ao 全都找到了）；
  glTF 的贴图在文件内部，这一列显示 `built-in`。
- 解析、解码贴图、建切线、建 BVH 全在后台线程做，面板上有进度条，加载期间窗口照常响应。
  加载完成会**新建一个场景**并自动切过去，原来的 scene1~5 不受影响。
- 相机按模型的包围盒自动取景，导进来的是 0.1 单位的茶壶还是上百单位的雕像都能一次看全。
- 每个动态加载的模型都常驻内存（贴图的 mip 链很占地方），连开几个高模要留意内存。

### 目录约定（OBJ）

```
scenes/<组>/meshes/<名>.obj             ← 网格
scenes/<组>/materials/<材质>/<材质>_albedo.png   ← 贴图（放 materials/ 下或再套一层子目录都行）
```

贴图按后缀自动识别，大小写不敏感：

| 用途 | 认的后缀 |
| --- | --- |
| 基础色 | `_albedo` / `_diffuse` / `_basecolor` / `_base_color` / `_color` |
| 法线 | `_normal` / `_nrm` |
| 粗糙度 | `_rough` / `_roughness` |
| 金属度 | `_metal` / `_metallic` |
| AO | `_ao` / `_occlusion` |

找不到成套贴图也能加载，只是会变成白模（粗糙度 0.5、金属度 0、无 AO）。中文目录名和中文文件名都支持。

这套命名约定只对 OBJ 生效。glTF 自带材质，把文件丢进 `scenes/` 任意位置就能被扫到。

### glTF 2.0

`.glb`（单文件二进制）和 `.gltf`（JSON + 外部/内嵌 buffer）都能直接加载。

- 几何：`POSITION` / `NORMAL` / `TEXCOORD_0`，索引或非索引，常见 `componentType` 都支持。
- 节点层级会递归烘焙成世界矩阵再乘到顶点上，所以带嵌套节点的模型位置是对的。
- 材质走 `pbrMetallicRoughness`：`baseColorTexture`、`metallicRoughnessTexture`、
  `normalTexture`、`occlusionTexture`，以及 `baseColorFactor` / `roughnessFactor` /
  `metallicFactor` 这些常数项（没贴图时用 factor 填 1×1 常数色）。
- **ORM 打包图按规范拆通道**：glTF 一张 `metallicRoughnessTexture` 里 G 是粗糙度、B 是金属度，
  AO 在 `occlusionTexture` 的 R。加载时会分别抽成三张灰度图，所以粗糙度和金属度不会是同一份数据。
- **多材质模型拆成多个 Model**：一个 glTF 里不同 primitive 用不同材质时（房间、机械这类），
  按材质拆开，各自带自己的五张贴图，放进同一个场景。

### 从任意位置加载

- 面板里的 `Load model file...` 调系统文件对话框，可以挑 `scenes/` 之外的 `.obj` / `.glb` / `.gltf`。
- 命令行直接指定：`EasyRenderer.exe D:\models\chest.obj` 或 `EasyRenderer.exe D:\models\helmet.glb`，
  启动后自动加载成一个场景。相对路径按敲命令时的目录解析，不受资源释放目录影响。

### 限制

- 只支持**静态模型**：没有 FBX、没有骨骼蒙皮和动画、不解析 OBJ 的 `mtllib`/`usemtl`（材质靠上面的命名约定）。
- glTF 的动画、蒙皮、morph target、稀疏 accessor 会被跳过；KTX2 / DDS 压缩贴图不支持（只认 PNG / JPEG）。
- 四边形和多边形面会按扇形自动三角化；索引越界或格式不对的面直接跳过，不会崩。
- 一个 `.obj` 就是一个模型，OBJ 内部按 `usemtl` 分组的多个材质不会被拆开（glTF 会拆）。

## 截图

截图放在 `docs/screenshots/`。

主界面：

![主界面](docs/screenshots/02_main_fullscreen.png)

场景：

| 场景 1 | 场景 2 | 场景 3 |
| --- | --- | --- |
| ![scene1](docs/screenshots/03_scene1.png) | ![scene2](docs/screenshots/04_scene2_cerberus.png) | ![scene3](docs/screenshots/05_scene3_chest.png) |

| 场景 4 多茶壶 | 场景 5 雕像 |
| --- | --- |
| ![scene4](docs/screenshots/20_five_teapot.png) | ![scene5](docs/screenshots/07_scene5_statue.png) |

犹他茶壶多材质（场景 4，可在面板里切换材质）：

| marble | metal | granite |
| --- | --- | --- |
| ![marble](docs/screenshots/21_marble.png) | ![metal](docs/screenshots/22_metal.png) | ![granite](docs/screenshots/23_granite.png) |

| gold | azulejos | lapis |
| --- | --- | --- |
| ![gold](docs/screenshots/24_gold.png) | ![azulejos](docs/screenshots/25_azulejos.png) | ![lapis](docs/screenshots/26_lapis.png) |

法线贴图对比：

| 开启 | 关闭 |
| --- | --- |
| ![normal on](docs/screenshots/08_normalmap_on.png) | ![normal off](docs/screenshots/09_normalmap_off.png) |

AO 对比：

| 开启 | 关闭 |
| --- | --- |
| ![ao on](docs/screenshots/10_ao_on.png) | ![ao off](docs/screenshots/11_ao_off.png) |

Gamma 对比：

| 开启 | 关闭 |
| --- | --- |
| ![gamma on](docs/screenshots/12_gamma_on.png) | ![gamma off](docs/screenshots/13_gamma_off.png) |

环境光 + 程序化天空（同一套渐变既画背景，也当间接光照用）：

| 开启 | 关闭 |
| --- | --- |
| ![env on](docs/screenshots/27_env_sky_on.png) | ![env off](docs/screenshots/28_env_sky_off.png) |

色调映射（下面这组把曝光抬到 1.8 来放大差异：关掉 ACES 后太阳糊成一团死白，高光也成片截断）：

| ACES | 关闭（只做 gamma） |
| --- | --- |
| ![tonemap on](docs/screenshots/29_tonemap_on.png) | ![tonemap off](docs/screenshots/30_tonemap_off.png) |

软阴影（BVH + 4 条阴影射线；截图用的是临时加的落地平面场景，只用来出图）：

| 开启 | 关闭 |
| --- | --- |
| ![shadow on](docs/screenshots/31_shadow_on.png) | ![shadow off](docs/screenshots/32_shadow_off.png) |

以上对比图都是 `render_shot.exe` 直接出的（`--no-env` / `--no-tonemap` / `--exposure` / `--no-shadows`），
不用手点面板。AO、Mipmap、FOV、自由相机和 FPS 面板的截图也在 `docs/screenshots/` 里。

## 目录结构

```
include/                 头文件，除 OBJLoader 和 stb_image 外基本是 header-only
src/                     入口 main.cpp、OBJLoader.cpp、stb_image.cpp
tools/                   asset_packer.cpp（构建期资源打包）、render_shot.cpp（离线截图）
scenes/                  OBJ 模型、贴图、场景配置 txt，按 `scenes/<组>/` 分文件夹（构建时内嵌进 exe）
resources/               应用图标、启动 logo、Windows 资源文件（构建时内嵌进 exe）
vendored/                SDL3 子模块、stb_image、Dear ImGui
docs/screenshots/        截图
```

主要模块：

| 文件 | 职责 |
| --- | --- |
| Engine.h | 初始化子系统，主循环编排 |
| AssetArchive.h | 首次运行释放内嵌资源、切换工作目录 |
| DisplayManager.h | SDL 窗口、纹理呈现、全屏、splash |
| InputManager.h | 输入事件转成高层意图 |
| SceneManager.h / Scene.h | 场景加载与切换 |
| ModelLibrary.h | 扫描 `scenes/` 下的 OBJ，按命名约定匹配配套贴图 |
| AsyncModelLoader.h | 在工作线程里加载模型，主线程接管成新场景 |
| PathUtil.h | UTF-8 路径转换与整文件读取（中文路径要用） |
| RenderManager.h | 渲染队列 |
| EasyRenderer.h | 顶点变换、近平面裁剪和分带光栅化 |
| Rasterizer.h | 三角形光栅化、深度测试、透视校正 |
| Shader.h | 各着色器，PBRShader 是主力 |
| Environment.h | 程序化天光：背景天空与间接光共用同一函数 |
| Gamma.h | 线性→sRGB（查表）、ACES 色调映射与曝光 |
| BVH.h | 射线求交 + BVH 加速结构 + 阴影场景（CPU 阴影射线用） |
| Settings.h | 显示模式 / 灵敏度 / 抗锯齿 / 阴影，读写 settings.ini |
| texture.h | 贴图加载、tiling、mipmap、采样 |
| Camera.h | 环绕/自由双模式相机 |

## 已知问题与后续方向

- 阶段 2 的每条屏幕条带仍要遍历全部 `FaceOutput`。42 万面、32 线程时这等于每帧
  扫 1.1 GB 中间数组，实测约 8.6 ms。下一步是按屏幕 y 把三角形分箱（binning），
  每条带只处理自己的桶；或先收集可见三角形的紧凑索引表（实测能降到 2.4 ms）
- 光栅器的边函数还是每像素重算，MSAA 4× 下每像素 12 次乘加。改成行首算一次、
  行内增量累加可以显著降低覆盖测试的算术量
- 阴影目前只让前 N 个光源投射（面板可调），全部光源都投射时开销会成倍上涨
- 阴影射线是在**切线空间之外**用世界坐标重算的，法线贴图造成的凹凸不会影响阴影
  轮廓（也就是不做"法线贴图自阴影"），这是刻意的取舍
- 没有逐像素的 mipmap 导数，LOD 按三角形估算，远处偶尔仍有轻微走样
- 环境光是解析式近似（渐变 + 太阳），不是真实 HDRI/IBL；室内或强遮挡场景的间接光会偏平
- ACES 与天空采样仍是逐像素调用，可以像 Gamma 那样改成查找表
- 多光源 SIMD 目前是 AoS 布局，光源数很多时可以改成 SoA
- 相机移动速度还没有按帧时间归一化
- 路径追踪尚未开始，适合作为后续工作（BVH 已经可以直接复用）

## 参考

- Angelo1211/SoftwareRenderer：https://github.com/Angelo1211/SoftwareRenderer
- LearnOpenGL：https://learnopengl.com/
- Scratchapixel：https://www.scratchapixel.com/
- Dear ImGui：https://github.com/ocornut/imgui
- stb_image：https://github.com/nothings/stb

模型和贴图来自 SoftwareRenderer 仓库以及网上下载。
