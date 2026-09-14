#pragma once 

#include "Vec3.h"
#include <vector>
#include <string>
#include <algorithm>

//面
struct Face
{
	int v[3];//顶点
	int vt[3];//纹理
	int vn[3];//法线
};

struct Mesh
{
	std::vector<Vec3> vertices;
	std::vector<Vec3> Textures;
	std::vector<Vec3> Normals;
	std::vector<Face> Faces;
};

struct AABox
{
	Vec3 Min, Max;
};

inline AABox BuildAABB(const Mesh& mesh)
{
	AABox box;
	for (auto& v : mesh.vertices)
	{
		box.Min.x = std::min(box.Min.x, v.x);
		box.Min.y = std::min(box.Min.y, v.y);
		box.Min.z = std::min(box.Min.z, v.z);
		box.Max.x = std::max(box.Max.x, v.x);
		box.Max.y = std::max(box.Max.y, v.y);
		box.Max.z = std::max(box.Max.z, v.z);
	}
	return box;
}