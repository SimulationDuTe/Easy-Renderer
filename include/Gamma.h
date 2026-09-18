#pragma once
#include <cmath>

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