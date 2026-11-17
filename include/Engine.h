#pragma once

#include <atomic>
#include <cctype>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL_dialog.h>

#include "DisplayManager.h"
#include "InputManager.h"
#include "SceneManager.h"
#include "RenderManager.h"
#include "Settings.h"
#include "LoadProgress.h"
#include "ModelLibrary.h"
#include "AsyncModelLoader.h"

#include "imgui.h"

// 应用外壳：初始化各子系统 + 主循环，只做编排。
class Engine
{
public:

    //初始化子系统
    //startupModel 非空时，加载完成后立刻把这个模型加载成一个场景（命令行参数用）
    bool StartUp(int W = 1200, int H = 720, const std::string& startupModel = std::string())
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

        // 模型库只在启动时扫一次目录（只读元数据，几十毫秒）。
        // 之后面板上有 Refresh，往 scenes/ 里加了新文件夹不用重启程序。
        RescanLibrary();

        // 命令行直接指定模型：跳过 UI，启动后马上开始后台加载
        if (!startupModel.empty())
        {
            const ModelLibrary::MaterialSet materials = ModelLibrary::FindMaterials(startupModel);
            modelLoader.Start(ModelLibrary::DisplayName(startupModel), startupModel, materials);
            loadMessage = "正在加载 " + ModelLibrary::DisplayName(startupModel) + " ...";
            loadMessageIsError = false;
        }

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

            // ===== 运行时动态加载 =====
            // 先收文件对话框的选择，再看后台线程有没有把模型建好。
            // 两件事都只碰主线程的数据（SceneManager / ImGui），加载本身在工作线程。
            PollModelDialog();
            {
                Scene loadedScene;
                std::string loadedName, loadError;
                const AsyncModelLoader::Event ev = modelLoader.Update(loadedScene, loadedName, loadError);

                if (ev == AsyncModelLoader::Event::Loaded)
                {
                    // 每个动态加载的模型单独成一个场景，不破坏原来的 scene1~5，
                    // 也不会把已加载场景的渲染色/相机搞乱。
                    const size_t index = sceneManager.AddScene(std::move(loadedScene), loadedName);
                    sceneManager.SwitchToIndex(index);
                    scene = sceneManager.GetCurrent();

                    size_t triangles = 0;
                    if (!scene->models.empty()) triangles = scene->models[0].mesh.Faces.size();
                    loadMessage = "已加载 " + loadedName + "（" + std::to_string(triangles) + " 面）";
                    loadMessageIsError = false;
                }
                else if (ev == AsyncModelLoader::Event::Failed)
                {
                    loadMessage = "加载失败：" + loadError;
                    loadMessageIsError = true;
                }
            }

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
            ImGui::SetNextWindowSize(ImVec2(300, 108), ImGuiCond_Always);
            if (ImGui::Begin("Stats", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                ImGui::Text("FPS: %.1f", fps);
                ImGui::Text("Frame: %.1f ms", (float)deltaMs);
                if (ImGui::Button("Settings (ESC)", ImVec2(150, 0))) showSettings = true;
                ImGui::SameLine();
                if (ImGui::Button("Exit", ImVec2(100, 0))) quitRequested = true;
            }
            ImGui::End();

            // ================= 2. 场景窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 124), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 130), ImGuiCond_Always);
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
                ImGui::SetNextItemWidth(150.0f);
                if (ImGui::Combo("Material", &materialIndex, materialNames, 6))
                {
                    if (scene)
                        for (auto& m : scene->models)
                            m.LoadMaterial(materialFolders[materialIndex]);
                }

                // 运行时动态加载的入口：扫描 scenes/ 选模型，或者直接挑一个 .obj
                ImGui::Separator();
                if (ImGui::Button("Model Library...", ImVec2(-1.0f, 0))) showLibrary = true;
            }
            ImGui::End();

            // ================= 3. 相机窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 262), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 90), ImGuiCond_Always);
            if (ImGui::Begin("Camera", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                if (scene)
                {
                    // 用「滑条 + 数值」而不是 SliderFloat 自带的值：后者在数值正好落在
                    // 滑块位置时会被抓手盖住半截，看着像坏掉了
                    float fov = scene->camera.GetFov();
                    ImGui::SetNextItemWidth(160.0f);
                    if (ImGui::SliderFloat("##fov", &fov, 10.0f, 120.0f, ""))
                        scene->camera.SetFov(fov);
                    ImGui::SameLine();
                    ImGui::Text("FOV %.0f", fov);
                    ImGui::Text("Mode: %s", scene->camera.IsFreeMode() ? "Free (WASD)" : "Orbit");
                }
            }
            ImGui::End();

            // ================= 4. 光照窗口（全部直接显示，不用展开） =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 360), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_Always);
            if (ImGui::Begin("Lights", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                if (scene)
                {
                    for (size_t i = 0; i < scene->lights.size(); ++i)
                    {
                        BaseLight& L = scene->lights[i];
                        ImGui::PushID((int)i);   // 让每个光源的控件 ID 互不相同
                        ImGui::Text("Light %d (type %c)", (int)i, L.type);
                        ImGui::SetNextItemWidth(205.0f);
                        ImGui::DragFloat3("Direction", &L.position.x, 0.01f, -1.0f, 1.0f, "%.2f");
                        ImGui::SetNextItemWidth(190.0f);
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
            ImGui::SetNextWindowSize(ImVec2(300, 344), ImGuiCond_Always);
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

            // ================= 6. 模型库（运行时动态加载） =================
            // 做成独立浮层而不是常驻面板：只有真的要加载时才需要它，平时不挡模型
            if (showLibrary) DrawModelLibrary();

            // ================= 7. 设置浮层（ESC 开关） =================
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

    //==================================================================
    // 模型库：扫描 scenes/ 列表 + 动态加载
    //==================================================================

    void RescanLibrary()
    {
        ModelLibrary::Scan(libraryRoot, libraryEntries, libraryError);
        librarySelected = libraryEntries.empty() ? -1 : 0;
    }

    static bool ContainsNoCase(const std::string& haystack, const std::string& needle)
    {
        if (needle.empty()) return true;
        if (haystack.size() < needle.size()) return false;

        const auto same = [](char a, char b)
        {
            return std::tolower((unsigned char)a) == std::tolower((unsigned char)b);
        };

        for (size_t i = 0; i + needle.size() <= haystack.size(); ++i)
        {
            size_t j = 0;
            while (j < needle.size() && same(haystack[i + j], needle[j])) ++j;
            if (j == needle.size()) return true;
        }
        return false;
    }

    bool MatchesFilter(const ModelLibrary::Entry& entry, const char* filter) const
    {
        if (!filter || !*filter) return true;
        const std::string needle(filter);
        return ContainsNoCase(entry.name, needle) ||
            ContainsNoCase(entry.fileName, needle) ||
            ContainsNoCase(entry.group, needle) ||
            ContainsNoCase(entry.objPath, needle);
    }

    // 列表里点“加载”：把路径和材质交给后台线程
    void RequestLoad(int index)
    {
        if (index < 0 || index >= (int)libraryEntries.size()) return;

        if (modelLoader.Busy())
        {
            loadMessage = "上一个模型还在加载，等它完成";
            loadMessageIsError = true;
            return;
        }

        const ModelLibrary::Entry& entry = libraryEntries[index];
        modelLoader.Start(entry.name, entry.objPath, entry.materials);
        loadMessage = "正在加载 " + entry.name + " ...";
        loadMessageIsError = false;
    }

    // 任意位置的模型文件：用系统文件对话框挑，挑完同样走后台线程
    void OpenModelDialog()
    {
        static const SDL_DialogFileFilter filters[] =
        {
            { "3D model (*.obj, *.glb, *.gltf)", "obj;glb;gltf" },
            { "glTF 2.0 (*.glb, *.gltf)", "glb;gltf" },
            { "Wavefront OBJ (*.obj)", "obj" },
        };
        SDL_ShowOpenFileDialog(&Engine::ModelDialogCallback, this, display.Window(), filters, 3, nullptr, false);
    }

    // 注意：这个回调可能在工作线程上被调用，所以只把结果塞进受互斥量保护的两个字段
    static void SDLCALL ModelDialogCallback(void* userdata, const char* const* filelist, int filter)
    {
        Engine* self = static_cast<Engine*>(userdata);
        std::lock_guard<std::mutex> lock(self->dialogMutex);

        if (filelist && filelist[0] && filelist[0][0]) self->dialogPath = filelist[0];
        else self->dialogPath.clear();   // 用户点了取消
        self->dialogReady = true;
    }

    void PollModelDialog()
    {
        std::string picked;
        {
            std::lock_guard<std::mutex> lock(dialogMutex);
            if (!dialogReady) return;
            picked.swap(dialogPath);
            dialogReady = false;
        }

        if (picked.empty()) return;

        if (modelLoader.Busy())
        {
            loadMessage = "上一个模型还在加载，等它完成";
            loadMessageIsError = true;
            return;
        }

        const ModelLibrary::MaterialSet materials = ModelLibrary::FindMaterials(picked);
        modelLoader.Start(ModelLibrary::DisplayName(picked), picked, materials);
        loadMessage = "正在加载 " + ModelLibrary::DisplayName(picked) + " ...";
        loadMessageIsError = false;
    }

    // 模型库浮层
    void DrawModelLibrary()
    {
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(660, 470), ImGuiCond_Appearing);

        if (!ImGui::Begin("Model Library", &showLibrary, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::End();   // 被折叠 / 关掉时也要配对
            return;
        }

        ImGui::TextDisabled("Model files are scanned under the root below; each load becomes its own scene.");

        // ---- 顶栏：扫描根目录、重扫 ----
        ImGui::SetNextItemWidth(330.0f);
        if (ImGui::InputText("##root", libraryRootBuf, sizeof(libraryRootBuf), ImGuiInputTextFlags_EnterReturnsTrue))
        {
            libraryRoot = libraryRootBuf;
            RescanLibrary();
        }
        ImGui::SameLine();
        if (ImGui::Button("Rescan"))
        {
            libraryRoot = libraryRootBuf;
            RescanLibrary();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%d model(s)", (int)libraryEntries.size());

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "Filter by name / folder / file", libraryFilter, sizeof(libraryFilter));

        if (!libraryError.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.30f, 1.0f), "%s", libraryError.c_str());

        // ---- 列表 ----
        // 底部留给进度条和按钮，表格自己滚动
        const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 16.0f;
        const ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

        if (ImGui::BeginTable("##models", 4, tableFlags, ImVec2(0.0f, -footerHeight)))
        {
            ImGui::TableSetupColumn("Model", ImGuiTableColumnFlags_WidthStretch, 1.5f);
            ImGui::TableSetupColumn("Maps", ImGuiTableColumnFlags_WidthFixed, 56.0f);
            ImGui::TableSetupColumn("OBJ size", ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 2.0f);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            for (int i = 0; i < (int)libraryEntries.size(); ++i)
            {
                const ModelLibrary::Entry& entry = libraryEntries[i];
                if (!MatchesFilter(entry, libraryFilter)) continue;

                ImGui::TableNextRow();
                ImGui::PushID(i);

                ImGui::TableSetColumnIndex(0);
                if (ImGui::Selectable(entry.name.c_str(), librarySelected == i,
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
                {
                    librarySelected = i;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) RequestLoad(i);
                }

                // 悬停显示完整路径，路径太长也不挤占列宽
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s\n%d map(s) found", entry.objPath.c_str(), entry.materials.Count());

                ImGui::TableSetColumnIndex(1);
                if (entry.gltf)              ImGui::TextDisabled("built-in");
                else if (entry.materials.Empty()) ImGui::TextDisabled("-");
                else                         ImGui::Text("%d/5", entry.materials.Count());

                ImGui::TableSetColumnIndex(2);
                ImGui::TextDisabled("%s", ModelLibrary::SizeLabel(entry.objBytes).c_str());

                ImGui::TableSetColumnIndex(3);
                ImGui::TextDisabled("%s", entry.fileName.c_str());

                ImGui::PopID();
            }

            ImGui::EndTable();
        }

        // ---- 底部：进度 / 状态 / 按钮 ----
        ImGui::Separator();
        if (modelLoader.Busy())
        {
            const std::string label = LoadProgress::GetLabel();
            ImGui::ProgressBar(LoadProgress::Fraction(), ImVec2(-1.0f, 0.0f), label.c_str());
        }
        else
        {
            const ImVec4 color = loadMessageIsError ? ImVec4(1.0f, 0.45f, 0.40f, 1.0f)
                                                    : ImVec4(0.55f, 0.78f, 0.62f, 1.0f);
            ImGui::TextColored(color, "%s",
                loadMessage.empty() ? "Pick a model and press Load Selected (double-click also works)."
                                    : loadMessage.c_str());
        }

        const bool canLoad = !modelLoader.Busy() && librarySelected >= 0 &&
            librarySelected < (int)libraryEntries.size();

        ImGui::BeginDisabled(!canLoad);
        if (ImGui::Button("Load Selected", ImVec2(150.0f, 0.0f))) RequestLoad(librarySelected);
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::BeginDisabled(modelLoader.Busy());
        if (ImGui::Button("Load model file...", ImVec2(150.0f, 0.0f))) OpenModelDialog();
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::TextDisabled("loaded models stay in memory");

        ImGui::End();
    }

    DisplayManager display;
    InputManager input;
    SceneManager sceneManager;
    RenderManager renderManager;

    Settings settings;                   // 显示模式 + 灵敏度，存 settings.ini
    bool showSettings = false;           // 设置浮层是否打开（ESC 开关）

    Uint64 lastTicks = SDL_GetTicks();   // 上一帧时间戳（FPS 用）
    bool quitEarly = false;              // 加载期间是否收到过退出请求

    // ---- 运行时动态加载模型 ----
    bool showLibrary = false;           // 模型库浮层是否打开
    std::string libraryRoot = "scenes";  // 扫描根目录（单文件运行时就是解压出来的资源目录）
    char libraryRootBuf[256] = "scenes"; // InputText 用的缓冲区
    char libraryFilter[96] = "";         // 过滤框
    std::vector<ModelLibrary::Entry> libraryEntries;
    std::string libraryError;
    int librarySelected = -1;

    AsyncModelLoader modelLoader;        // 后台加载线程 + 建好的结果 Scene
    std::string loadMessage;             // 面板底部的状态行
    bool loadMessageIsError = false;

    std::mutex dialogMutex;              // 文件对话框回调可能在别的线程上跑
    std::string dialogPath;
    bool dialogReady = false;
};



