// EasyRenderer 离线性能基准
// ---------------------------------------------------------------------------
// 目的：在不创建窗口的前提下驱动真实的渲染核心（顶点变换 + 分带光栅化 + PBR 着色），
//       用 std::chrono 统计稳定帧耗时，为论文第 6 章提供可复现的数据。
//
// 与主程序的关系：本文件只负责“建缓冲、算时间、打印结果”，
// 实际绘制调用的是与主程序完全相同的三个接口：
//       EasyRenderer::BeginFrame   （清屏 + 用相机算 viewProj）
//       EasyRenderer::IsVisible    （AABB 视锥剔除）
//       EasyRenderer::DrawModel    （两阶段并行绘制）
// 因此测到的是渲染核心的真实开销，不含窗口呈现、垂直同步与 ImGui 绘制。
//
// 用法示例：
//   bench.exe --scene scenes/scene2.txt --frames 30 --threads 32
//   bench.exe --scene benchmark/scenes/multi.txt --frames 15 --threads 1 --mip 0
// ---------------------------------------------------------------------------
#include <SDL3/SDL.h>
#include <omp.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Scene.h"
#include "EasyRenderer.h"

static int ArgInt(int argc, char** argv, const char* name, int def)
{
	for (int i = 1; i + 1 < argc; ++i)
		if (std::strcmp(argv[i], name) == 0) return std::atoi(argv[i + 1]);
	return def;
}

static std::string ArgStr(int argc, char** argv, const char* name, const char* def)
{
	for (int i = 1; i + 1 < argc; ++i)
		if (std::strcmp(argv[i], name) == 0) return std::string(argv[i + 1]);
	return std::string(def);
}

int main(int argc, char** argv)
{
	const std::string scenePath = ArgStr(argc, argv, "--scene", "scenes/scene1.txt");
	const int w       = ArgInt(argc, argv, "--w", 1200);
	const int h       = ArgInt(argc, argv, "--h", 720);
	const int frames  = ArgInt(argc, argv, "--frames", 20);
	const int threads = ArgInt(argc, argv, "--threads", 0);   // 0 = 用默认（全部核）
	const int mip     = ArgInt(argc, argv, "--mip", 1);
	const int normal  = ArgInt(argc, argv, "--normal", 1);
	const int ao      = ArgInt(argc, argv, "--ao", 1);
	const int gamma   = ArgInt(argc, argv, "--gamma", 1);
	const int warmup  = ArgInt(argc, argv, "--warmup", 2);

	// 线程数必须在任何 OpenMP 区域之前设定
	if (threads > 0) omp_set_num_threads(threads);
	const int effThreads = omp_get_max_threads();

	// ---- 1. 加载场景（加载耗时不计入统计）----
	Scene scene;
	if (!scene.Load(scenePath))
	{
		printf("LOAD_FAIL %s\n", scenePath.c_str());
		return 1;
	}

	size_t totalFaces = 0;
	for (auto& m : scene.models) totalFaces += m.mesh.Faces.size();

	// ---- 2. 建渲染器（与主程序同一个类）----
	EasyRenderer renderer;
	renderer.StartUp(w, h);

	PBRShader& sh = renderer.GetShader();
	sh.enableMipmap    = (mip != 0);
	sh.enableNormalMap = (normal != 0);
	sh.enableAO        = (ao != 0);
	sh.enableGamma     = (gamma != 0);

	// 不初始化 SDL、不建窗口，只需要一份像素格式描述符用于写帧缓冲
	const SDL_PixelFormatDetails* fmt = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_XRGB8888);

	// 一帧 = 场景动画 + 建可见队列（视锥剔除） + 逐个模型绘制
	auto frame = [&]()
	{
		scene.UpDate();
		renderer.BeginFrame(scene.camera, scene.lights, w, h);
		for (auto& m : scene.models)
			if (renderer.IsVisible(m))
				renderer.DrawModel(m, w, h, fmt);
	};

	// ---- 3. 预热：排除首次访问内存/缓存冷启动的干扰 ----
	for (int f = 0; f < warmup; ++f) frame();

	// ---- 4. 计时 ----
	auto t0 = std::chrono::high_resolution_clock::now();
	for (int f = 0; f < frames; ++f) frame();
	auto t1 = std::chrono::high_resolution_clock::now();

	const double totalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	const double avgMs   = totalMs / (double)frames;

	printf("RESULT scene=%s models=%zu tris=%zu w=%d h=%d threads=%d frames=%d avgMs=%.2f fps=%.2f mtris=%.2f mip=%d normal=%d ao=%d gamma=%d\n",
		scenePath.c_str(), scene.models.size(), totalFaces, w, h, effThreads, frames,
		avgMs, 1000.0 / avgMs, (double)totalFaces / avgMs / 1000.0,
		mip, normal, ao, gamma);

	return 0;
}
