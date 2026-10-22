// 离线截图工具：不开窗口，直接调用渲染核心画一帧，写出 PPM。
//
// 用途：
//   - 改渲染代码后对比改动前后的画面（回归检查）
//   - 给 README / 论文生成不依赖窗口分辨率的固定截图
//   - 测试近平面裁剪：把相机放进模型内部，看画面是否还正常
//
// 用法（在仓库根目录执行）：
//   render_shot <scene.txt> <out.ppm> [--w 1200] [--h 720] [--frames 2] [--msaa 4]
//               [--no-env] [--no-tonemap] [--no-sky] [--exposure 1.0]
//               [--no-shadows] [--cam x,y,z] [--look yaw,pitch]
//
// --cam 会把相机切到自由模式并放到指定位置，--look 给角度（度）。
#include <SDL3/SDL.h>
#include <omp.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "EasyRenderer.h"
#include "Scene.h"

static int ArgInt(int argc, char** argv, const char* name, int def)
{
	for (int i = 1; i + 1 < argc; ++i)
		if (std::strcmp(argv[i], name) == 0) return std::atoi(argv[i + 1]);
	return def;
}

static float ArgFloat(int argc, char** argv, const char* name, float def)
{
	for (int i = 1; i + 1 < argc; ++i)
		if (std::strcmp(argv[i], name) == 0) return (float)std::atof(argv[i + 1]);
	return def;
}

static bool HasFlag(int argc, char** argv, const char* name)
{
	for (int i = 1; i < argc; ++i)
		if (std::strcmp(argv[i], name) == 0) return true;
	return false;
}

static bool ArgVec3(int argc, char** argv, const char* name, Vec3& out)
{
	for (int i = 1; i + 1 < argc; ++i)
	{
		if (std::strcmp(argv[i], name) != 0) continue;
		float x = 0, y = 0, z = 0;
		if (std::sscanf(argv[i + 1], "%f,%f,%f", &x, &y, &z) == 3)
		{
			out = Vec3(x, y, z);
			return true;
		}
	}
	return false;
}

int main(int argc, char** argv)
{
	if (argc < 3)
	{
		std::printf("usage: render_shot <scene.txt> <out.ppm> [--w N] [--h N] [--msaa N]\n");
		return 2;
	}

	const std::string scenePath = argv[1];
	const std::string outPath = argv[2];
	const int w = ArgInt(argc, argv, "--w", 1200);
	const int h = ArgInt(argc, argv, "--h", 720);
	const int frames = ArgInt(argc, argv, "--frames", 2);
	const int msaa = ArgInt(argc, argv, "--msaa", 4);

	Scene scene;
	if (!scene.Load(scenePath))
	{
		std::printf("LOAD_FAIL %s\n", scenePath.c_str());
		return 1;
	}

	EasyRenderer renderer;
	renderer.StartUp(w, h, msaa);

	PBRShader& sh = renderer.GetShader();
	sh.enableEnv = !HasFlag(argc, argv, "--no-env");
	sh.enableSky = !HasFlag(argc, argv, "--no-sky");
	sh.enableTonemap = !HasFlag(argc, argv, "--no-tonemap");
	sh.exposure = ArgFloat(argc, argv, "--exposure", 1.0f);
	sh.env.intensity = ArgFloat(argc, argv, "--env-intensity", sh.env.intensity);
	sh.shadowEnabled = !HasFlag(argc, argv, "--no-shadows");

	Vec3 camPos;
	if (ArgVec3(argc, argv, "--cam", camPos))
	{
		float yawDeg = 0.0f, pitchDeg = 0.0f;
		for (int i = 1; i + 1 < argc; ++i)
		{
			if (std::strcmp(argv[i], "--look") == 0)
				std::sscanf(argv[i + 1], "%f,%f", &yawDeg, &pitchDeg);
		}
		scene.camera.SetFreePose(camPos,
			yawDeg * 3.14159265f / 180.0f,
			pitchDeg * 3.14159265f / 180.0f);
	}

	const SDL_PixelFormatDetails* fmt = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_XRGB8888);

	// 和 RenderManager 一样：每帧刷新“世界 → 模型”的逆矩阵，BVH 本身建在模型空间不用重建
	ShadowScene shadowScene;

	const auto t0 = std::chrono::high_resolution_clock::now();
	for (int f = 0; f < frames; ++f)
	{
		scene.UpDate();

		shadowScene.objects.clear();
		shadowScene.objects.reserve(scene.models.size());
		for (const Model& m : scene.models)
		{
			ShadowObject so;
			so.bvh = &m.bvh;
			so.invModel = m.modelMatrix.InverseAffine();
			shadowScene.objects.push_back(so);
		}
		sh.shadowScene = &shadowScene;

		renderer.BeginFrame(scene.camera, scene.lights, w, h);
		for (auto& m : scene.models)
			if (renderer.IsVisible(m))
				renderer.DrawModel(m, w, h, fmt);
	}
	const auto t1 = std::chrono::high_resolution_clock::now();
	const double avgMs = std::chrono::duration<double, std::milli>(t1 - t0).count() / (double)frames;

	const ColorBuffer& fb = renderer.GetFramebuffer();

	FILE* fp = std::fopen(outPath.c_str(), "wb");
	if (!fp)
	{
		std::printf("OPEN_FAIL %s\n", outPath.c_str());
		return 1;
	}
	std::fprintf(fp, "P6\n%d %d\n255\n", w, h);
	std::vector<unsigned char> row((size_t)w * 3);
	for (int y = 0; y < h; ++y)
	{
		for (int x = 0; x < w; ++x)
		{
			const uint32_t p = fb(x, y);
			row[(size_t)x * 3 + 0] = (unsigned char)((p >> 16) & 0xFFu);
			row[(size_t)x * 3 + 1] = (unsigned char)((p >> 8) & 0xFFu);
			row[(size_t)x * 3 + 2] = (unsigned char)(p & 0xFFu);
		}
		std::fwrite(row.data(), 1, row.size(), fp);
	}
	std::fclose(fp);

	std::printf("SHOT %s %dx%d msaa=%d env=%d sky=%d tonemap=%d exposure=%.2f avgMs=%.2f\n",
		outPath.c_str(), w, h, msaa, (int)sh.enableEnv, (int)sh.enableSky,
		(int)sh.enableTonemap, sh.exposure, avgMs);
	return 0;
}
