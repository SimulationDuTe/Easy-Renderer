#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "Mesh.h"
#include "Matrix4.h"
#include "texture.h"
#include "OBJLoader.h"
#include "GltfLoader.h"
#include "BVH.h"
#include "LoadProgress.h"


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
	BVH bvh;   // 模型空间的加速结构，阴影射线用（不建世界空间的，否则模型自转就要重建）

	TransformParameters transform;      // 想在哪、转多少、缩多大
	float angularSpeed = 0.01f;         // 绕 Y 的转速（演示用）
	Matrix4 modelMatrix = Matrix4::Identity(); //空矩阵



	// 进度条上显示的短名字（只取文件名）
	static std::string LeafName(const std::string& path)
	{
		const size_t pos = path.find_last_of("/\\");
		return (pos == std::string::npos) ? path : path.substr(pos + 1);
	}

	// 加载一张贴图并记账。path 为空就跳过（对应"这个材质没有这张图"）。
	bool LoadOneTexture(std::unique_ptr<texture>& target, const std::string& path)
	{
		if (path.empty()) return true;

		LoadProgress::SetLabel("texture  " + LeafName(path));
		target = std::make_unique<texture>();
		const bool ok = target->Load(path);
		LoadProgress::Add(LoadProgress::FileSize(path));
		return ok;
	}

	// 加载网格和贴图；网格失败直接失败，贴图失败也返回 false（失败时 sample 会兜底洋红）
	//
	// 进度记账要和 LoadProgress::EstimateTotalWork 的规则对上：
	// .obj 计 3 份权重（解析 / 切线 / BVH 各 1 份），图片各计自己 1 份体积。
	bool Load(const std::string& meshPath,
		const std::string& texPath,
		const std::string& normalPath = "",
		const std::string& roughPath = "",
		const std::string& metalPath = "",
		const std::string& aoPath = "")
	{
		const uint64_t meshBytes = LoadProgress::FileSize(meshPath);

		// ---- 网格解析：占 1 份。解析器内部会按文件读取位置报告内部进度 ----
		LoadProgress::BeginItem("mesh  " + LeafName(meshPath), meshBytes);
		const bool meshOk = loadOBJ(mesh, meshPath);
		LoadProgress::EndItem();
		if (!meshOk)
		{
			printf("Failed to load OBJ: %s\n", meshPath.c_str());
			return false;
		}

		//创建包围盒
		box = BuildAABB(mesh);

		// ---- 贴图：每张按自己的文件体积计权 ----
		if (!LoadOneTexture(tex, texPath)) return false;
		if (!LoadOneTexture(normalTex, normalPath)) return false;
		if (!LoadOneTexture(roughTex, roughPath)) return false;
		if (!LoadOneTexture(metalTex, metalPath)) return false;
		if (!LoadOneTexture(aoTex, aoPath)) return false;

		// ---- 切线空间：占 1 份 ----
		LoadProgress::BeginItem("tangents  " + LeafName(meshPath), meshBytes);
		mesh.BuildTangentSpace();
		LoadProgress::EndItem();

		// ---- BVH：占 1 份，构建内部会报告内部进度 ----
		LoadProgress::BeginItem("BVH  " + LeafName(meshPath), meshBytes);
		BuildShadowBVH();
		LoadProgress::EndItem();

		return true;
	}

	// 由 GLB / glTF 加载。和 Load 的区别：
	//   - 网格、贴图都来自同一个文件，没有"外挂五张 png"的路子
	//   - glTF 的 metallicRoughness 是打包图，加载器已经拆成独立的粗糙度/金属度图
	//   - 节点树已经在加载器里烘焙进顶点，transform 保持单位变换即可
	//   - 多材质的 glTF 会产出多个 Model（一个材质一份），由调用方放进同一个场景
	//
	// progressWeight 是一次 LoadGltf 在进度条上占的权重（4 份：解析/贴图/切线/BVH）。
	static bool LoadGltfScene(const std::string& path, std::vector<Model>& out,
		std::string& error, float& bboxScaleHint)
	{
		out.clear();
		bboxScaleHint = 1.0f;

		const uint64_t fileBytes = LoadProgress::FileSize(path);
		const std::string leaf = LeafName(path);

		// ---- 解析容器、几何、贴图：占 1 份 ----
		LoadProgress::BeginItem("gltf  " + leaf, fileBytes);

		Gltf::Result gltf;
		Gltf::Loader loader;
		const bool ok = loader.Load(path, gltf, error);
		LoadProgress::EndItem();

		if (!ok)
		{
			printf("Failed to load glTF: %s (%s)\n", path.c_str(), error.c_str());
			return false;
		}

		if (gltf.parts.empty())
		{
			error = "glTF 里没有可用的几何";
			return false;
		}

		out.reserve(gltf.parts.size());

		for (Gltf::Result::Part& part : gltf.parts)
		{
			if (part.mesh.vertices.empty() || part.mesh.Faces.empty()) continue;

			Model model;
			model.mesh = std::move(part.mesh);
			model.box = BuildAABB(model.mesh);

			// 贴图直接从内存像素建，不再读文件
			model.LoadOneImage(model.tex, part.albedo);
			model.LoadOneImage(model.normalTex, part.normal);
			model.LoadOneImage(model.roughTex, part.rough);
			model.LoadOneImage(model.metalTex, part.metal);
			model.LoadOneImage(model.aoTex, part.ao);

			// 切线 + BVH 各占 1 份
			LoadProgress::BeginItem("tangents  " + leaf, fileBytes);
			model.mesh.BuildTangentSpace();
			LoadProgress::EndItem();

			LoadProgress::BeginItem("BVH  " + leaf, fileBytes);
			model.BuildShadowBVH();
			LoadProgress::EndItem();

			model.UpdateModelMatrix();
			out.push_back(std::move(model));
		}

		if (out.empty())
		{
			error = "glTF 里的几何为空";
			return false;
		}

		return true;
	}

	// glTF 的贴图已经从内存解出来了，直接走 texture::LoadFromRgba
	void LoadOneImage(std::unique_ptr<texture>& target, const Gltf::Image& image)
	{
		if (!image.Valid()) return;   // 这个槽位没有图，让 sample 走默认值

		target = std::make_unique<texture>();
		target->LoadFromRgba(image.rgba.data(), image.width, image.height);
	}

	// 由网格建 BVH。索引非法的三角形（OBJ 里可能出现）直接跳过，交给 BVH 内部处理。
	void BuildShadowBVH()
	{
		std::vector<uint32_t> indices;
		indices.reserve(mesh.Faces.size() * 3);
		for (const Face& f : mesh.Faces)
		{
			if (f.v[0] < 0 || f.v[1] < 0 || f.v[2] < 0) continue;
			indices.push_back(static_cast<uint32_t>(f.v[0]));
			indices.push_back(static_cast<uint32_t>(f.v[1]));
			indices.push_back(static_cast<uint32_t>(f.v[2]));
		}
		bvh.Build(mesh.vertices, indices);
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