# 软件 CPU 渲染器的 Vulkan 双后端设计与规划

## 1. 背景

现有 EasyRenderer 是纯 CPU 软件光栅器，把 OpenGL 风格的渲染流程逐行展开为代码（顶点变换 → 裁剪 → 光栅化 → 片元着色 → 呈现），用于教学。它**沿用 GL 约定**（NDC z∈[-1,1]、纹理 v=0 底部、tile 布局），但**不符合 OpenGL 标准**：没有 GL API、GLSL、状态机，`DrawModel` 是立即模式。

本项目的目标不是再做一个“Vulkan 版教学渲染器”，而是：

> 用 Vulkan 语义组织一个可切换后端的 CPU 软件渲染器，并以真实 SPIR-V 为输入，演示现代渲染技术的数据驱动组织方式。

## 2. 三层区分（问题定位）

| 层 | 内容 | 定位 |
| --- | --- | --- |
| API 层 | GL → Vulkan / D3D12 / Metal / WebGPU | Vulkan 是现代显式 API 之一 |
| 管线架构层 | 命令缓冲、管线烘焙、描述符、显式同步、frame graph | 行业基础 |
| 渲染技术层 | deferred/forward+、clustered lighting、GPU-driven、bindless、meshlet、visibility buffer、光追、temporal | **现代渲染技术核心** |

结论：只做 Vulkan API 壳，仍然停留在基础层；必须叠加第 3 层才有“现代核心”的说服力。

## 3. 目标与非目标

**目标**

- RHI 抽象 + 两个软件后端（GL 风格 / Vulkan 语义），运行时可选择
- 真实 Vulkan 调用序列：Instance/Device/Queue/CommandBuffer/RenderPass/Pipeline/DescriptorSet/Submit
- 真实 SPIR-V：GLSL 经 glslang 编译，CPU 解析并执行
- 真实规则：z∈[0,1]、Y-down、top-left rule、显式 cull/depth/blend、barrier 语义
- 现代技术模拟：bindless、indirect draw、compute pass、visibility buffer/deferred
- 与现有输出做 A/B 对比

**非目标**

- 完整 Vulkan 规范 / CTS 合规 / ICD、外部 Vulkan 程序可加载
- GPU 性能调优（CPU 版显式同步只做语义与断言）
- 硬件 mesh shader、硬件光追（以 compute 软件光追模拟，明确标注）

## 4. 总体架构

```
Engine / Scene / Camera / Lights / ImGui      ← 不认识后端
                │
          RHI 抽象层（唯一渲染入口）
                │
   ┌────────────┴────────────┐
Backend A: SoftwareGL     Backend B: SoftwareVK
现有 EasyRenderer 适配     命令录制 + 管线 + 描述符 + SPIR-V
立即模式，直通执行           Queue 回放执行
```

- 中立资源描述：`Mesh`（顶点/面）、`TextureData`（RGBA+mip）、`Material`（五张贴图+参数）
- 后端各自把中立资源上传为自身资源；切换后端时销毁并重建
- 现有 `EasyRenderer` 原样保留为 Backend A，输出作为 baseline

## 5. 关键决策记录（ADR）

| 编号 | 决策 | 理由 |
| --- | --- | --- |
| D1 | RHI 采用 **Vulkan-first**（`BeginPass/BindPipeline/BindDescriptor/DrawIndexed/EndPass/Submit`） | 抽象若以简单 Draw 为基准，上层永远学不到显式语义 |
| D2 | Backend A 提供“直通”模式：录制即执行 | 不改变现有渲染顺序与并行策略，重构风险最小 |
| D3 | 新增独立 target，运行时可切换（启动参数 + ImGui 下拉） | 便于 A/B，不破坏现有构建 |
| D4 | **真 SPIR-V 从第一天开始** | 用户明确要求；避免后期重写着色器接口 |
| D5 | 不做 ICD / CTS，只定义“Vulkan 语义子集” | 驱动工程会吞掉全部时间，偏离渲染学习 |
| D6 | 保留现有 PBR/MSAA/阴影效果作为对比基准 | 可量化验收，防止“跑通即正确” |
| D7 | 加入 M6–M8 现代技术层 | 回答“现代渲染核心”问题 |
| D8 | 切换后端时重建后端资源，不做同帧双后端 | 复杂度花在无关处 |
| D9 | 维护“允许差异清单”（覆盖规则/采样点/裁剪空间） | 两后端不可能逐像素一致，需可解释差异 |
| D10 | BVH 阴影单列为扩展 pass | 不属于 Vulkan 光栅管线 |

## 6. 目录结构

```
include/rhi/              RHI 接口（无后端实现）
include/backend_gl/       现有 EasyRenderer 的 RHI 适配
include/backend_vk/       Vulkan 语义实现
  VkObject.h  VkCommand.h  VkQueue.h  VkPipeline.h
  VkDescriptor.h  VkRenderPass.h  VkSync.h  VkRaster.h
  Spirv/Module.h  Spirv/VM.h  VkRenderer.h
tools/render_shot.cpp     现有后台出图（Backend A）
tools/vk_shot.cpp         Vulkan 后端出图（Backend B）
docs/软件CPU-Vulkan双后端设计与规划.md
```

## 7. 里程碑

| 阶段 | 内容 | 验收 |
| --- | --- | --- |
| **R0** | RHI 子集定义；EasyRenderer 适配为 Backend A | 5 场景输出与重构前逐字节一致 |
| **R1** | 后端选择（命令行/ImGui）、资源重建、状态显示 | 切换后画面/FPS 正常，无泄漏 |
| M0 | SPIR-V 解析/反汇编工具 | 能 dump 真实 `.spv` |
| M1 | 最小 Vulkan 三角形（对象/命令/管线/渲染） | 两后端同尺寸三角形对比 |
| M2 | z∈[0,1]、Y-down、top-left rule、完整裁剪 | scene1 差异可解释 |
| M3 | 描述符、sampler、std140/std430 | 贴图模型两后端对比 |
| M4 | PBR 的 SPIR-V 化（控制流 + GLSL.std.450） | 与 Backend A 的 PBR 对比 |
| M5 | 并行录制、barrier/fence 断言 | 多线程录制逐字节一致 |
| M6 | bindless + indirect draw | 一次 indirect 画完场景 |
| M7 | compute（clustered/tile binning） | compute 产物被光栅 pass 消费 |
| M8 | visibility buffer / deferred | 与 forward 对比 |
| M9 | 测量与报告 | 命令数/回放/解释器开销/热力图 |

## 8. SPIR-V 策略

1. 解析：Shader 模块、Logical addressing、SPIR-V 1.0+，严格校验 word count
2. 类型：Float/Int/Vector/Matrix/Pointer/Struct/Image/Sampler/SampledImage，列主序
3. 执行：寄存器式解释器 + 函数调用栈；interface 按 Location/DescriptorSet/Binding 绑定
4. 指令白名单逐阶段扩大；未实现指令明确报错，不静默
5. `.glsl` 与 `.spv` 均入库；构建期不强依赖 glslang
6. 隐式 LOD 需要 CPU 端手动求导；M3 先用显式 LOD

## 9. 验收与对比

- `render_shot` 与 `vk_shot` 共用场景、相机、分辨率、MSAA 档位
- 指标：逐像素最大通道差、超阈值像素占比、16×16 分块差异热力图、关键材质区域对比
- 两后端差异必须能归因到 D9 清单中的某一项

## 10. 风险与预案

| 风险 | 预案 |
| --- | --- |
| RHI 过度设计 | 只抽象上层真正用到的子集 |
| SPIR-V 工期失控 | 严格白名单 + 每阶段最小 shader |
| std140/std430 错位 | 手算偏移做单元测试 |
| 完整视锥裁剪量大 | 先 guard band + 近远平面 |
| 双后端行为漂移 | R0/M2/M4 守住逐字节或可解释差异 |
| 性能下降 | 明确非目标；把开销做成测量项 |

## 11. 待定事项

- 是否在后期增加真实 GPU 的 Vulkan 最小对照
- 文档是否拆分为“设计”与“学习笔记”两份
- M6–M8 的优先级（若时间收缩，先保留 M6）

## 12. 项目意义与边界

项目的意义不在“跑得更快”，而在把渲染管线的黑盒变成可单步、可断言、可对照的白盒：

- **学习**：顶点变换、近平面裁剪、透视校正、top-left 覆盖规则、MSAA 的覆盖/深度/着色顺序、PBR 各 term、mip LOD、阴影可见度，全部可在 CPU 端单步观察。
- **架构**：RHI + 双后端训练“渲染什么”和“怎么提交”的分离；显式资源生命周期、管线烘焙、描述符、同步屏障、frame graph 的动机都能被亲手验证。
- **工程**：中间数组复用、结构压紧、逐字节 A/B 验证，形成可复现的性能工程样本，而不是“优化后变快了”的口头结论。
- **现实用途**：黄金参考实现（验证驱动/编译器输出）、无 GPU 环境的 CI 回归、离线预览、确定性渲染；Mesa lavapipe 正是 CPU 上的 Vulkan 驱动。
- **能力叙事**：对毕设/求职，这套项目能支撑“从原理到架构”的完整叙述，而不只是“会调 API”。

边界：

- 不提升 GPU 性能调优能力（带宽、occupancy、warp 只能在真实 GPU 上练）。
- 不做 ICD/CTS，不能声称 Vulkan 合规，只能称“Vulkan 语义子集”。
- 若仅把 `DrawModel` 换成 `vkCmdDraw`，而不做 M6–M8，仍停留在基础层。