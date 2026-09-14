#pragma once

#include <SDL3/SDL.h>

#include "Camera.h"

//把原始输入事件翻译成高层操作
class InputManager
{
public:
	// 处理一帧内的所有事件；返回 true 表示收到退出请求
	bool ProcessEvents(Camera& camera)
	{
		SDL_Event  event;
		while (SDL_PollEvent(&event))
		{
			switch (event.type)
			{
			case SDL_EVENT_QUIT:
				return true;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (event.button.button == SDL_BUTTON_RIGHT) dragging = true;
				break;
			case SDL_EVENT_MOUSE_BUTTON_UP:
				if (event.button.button == SDL_BUTTON_RIGHT) dragging = false;
				break;
			case SDL_EVENT_MOUSE_MOTION://鼠标滑动
				if (dragging)
					camera.Orbit(event.motion.xrel * 0.005f, event.motion.yrel * 0.005f);
				break;
			case SDL_EVENT_MOUSE_WHEEL://中键滚动
				//乘性缩放，远近距离都平滑
				camera.Zoom((event.wheel.y > 0) ? 0.9f : 1.1f);
				break;
			default:
				break;
			}
			
		}
		return false;
	}

private:

	bool dragging = false;
};