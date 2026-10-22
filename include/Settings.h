#pragma once

// 用户设置：显示模式 + 各项灵敏度。
// 存成工作目录下的 settings.ini（单文件 exe 运行时工作目录就是资源缓存目录，
// 即 %LOCALAPPDATA%\EasyRenderer\assets）。格式是最简单的 key=value，方便手改。

#include <cstdio>
#include <cstring>

enum class DisplayMode
{
	Fullscreen = 0,   // 桌面全屏：铺满显示器，不切分辨率
	Borderless = 1,   // 无边框窗口：普通窗口，去掉边框并铺满显示器
	Windowed   = 2,   // 普通窗口：回到创建时的尺寸并居中
};

struct Settings
{
	DisplayMode displayMode = DisplayMode::Fullscreen;

	// 灵敏度
	float orbitSensitivity = 0.005f;   // 鼠标环绕：xrel * 该值，越小越稳
	float zoomStep         = 0.10f;    // 滚轮每格缩放比例（0.1 = 10%）
	float moveSpeed        = 0.10f;    // 自由相机 WASD 移动速度
	float fovStep          = 1.0f;     // Q/E 每次调 FOV 的幅度

	int   msaaSamples      = 4;        // MSAA 子采样点数：1(关闭) / 2 / 4

	// 阴影（CPU 射线求交）
	bool  shadowsEnabled   = true;     // 总开关
	int   shadowSamples    = 4;        // 每个像素的射线数：1 = 硬阴影
	float shadowSoftness   = 0.03f;    // 光源角度半径（弧度），越大半影越宽
	int   shadowMaxLights  = 1;        // 只让前 N 个光源投阴影，用来控制开销

	static const char* FileName() { return "settings.ini"; }

	// 文件不存在或某一行不合法时保留默认值，不会写坏
	void Load()
	{
		FILE* f = std::fopen(FileName(), "rb");
		if (!f) return;

		char line[256];
		while (std::fgets(line, sizeof(line), f))
		{
			char key[64] = { 0 };
			float value = 0.0f;
			if (std::sscanf(line, "%63[^= \t]=%f", key, &value) != 2) continue;

			if (std::strcmp(key, "displayMode") == 0)
			{
				const int m = (int)value;
				if (m >= 0 && m <= 2) displayMode = (DisplayMode)m;
			}
			else if (std::strcmp(key, "orbitSensitivity") == 0) orbitSensitivity = value;
			else if (std::strcmp(key, "zoomStep") == 0)         zoomStep = value;
			else if (std::strcmp(key, "moveSpeed") == 0)        moveSpeed = value;
			else if (std::strcmp(key, "fovStep") == 0)          fovStep = value;
			else if (std::strcmp(key, "msaaSamples") == 0)
			{
				const int n = (int)value;
				if (n == 1 || n == 2 || n == 4) msaaSamples = n;
			}
			else if (std::strcmp(key, "shadowsEnabled") == 0)  shadowsEnabled = (value != 0.0f);
			else if (std::strcmp(key, "shadowSamples") == 0)
			{
				const int n = (int)value;
				if (n >= 1 && n <= 16) shadowSamples = n;
			}
			else if (std::strcmp(key, "shadowSoftness") == 0)  shadowSoftness = value;
			else if (std::strcmp(key, "shadowMaxLights") == 0)
			{
				const int n = (int)value;
				if (n >= 1 && n <= 4) shadowMaxLights = n;
			}
		}
		std::fclose(f);
	}

	void Save() const
	{
		FILE* f = std::fopen(FileName(), "wb");
		if (!f) return;
		std::fprintf(f, "displayMode=%d\n", (int)displayMode);
		std::fprintf(f, "orbitSensitivity=%.6f\n", orbitSensitivity);
		std::fprintf(f, "zoomStep=%.6f\n", zoomStep);
		std::fprintf(f, "moveSpeed=%.6f\n", moveSpeed);
		std::fprintf(f, "fovStep=%.6f\n", fovStep);
		std::fprintf(f, "msaaSamples=%d\n", msaaSamples);
		std::fprintf(f, "shadowsEnabled=%d\n", shadowsEnabled ? 1 : 0);
		std::fprintf(f, "shadowSamples=%d\n", shadowSamples);
		std::fprintf(f, "shadowSoftness=%.6f\n", shadowSoftness);
		std::fprintf(f, "shadowMaxLights=%d\n", shadowMaxLights);
		std::fclose(f);
	}
};
