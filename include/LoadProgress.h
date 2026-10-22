#pragma once

// 加载进度：加载线程写，界面线程读。
//
// 为什么按"资源字节数"而不是"第几个场景"算进度：
// 场景 5 是单个 42 万面的模型，按场景数分 5 档的话，进度条会在 80% 卡十几秒，
// 看起来跟卡死没区别。改成按体积计权之后，OBJ 解析和 BVH 构建这些"大头"
// 都能在进度条上平滑体现出来。
//
// 计权规则（前置扫描和实际加载必须一致，否则进度会对不上）：
//     .obj  → 体积 × 3（解析占 1 份，切线 + BVH 各占 1 份）
//     图片  → 体积

#include <atomic>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>

namespace LoadProgress
{
	// ---------------- 内部状态 ----------------
	inline std::atomic<uint64_t>& CompletedRef() { static std::atomic<uint64_t> v{ 0 }; return v; }
	inline std::atomic<uint64_t>& CurrentWeightRef() { static std::atomic<uint64_t> v{ 0 }; return v; }
	inline std::atomic<uint32_t>& ItemFractionRef() { static std::atomic<uint32_t> v{ 0 }; return v; } // 0..10000
	inline std::atomic<uint64_t>& TotalRef() { static std::atomic<uint64_t> v{ 1 }; return v; }
	inline std::atomic<bool>& IndeterminateRef() { static std::atomic<bool> v{ false }; return v; }

	inline std::mutex& LabelMutex() { static std::mutex m; return m; }
	inline std::string& LabelRef() { static std::string s; return s; }

	// ---------------- 界面线程读 ----------------

	inline float Fraction()
	{
		const uint64_t total = TotalRef().load(std::memory_order_relaxed);
		if (total == 0) return 0.0f;

		const uint64_t done = CompletedRef().load(std::memory_order_relaxed);
		const uint64_t weight = CurrentWeightRef().load(std::memory_order_relaxed);
		const uint32_t frac = ItemFractionRef().load(std::memory_order_relaxed);

		// 正在加载的那一项按它自己的内部进度折算
		const double value = (double)done + (double)weight * ((double)frac / 10000.0);
		const double f = value / (double)total;
		return (float)(f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f));
	}

	// 估算不出来时为 true，界面改成来回滚动的不确定进度条
	inline bool Indeterminate() { return IndeterminateRef().load(std::memory_order_relaxed); }

	inline std::string GetLabel()
	{
		std::lock_guard<std::mutex> lock(LabelMutex());
		return LabelRef();
	}

	// ---------------- 加载线程写 ----------------

	inline void Reset(uint64_t total)
	{
		CompletedRef() = 0;
		CurrentWeightRef() = 0;
		ItemFractionRef() = 0;
		TotalRef() = (total > 0) ? total : 1;
		IndeterminateRef() = (total == 0);

		std::lock_guard<std::mutex> lock(LabelMutex());
		LabelRef().clear();
	}

	inline void SetLabel(const std::string& text)
	{
		std::lock_guard<std::mutex> lock(LabelMutex());
		LabelRef() = text;
	}

	// 开始一项：给它一个权重，进度条在这个权重区间内按 SetItemFraction 平滑推进
	inline void BeginItem(const std::string& label, uint64_t weight)
	{
		SetLabel(label);
		CurrentWeightRef() = (weight > 0) ? weight : 1;
		ItemFractionRef() = 0;
	}

	inline void SetItemFraction(double f)
	{
		if (f < 0.0) f = 0.0;
		if (f > 1.0) f = 1.0;
		ItemFractionRef() = (uint32_t)(f * 10000.0);
	}

	inline void EndItem()
	{
		CompletedRef() += CurrentWeightRef().load();
		CurrentWeightRef() = 0;
		ItemFractionRef() = 0;
	}

	// 不需要细分的项（比如一张贴图）：加载完直接把它的体积计入完成
	inline void Add(uint64_t bytes)
	{
		CompletedRef() += bytes;
	}

	// 全部结束时收尾。前置扫描是保守估计（会把 gun_mesh.obj、
	// 只在材质下拉框里用到的 lapis 贴图也算进去），所以最后一定差一点点。
	inline void Finish()
	{
		CompletedRef() = TotalRef().load();
		CurrentWeightRef() = 0;
		ItemFractionRef() = 0;
	}

	inline uint64_t FileSize(const std::string& path)
	{
		std::error_code ec;
		const uint64_t size = (uint64_t)std::filesystem::file_size(path, ec);
		return ec ? 0 : size;
	}

	// 前置扫描：把所有会被加载的资源的计权体积加起来。
	// 遍历的是当前工作目录下的 scenes/ —— 单文件运行时它就是释放出来的资源目录。
	inline uint64_t EstimateTotalWork(const char* assetDir = "scenes")
	{
		std::error_code ec;
		if (!std::filesystem::is_directory(assetDir, ec)) return 0;

		uint64_t total = 0;
		for (std::filesystem::recursive_directory_iterator it(assetDir,
				std::filesystem::directory_options::skip_permission_denied, ec), end;
			it != end; it.increment(ec))
		{
			if (ec) break;

			std::error_code fec;
			if (!it->is_regular_file(fec) || fec) continue;

			const uint64_t size = (uint64_t)it->file_size(fec);
			if (fec) continue;

			std::string ext = it->path().extension().string();
			for (char& c : ext) c = (char)std::tolower((unsigned char)c);

			if (ext == ".obj") total += size * 3;   // 解析 + 切线 + BVH
			else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") total += size;
		}
		return total;
	}
}
