#pragma once

#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Scene.h"

// 持有多个场景，负责切换
class SceneManager
{
public:
	//注册一个场景，第一个添加的自动成为当前场景
	size_t AddScene(const std::string& name, const std::string& configPath)
	{
		Scene scene;
		if (!scene.Load(configPath))
		{
			printf("Failed to load scene: %s\n", name.c_str());
			return (size_t)-1;
		}

		size_t index = scenes.size();
		scenes.push_back(std::move(scene));
		nameToIndex[name] = index;
		if (currentIndex == (size_t)-1) currentIndex = index;   // 第一个自动成为当前
		return index;
	}

	// 获取场景数
	size_t GetSceneCount() const { return scenes.size(); }

	// 运行时动态加载：接管一个已经建好的场景（网格、贴图、BVH 都在加载线程里完成了）。
	// 参数是右值引用：Model 里有 unique_ptr，只能移动，不能拷贝。
	size_t AddScene(Scene&& scene, const std::string& name)
	{
		size_t index = scenes.size();
		scenes.push_back(std::move(scene));
		nameToIndex[MakeUniqueName(name)] = index;
		if (currentIndex == (size_t)-1) currentIndex = index;
		return index;
	}

	// 场景名会直接显示在 ImGui 下拉框里，重名会互相覆盖，所以加个序号
	std::string MakeUniqueName(const std::string& base) const
	{
		if (nameToIndex.find(base) == nameToIndex.end()) return base;
		for (int suffix = 2; suffix < 1000; ++suffix)
		{
			const std::string candidate = base + " (" + std::to_string(suffix) + ")";
			if (nameToIndex.find(candidate) == nameToIndex.end()) return candidate;
		}
		return base;
	}

	//获取当前场景
	Scene* GetCurrent()
	{
		return currentIndex == (size_t)-1 ? nullptr : &scenes[currentIndex];
	}

	// 按 0-based 索引切换
	bool SwitchToIndex(size_t index)
	{
		if (index >= scenes.size()) return false;
		currentIndex = index;
		return true;
	}

	// 按名字切换（ImGui 下拉框/以后用）
	bool SwitchTo(const std::string& name)
	{
		auto it = nameToIndex.find(name);
		if (it == nameToIndex.end()) return false;
		currentIndex = it->second;
		return true;
	}

	// 当前场景索引（ImGui 下拉框用）
	size_t GetCurrentIndex() const { return currentIndex; }

	// 按索引取场景名
	std::string GetSceneName(size_t index) const
	{
		for (auto& kv : nameToIndex)
			if (kv.second == index) return kv.first;
		return "";
	}

	// 按索引顺序返回所有场景名（下拉框选项）
	std::vector<std::string> GetSceneNames() const
	{
		std::vector<std::string> names(scenes.size());
		for (auto& kv : nameToIndex)
			if (kv.second < names.size()) names[kv.second] = kv.first;
		return names;
	}

	// 给以后 ImGui 运行时建场景用：先建空场景，再往里面塞模型
	size_t CreateEmptyScene(const std::string& name)
	{
		size_t index = scenes.size();
		scenes.emplace_back();
		nameToIndex[name] = index;
		if (currentIndex == (size_t)-1) currentIndex = index;
		return index;
	}

	Scene* GetScene(size_t index)
	{
		return index < scenes.size() ? &scenes[index] : nullptr;
	}

private:
	std::vector<Scene> scenes;                    // 顺序 = 场景序号
	std::map<std::string, size_t> nameToIndex;    // 名字 → 索引
	size_t currentIndex = (size_t)-1;             // 当前场景索引
};