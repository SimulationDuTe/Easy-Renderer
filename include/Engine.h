#pragma once

#include "DisplayManager.h"
#include "InputManager.h"
#include "SceneManager.h"
#include "RenderManager.h"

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

        //加载主场景：从文件读场景数据
        if (sceneManager.AddScene("main", "scenes/scene1.txt") == (size_t)-1) return false;
        if (sceneManager.AddScene("secend", "scenes/scene2.txt") == (size_t)-1) return false;
        if (sceneManager.AddScene("third", "scenes/scene3.txt") == (size_t)-1) return false;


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
            display.Present(renderManager.GetFramebuffer());
        }
    }


private:

    DisplayManager display;
    InputManager input;
    SceneManager sceneManager;
    RenderManager renderManager;
};



