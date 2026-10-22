#pragma once

#include <atomic>
#include <string>
#include <thread>

#include "DisplayManager.h"
#include "InputManager.h"
#include "SceneManager.h"
#include "RenderManager.h"
#include "Settings.h"
#include "LoadProgress.h"

#include "imgui.h"

// 应用外壳：初始化各子系统 + 主循环，只做编排。
class Engine
{
public:

    //初始化子系统
    bool StartUp(int W = 1200, int H = 720)
    {
        // 初始化顺序很重要，有依赖关系：
        // 先有窗口，渲染器才能按窗口尺寸创建缓冲

        //启动显示：创建窗口、渲染器、纹理
        if (!display.StartUp(W, H)) return false;

        // 先读用户设置：显示模式和 MSAA 档位都必须赶在创建缓冲之前确定
        // （工作目录此时已经是资源缓存目录，settings.ini 就在那里）
        settings.Load();

        //启动渲染管理器：按窗口尺寸创建多重采样的颜色/深度平面
        if (!renderManager.StartUp(display.Width(), display.Height(), settings.msaaSamples)) return false;

        // 阴影参数直接写进着色器（面板里改的也是这几个字段）
        ApplyShadowSettings();

        // 立刻应用显示模式。放在加载之前有两个好处：
        //   1. 开屏遮罩直接就以正确模式显示，不会再"切一下"
        //   2. 避开"加载刚结束、窗口还被系统视为挂起时切全屏"这个坑
        display.SetDisplayMode((int)settings.displayMode);

        // 场景加载（OBJ 解析 + 贴图解码 + mipmap）可能要几十秒。
        // 如果放在主线程，这段时间里没有一个 Windows 消息被处理，
        // 系统超过约 5 秒就会把窗口标成"未响应"（并顺带让后面的全屏切换失效）。
        // 所以放到工作线程，主线程继续泵消息 + 重画开屏遮罩。
        //
        // 线程安全前提（已核对）：加载线程只碰 SceneManager / OBJ / 贴图，
        // 这条路径上没有任何 SDL 调用；主线程只碰 SDL / ImGui。两边没有共享数据。
        struct SceneSpec { const char* name; const char* file; };
        static const SceneSpec kScenes[] =
        {
            { "main",     "scenes/scene1.txt" },
            { "cerberus", "scenes/scene2.txt" },
            { "chest",    "scenes/scene3.txt" },
            { "multiple", "scenes/scene4.txt" },
            { "statue",   "scenes/scene5.txt" },
        };
        const int sceneCount = (int)(sizeof(kScenes) / sizeof(kScenes[0]));

        // 前置扫描：把会被加载的资源的计权体积加起来，作为进度条的分母。
        // 只是一次目录遍历，几毫秒，但能让进度条按"真实的加载量"推进，
        // 而不是按"第几个场景"跳 5 档（场景 5 是单个 42 万面的模型，
        // 按场景数算的话会卡在 80% 十几秒）。
        LoadProgress::Reset(LoadProgress::EstimateTotalWork("scenes"));

        std::atomic<int> loaded{ 0 };
        std::atomic<bool> failed{ false };

        std::thread worker([&]
        {
            for (int i = 0; i < sceneCount; ++i)
            {
                LoadProgress::SetLabel("scene " + std::to_string(i + 1) + "/" +
                    std::to_string(sceneCount) + "  " + kScenes[i].name);

                if (sceneManager.AddScene(kScenes[i].name, kScenes[i].file) == (size_t)-1)
                {
                    failed = true;
                    return;
                }
                loaded = i + 1;
            }

            // 前置扫描是保守估计（会把 gun_mesh.obj、只在材质下拉框里用到的
            // lapis 贴图也算进去），所以最后差一点点，这里直接收尾到 100%
            LoadProgress::Finish();
        });

        // 等待期间保持窗口活着：每帧泵一次消息队列并重画开屏遮罩
        while (loaded.load() < sceneCount && !failed.load())
        {
            if (display.PumpEvents()) quitEarly = true;

            const float progress = LoadProgress::Indeterminate() ? -1.0f : LoadProgress::Fraction();
            const std::string label = LoadProgress::GetLabel();
            display.ShowSplash(progress, label.c_str());
            SDL_Delay(16);   // 别把 CPU 全占了，加载线程还要用
        }
        worker.join();

        if (failed.load()) return false;

        // 收尾帧：让进度条真正走到 100% 再进画面。
        // 主循环是在 loaded 到达场景数时就退出的，不等 worker 的 Finish()，
        // 不收这一帧的话进度条会停在 95% 左右直接消失。
        display.ShowSplash(1.0f, "ready");

        return true;
    }

    // 主循环
    // 每个循环 = 一帧
    void Run()
    {
        if (quitEarly) return;   // 加载期间用户就要求退出了

        // 加载可能花了几十秒，不重置的话首帧会被算成一个巨大的 delta
        lastTicks = SDL_GetTicks();

        while (true)
        {
            //处理本帧所有 SDL 事件，翻译成高层输入意图
            InputState s = input.Poll(settings);

            // 收到窗口关闭等退出请求，直接跳出主循环
            if (s.quit) break;

            // 2. 数字键 1-9 → 场景切换
            if (s.switchSceneIndex > 0)
            {
                size_t index = (size_t)(s.switchSceneIndex - 1);

                if (index >= sceneManager.GetSceneCount())
                    printf("No scene at index %d\n", s.switchSceneIndex);
                else
                    sceneManager.SwitchToIndex(index);
            }

            //取出当前场景，没有场景就没法继续，直接退出
            Scene* scene = sceneManager.GetCurrent();
            if (!scene) break;

            // 4. 把输入意图应用到当前场景的相机上
            // ESC：开关设置浮层（不再直接退出程序）
            if (s.toggleSettings) showSettings = !showSettings;

            // F11：在全屏与窗口之间快速切换，并记住选择
            if (s.toggleFullscreen)
            {
                settings.displayMode = (settings.displayMode == DisplayMode::Fullscreen)
                    ? DisplayMode::Windowed : DisplayMode::Fullscreen;
                display.SetDisplayMode((int)settings.displayMode);
                settings.Save();
            }

            // 按 F 切换环绕/自由模式
            if (s.toggleFreeMode) scene->camera.ToggleFreeMode();

            scene->camera.Orbit(s.orbitYaw, s.orbitPitch);
            scene->camera.Zoom(s.zoomFactor);
            scene->camera.AddFov(s.fovDelta);

            // 自由模式移动（环绕模式下 Move 内部直接忽略），速度来自设置
            const float moveSpeed = settings.moveSpeed;
            scene->camera.Move(s.moveForward * moveSpeed, s.moveRight * moveSpeed, 0.0f);


            //更新场景逻辑（动画,变换等）→ 渲染到帧缓冲 → 呈现到窗口
            scene->UpDate();
            renderManager.Render(*scene,
                display.Width(),
                display.Height(),
                display.PixelFormat());

            // 计算帧时间 / FPS
            Uint64 now = SDL_GetTicks();
            unsigned int deltaMs = (unsigned int)(now - lastTicks);
            lastTicks = now;
            float fps = (deltaMs > 0) ? 1000.0f / (float)deltaMs : 0.0f;

            // 构建 UI（NewFrame 必须在任何 ImGui 控件之前）
            display.NewFrame();

            // 面板统一靠左，把中间留给模型
            const float panelX = 8.0f;
            bool quitRequested = false;   // UI 里的 Exit 按钮会置 true

            // ================= 1. 统计窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 8), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 60), ImGuiCond_Always);
            if (ImGui::Begin("Stats", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                ImGui::Text("FPS: %.1f", fps);
                ImGui::Text("Frame: %.1f ms", (float)deltaMs);
                if (ImGui::Button("Settings (ESC)")) showSettings = true;
                if (ImGui::Button("Exit")) quitRequested = true;
            }
            ImGui::End();

            // ================= 2. 场景窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 76), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 140), ImGuiCond_Always);
            if (ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                std::vector<std::string> sceneNames = sceneManager.GetSceneNames();
                int currentScene = (int)sceneManager.GetCurrentIndex();
                if (ImGui::BeginCombo("Scene", sceneManager.GetSceneName(currentScene).c_str()))
                {
                    for (int i = 0; i < (int)sceneNames.size(); ++i)
                    {
                        bool selected = (i == currentScene);
                        if (ImGui::Selectable(sceneNames[i].c_str(), selected))
                        {
                            sceneManager.SwitchToIndex((size_t)i);
                            scene = sceneManager.GetCurrent();
                        }
                        if (selected) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                // 犹他茶壶材质切换：对当前场景所有模型生效（在场景 4 使用）
                static const char* const materialNames[] = { "marble", "metal1", "granite", "gold", "azulejos", "lapis" };
                static const char* const materialFolders[] = {
                    "scenes/teapotMultiMaterial/materials/marble/marble",
                    "scenes/teapotMultiMaterial/materials/metal1/metal1",
                    "scenes/teapotMultiMaterial/materials/granite/granite",
                    "scenes/teapotMultiMaterial/materials/gold/gold",
                    "scenes/teapotMultiMaterial/materials/azulejos/azulejos",
                    "scenes/teapotMultiMaterial/materials/lapis/lapis",
                };
                static int materialIndex = 0;
                if (ImGui::Combo("Teapot Material", &materialIndex, materialNames, 6))
                {
                    if (scene)
                        for (auto& m : scene->models)
                            m.LoadMaterial(materialFolders[materialIndex]);
                }
            }
            ImGui::End();

            // ================= 3. 相机窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 174), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 110), ImGuiCond_Always);
            if (ImGui::Begin("Camera", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                if (scene)
                {
                    float fov = scene->camera.GetFov();
                    if (ImGui::SliderFloat("FOV", &fov, 10.0f, 120.0f))
                        scene->camera.SetFov(fov);
                    ImGui::Text("Mode: %s", scene->camera.IsFreeMode() ? "Free (WASD)" : "Orbit");
                }
            }
            ImGui::End();

            // ================= 4. 光照窗口（全部直接显示，不用展开） =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 292), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 260), ImGuiCond_Always);
            if (ImGui::Begin("Lights", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                if (scene)
                {
                    for (size_t i = 0; i < scene->lights.size(); ++i)
                    {
                        BaseLight& L = scene->lights[i];
                        ImGui::PushID((int)i);   // 让每个光源的控件 ID 互不相同
                        ImGui::Text("Light %d (type %c)", (int)i, L.type);
                        ImGui::SliderFloat3("Direction", &L.position.x, -1.0f, 1.0f);
                        ImGui::ColorEdit3("Color", &L.color.x);
                        ImGui::Separator();
                        ImGui::PopID();
                    }
                }
            }
            ImGui::End();

            // ================= 5. 渲染选项窗口（右侧，给左侧腾出空间） =================
            PBRShader& pbr = renderManager.GetShader();
            const float rightX = ImGui::GetIO().DisplaySize.x - 308.0f;
            ImGui::SetNextWindowPos(ImVec2(rightX, 8), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_Always);
            if (ImGui::Begin("Render Options", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                ImGui::Checkbox("Normal Map", &pbr.enableNormalMap);
                ImGui::Checkbox("AO", &pbr.enableAO);
                ImGui::Checkbox("Gamma", &pbr.enableGamma);
                ImGui::Checkbox("Mipmap", &pbr.enableMipmap);

                ImGui::Separator();
                ImGui::Text("Post & Environment");
                ImGui::Checkbox("Environment", &pbr.enableEnv);
                ImGui::Checkbox("Sky", &pbr.enableSky);
                ImGui::Checkbox("Tonemap (ACES)", &pbr.enableTonemap);
                ImGui::SliderFloat("Exposure", &pbr.exposure, 0.2f, 3.0f, "%.2f");
                ImGui::SliderFloat("Env Intensity", &pbr.env.intensity, 0.0f, 3.0f, "%.2f");

                // 阴影比上面几个重得多，所以这里顺带把开关记进 settings.ini，
                // 下次启动保持（ESC 浮层里也有同一个开关，两边绑的是同一个字段）
                ImGui::Separator();
                if (ImGui::Checkbox("Shadows", &pbr.shadowEnabled))
                {
                    settings.shadowsEnabled = pbr.shadowEnabled;
                    settings.Save();
                }
            }
            ImGui::End();

            // ================= 6. 设置浮层（ESC 开关） =================
            // 左侧栏已被 5 个面板占满，所以做成居中的浮层
            if (showSettings)
            {
                const ImVec2 screen = ImGui::GetIO().DisplaySize;
                ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.5f),
                                        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
                ImGui::SetNextWindowSize(ImVec2(400, 0), ImGuiCond_Always);

                if (ImGui::Begin("Settings", nullptr,
                        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                        ImGuiWindowFlags_NoMove))
                {
                    ImGui::Text("Display");
                    int mode = (int)settings.displayMode;
                    bool modeChanged = false;
                    modeChanged |= ImGui::RadioButton("Fullscreen", &mode, 0);
                    modeChanged |= ImGui::RadioButton("Borderless", &mode, 1);
                    modeChanged |= ImGui::RadioButton("Window", &mode, 2);
                    if (modeChanged)
                    {
                        settings.displayMode = (DisplayMode)mode;
                        display.SetDisplayMode(mode);
                        settings.Save();
                    }
                    ImGui::TextDisabled("F11 quick-toggles Fullscreen / Window");

                    ImGui::Separator();
                    ImGui::Text("Sensitivity");
                    ImGui::SliderFloat("Orbit Mouse", &settings.orbitSensitivity, 0.001f, 0.02f, "%.4f");
                    if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();
                    ImGui::SliderFloat("Zoom Step", &settings.zoomStep, 0.02f, 0.30f, "%.2f");
                    if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();
                    ImGui::SliderFloat("Move Speed", &settings.moveSpeed, 0.01f, 0.50f, "%.2f");
                    if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();
                    ImGui::SliderFloat("FOV Step", &settings.fovStep, 0.2f, 5.0f, "%.1f");
                    if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();

                    ImGui::Separator();
                    ImGui::Text("Anti-aliasing (MSAA)");
                    int aa = settings.msaaSamples;
                    bool aaChanged = false;
                    aaChanged |= ImGui::RadioButton("Off", &aa, 1);
                    ImGui::SameLine();
                    aaChanged |= ImGui::RadioButton("2x", &aa, 2);
                    ImGui::SameLine();
                    aaChanged |= ImGui::RadioButton("4x", &aa, 4);
                    if (aaChanged)
                    {
                        settings.msaaSamples = aa;
                        renderManager.SetSampleCount(aa);
                        settings.Save();
                    }
                    ImGui::TextDisabled("N sub-samples per pixel; shading still runs once");
                    ImGui::Text("Sampling %d x %d @ %dx",
                        display.Width(), display.Height(), renderManager.SampleCount());

                    ImGui::Separator();
                    ImGui::Text("Shadows (CPU ray-traced)");
                    PBRShader& pbr = renderManager.GetShader();
                    if (ImGui::Checkbox("Enabled", &pbr.shadowEnabled))
                    {
                        settings.shadowsEnabled = pbr.shadowEnabled;
                        settings.Save();
                    }
                    if (pbr.shadowEnabled)
                    {
                        if (ImGui::SliderInt("Rays / pixel", &pbr.shadowSamples, 1, 16))
                            settings.shadowSamples = pbr.shadowSamples;
                        if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();

                        if (ImGui::SliderFloat("Softness", &pbr.shadowSoftness, 0.0f, 0.15f, "%.3f"))
                            settings.shadowSoftness = pbr.shadowSoftness;
                        if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();

                        if (ImGui::SliderInt("Shadow lights", &pbr.shadowMaxLights, 1, 4))
                            settings.shadowMaxLights = pbr.shadowMaxLights;
                        if (ImGui::IsItemDeactivatedAfterEdit()) settings.Save();

                        ImGui::TextDisabled("1 ray = hard shadow; softness is the light's angular radius");
                    }

                    ImGui::Separator();
                    if (ImGui::Button("Resume (ESC)", ImVec2(170, 0)))
                    {
                        showSettings = false;
                        settings.Save();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Exit", ImVec2(90, 0))) quitRequested = true;
                }
                ImGui::End();
            }

            if (quitRequested) break;

            // UI 可能切换了场景，重新取一次，保证渲染的是最新场景
            scene = sceneManager.GetCurrent();

            display.Present(renderManager.GetFramebuffer());
        }
    }


private:

    // 把 settings 里的阴影参数同步到着色器（面板改的也是这几个字段）
    void ApplyShadowSettings()
    {
        PBRShader& pbr = renderManager.GetShader();
        pbr.shadowEnabled   = settings.shadowsEnabled;
        pbr.shadowSamples   = settings.shadowSamples;
        pbr.shadowSoftness  = settings.shadowSoftness;
        pbr.shadowMaxLights = settings.shadowMaxLights;
    }

    DisplayManager display;
    InputManager input;
    SceneManager sceneManager;
    RenderManager renderManager;

    Settings settings;                   // 显示模式 + 灵敏度，存 settings.ini
    bool showSettings = false;           // 设置浮层是否打开（ESC 开关）

    Uint64 lastTicks = SDL_GetTicks();   // 上一帧时间戳（FPS 用）
    bool quitEarly = false;              // 加载期间是否收到过退出请求
};



