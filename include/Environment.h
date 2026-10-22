#pragma once

#include <algorithm>

#include "Vec3.h"

// 程序化环境：天顶 → 地平线 → 地面的渐变，加一个太阳光晕。
// 所有颜色都是线性空间，太阳附近可以超过 1，最后由色调映射压回显示范围。
//
// 同一个函数服务两处，保证“看到的天空”和“照到模型上的环境光”是一回事：
//   1) 背景天空：EasyRenderer 每帧按视线方向采样；
//   2) PBR 间接光：漫反射按法线方向采样，镜面按反射方向采样。
struct Environment
{
	Vec3 zenith   = Vec3(0.09f, 0.20f, 0.46f);   // 天顶：偏冷的蓝
	Vec3 horizon  = Vec3(0.46f, 0.55f, 0.66f);   // 地平线：发白
	Vec3 ground   = Vec3(0.09f, 0.085f, 0.08f);  // 地面：暖灰
	Vec3 sunColor = Vec3(1.00f, 0.93f, 0.80f);   // 太阳偏暖
	Vec3 sunDir   = Vec3(0.45f, 0.38f, 0.80f);   // 指向太阳：前方偏右上，能看到高光
	float intensity = 0.55f;                      // 环境光整体强度（漫反射、镜面、天空共用）

	Vec3 Sample(const Vec3& dir) const
	{
		const Vec3 d = dir.normalized();
		const float y = d.y;

		// 天顶 ↔ 地平线 ↔ 地面。smoothstep 比 pow 便宜，逐像素调用也不心疼。
		float t = (y >= 0.0f) ? y : -y;
		t = t * t * (3.0f - 2.0f * t);
		const Vec3 base = (y >= 0.0f)
			? (horizon + (zenith - horizon) * t)
			: (horizon + (ground - horizon) * t);

		// 太阳：小而亮的盘 + 一圈柔和光晕。
		// 不用 pow(cos, n)：n 要上千才能收出 2° 的盘，逐像素算太贵。
		// 改成对 (1 - cosθ) 做线性阈值——它在太阳附近近似 θ²/2，配合两次 smoothstep
		// 就能同时得到硬边日面和两段衰减的光晕，全程只有乘加。
		const Vec3 sun = sunDir.normalized();
		const float x = std::max(0.0f, 1.0f - d.dot(sun));   // 0 = 正对太阳
		const float core = 1.0f - std::min(1.0f, x * 3000.0f);  // 角半径约 1.5°
		const float halo = 1.0f - std::min(1.0f, x * 170.0f);   // 角半径约 6.9°
		const float glow = core * core * 2.6f + halo * halo * 0.10f + halo * 0.22f;

		return (base + sunColor * glow) * intensity;
	}

	// 粗糙表面的近似“预过滤”：把镜面反射往整体平均值拉，避免低频环境也出现锐利反射
	Vec3 Average() const
	{
		return (zenith * 0.45f + horizon * 0.40f + ground * 0.15f) * intensity;
	}

	// 给定入射方向（从眼睛指向表面），返回关于法线的反射方向
	static Vec3 Reflect(const Vec3& incident, const Vec3& n)
	{
		return incident - n * (2.0f * n.dot(incident));
	}
};
