#pragma once

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Model.h"
#include "Camera.h"
#include "Light.h"


// 一个场景 = 模型列表（相机、灯光后面再搬进来）。
// 参考项目 scene.h 的简化版：从 txt 配置文件加载所有模型。
class Scene
{
public:
	std::vector<Model> models;
	Camera camera;
	std::vector<BaseLight> lights;

	//每帧更新场景里的对象
	void UpDate()
	{
		for (auto& L : lights) L.UpDate();
		for (auto& m : models)
		{
			m.transform.rotation.y += m.angularSpeed;
			m.UpdateModelMatrix();
		}
	}

	// 加载场景配置文件。每行一个模型，用分号分隔 key=value。
	bool Load(const std::string& configPath)
	{
		std::ifstream file(configPath);
		if (!file)
		{
			printf("Failed to open scene config:%s\n", configPath.c_str());
			return false;
		}

		std::string line;
		int lineNo = 0;
		while (std::getline(file, line))
		{
			lineNo++;
			if (line.empty() || line[0] == '#') continue;//空行或注释
			if (!ParseModelLine(line))
			{
				printf("Bad model line %d: %s\n", lineNo, line.c_str());
				return false;
			}
		}

		if (lights.empty())
		{
			// 默认两盏方向光都从相机一侧（-z）照向场景，保证正面可见
			BaseLight keyLight;
			keyLight.position = Vec3(0.6f, 0.4f, -1.0f);
			keyLight.color = Vec3(1, 1, 1);
			keyLight.type = 'o';
			lights.push_back(keyLight);

			BaseLight fillLight;
			fillLight.position = Vec3(-0.6f, -0.3f, -1.0f);
			fillLight.color = Vec3(0.8f, 0.3f, 0.3f);
			fillLight.type = 'c';
			lights.push_back(fillLight);

			// 点光源：有明确位置，距离越远越暗
			BaseLight pointLight;
			pointLight.position = Vec3(0.0f, 1.5f, -2.0f);
			pointLight.color = Vec3(1.0f, 0.9f, 0.7f);
			pointLight.type = 'p';
			lights.push_back(pointLight);
		}
		return true;
	}

private:
	// 解析一行：mesh=...;albedo=...;normal=...;rough=...;metal=...;ao=...;x=..;y=..;z=..;scale=..;speed=..
	bool ParseModelLine(const std::string& line)
	{
		Model m;
		Vec3 pos(0, 0, 0);
		Vec3 rot(0, 0, 0);          // 旋转（弧度）
		float scale = 1.0f;
		float speed = 0.01f;
		std::string mesh, albedo, normal, rough, metal, ao;

		std::istringstream ss(line);
		std::string token;
		while (std::getline(ss, token, ';'))
		{
			size_t eq = token.find('=');
			if (eq == std::string::npos) continue;
			std::string key = token.substr(0, eq);
			std::string val = token.substr(eq + 1);

			if (key == "mesh")   mesh = val;
			else if (key == "albedo") albedo = val;
			else if (key == "normal") normal = val;
			else if (key == "rough")  rough = val;
			else if (key == "metal")  metal = val;
			else if (key == "ao")     ao = val;
			else if (key == "x")      pos.x = std::stof(val);
			else if (key == "y")      pos.y = std::stof(val);
			else if (key == "z")      pos.z = std::stof(val);
			else if (key == "scale")  scale = std::stof(val);
			else if (key == "speed")  speed = std::stof(val);
			// rotx/roty/rotz：配置里写角度（和参考项目一致），这里转成弧度
			else if (key == "rotx")   rot.x = std::stof(val) * PI / 180.0f;
			else if (key == "roty")   rot.y = std::stof(val) * PI / 180.0f;
			else if (key == "rotz")   rot.z = std::stof(val) * PI / 180.0f;
		}

		if (mesh.empty())
		{
			printf("model line missing mesh=...\n");
			return false;
		}

		m.transform.Translation = pos;
		m.transform.rotation = rot;
		m.transform.Scaling = Vec3(scale, scale, scale);
		m.angularSpeed = speed;

		if (!m.Load(mesh, albedo, normal, rough, metal, ao)) return false;
		models.push_back(std::move(m));   // Model 有 unique_ptr，只能 move
		return true;
	}
};