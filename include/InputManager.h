#pragma once

#include <SDL3/SDL.h>

#include "imgui_impl_sdl3.h"


// 一帧内所有输入意图。
// 主循环每帧调一次 Poll()，返回这个结构体。
struct InputState
{
    bool quit = false;              // 收到退出事件
    float orbitYaw = 0.0f;          // 本帧鼠标横向拖拽量
    float orbitPitch = 0.0f;        // 本帧鼠标纵向拖拽量
    float zoomFactor = 1.0f;        // 本帧滚轮缩放倍率
    int switchSceneIndex = 0;       // 0 = 不切换；1-9 = 数字键
    float fovDelta = 0.0f;          // Q/E 调 FOV
    float moveForward = 0.0f;       // W(+1) / S(-1)
    float moveRight = 0.0f;         // D(+1) / A(-1)
    bool toggleFreeMode = false;    // 按 F 切换环绕/自由
    bool toggleFullscreen = false;  // 按 F11 切换全屏
};

class InputManager
{
public:
    // 处理本帧所有 SDL 事件，返回输入意图
    InputState Poll()
    {
        InputState s;
        SDL_Event event;

        // 遍历事件队列
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);   // 先让 ImGui 处理，再走我们的输入
            switch (event.type)
            {
            case SDL_EVENT_QUIT:
                // 收到退出事件，立即返回
                s.quit = true;
                return s;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                // 右键按下：开始拖拽
                if (event.button.button == SDL_BUTTON_RIGHT) dragging = true;
                break;

            case SDL_EVENT_MOUSE_BUTTON_UP:
                // 右键松开：停止拖拽
                if (event.button.button == SDL_BUTTON_RIGHT) dragging = false;
                break;

            case SDL_EVENT_MOUSE_MOTION:
                // 拖拽中：累计鼠标相对位移
                if (dragging)
                {
                    s.orbitYaw = event.motion.xrel * 0.005f;
                    s.orbitPitch = event.motion.yrel * 0.005f;
                }
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                // 滚轮：向前缩小距离，向后放大
                s.zoomFactor = (event.wheel.y > 0) ? 0.9f : 1.1f;
                break;

            case SDL_EVENT_KEY_DOWN:
                // 数字键 1-9：切换场景
                if (event.key.key >= SDLK_1 && event.key.key <= SDLK_9)
                    s.switchSceneIndex = event.key.key - SDLK_1 + 1;
                // Q/E：调 FOV
                else if (event.key.key == SDLK_Q) s.fovDelta = -1.0f;
                else if (event.key.key == SDLK_E) s.fovDelta = +1.0f;
                // WASD：移动（记录按键状态，在函数末尾算方向）
                else if (event.key.key == SDLK_W) keyW = true;
                else if (event.key.key == SDLK_A) keyA = true;
                else if (event.key.key == SDLK_S) keyS = true;
                else if (event.key.key == SDLK_D) keyD = true;
                // F：切换自由/环绕模式
                else if (event.key.key == SDLK_F) s.toggleFreeMode = true;
                // F11：切换全屏
                else if (event.key.key == SDLK_F11) s.toggleFullscreen = true;
                // ESC：退出
                else if (event.key.key == SDLK_ESCAPE) s.quit = true;
                break;

            case SDL_EVENT_KEY_UP:
                // 松开 WASD：清除按键状态
                if (event.key.key == SDLK_W) keyW = false;
                else if (event.key.key == SDLK_A) keyA = false;
                else if (event.key.key == SDLK_S) keyS = false;
                else if (event.key.key == SDLK_D) keyD = false;
                break;
            }
        }

        // 由按键状态算出这一帧的连续移动方向（-1 / 0 / +1）
        // 按住 W 是 +1，按住 S 是 -1，都不按是 0；同时按 W+S 也是 0
        s.moveForward = (keyW ? 1.0f : 0.0f) - (keyS ? 1.0f : 0.0f);
        s.moveRight = (keyD ? 1.0f : 0.0f) - (keyA ? 1.0f : 0.0f);
        return s;
    }

private:
    bool dragging = false;   // 右键是否按下
    bool keyW = false, keyA = false, keyS = false, keyD = false;   // WASD 按键状态
};