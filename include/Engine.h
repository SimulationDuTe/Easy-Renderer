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
        if (!sceneManager.AddScene("main", "scenes/scenel.txt")) return false;

        return true;
    }

    // 主循环
    // 每个循环 = 一帧
    void Run()
    {
        bool quit = false;

        // 主循环：直到收到退出信号
        while (!quit)
        {
            // 取当前场景
            Scene* scene = sceneManager.GetCurrent();

            // 防御：没有场景就退出，避免空指针崩溃
            if (!scene) break;

            // 输入处理：读鼠标键盘 → 更新相机
            quit = input.ProcessEvents(scene->camera);

            // 更新场景：物理、动画、状态机等
            scene->UpDate();

            // 渲染：把场景画到 framebuffer 里
            renderManager.Render(*scene,
                display.Width(),
                display.Height(),
                display.PixelFormat());

            // 显示：把 framebuffer 内容推到屏幕上
            display.Present(renderManager.GetFramebuffer());
        }
    }


private:

    DisplayManager display;
    InputManager input;
    SceneManager sceneManager;
    RenderManager renderManager;
};



