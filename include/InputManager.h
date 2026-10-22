#pragma once

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"

#include "Settings.h"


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
    bool toggleFullscreen = false;  // 按 F11 快速切换 全屏/窗口
    bool toggleSettings = false;    // 按 ESC 开关设置浮层
};

class InputManager
{
public:
    // 处理本帧所有 SDL 事件，返回输入意图。
    // 鼠标/滚轮的灵敏度来自 cfg；ImGui 正在用键盘或鼠标时不抢输入。
    InputState Poll(const Settings& cfg)
    {
        InputState s;
        SDL_Event event;

        // ImGui 上一帧算出来的捕获状态：拖面板滑条、输入框有焦点时为 true。
        // 不判断的话，拖灵敏度滑条会同时把相机也转了；输入框里按数字键会误切场景。
        const ImGuiIO& io = ImGui::GetIO();
        const bool uiMouse = io.WantCaptureMouse;
        const bool uiKeys = io.WantCaptureKeyboard;

        // 遍历事件队列
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);   // 先让 ImGui 处理，再走我们的输入
            switch (event.type)
            {
            case SDL_EVENT_QUIT:
                // 退出请求任何时候都要认（关窗口、Alt+F4）
                s.quit = true;
                return s;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                // 右键按下：开始拖拽（面板上按下不算）
                if (!uiMouse && event.button.button == SDL_BUTTON_RIGHT) dragging = true;
                break;

            case SDL_EVENT_MOUSE_BUTTON_UP:
                // 松开无条件认，否则在面板上松开会让拖拽状态卡住
                if (event.button.button == SDL_BUTTON_RIGHT) dragging = false;
                break;

            case SDL_EVENT_MOUSE_MOTION:
                // 拖拽中：累计鼠标相对位移，乘灵敏度
                if (dragging && !uiMouse)
                {
                    s.orbitYaw = event.motion.xrel * cfg.orbitSensitivity;
                    s.orbitPitch = event.motion.yrel * cfg.orbitSensitivity;
                }
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                // 滚轮：向前缩小距离，向后放大
                if (!uiMouse && event.wheel.y != 0)
                    s.zoomFactor = (event.wheel.y > 0) ? (1.0f - cfg.zoomStep)
                                                       : (1.0f + cfg.zoomStep);
                break;

            case SDL_EVENT_KEY_DOWN:
                if (uiKeys) break;   // 键盘归 ImGui（比如正在改输入框），不抢
                // 数字键 1-9：切换场景
                if (event.key.key >= SDLK_1 && event.key.key <= SDLK_9)
                    s.switchSceneIndex = event.key.key - SDLK_1 + 1;
                // Q/E：调 FOV
                else if (event.key.key == SDLK_Q) s.fovDelta = -cfg.fovStep;
                else if (event.key.key == SDLK_E) s.fovDelta = +cfg.fovStep;
                // WASD：移动（记录按键状态，在函数末尾算方向）
                else if (event.key.key == SDLK_W) keyW = true;
                else if (event.key.key == SDLK_A) keyA = true;
                else if (event.key.key == SDLK_S) keyS = true;
                else if (event.key.key == SDLK_D) keyD = true;
                // F：切换自由/环绕模式
                else if (event.key.key == SDLK_F) s.toggleFreeMode = true;
                // F11：快速切换 全屏/窗口
                else if (event.key.key == SDLK_F11) s.toggleFullscreen = true;
                // ESC：开关设置浮层（不再直接退出程序）
                else if (event.key.key == SDLK_ESCAPE) s.toggleSettings = true;
                break;

            case SDL_EVENT_KEY_UP:
                // 松开 WASD：无条件清除，否则按住 WASD 时点面板会让按键卡住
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
