#pragma once

#include "DisplayManager.h"
#include "InputManager.h"
#include "SceneManager.h"
#include "RenderManager.h"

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

        //启动渲染管理器：按窗口尺寸创建 framebuffer、zbuffer
        if (!renderManager.StartUp(display.Width(), display.Height())) return false;

        //加载场景：splash 显示进度，掩盖加载等待
        display.ShowSplash("Loading scene 1/5 ...");
        if (sceneManager.AddScene("main", "scenes/scene1.txt") == (size_t)-1) return false;

        display.ShowSplash("Loading scene 2/5 ...");
        if (sceneManager.AddScene("cerberus", "scenes/scene2.txt") == (size_t)-1) return false;

        display.ShowSplash("Loading scene 3/5 ...");
        if (sceneManager.AddScene("chest", "scenes/scene3.txt") == (size_t)-1) return false;

        display.ShowSplash("Loading scene 4/5 ...");
        if (sceneManager.AddScene("multiple", "scenes/scene4.txt") == (size_t)-1) return false;

        display.ShowSplash("Loading scene 5/5 ...");
        if (sceneManager.AddScene("statue", "scenes/scene5.txt") == (size_t)-1) return false;

        // 加载完成，立刻进入全屏展示模型
        display.SetFullscreen(true);

        return true;
    }

    // 主循环
    // 每个循环 = 一帧
    void Run()
    {
        while (true)
        {
            //处理本帧所有 SDL 事件，翻译成高层输入意图
            InputState s = input.Poll();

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
            if (s.toggleFullscreen) display.ToggleFullscreen();   // 全屏切换
            // 按 F 切换环绕/自由模式
            if (s.toggleFreeMode) scene->camera.ToggleFreeMode();

            scene->camera.Orbit(s.orbitYaw, s.orbitPitch);
            scene->camera.Zoom(s.zoomFactor);
            scene->camera.AddFov(s.fovDelta);

            // 自由模式移动（环绕模式下 Move 内部直接忽略）
            const float moveSpeed = 0.1f;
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
                if (ImGui::Button("Fullscreen (F11)")) display.ToggleFullscreen();
                if (ImGui::Button("Exit (ESC)")) quitRequested = true;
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

            // ================= 5. 渲染选项窗口 =================
            ImGui::SetNextWindowPos(ImVec2(panelX, 560), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300, 130), ImGuiCond_Always);
            if (ImGui::Begin("Render Options", nullptr, ImGuiWindowFlags_NoCollapse))
            {
                PBRShader& pbr = renderManager.GetShader();
                ImGui::Checkbox("Normal Map", &pbr.enableNormalMap);
                ImGui::Checkbox("AO", &pbr.enableAO);
                ImGui::Checkbox("Gamma", &pbr.enableGamma);
                ImGui::Checkbox("Mipmap", &pbr.enableMipmap);
            }
            ImGui::End();

            if (quitRequested) break;

            // UI 可能切换了场景，重新取一次，保证渲染的是最新场景
            scene = sceneManager.GetCurrent();

            display.Present(renderManager.GetFramebuffer());
        }
    }


private:

    DisplayManager display;
    InputManager input;
    SceneManager sceneManager;
    RenderManager renderManager;

    Uint64 lastTicks = SDL_GetTicks();   // 上一帧时间戳（FPS 用）
};



