#pragma once
#include <algorithm>
#include <array>
#include <cmath>

#include "Vec3.h"

// sRGB → 线性。输入/输出都保持 0~255，和现有管线单位一致。
// 用标准 sRGB 分段公式（比纯 pow(2.2) 更准；pow 近似版也够教学用）
inline float SrgbToLinear(float c)
{
	float x = c / 255.0f;
	x = (x <= 0.04045f) ? (x / 12.92f)
		: powf((x + 0.055f) / 1.055f, 2.4f);
	return x * 255.0f;
}


// 线性 → sRGB。写帧缓冲前调用。
inline float LinearToSrgb(float c)
{
	if (c <= 0.0f) return 0.0f;
	float x = c / 255.0f;
	x = (x <= 0.0031308f) ? (x * 12.92f)
		: (1.055f * powf(x, 1.0f / 2.4f) - 0.055f);
	return x * 255.0f;
}

// ACES 电影色调映射（Narkowicz 2015 的拟合式）。
// 作用是把高光平滑地压进 [0,1]，而不是像直接 clamp 那样把亮的金属高光
// 切成一片死白；暗部也会被稍微提亮一点，观感更接近相机。
inline Vec3 TonemapACES(const Vec3& c)
{
	const float a = 2.51f, b = 0.03f, cc = 2.43f, d = 0.59f, e = 0.14f;
	const auto curve = [&](float x)
	{
		x = std::max(0.0f, x);
		return std::min(1.0f, (x * (a * x + b)) / (x * (cc * x + d) + e));
	};
	return Vec3(curve(c.x), curve(c.y), curve(c.z));
}

// 线性 → sRGB，但走查表。
// 逐像素着色里每个片元要做 3 次 powf，是实打实的开销；输出只有 8 位，
// 所以预先算一张 4096 项的表，之后每个通道就是一次乘加 + 一次查表。
// 表在第一次调用时构造（函数局部 static，线程安全）。
inline unsigned char LinearToSrgbByte(float c)
{
	static const auto table = []()
	{
		std::array<unsigned char, 4097> t{};
		for (int i = 0; i <= 4096; ++i)
		{
			const float x = (float)i / 4096.0f;
			t[i] = (unsigned char)std::min(255.0f, std::max(0.0f, LinearToSrgb(x * 255.0f)));
		}
		return t;
	}();

	if (!(c > 0.0f)) return 0;      // 同时挡住 NaN
	if (c >= 1.0f) return 255;
	return table[(int)(c * 4096.0f + 0.5f)];
}

// 供画面输出（片段着色器与天空背景）共用的最后一步：
//   曝光 → 色调映射（可选）→ Gamma 编码（可选）
// 输入是线性的、可以大于 1 的颜色；输出是 0~255 的帧缓冲颜色。
inline Vec3 EncodeOutput(const Vec3& linear, bool tonemap, float exposure, bool gamma)
{
	Vec3 c = linear * std::max(0.0f, exposure);
	if (tonemap) c = TonemapACES(c);

	auto channel = [gamma](float v)
	{
		return gamma ? (float)LinearToSrgbByte(v) : v * 255.0f;
	};

	return Vec3(channel(c.x), channel(c.y), channel(c.z));
}
