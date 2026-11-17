#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Model.h"
#include "Camera.h"
#include "Light.h"


// 一个场景 = 若干个模型 + 一台相机 + 一组光源，全部由 txt 描述。
// 参考项目 scene.h 的简化版，但相机与光源也做成了配置项（sceneN.txt 里的
// camera / light 行），代码里只保留“没有配置时”的默认值。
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

	// 加载场景配置文件。一行一个对象，用分号分隔 key=value：
	//   camera target=0,0,0;dist=5;yaw=0;pitch=0;fov=60
	//   light  type=o;color=1,1,1
	//   mesh=...;albedo=...;x=..;scale=..
	// 以 # 开头的是注释，空行忽略。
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
			if (!line.empty() && line.back() == '\r') line.pop_back();
			const std::string text = Trim(line);
			if (text.empty() || text[0] == '#') continue;//空行或注释

			// 先看这一行是不是 camera / light，剩下的一律按模型行解析
			const std::string kind = FirstToken(text);
			bool ok = true;
			if (kind == "camera")      ok = ParseCameraLine(text);
			else if (kind == "light")  ok = ParseLightLine(text);
			else                       ok = ParseModelLine(text);

			if (!ok)
			{
				printf("Bad scene line %d: %s\n", lineNo, text.c_str());
				return false;
			}
		}

		if (lights.empty())
		{
			// 没配置光源就走一组默认光。运行时动态加载的模型没有场景文件，
			// 也调用这个方法拿到同样的三盏灯。
			UseDefaultLights();
		}
		return true;
	}

	// 默认三点光：两盏方向光从相机一侧（-z）照过来保证正面可见，外加一盏点光。
	void UseDefaultLights()
	{
		lights.clear();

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

	// 把环绕相机摆到刚好框住整个场景的位置。
	// 运行时动态加载的模型尺寸完全未知（可能是 0.1 单位的茶壶，也可能是上百单位的
	// 雕像），不能沿用场景文件里的相机参数，所以按世界空间包围盒反推距离。
	void FrameCamera(float fovDeg = 60.0f)
	{
		if (models.empty()) return;

		Vec3 mn(1e30f, 1e30f, 1e30f);
		Vec3 mx(-1e30f, -1e30f, -1e30f);

		for (const Model& model : models)
		{
			// AABB 的八个角变换到世界空间，再取整体的最小/最大
			for (int c = 0; c < 8; ++c)
			{
				const Vec3 corner(
					(c & 1) ? model.box.Max.x : model.box.Min.x,
					(c & 2) ? model.box.Max.y : model.box.Min.y,
					(c & 4) ? model.box.Max.z : model.box.Min.z);

				const Vec3 world = model.modelMatrix * corner;
				mn.x = std::min(mn.x, world.x);
				mn.y = std::min(mn.y, world.y);
				mn.z = std::min(mn.z, world.z);
				mx.x = std::max(mx.x, world.x);
				mx.y = std::max(mx.y, world.y);
				mx.z = std::max(mx.z, world.z);
			}
		}

		const Vec3 center = (mn + mx) * 0.5f;
		const Vec3 extent = mx - mn;
		const float halfSpan = 0.5f * std::max(extent.x, std::max(extent.y, extent.z));
		const float halfFov = fovDeg * 0.5f * 3.14159265358979f / 180.0f;

		// 1.35 是留白系数：包围盒正好贴边会显得很挤
		const float perspective = 1.0f / std::max(0.05f, std::sin(halfFov));
		const float distance = std::max(0.001f, halfSpan) * perspective * 1.35f;

		camera.SetOrbit(center, distance, 0.0f, 0.0f, fovDeg);
	}

private:
	// ---- 文本小工具 ----
	static std::string Trim(const std::string& s)
	{
		size_t b = s.find_first_not_of(" \t");
		// 记事本保存的 UTF-8 带 BOM，不清掉的话第一行会被当成未知关键字
		if (b != std::string::npos && s.compare(b, 3, "\xEF\xBB\xBF") == 0)
			b = s.find_first_not_of(" \t", b + 3);
		if (b == std::string::npos) return std::string();
		const size_t e = s.find_last_not_of(" \t");
		return s.substr(b, e - b + 1);
	}

	// 取行首的关键字：到 ; = 空格 为止（"camera target=..." → "camera"）
	static std::string FirstToken(const std::string& line)
	{
		const size_t end = line.find_first_of(";= \t");
		return Trim(end == std::string::npos ? line : line.substr(0, end));
	}

	static bool ToFloat(const std::string& s, float& out)
	{
		if (s.empty()) return false;
		char* end = nullptr;
		const float v = std::strtof(s.c_str(), &end);
		if (end == s.c_str()) return false;
		out = v;
		return true;
	}

	// "0,1.5,-2" → Vec3
	static bool ToVec3(const std::string& s, Vec3& out)
	{
		std::istringstream ss(s);
		std::string part;
		float v[3] = { 0.0f, 0.0f, 0.0f };
		for (int i = 0; i < 3; ++i)
		{
			if (!std::getline(ss, part, ',')) return false;
			if (!ToFloat(Trim(part), v[i])) return false;
		}
		out = Vec3(v[0], v[1], v[2]);
		return true;
	}

	static float Deg2Rad(float d) { return d * 3.14159265358979f / 180.0f; }

	// 行首关键字会粘在第一个键上（"light type" / "camera target"），这里剥掉
	static std::string NormalizeKey(const std::string& key)
	{
		const size_t sp = key.find(' ');
		return (sp == std::string::npos) ? key : Trim(key.substr(sp + 1));
	}

	// camera target=0,0,0;dist=5;yaw=0;pitch=0;fov=60[;free=1;pos=x,y,z]
	bool ParseCameraLine(const std::string& line)
	{
		Vec3 target = camera.GetTarget();
		Vec3 pos = camera.GetPosition();
		float dist = camera.GetDistance();
		float yaw = camera.GetYaw();       // 内部是弧度，只有解析到的值才做度→弧度
		float pitch = camera.GetPitch();
		float fov = camera.GetFov();
		bool free = false;

		std::istringstream ss(line);
		std::string token;
		while (std::getline(ss, token, ';'))
		{
			const size_t eq = token.find('=');
			if (eq == std::string::npos) continue;
			const std::string key = NormalizeKey(Trim(token.substr(0, eq)));
			const std::string val = Trim(token.substr(eq + 1));

			float deg = 0.0f;
			if (key == "target")      ToVec3(val, target);
			else if (key == "pos")    ToVec3(val, pos);
			else if (key == "dist")   ToFloat(val, dist);
			else if (key == "yaw")    { if (ToFloat(val, deg)) yaw = Deg2Rad(deg); }
			else if (key == "pitch")  { if (ToFloat(val, deg)) pitch = Deg2Rad(deg); }
			else if (key == "fov")    ToFloat(val, fov);
			else if (key == "free")   { if (ToFloat(val, deg)) free = (deg != 0.0f); }
		}

		if (free) camera.SetFreePose(pos, yaw, pitch);
		else      camera.SetOrbit(target, dist, yaw, pitch, fov);
		return true;
	}

	// light type=o|f|c|p;pos=x,y,z;color=r,g,b;radius=2;speed=0.02
	bool ParseLightLine(const std::string& line)
	{
		BaseLight light;

		std::istringstream ss(line);
		std::string token;
		while (std::getline(ss, token, ';'))
		{
			const size_t eq = token.find('=');
			if (eq == std::string::npos) continue;
			const std::string key = NormalizeKey(Trim(token.substr(0, eq)));
			const std::string val = Trim(token.substr(eq + 1));

			if (key == "type")
			{
				if (val.empty()) return false;
				const char t = val[0];
				if (t != 'f' && t != 'o' && t != 'c' && t != 'p') return false;
				light.type = t;
			}
			else if (key == "pos")    ToVec3(val, light.position);
			else if (key == "x")      ToFloat(val, light.position.x);
			else if (key == "y")      ToFloat(val, light.position.y);
			else if (key == "z")      ToFloat(val, light.position.z);
			else if (key == "color")  ToVec3(val, light.color);
			else if (key == "colorx") ToFloat(val, light.color.x);
			else if (key == "colory") ToFloat(val, light.color.y);
			else if (key == "colorz") ToFloat(val, light.color.z);
			else if (key == "radius") ToFloat(val, light.radius);
			else if (key == "speed")  ToFloat(val, light.angularSpeed);
		}

		lights.push_back(light);
		return true;
	}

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