#pragma once

#include <cstdio>
#include <vector>
#include <string>

#include "Vec3.h"
#include "../vendored/stb_image/stb_image.h"

class texture
{
public:
	texture() = default;
	texture(const std::string& path) { Load(path); }

	//加载纹理，并重排成 32×32 tile
	bool Load(const std::string& path)
	{
		stbi_set_flip_vertically_on_load(true);//让 v=0 在底部（OpenGL 约定）
		int w, h, ch;
		unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
		if (!data)
		{
			printf("Failed to load texture: %s\n", path.c_str());
			width = height = 0;
			pixels.clear();
			return false;
		}

		width = w; height = h;
		TileData(data);          // 关键：线性 → tiled
		stbi_image_free(data);
		return true;
	}

	//采样 U,V->[0,1]，双线性过滤，返回颜色 (0-255)
	Vec3 sample(float u, float v) const
	{
		if (width == 0 || height == 0) return Vec3(255, 0, 255);

		// wrap 环绕
		u = u - floorf(u);
		v = v - floorf(v);

		// 连续浮点坐标 → 整数纹素 + 小数偏移
		float fx = u * width;
		float fy = v * height;
		int x0 = (int)fx;
		int y0 = (int)fy;
		float tx = fx - x0;
		float ty = fy - y0;

		int x1 = (x0 + 1) % width;
		int y1 = (y0 + 1) % height;

		Vec3 c00 = Coloring(x0, y0);
		Vec3 c10 = Coloring(x1, y0);
		Vec3 c01 = Coloring(x0, y1);
		Vec3 c11 = Coloring(x1, y1);

		// 先横向两次插值，再纵向一次
		Vec3 top = c00 * (1.0f - tx) + c10 * tx;
		Vec3 bottom = c01 * (1.0f - tx) + c11 * tx;
		return top * (1.0f - ty) + bottom * ty;
	}

private:
	static const int TILE = 32;   // 每块 32×32

	int width = 0, height = 0;    // 原始尺寸（采样计算用）
	int tilesX = 0, tilesY = 0;   // 横向 / 纵向各多少个 tile
	std::vector<unsigned char> pixels;   // tiled 布局

	// 把线性 RGBA 重排成 32×32 tile。
	// 采样时 (x,y) 附近的 4 个纹素落在同一小块内 → 缓存友好。
	void TileData(const unsigned char* src)
	{
		tilesX = (width + TILE - 1) / TILE;
		tilesY = (height + TILE - 1) / TILE;

		int paddedW = tilesX * TILE;
		int paddedH = tilesY * TILE;

		// 零填充到整块尺寸，边界不会越界
		pixels.assign((size_t)paddedW * paddedH * 4, 0);

		for (int y = 0; y < height; ++y)
		{
			for (int x = 0; x < width; ++x)
			{
				int tx = x / TILE;         // 第几列 tile
				int ty = y / TILE;         // 第几行 tile
				int inX = x % TILE;        // tile 内坐标
				int inY = y % TILE;

				// tiled 地址 = (tile 序号 × TILE×TILE + tile 内偏移) × 4
				size_t dst = ((size_t)(ty * tilesX + tx) * TILE * TILE
					+ (size_t)inY * TILE + inX) * 4;
				size_t srcIdx = ((size_t)y * width + x) * 4;

				pixels[dst + 0] = src[srcIdx + 0];
				pixels[dst + 1] = src[srcIdx + 1];
				pixels[dst + 2] = src[srcIdx + 2];
				pixels[dst + 3] = src[srcIdx + 3];
			}
		}
	}

	// 取第 (x, y) 个纹素（tiled 寻址）
	Vec3 Coloring(int x, int y) const
	{
		int tx = x / TILE;
		int ty = y / TILE;
		int inX = x % TILE;
		int inY = y % TILE;

		size_t idx = ((size_t)(ty * tilesX + tx) * TILE * TILE
			+ (size_t)inY * TILE + inX) * 4;
		return Vec3(pixels[idx], pixels[idx + 1], pixels[idx + 2]);
	}
};