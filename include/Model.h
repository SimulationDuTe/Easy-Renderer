#pragma once

#include <cstdio>
#include <memory>
#include <string>

#include "Mesh.h"
#include "Matrix4.h"
#include "texture.h"
#include "OBJLoader.h"


//每个模型的变换参数，平移 / 旋转(弧度) / 缩放。
struct TransformParameters
{
	Vec3 Translation = Vec3(0, 0, 0);
	Vec3 rotation = Vec3(0, 0, 0);
	Vec3 Scaling = Vec3(1, 1, 1);
};


// 一个模型 = 网格 + 贴图 + 世界变换 + 包围盒。
struct Model
{
	Mesh mesh;
	std::unique_ptr<texture> tex;//纹理
	std::unique_ptr<texture> normalTex; //法线贴图
	std::unique_ptr<texture> roughTex; //粗糙度贴图
	std::unique_ptr<texture> metalTex; //金属度贴图
	std::unique_ptr<texture> aoTex;	   //AO图
	AABox box;

	TransformParameters transform;      // 想在哪、转多少、缩多大
	float angularSpeed = 0.01f;         // 绕 Y 的转速（演示用）
	Matrix4 modelMatrix = Matrix4::Identity(); //空矩阵



	// 加载网格和贴图；网格失败直接失败，贴图失败也返回 false（失败时 sample 会兜底洋红）
	bool Load(const std::string& meshPath,
		const std::string& texPath,
		const std::string& normalPath = "",
		const std::string& roughPath = "",
		const std::string& metalPath = "",
		const std::string& aoPath = "")
	{
		//加载模型
		if (!loadOBJ(mesh, meshPath))
		{
			printf("Failed to load OBJ: %s\n", meshPath.c_str());
			return false;
		}
		//创建包围盒
		box = BuildAABB(mesh);

		//加载纹理
		tex = std::make_unique<texture>();
		if (!tex->Load(texPath)) return false;

		//加载法线贴图
		if (!normalPath.empty())
		{
			normalTex = std::make_unique<texture>();
			if (!normalTex->Load(normalPath)) return false;
		}
		//加载粗糙度图
		if (!roughPath.empty())
		{
			roughTex = std::make_unique<texture>();
			if (!roughTex->Load(roughPath)) return false;
		}
		//加载金属度图						
		if (!metalPath.empty())
		{
			metalTex = std::make_unique<texture>();
			if (!metalTex->Load(metalPath)) return false;
		}
		//加载AO图						
		if (!aoPath.empty())
		{
			aoTex = std::make_unique<texture>();
			if (!aoTex->Load(aoPath)) return false;
		}

		mesh.BuildTangentSpace();   //计算切线
		return true;
	}

	// 只重新加载材质贴图，网格和切线不变。
	// materialFolder 是不带后缀的路径前缀，例如 "scenes/teapotMultiMaterial/materials/gold"。
	bool LoadMaterial(const std::string& materialFolder)
	{
		tex = std::make_unique<texture>();
		if (!tex->Load(materialFolder + "_albedo.png")) return false;

		normalTex = std::make_unique<texture>();
		if (!normalTex->Load(materialFolder + "_normal.png")) return false;

		roughTex = std::make_unique<texture>();
		if (!roughTex->Load(materialFolder + "_rough.png")) return false;

		metalTex = std::make_unique<texture>();
		if (!metalTex->Load(materialFolder + "_metal.png")) return false;

		aoTex = std::make_unique<texture>();
		if (!aoTex->Load(materialFolder + "_ao.png")) return false;

		return true;
	}


	// 由 transform 重算世界矩阵。
	// 注意：A*B 表示"先 B 后 A"，所以写在最右边的最先应用。
	// ZYX 欧拉角 = Rz * Ry * Rx：先绕 X，再绕 Y，最后绕 Z（对齐参考项目约定）。
	void UpdateModelMatrix()
	{
		modelMatrix = Matrix4::Translation(transform.Translation.x, transform.Translation.y, transform.Translation.z)
			* Matrix4::RotationZ(transform.rotation.z)
			* Matrix4::RotationY(transform.rotation.y)
			* Matrix4::RotationX(transform.rotation.x)
			* Matrix4::Scale(transform.Scaling.x, transform.Scaling.y, transform.Scaling.z);
	}
};