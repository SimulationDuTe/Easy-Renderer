#pragma once

#include <SDL3/SDL.h>

#include <algorithm>

#include "Buffer.h"
#include "Vec3.h"
#include "Shader.h"


//光栅化器
//
// 支持 MSAA：每个像素有 N 个子采样点。
//   - 覆盖测试、深度测试：按子采样点做（便宜）
//   - 片段着色：每像素只做一次（贵），用的是被覆盖子采样点的质心
class Rasterizer
{
public:

	//边函数(p在a-b间哪一点)
	//edge(A, B, P) = (B-A) × (P-A)
	static float Edge(const Vec3& A, const Vec3& B, const Vec3& P)
	{
		return (B.x - A.x) * (P.y - A.y) - (B.y - A.y) * (P.x - A.x);
	}

	// 第 i 个子采样点相对像素左上角的偏移。
	// 1x 特意用 (0,0)，也就是保持原来"在整数像素位置取样"的行为，
	// 这样关掉抗锯齿时的画面和加 MSAA 之前逐像素一致（方便对比截图）。
	static void SampleOffset(int samples, int i, float& dx, float& dy)
	{
		static const float k1[1][2] = { { 0.00f, 0.00f } };
		static const float k2[2][2] = { { 0.25f, 0.25f }, { 0.75f, 0.75f } };
		static const float k4[4][2] = { { 0.25f, 0.25f }, { 0.75f, 0.25f },
										{ 0.25f, 0.75f }, { 0.75f, 0.75f } };

		if (samples <= 1) { dx = k1[0][0]; dy = k1[0][1]; return; }
		if (samples == 2) { dx = k2[i][0]; dy = k2[i][1]; return; }
		dx = k4[i][0]; dy = k4[i][1];
	}

	// 整屏光栅化：转发成"画整个高度范围的条带"
	static void DrawTriangle(MSAABuffer& target, const SDL_PixelFormatDetails* fmt,
		const Vec3 v[3], const float invW[3], Shader& shader)
	{
		DrawTriangleBand(target, fmt, v, invW, shader, 0, target.Height());
	}

	// 只光栅化 y ∈ [yStart, yEnd) 的条带。
	// 多线程:每个线程负责一条带，条带互不重叠 → 没有数据竞争。
	static void DrawTriangleBand(MSAABuffer& target, const SDL_PixelFormatDetails* fmt,
		const Vec3 v[3], const float invW[3], Shader& shader, int yStart, int yEnd)
	{
		/*
		*包围盒是矩形的，超出了实际三角形的面积，故而有点并不在三角形中，所以需要通过边函数来判断，这是为了优化，
		*而判断产生的副产物——三角形面积比值（小三角形与整个三角形），则可以用来通过归一化计算重心坐标，因为重心坐标等于归一化的面积比值
		*/
		const int W = target.Width();
		const int H = target.Height();
		const int N = target.Samples();

		//计算三角形包围盒，只是三角形的最小外接矩形，方便遍历像素
		int minX = std::max(0, (int)std::min({ v[0].x,v[1].x,v[2].x }));//左边界和最左边的x比谁大
		int maxX = std::min(W - 1, (int)std::max({ v[0].x,v[1].x,v[2].x }));//右边界和最右边的x比谁小

		//y 范围和本线程的条带求交集(达到每个线程渲染该条带的效果)
		int minY = std::max(yStart, std::max(0, (int)std::min({ v[0].y, v[1].y, v[2].y })));
		int maxY = std::min(yEnd - 1, std::min(H - 1, (int)std::max({ v[0].y, v[1].y, v[2].y })));

		// 如果包围盒无效，直接返回
		if (minX > maxX || minY > maxY) return;

		for (int y = minY; y <= maxY; ++y)
		{
			for (int x = minX; x <= maxX; ++x)
			{
				uint32_t covered = 0;      // 位掩码：哪些子采样点通过了覆盖 + 深度测试
				int coverCount = 0;
				float zs[MSAABuffer::kMaxSamples] = { 0.0f, 0.0f, 0.0f, 0.0f };
				float sumW0 = 0.0f, sumW1 = 0.0f, sumW2 = 0.0f;

				// ---- 1. 逐子采样点：覆盖测试 + 深度测试（便宜的部分）----
				for (int s = 0; s < N; ++s)
				{
					float dx = 0.0f, dy = 0.0f;
					SampleOffset(N, s, dx, dy);
					const Vec3 p(x + dx, y + dy, 0.0f);

					//假设顶点顺序 v[0]→v[1]→v[2] 是逆时针
					//顺序可更改，但不可混用，否则会出现负面积
					//e012为未归一化的权重，e0,e1,e2为点到边的距离
					const float e0 = Edge(v[1], v[2], p);
					const float e1 = Edge(v[2], v[0], p);
					const float e2 = Edge(v[0], v[1], p);

					//判断点是否在三角形内(包含边界)
					const bool inside = (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
					if (!inside) continue;

					//计算重心坐标(该点的权重)e0, e1, e2 是未归一化的权重，除以总和得到归一化的重心坐标。
					const float area = e0 + e1 + e2;
					if (area == 0.0f) continue;
					const float w0 = e0 / area, w1 = e1 / area, w2 = e2 / area;

					//深度插值及深度测试
					//z(ndc) 是 1/z(view) 的仿射函数，屏幕空间线性插值恰好正确，所以 z 不用校正
					const float z = w0 * v[0].z + w1 * v[1].z + w2 * v[2].z;
					if (z <= target.Depth(s)(x, y)) continue;//z 越小越远 → 被挡住

					covered |= (1u << s);
					++coverCount;
					zs[s] = z;
					sumW0 += w0; sumW1 += w1; sumW2 += w2;
				}

				if (covered == 0) continue;

				// ---- 2. 每个像素只跑一次片段着色（贵的部分）----
				// 用被覆盖子采样点的质心，而不是固定用像素中心：
				// 像素中心有可能落在三角形外面，那样插值出来的属性就是外推的，边缘会出现杂色。
				const float invCount = 1.0f / (float)coverCount;
				const float w0 = sumW0 * invCount;
				const float w1 = sumW1 * invCount;
				const float w2 = sumW2 * invCount;

				//透视矫正（屏幕重心坐标 × 每顶点 1/w，再归一化）
				//矫正重心坐标（权重），然后用矫正后的权重去插值其他属性
				//屏幕空间里线性的是 (A/w) 和 (1/w)，不是 A 本身
				float c0 = w0 * invW[0], c1 = w1 * invW[1], c2 = w2 * invW[2];//屏幕重心坐标 * (1/w)
				float cSum = c0 + c1 + c2;
				if (cSum <= 0.0f) cSum = 1.0f;//放除零保护
				c0 /= cSum, c1 /= cSum, c2 /= cSum;//归一化,

				//计算颜色插值(调用片段着色器)
				Vec3 color = shader.Fragment(c1, c2);

				// 钳制到 [0, 255]
				color.x = std::max(0.0f, std::min(255.0f, color.x));
				color.y = std::max(0.0f, std::min(255.0f, color.y));
				color.z = std::max(0.0f, std::min(255.0f, color.z));

				const uint32_t packed = SDL_MapRGBA(fmt, NULL,
					(Uint8)color.x,
					(Uint8)color.y,
					(Uint8)color.z,
					255);

				// ---- 3. 把这一次着色的结果写进所有通过测试的子采样点 ----
				for (int s = 0; s < N; ++s)
				{
					if ((covered & (1u << s)) == 0) continue;
					target.Depth(s)(x, y) = zs[s];
					target.Color(s)(x, y) = packed;
				}
			}
		}

	}

	
};
