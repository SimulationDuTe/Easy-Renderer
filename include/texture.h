#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Vec3.h"
#include "../vendored/stb_image/stb_image.h"

// 纹理类：负责加载、tiled 布局、mipmap 链和三线性采样。
//
// 内存布局：
//   - 每一级 mip 都是 32×32 tile 重排（缓存友好）；
//   - mip 0 = 原图；mip 1 = 长宽各减半；以此类推，直到 1×1。
//
// 采样：
//   - sample(u,v)      = mip 0 双线性（旧行为保留，其它 shader 还在用）；
//   - sampleMip(u,v,lod) = 三线性：在相邻两级各双线性一次，再按 lod 小数部分混合。
class texture
{
public:
	texture() = default;
	texture(const std::string& path) { Load(path); }

	// 加载纹理并生成完整 mip chain。
	// 加载失败时 width/height 归 0、mips 清空，采样会兜底返回洋红。
	bool Load(const std::string& path)
	{
		stbi_set_flip_vertically_on_load(true);   // v=0 在底部（OpenGL 约定）
		int w, h, ch;
		unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
		if (!data)
		{
			printf("Failed to load texture: %s\n", path.c_str());
			width = height = 0;
			mips.clear();
			return false;
		}

		width = w;
		height = h;
		BuildMipChain(data);   // 从原始 RGBA 出发，逐级降采样 + tiled
		stbi_image_free(data);
		return true;
	}

	// 原始尺寸（EasyRenderer 计算 LOD 时要用）
	int Width() const { return width; }
	int Height() const { return height; }

	// 普通双线性采样 = 始终用 mip 0。
	// 保留给不关心 mipmap 的 shader（NormalMapShader / TextureShader 等）。
	Vec3 sample(float u, float v) const
	{
		return sampleMip(u, v, 0.0f);
	}

	// 三线性采样：在 lod 处选择相邻两级 mip，
	// 每级各自双线性一次，再按 lod 的小数部分线性混合。
	Vec3 sampleMip(float u, float v, float lod) const
	{
		// 加载失败 / 无 mip 时兜底洋红，防止对空数组寻址崩溃
		if (width == 0 || height == 0 || mips.empty()) return Vec3(255, 0, 255);

		// 把 lod 夹在 [0, 最大级] 之间
		int maxLevel = (int)mips.size() - 1;
		lod = std::max(0.0f, std::min((float)maxLevel, lod));

		// 取相邻两级
		int level0 = (int)lod;                                  // 向下取整的级
		int level1 = (level0 < maxLevel) ? level0 + 1 : level0; // 上一级（已到顶就同级别）
		float frac = lod - level0;                              // 两级之间的权重

		// 两级各双线性，再混合 = 三线性
		Vec3 c0 = SampleLevel(u, v, level0);
		Vec3 c1 = SampleLevel(u, v, level1);
		return c0 * (1.0f - frac) + c1 * frac;
	}

private:
	static const int TILE = 32;   // tile 边长

	// 一级 mip：tiled 布局。
	// 每级尺寸不同，所以 tilesX/tilesY/pixels 都随级存储。
	struct MipLevel
	{
		int width = 0, height = 0;   // 本级实际尺寸（可能不是 32 的倍数）
		int tilesX = 0, tilesY = 0;  // 横向/纵向 tile 个数
		std::vector<unsigned char> pixels;   // RGBA，tiled 排布
	};

	int width = 0, height = 0;   // mip 0 尺寸：wrap 与 LOD 计算用
	std::vector<MipLevel> mips;  // mip 链，mips[0] 是原始尺寸

	// 把线性 RGBA 重排成 32×32 tile。
	// 为什么 tile：双线性采样要读 (x0,y0)(x1,y0)(x0,y1)(x1,y1) 四个邻近纹素，
	// 线性布局下 (x,y) 和 (x,y+1) 相隔一整行（4K 图 = 16KB），必 cache miss；
	// tiled 后 32×32 邻域连续，四个点大概率落在同一条 cache line 内。
	MipLevel MakeTiled(const unsigned char* linear, int w, int h)
	{
		MipLevel m;
		m.width = w;
		m.height = h;
		m.tilesX = (w + TILE - 1) / TILE;
		m.tilesY = (h + TILE - 1) / TILE;

		// 按整块尺寸分配并清零：边缘不足一块的用 0 填充，
		// 这样寻址不会越界（sample 保证 x<width、y<height，读不到填充区）。
		int paddedW = m.tilesX * TILE;
		int paddedH = m.tilesY * TILE;
		m.pixels.assign((size_t)paddedW * paddedH * 4, 0);

		for (int y = 0; y < h; ++y)
		{
			for (int x = 0; x < w; ++x)
			{
				// tile 坐标 + tile 内坐标
				int tx = x / TILE;
				int ty = y / TILE;
				int inX = x % TILE;
				int inY = y % TILE;

				// tiled 地址 = (tile 序号 × TILE×TILE + tile 内偏移) × 4 通道
				size_t dst = ((size_t)(ty * m.tilesX + tx) * TILE * TILE
				              + (size_t)inY * TILE + inX) * 4;
				size_t src = ((size_t)y * w + x) * 4;

				m.pixels[dst + 0] = linear[src + 0];
				m.pixels[dst + 1] = linear[src + 1];
				m.pixels[dst + 2] = linear[src + 2];
				m.pixels[dst + 3] = linear[src + 3];
			}
		}
		return m;
	}

	// 生成 mip chain：每级长宽减半，2×2 盒式滤波降采样，再 tiled。
	// 盒式滤波 = 取 2×2 四个纹素的平均值；边界用 min 防越界（奇数尺寸也能工作）。
	void BuildMipChain(const unsigned char* level0)
	{
		mips.clear();
		mips.push_back(MakeTiled(level0, width, height));

		int w = width, h = height;
		std::vector<unsigned char> linear(level0, level0 + (size_t)w * h * 4);   // 上一级的线性数据

		while (w > 1 || h > 1)
		{
			int nw = std::max(1, w / 2);
			int nh = std::max(1, h / 2);
			std::vector<unsigned char> next((size_t)nw * nh * 4);

			for (int y = 0; y < nh; ++y)
			{
				for (int x = 0; x < nw; ++x)
				{
					// 源图里对应的 2×2 区域（奇数尺寸时右/下边界用 min 收紧）
					int x0 = x * 2;
					int y0 = y * 2;
					int x1 = std::min(x0 + 1, w - 1);
					int y1 = std::min(y0 + 1, h - 1);

					for (int c = 0; c < 4; ++c)   // RGBA 四个通道
					{
						unsigned s = linear[((size_t)y0 * w + x0) * 4 + c]
						           + linear[((size_t)y0 * w + x1) * 4 + c]
						           + linear[((size_t)y1 * w + x0) * 4 + c]
						           + linear[((size_t)y1 * w + x1) * 4 + c];
						next[((size_t)y * nw + x) * 4 + c] = (unsigned char)(s / 4);
					}
				}
			}

			mips.push_back(MakeTiled(next.data(), nw, nh));
			linear = std::move(next);   // 下一轮从这一级继续降采样
			w = nw;
			h = nh;
		}
	}

	// 某一级内的双线性采样：wrap 环绕 + tiled 寻址。
	Vec3 SampleLevel(float u, float v, int level) const
	{
		const MipLevel& m = mips[level];

		// wrap：把 u/v 映射到 [0,1)
		u = u - floorf(u);
		v = v - floorf(v);

		// 连续浮点坐标 → 整数纹素 + 小数偏移
		float fx = u * m.width;
		float fy = v * m.height;
		int x0 = (int)fx;
		int y0 = (int)fy;
		float tx = fx - x0;   // [0,1)
		float ty = fy - y0;

		// 右下角纹素：+1 后取模实现无缝环绕
		int x1 = (x0 + 1) % m.width;
		int y1 = (y0 + 1) % m.height;

		// 四个邻近纹素
		Vec3 c00 = Coloring(m, x0, y0);
		Vec3 c10 = Coloring(m, x1, y0);
		Vec3 c01 = Coloring(m, x0, y1);
		Vec3 c11 = Coloring(m, x1, y1);

		// 先横向两次插值，再纵向一次
		Vec3 top = c00 * (1.0f - tx) + c10 * tx;
		Vec3 bottom = c01 * (1.0f - tx) + c11 * tx;
		return top * (1.0f - ty) + bottom * ty;
	}

	// 取某级第 (x, y) 个纹素（tiled 寻址）
	Vec3 Coloring(const MipLevel& m, int x, int y) const
	{
		int tx = x / TILE;
		int ty = y / TILE;
		int inX = x % TILE;
		int inY = y % TILE;

		size_t idx = ((size_t)(ty * m.tilesX + tx) * TILE * TILE
		              + (size_t)inY * TILE + inX) * 4;
		return Vec3(m.pixels[idx], m.pixels[idx + 1], m.pixels[idx + 2]);
	}
};
