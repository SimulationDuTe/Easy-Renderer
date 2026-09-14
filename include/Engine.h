#pragma once

#include "DisplayManager.h"
#include "InputManager.h"
#include "EasyRenderer.h"


//应用外壳：初始化并组装各子系统，运行主循环。
//高层逻辑只在这里，具体工作都下发给子系统。
class Engine
{
public:

	bool StartUp(int W = 1200, int H = 720)
	{
		// 初始化顺序,先有窗口，渲染器才能按窗口尺寸创建缓冲
		if (!display.StartUp(W, H)) return false;
		if (!renderer.StartUp(display.Width(), display.Height())) return false;
		return true;
	}

	void Run()
	{
		bool quit = false;
		while (!quit)
		{
			// 三个子系统各司其职，主循环只有三行：
			quit = input.ProcessEvents(renderer.GetCamera());                        // 输入 → 相机
			renderer.Render(display.Width(), display.Height(), display.PixelFormat()); // 计算 → 帧缓冲
			display.Present(renderer.GetFramebuffer());                               // 帧缓冲 → 屏幕
		}
	}

private:
	DisplayManager display;
	InputManager input;
	EasyRenderer renderer;
};



