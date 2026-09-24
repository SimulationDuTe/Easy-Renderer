#pragma once

#include <SDL3/SDL.h>
#include <cstring>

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
		return true;
	}
		
	~DisplayManager()
	{
		ShutDown();
	}
	
	void ShutDown()
	{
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
		SDL_RenderPresent(renderer);
	}

private:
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