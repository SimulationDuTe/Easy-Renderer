#pragma once

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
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
		// 开垂直同步：软件光栅化本来就重，不限制帧率的话主循环会把 CPU 吃满，
		// 系统整体发闷、FPS 数字也没有参考价值
		SDL_SetRenderVSync(renderer, 1);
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
		style.WindowPadding = ImVec2(10, 6);
		style.ItemSpacing = ImVec2(8, 5);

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

		LoadUiFont();  // 内置字体只有 ASCII，模型库里的中文目录名需要中文字体
		LoadLogo();    // 加载开屏 logo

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
	SDL_Window* Window() const { return window; }   // 文件对话框需要父窗口

	// 实际窗口尺寸（全屏后 SDL 会拉伸内部缓冲，UI 位置要用这个）
	int GetWindowWidth() const { int w = 0, h = 0; SDL_GetWindowSize(window, &w, &h); return w; }
	int GetWindowHeight() const { int w = 0, h = 0; SDL_GetWindowSize(window, &w, &h); return h; }

	// 应用显示模式：
	//   0 全屏     —— 桌面全屏，铺满显示器，不切分辨率
	//   1 无边框   —— 普通窗口，去掉边框并铺满显示器
	//   2 窗口     —— 普通窗口，回到创建时的尺寸并居中
	// SDL 的窗口变更是异步的，每步都用 SDL_SyncWindow 等它真正生效，
	// 否则会拿到"尺寸变了但位置还没应用"的中间态，看起来就是没盖满屏幕。
	void SetDisplayMode(int mode)
	{
		// 先统一退出全屏，避免残留的全屏标记干扰后面的设置
		SDL_SetWindowFullscreen(window, false);
		SDL_SyncWindow(window);

		if (mode == 0)
		{
			SDL_SetWindowFullscreen(window, true);
			SDL_SyncWindow(window);
			fullscreen = true;
			return;
		}

		fullscreen = false;

		if (mode == 1)
		{
			SDL_SetWindowBordered(window, false);
			SDL_Rect bounds;
			if (SDL_GetDisplayBounds(SDL_GetDisplayForWindow(window), &bounds))
			{
				SDL_SetWindowPosition(window, bounds.x, bounds.y);
				SDL_SetWindowSize(window, bounds.w, bounds.h);
			}
			SDL_SyncWindow(window);
			return;
		}

		SDL_SetWindowBordered(window, true);
		SDL_SetWindowSize(window, width, height);
		SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
		SDL_SyncWindow(window);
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

	// 泵一次事件队列：只把事件喂给 ImGui，不做输入解释。
	// 返回是否收到退出请求。
	// 注意 ImGui_ImplSDL3_NewFrame() 自己不泵消息，所以加载期间必须显式调用这个，
	// 否则 Windows 会因为窗口长时间不处理消息而把它标记成"未响应"。
	bool PumpEvents()
	{
		bool quit = false;
		SDL_Event e;
		while (SDL_PollEvent(&e))
		{
			ImGui_ImplSDL3_ProcessEvent(&e);
			if (e.type == SDL_EVENT_QUIT) quit = true;
		}
		return quit;
	}

	// 开屏遮罩：加载场景时显示 logo + 进度条 + 当前正在加载的资源。
	// progress < 0 表示"总量估不出来"，这时显示来回滚动的不确定进度条。
	// 注意：这里不泵消息，调用方负责。加载等待循环先 PumpEvents() 再调它，
	// 这样退出请求不会被吞掉。
	void ShowSplash(float progress, const char* label)
	{
		SDL_SetRenderDrawColor(renderer, 10, 10, 14, 255);
		SDL_RenderClear(renderer);

		NewFrame();

		const ImVec2 size(440, 260);
		// 用真实窗口尺寸居中，而不是帧缓冲的 1200x720 ——
		// 全屏/无边框下窗口比帧缓冲大得多，按帧缓冲算会把 logo 摆到左上角去
		const float winW = (float)GetWindowWidth();
		const float winH = (float)GetWindowHeight();
		ImGui::SetNextWindowPos(ImVec2((winW - size.x) * 0.5f, (winH - size.y) * 0.5f));
		ImGui::SetNextWindowSize(size);
		ImGui::Begin("Splash", nullptr,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
			ImGuiWindowFlags_NoSavedSettings);

		if (logoTexture)
		{
			const ImVec2 imgSize(128, 128);
			ImGui::SetCursorPosX((size.x - imgSize.x) * 0.5f);
			ImGui::Image((ImTextureID)(intptr_t)logoTexture, imgSize);
		}

		ImGui::Spacing();

		if (progress >= 0.0f)
		{
			char overlay[32];
			snprintf(overlay, sizeof(overlay), "%.0f%%", progress * 100.0f);
			ImGui::ProgressBar(progress, ImVec2(-1.0f, 18.0f), overlay);
		}
		else
		{
			// 估不出总量：用一个来回跑的滑块表示"还在干活"，不要假装有百分比
			const float t = (float)(SDL_GetTicks() % 1400u) / 1400.0f;
			const float x = (t < 0.5f) ? (t * 2.0f) : (1.0f - (t - 0.5f) * 2.0f);
			ImGui::ProgressBar(0.08f + x * 0.84f, ImVec2(-1.0f, 18.0f), "");
		}

		ImGui::Spacing();
		if (label && *label)
			ImGui::TextUnformatted(label);
		else
			ImGui::TextDisabled("preparing assets ...");

		ImGui::End();
		ImGui::Render();
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
		SDL_RenderPresent(renderer);
	}


private:
	// 换掉 ImGui 的内置字体。
	// 内置的 ProggyClean 只有 ASCII，模型库里一旦出现中文目录名就会显示成方块。
	// 从系统字体目录里捡一个能显示中文的，捡不到就保持原样（ASCII 仍然正常）。
	static void LoadUiFont()
	{
		static const char* const kCandidates[] =
		{
			"C:/Windows/Fonts/msyh.ttc",     // 微软雅黑（Win7 起都有）
			"C:/Windows/Fonts/msyhl.ttc",
			"C:/Windows/Fonts/simhei.ttf",   // 黑体
			"C:/Windows/Fonts/simsun.ttc",   // 宋体
			"C:/Windows/Fonts/Deng.ttf",     // 等线
		};

		ImGuiIO& io = ImGui::GetIO();
		for (const char* path : kCandidates)
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(path, ec) || ec) continue;

			ImFontConfig cfg;
			cfg.OversampleH = 2;
			cfg.OversampleV = 1;

			ImFont* font = io.Fonts->AddFontFromFileTTF(path, 15.0f, &cfg,
				io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
			if (font)
			{
				io.FontDefault = font;
				return;
			}
		}
	}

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