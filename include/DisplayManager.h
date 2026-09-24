#pragma once

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include "../vendored/stb_image/stb_image.h"

#include "Buffer.h"


// 负责 SDL 窗口 / 渲染器 / 呈现纹理的创建与销毁
// 只关心"把像素显示到屏幕上"，不关心像素是怎么算出来的。
class DisplayManager
{
public:
	bool StartUp(int w, int h)
	{
		//初始化SDL
		if (!SDL_Init(SDL_INIT_VIDEO))
		{
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "SDL_Init failed: %s", SDL_GetError());
			return false;
		}
		//创建SDL窗口
		window = SDL_CreateWindow("EasyRenderer", w, h,0);
		if (!window)
		{
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "CreateWindow failed: %s", SDL_GetError());
			return false;
		}
		//创建渲染器
		renderer = SDL_CreateRenderer(window, NULL);
		if (!renderer)
		{
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "CreateRenderer failed: %s", SDL_GetError());
			return false;
		}
		//创建帧缓冲区
		texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!texture)
		{
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "CreateTexture failed: %s", SDL_GetError());
			return false;
		}
		//获取像素格式的描述
		pixelFormat = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_XRGB8888);
		width = w;
		height = h;

		// 初始化 ImGui（使用 SDL_Renderer 后端，不引入任何 GPU API）
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGui::StyleColorsDark();

		// 深色主题 + 半透明背景 + 圆角
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 8.0f;    // 窗口圆角
		style.FrameRounding = 4.0f;     // 控件圆角
		style.ChildRounding = 4.0f;
		style.WindowBorderSize = 0.0f;
		style.WindowPadding = ImVec2(10, 8);
		style.ItemSpacing = ImVec2(8, 6);

		style.Colors[ImGuiCol_WindowBg]       = ImVec4(0.06f, 0.06f, 0.08f, 0.85f);   // 半透明深色底
		style.Colors[ImGuiCol_TitleBg]        = ImVec4(0.10f, 0.10f, 0.14f, 0.90f);
		style.Colors[ImGuiCol_TitleBgActive]  = ImVec4(0.16f, 0.16f, 0.22f, 0.95f);
		style.Colors[ImGuiCol_FrameBg]        = ImVec4(0.20f, 0.20f, 0.26f, 0.60f);
		style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.26f, 0.26f, 0.34f, 0.70f);
		style.Colors[ImGuiCol_FrameBgActive]  = ImVec4(0.30f, 0.30f, 0.40f, 0.80f);
		style.Colors[ImGuiCol_CheckMark]      = ImVec4(0.40f, 0.80f, 1.00f, 1.00f);
		style.Colors[ImGuiCol_SliderGrab]     = ImVec4(0.40f, 0.80f, 1.00f, 1.00f);
		style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.55f, 0.90f, 1.00f, 1.00f);
		style.Colors[ImGuiCol_Button]         = ImVec4(0.16f, 0.16f, 0.22f, 0.80f);
		style.Colors[ImGuiCol_ButtonHovered]  = ImVec4(0.24f, 0.24f, 0.32f, 0.90f);
		style.Colors[ImGuiCol_ButtonActive]   = ImVec4(0.30f, 0.30f, 0.40f, 0.95f);
		style.Colors[ImGuiCol_Header]         = ImVec4(0.18f, 0.18f, 0.24f, 0.85f);
		style.Colors[ImGuiCol_HeaderHovered]  = ImVec4(0.24f, 0.24f, 0.32f, 0.90f);
		style.Colors[ImGuiCol_HeaderActive]   = ImVec4(0.30f, 0.30f, 0.40f, 0.95f);
		style.Colors[ImGuiCol_Separator]      = ImVec4(0.25f, 0.25f, 0.32f, 0.60f);
		style.Colors[ImGuiCol_Text]           = ImVec4(0.90f, 0.90f, 0.92f, 1.00f);

		ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
		ImGui_ImplSDLRenderer3_Init(renderer);

		LoadLogo();   // 加载开屏 logo

		return true;
	}
		
	~DisplayManager()
	{
		ShutDown();
	}
	
	void ShutDown()
	{
		//销毁imgui对象
		ImGui_ImplSDLRenderer3_Shutdown();
		ImGui_ImplSDL3_Shutdown();
		ImGui::DestroyContext();

		//销毁logo
		if (logoTexture) SDL_DestroyTexture(logoTexture);
		logoTexture = nullptr;

		//销毁sdl对象
		if (texture) SDL_DestroyTexture(texture);
		if (renderer) SDL_DestroyRenderer(renderer);
		if (window) SDL_DestroyWindow(window);
		SDL_Quit();

		texture = nullptr;
		renderer = nullptr;
		window = nullptr;	



	}

	int Width() const { return width; }
	int Height() const { return height; }
	const SDL_PixelFormatDetails* PixelFormat() const { return pixelFormat; }

	// 实际窗口尺寸（全屏后 SDL 会拉伸内部缓冲，UI 位置要用这个）
	int GetWindowWidth() const { int w = 0, h = 0; SDL_GetWindowSize(window, &w, &h); return w; }
	int GetWindowHeight() const { int w = 0, h = 0; SDL_GetWindowSize(window, &w, &h); return h; }

	// 直接设置全屏状态（启动完成时用，不需要先知道旧状态）
	void SetFullscreen(bool fs)
	{
		fullscreen = fs;
		SDL_SetWindowFullscreen(window, fullscreen);
	}

	void Present(const ColorBuffer& framebuffer)
	{
		Uint32* pixels = nullptr;//像素格式
		int pitch = 0;//字节数
		//锁定纹理。
		SDL_LockTexture(texture, NULL, (void**)&pixels, &pitch);

		//上传到帧缓冲区，按字节数逐行上传（注意pitch）
		for (int y = 0; y < height; y++)
		{
			//因为pitch是字节数，而不是像素数，所以要用char*，按字节偏移
			memcpy((char*)pixels + y * pitch, framebuffer.data() + y * width, width * sizeof(uint32_t));
		}
		//解锁纹理
		SDL_UnlockTexture(texture);


		//纹理渲染到屏幕
		SDL_RenderTexture(renderer, texture, NULL, NULL);

		// 在场景之上画 UI，（SDL_RenderTexture 之后、SDL_RenderPresent 之前）
		ImGui::Render();
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),renderer);//GetDrawData():返回 ImGui 这一帧的所有绘制数据。

		SDL_RenderPresent(renderer);
	}

	
	//新框架
	void NewFrame()
	{
		ImGui_ImplSDLRenderer3_NewFrame();
		ImGui_ImplSDL3_NewFrame();
		ImGui::NewFrame();
	}

	// 全屏切换（F11 / 面板按钮）
	void ToggleFullscreen()
	{
		fullscreen = !fullscreen;
		SDL_SetWindowFullscreen(window, fullscreen);
	}

	// 开屏遮罩：加载场景时显示 logo + 进度文字，避免黑屏干等
	void ShowSplash(const char* text)
	{
		SDL_SetRenderDrawColor(renderer, 10, 10, 14, 255);
		SDL_RenderClear(renderer);

		NewFrame();

		ImVec2 size(180, 180);
		ImGui::SetNextWindowPos(ImVec2((width - size.x) * 0.5f, (height - size.y) * 0.5f));
		ImGui::SetNextWindowSize(size);
		ImGui::Begin("Splash", nullptr,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);

		// 只显示居中的 logo 图标，不显示文字
		if (logoTexture)
		{
			ImVec2 imgSize(128, 128);
			ImGui::SetCursorPosX((size.x - imgSize.x) * 0.5f);
			ImGui::Image((ImTextureID)(intptr_t)logoTexture, imgSize);
		}

		ImGui::End();
		ImGui::Render();
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
		SDL_RenderPresent(renderer);
	}


private:
	// 加载开屏 logo（PNG → SDL 纹理，给 ImGui::Image 用）
	void LoadLogo()
	{
		int w = 0, h = 0, ch = 0;
		unsigned char* data = stbi_load("resources/logo.png", &w, &h, &ch, 4);
		if (!data)
		{
			printf("Failed to load splash logo\n");
			return;
		}

		logoTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
		if (logoTexture)
		{
			SDL_UpdateTexture(logoTexture, NULL, data, w * 4);
			logoW = w;
			logoH = h;
		}
		stbi_image_free(data);
	}

	bool fullscreen = false;   // 是否全屏
	SDL_Texture* logoTexture = nullptr;   // 开屏 logo
	int logoW = 0, logoH = 0;

	//窗口
	SDL_Window* window = nullptr;
	//渲染器
	SDL_Renderer* renderer = nullptr;
	//帧缓冲区
	SDL_Texture* texture = nullptr;
	//像素格式的描述
	const SDL_PixelFormatDetails* pixelFormat = nullptr;

	int width = 0;
	int height = 0;
};