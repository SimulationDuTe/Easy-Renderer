#pragma once

// 运行时动态加载模型：把「解析 OBJ + 解码贴图 + 建切线 + 建 BVH」放到工作线程。
//
// 为什么必须异步：Engine::StartUp 里已经踩过一次——主线程超过约 5 秒不泵消息，
// Windows 就把窗口标成「未响应」，之后连全屏切换都会失效。这里随便一个几十万面
// 的模型，光 BVH 就要一秒多，同步加载会稳定复现那个坑。
//
// 生命周期：主线程 Start() → 工作线程建好一整个 Scene → 主线程 Update() 接管。
// Scene 里只有 vector / unique_ptr，移动是 O(1) 的指针搬运，不会深拷贝网格。

#include <atomic>
#include <chrono>
#include <exception>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "LoadProgress.h"
#include "Model.h"
#include "ModelLibrary.h"
#include "Scene.h"

class AsyncModelLoader
{
public:
	enum class Event
	{
		None,     // 没动静，或者还在加载
		Loaded,   // 加载好了，Scene 已经搬到调用者手里
		Failed,   // 失败，原因在 outError
	};

	AsyncModelLoader() = default;
	~AsyncModelLoader()
	{
		// 退出时如果还在加载，等它把文件读完再走。join 比 detach 安全：
		// 这里的成员（Scene、贴图）都在 this 上，detach 会悬空。
		Join();
	}

	AsyncModelLoader(const AsyncModelLoader&) = delete;
	AsyncModelLoader& operator=(const AsyncModelLoader&) = delete;

	bool Busy() const { return running.load(std::memory_order_acquire); }

	// 是否是 glTF 家族的文件（.glb / .gltf）。OBJ 走另一条加载路径。
	static bool IsGltfPath(const std::string& path)
	{
		const std::string ext = ModelLibrary::Lower(
			PathUtil::ToUtf8(PathUtil::FromUtf8(path).extension()));
		return ext == ".glb" || ext == ".gltf";
	}

	// displayName 会成为新场景在 ImGui 下拉框里的名字。
	// 返回 false 表示上一个模型还在加载，本次没有启动。
	bool Start(const std::string& displayName, const std::string& objPath,
		const ModelLibrary::MaterialSet& materials)
	{
		if (Busy()) return false;

		Join();

		error.clear();
		resultName = displayName;
		sourcePath = objPath;
		startedAt = std::chrono::steady_clock::now();

		// 进度条的分母，计权规则和 Model::Load 保持一致：
		// .obj 计 3 份（解析 / 切线 / BVH），贴图各计自己的体积。
		// glTF 把网格和贴图塞在一个文件里，所以整份算 4 份（解析 / 贴图 / 切线 / BVH）。
		const uint64_t fileBytes = ModelLibrary::FileSize(objPath);
		if (IsGltfPath(objPath))
			LoadProgress::Reset(fileBytes * 4);
		else
			LoadProgress::Reset(fileBytes * 3 + materials.Bytes());

		finished.store(0, std::memory_order_release);
		running.store(true, std::memory_order_release);

		worker = std::thread([this, objPath, materials]
		{
			Scene built;
			try
			{
				if (IsGltfPath(objPath))
				{
					// glTF / GLB：网格和贴图都在文件里，可能产出多个 Model（按材质分）
					std::vector<Model> models;
					std::string error;
					float hint = 1.0f;
					if (!Model::LoadGltfScene(objPath, models, error, hint))
						throw std::runtime_error(error.empty() ? "glTF 解析失败" : error);

					for (Model& model : models) built.models.push_back(std::move(model));
				}
				else
				{
					Model model;
					if (!model.Load(objPath, materials.albedo, materials.normal,
						materials.rough, materials.metal, materials.ao))
						throw std::runtime_error("OBJ 解析失败或贴图无法解码");

					model.UpdateModelMatrix();
					built.models.push_back(std::move(model));
				}

				built.UseDefaultLights();
				built.FrameCamera();     // 模型尺寸未知，把相机摆到刚好框住它

				resultScene = std::move(built);
				finished.store(1, std::memory_order_release);
			}
			catch (const std::exception& e)
			{
				Fail(e.what());
			}
			catch (...)
			{
				Fail("未知错误（内存不足？）");
			}
		});

		return true;
	}

	// 主线程每帧调用一次。返回 Loaded 时把 Scene 搬出来即可。
	Event Update(Scene& outScene, std::string& outName, std::string& outError)
	{
		if (!running.load(std::memory_order_acquire)) return Event::None;

		const int outcome = finished.load(std::memory_order_acquire);
		if (outcome == 0) return Event::None;

		Join();
		running.store(false, std::memory_order_release);
		finished.store(0, std::memory_order_release);

		if (outcome == 2)
		{
			outError = error;
			return Event::Failed;
		}

		outScene = std::move(resultScene);
		outName = resultName;
		return Event::Loaded;
	}

	// 面板上显示用
	const std::string& SourcePath() const { return sourcePath; }
	float ElapsedSeconds() const
	{
		return std::chrono::duration<float>(std::chrono::steady_clock::now() - startedAt).count();
	}

private:
	void Fail(const std::string& reason)
	{
		error = reason;
		finished.store(2, std::memory_order_release);
	}

	void Join()
	{
		if (worker.joinable()) worker.join();
	}

	std::thread worker;
	std::atomic<bool> running{ false };
	std::atomic<int> finished{ 0 };   // 0 未完成 / 1 成功 / 2 失败

	Scene resultScene;                // 工作线程写，主线程 Update 之后才读
	std::string resultName;
	std::string sourcePath;
	std::string error;

	std::chrono::steady_clock::time_point startedAt = std::chrono::steady_clock::now();
};
