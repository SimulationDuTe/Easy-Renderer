# EasyRenderer 性能基准测试工具

论文第 6 章的全部性能数据都由这里的程序产生。它不属于渲染器本体，而是一套“测量工具”：
**不创建窗口，直接调用渲染器最核心的三个接口**，从而把窗口呈现、垂直同步与 ImGui 绘制的影响排除掉。

```
Engine::Run()（主程序）                      bench.exe（基准程序）
  InputManager::Poll                          scene.UpDate()
  scene->UpDate()                             renderer.BeginFrame(camera, lights, w, h)
  renderer.BeginFrame(...)      <— 同一个 —>  renderer.IsVisible(model)
  renderer.IsVisible(model)     <— 同一个 —>  renderer.DrawModel(model, w, h, fmt)
  renderer.DrawModel(...)       <— 同一个 —>
  display.Present(...)          （基准程序不做这一步）
  ImGui 面板                    （基准程序不做这一步）
```

渲染路径逐行相同，只有“怎么把画面显示出去”被去掉了，所以测到的就是渲染核心的真实开销。

---

## 一、目录结构

| 文件 | 作用 |
| --- | --- |
| `bench.cpp` | 基准程序源码（约 150 行，核心只有三句调用 + `std::chrono` 计时） |
| `sizeof_test.cpp` | 打印 `FaceOutput` 中间数组的实测尺寸，用于论文 6.3.2 节的内存流量估算 |
| `prepare_nosimd.py` | 生成 SIMD 对照头文件（复制 `include/` 并删掉唯一那行 `#pragma omp simd`） |
| `build.bat` | 一键构建三个 exe |
| `run_suite.ps1` | 完整测试套件（A~F 六组，每项重复 N 次取最小值） |
| `run_ab.ps1` | 交错复测（每轮跑完全部配置，消除机器热漂移） |
| `scenes/multi.txt` | 基准场景 A：与项目场景 4 相同，84 059 个三角形 |
| `scenes/scene50k.txt` | 基准场景 B：五万三角形量级，50 629 个三角形 |
| `.nosimd/`、`obj_*/` | 构建产物（可随时删除，重新构建会自动生成） |

---

## 二、三步使用

### 第 1 步：构建

```bat
cd /d F:\CodingFolder\MySoftwareRenderer
thesis\benchmark\build.bat
```

> 仓库里**不存放** `bench.exe` / `bench_nosimd.exe` / `sizeof_test.exe`（它们是构建产物，已被 `.gitignore` 忽略）。
> 克隆或清理之后，请先运行 `build.bat` 生成，约 30 秒。

前提：已装 Visual Studio 2022，且**主工程构建过一次**（需要 `build\vendored\SDL\Release\SDL3-static.lib`）。
若主工程还没构建：

```bat
cmake -S . -B build
cmake --build build --config Release
```

### 第 2 步：跑一个场景看看

**必须在仓库根目录执行**，因为场景配置里的模型路径是相对仓库根目录写的。

```bat
cd /d F:\CodingFolder\MySoftwareRenderer
thesis\benchmark\bench.exe --scene scenes\scene2.txt --frames 30 --threads 32
```

输出示例：

```
RESULT scene=scenes/scene2.txt models=1 tris=33541 w=1200 h=720 threads=32 frames=30 avgMs=20.26 fps=49.36 mtris=1.66 mip=1 normal=1 ao=1 gamma=1
```

| 字段 | 含义 |
| --- | --- |
| `models` / `tris` | 模型数 / 三角形总数（由 OBJ 的 `f` 行统计） |
| `threads` | 实际生效的 OpenMP 线程数 |
| `frames` | 参与计时的帧数（另有 2 帧预热不计入） |
| `avgMs` | 平均单帧耗时 |
| `fps` | `1000 / avgMs` |
| `mtris` | 三角形吞吐，百万个/秒 |
| `mip normal ao gamma` | 四个渲染开关的当前状态 |

### 第 3 步：跑完整套件

```powershell
cd F:\CodingFolder\MySoftwareRenderer
& thesis\benchmark\run_suite.ps1 -Repeat 5 -Out thesis\benchmark\results.txt
```

`run_ab.ps1` 是 A/B 对比专用（特点见下文“为什么要交错复测”），结果会自动写到带时间戳的文件：

```powershell
& thesis\benchmark\run_ab.ps1
```

---

## 三、命令行参数

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `--scene <路径>` | `scenes/scene1.txt` | 场景配置文件（相对仓库根目录） |
| `--w` / `--h` | 1200 / 720 | 渲染分辨率 |
| `--frames` | 20 | 计时帧数 |
| `--warmup` | 2 | 预热帧数（不计入统计） |
| `--threads` | 0 | OpenMP 线程数，0 = 全部核心 |
| `--mip` | 1 | 是否启用 mipmap（0 = 关闭） |
| `--normal` | 1 | 是否启用法线贴图 |
| `--ao` | 1 | 是否启用环境光遮蔽 |
| `--gamma` | 1 | 是否启用 Gamma 校正 |

场景文件格式与项目一致，一行一个模型：

```
mesh=...;albedo=...;normal=...;rough=...;metal=...;ao=...;x=..;y=..;z=..;rotx=..;scale=..;speed=..
```

---

## 四、测量方法里的三个关键设计（答辩会被问到）

**1. 为什么不直接用界面上的 FPS？**
界面帧率里混了纹理上传（`SDL_LockTexture` + 逐行 `memcpy`）、`SDL_RenderPresent` 和 ImGui 绘制；
更重要的是界面上无法精确设定线程数。基准程序把这三项都去掉，只留渲染核心。

**2. 为什么重复多次取最小值，而不是取平均值？**
测量环境里的干扰（后台进程、CPU 降频、大小核迁移）是**单向**的——只会让某一次变慢，不会让某一次变快。
所以最小值比平均值更接近真实能力。所有原始值都保留在结果的 `runs=` 字段里，可以自己核对离散程度。

**3. 为什么要“交错复测”？**
如果按“1 线程跑 5 次 → 2 线程跑 5 次 → 4 线程跑 5 次……”的顺序测，机器会越跑越热，
后面的配置天然吃亏，得到的加速比会被系统性低估。
`run_ab.ps1` 改成“每一轮把全部配置各跑一次”，漂移对每个配置的影响就均等了。

---

## 五、SIMD 对照是怎么做到只改一个变量的

`build.bat` 会生成两个只差一行代码的可执行文件：

| 可执行文件 | 差异 |
| --- | --- |
| `bench.exe` | 正常编译，`/openmp:experimental`，保留 `#pragma omp simd` |
| `bench_nosimd.exe` | 头文件优先取 `.nosimd\include`，其中 `Shader.h` 的那行 `#pragma omp simd` 被删掉 |

编译选项、优化等级、源码完全一致，唯一差异就是“有没有显式要求向量化”。
`prepare_nosimd.py` 每次构建都会重新生成对照头文件，并打印被移除的指令条数（应为 1）。

---

## 六、论文数据与命令的对应关系

| 论文位置 | 数据来源 |
| --- | --- |
| 表 6-10 各场景帧率 | `run_suite.ps1` 的 A1~A6 |
| 表 6-11 / 6-12 线程扩展性 | `run_ab.ps1` 的 B1~B32、C1~C32 |
| 表 6-13 SIMD 对照 | `run_ab.ps1` 的 D1~D4（或 `run_suite.ps1` 的 D1~D6） |
| 表 6-14 渲染特性开销 | `run_ab.ps1` 的 A 组（E0~E4） |
| 表 6-15 分辨率影响 | `run_suite.ps1` 的 F1~F4 |
| 6.3.2 节内存流量估算 | `sizeof_test.exe` |

结果记录见仓库根目录 `thesis/benchmark_results.txt`（历史实测值）。

---

## 七、常见问题

**Q：`bench.exe` 报 `LOAD_FAIL`？**
A：多半是工作目录不对。场景文件里的路径是相对仓库根目录的，请 `cd` 到 `F:\CodingFolder\MySoftwareRenderer` 再运行。

**Q：`build.bat` 报 `找不到 vcvars64.bat`？**
A：用记事本打开 `build.bat`，把 `set "VCVARS=..."` 那一行手动改成本机 `vcvars64.bat` 的真实路径。

**Q：`build.bat` 报 `缺少 SDL3-static.lib`？**
A：主工程还没构建过。先执行 `cmake -S . -B build` 与 `cmake --build build --config Release`。

**Q：PowerShell 说脚本无法加载、中文乱码？**
A：两个 `.ps1` 必须保存为 **UTF-8 带 BOM**。如果被编辑器改成了无 BOM，用记事本“另存为 → 编码选 UTF-8”即可。

**Q：同一个配置跑两次结果差很多？**
A：正常。笔记本平台的动态频率与大小核调度会让同一配置的重复测量出现 5%~30% 的波动，
这也是论文里坚持“同批测量、交错顺序、取最小值”的原因。
