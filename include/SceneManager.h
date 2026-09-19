#pragma once

#include <cstdio>
#include <map>
#include <string>

#include "Scene.h"

// 持有多个场景，负责切换
class SceneManager
{
public:
	//注册一个场景，第一个添加的自动成为当前场景
	bool AddScene(const std::string& name, const std::string& configPath)
	{
		Scene scene;
		if (!scene.Load(configPath))
		{
			printf("Failed to load scene: %s\n", name.c_str());
			return false;
		}
		scenes[name] = std::move(scene);
		if (!current_scene) current_scene = &scenes[name];
		return true;
	}

	//获取当前场景
	Scene* GetCurrent() { return current_scene; }

	//切换到指定场景
	bool SwitchTo(std::string& name)
	{
		auto it = scenes.find(name);
		if (it == scenes.end()) return false;
		current_scene = &it->second;
		return true;
	}

private:
	std::map<std::string, Scene> scenes;
	Scene* current_scene = nullptr;
};