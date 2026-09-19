#pragma once

#include <SDL3/SDL.h>

#include <string>

//一帧内所有输入意图。InputManager 不认识 Camera，只报告发生了什么。
struct InputState
{
	bool quit = false;
	float orbitYaw = 0.0f;      // 这一帧想水平转多少
	float orbitPitch = 0.0f;    // 这一帧想垂直转多少
	float zoomFactor = 1.0f;    // 这一帧想缩放多少（1 = 不变）
	int switchSceneIndex = 0;    // 0 = 不切换；1-9 = 用户按下了数字键 1-9
};

//把原始输入事件翻译成高层操作
class InputManager
{
public:
	// 处理一帧内的所有事件；返回 true 表示收到退出请求
	InputState  Poll()
	{
		InputState state;
		SDL_Event  event;
		while (SDL_PollEvent(&event))
		{
			switch (event.type)
			{
			case SDL_EVENT_QUIT:
				state.quit = true;
				return state;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (event.button.button == SDL_BUTTON_RIGHT) dragging = true;
				break;
			case SDL_EVENT_MOUSE_BUTTON_UP:
				if (event.button.button == SDL_BUTTON_RIGHT) dragging = false;
				break;
			case SDL_EVENT_MOUSE_MOTION://鼠标滑动
				if (dragging)
				{
					state.orbitPitch += event.motion.yrel * 0.05f;
					state.orbitYaw += event.motion.xrel * 0.05f;
				}
				break;
			case SDL_EVENT_MOUSE_WHEEL://中键滚动
				//乘性缩放，远近距离都平滑
				state.zoomFactor = (event.wheel.y > 0) ? 0.9f : 1.1f;
				break;
			case SDL_EVENT_KEY_DOWN:
				if (event.key.key >= SDLK_1 && event.key.key <= SDLK_9)
					state.switchSceneIndex = event.key.key - SDLK_1 + 1;
				break;
			default:
				break;
			}
			
		}
		return state;
	}

private:

	bool dragging = false;
};