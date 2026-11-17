#pragma once 

#include "Vec3.h"
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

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

	std::vector<Vec3>  tangents;    // 切线T
	std::vector<Vec3>  bitangents;  // 副切线B
	std::vector<float> tangentW;    // 手性 ±1


	// 计算每个顶点的切线空间基。
	void BuildTangentSpace()
	{
		//清空累加器
		const int nv = (int)vertices.size();
		tangents.assign(nv, Vec3(0, 0, 0));
		bitangents.assign(nv, Vec3(0, 0, 0));
		tangentW.assign(nv,0.0f);
		

		// 如果 OBJ 的 vn 数和顶点数一致，直接用 Normals；
		// 否则（chest 这种 vn 比 v 少，或 firehydrant 这种 vn 和 v 不是一一对应）
		// 用面法线累加平均，保证访问不越界。
		std::vector<Vec3> vertexNormals(nv, Vec3(0, 0, 0));

		if ((int)Normals.size() == nv)
		{
			vertexNormals = Normals;
		}
		else
		{
			// 逐面、逐角处理：优先用 OBJ 的 vn，无效时用面法线兜底
			for (auto& f : Faces)
			{
				// 先算这个面的几何法线（兜底用）
				Vec3 e1 = vertices[f.v[1]] - vertices[f.v[0]];
				Vec3 e2 = vertices[f.v[2]] - vertices[f.v[0]];
				Vec3 fn = e1.cross(e2).normalized();
				if (fn.dot(fn) < 1e-12f) continue;   // 退化三角形，跳过

				for (int k = 0; k < 3; ++k)
				{
					int vi = f.v[k];                     // 顶点索引
					if (vi < 0 || vi >= nv) continue;    // 顶点索引越界保护

					if (f.vn[k] >= 0 && f.vn[k] < (int)Normals.size())//防止越界，f.vn[k] 索引合法 -> 就能保留 OBJ 法线"
					{
						//优先：OBJ 提供的法线
						//一个顶点被多个面共享，每个面都贡献一条法线，累加后归一化得到"平均方向"
						vertexNormals[vi] = vertexNormals[vi] + Normals[f.vn[k]];
					}
					else
					{
						//兜底：面法线
						vertexNormals[vi] = vertexNormals[vi] + fn;
					}
				}
			}

			// 归一化
			for (int i = 0; i < nv; ++i)
			{
				float lenSq = vertexNormals[i].dot(vertexNormals[i]);
				if (lenSq < 1e-12f)
					vertexNormals[i] = Vec3(0, 1, 0);   // 极端情况：完全没累加到，给个默认
				else
					vertexNormals[i] = vertexNormals[i].normalized();
			}
		}


		//遍历三角形，每个三角形算一组 T、B、w，累加到三个顶点，
		//为什么不赋值：赋值会让后一个面覆盖前一个面的贡献，导致法线不连续、模型出现硬边和光照接缝
		for (auto& f : Faces)
		{
			//vt为u，v索引，没有 UV，就算不出切线，因为切线依赖 UV 梯度。直接跳过。
			if (f.vt[0] < 0 || f.vt[1] < 0 || f.vt[2] < 0) continue;

			//e1 e2三角形两个单位向量
			Vec3 p0 = vertices[f.v[0]];
			Vec3 p1 = vertices[f.v[1]];
			Vec3 p2 = vertices[f.v[2]];
			Vec3 e1 = p1 - p0;
			Vec3 e2 = p2 - p0;

			//几何退化检查
			Vec3 faceN = e1.cross(e2);//未归一化的法线
			if (faceN.dot(faceN) < 1e-12f) continue;//如果长度接近 0，说明三个顶点共线或重合，几何退化，跳过

			Vec3 uv0 = Textures[f.vt[0]];
			Vec3 uv1 = Textures[f.vt[1]];
			Vec3 uv2 = Textures[f.vt[2]];

			//两条边在 UV 空间的增量,du 是 u 方向的变化，dv 是 v 方向的变化。
			float du1 = uv1.x - uv0.x, du2 = uv2.x - uv0.x;
			float dv1 = uv1.y - uv0.y, dv2 = uv2.y - uv0.y;

			//二维矩阵行列式：两个向量(du1,dv1)和(du2,dv2)张成的平行四边形面积（三角形在UV空间的面积）
			float det = du1 * dv2 - du2 * dv1;
			if (fabsf(det) < 1e-12f) continue;//说明三角形在 V空间被压成一条线（比如所有 V都一样，或者共线），无法解出T和B，跳过。

			//三角形的两条边在 UV 空间走了多少，对应在 3D 空间走了多少，反推出 T、B。
			float r = 1.0f / det;
			Vec3 t = (e1 * dv2 - e2 * dv1) * r;
			Vec3 b = (e2 * du1 - e1 * du2) * r;

			// 手性：B 和 cross(N, T) 同向为 +1，反向为 -1
			//UV可能被镜像,UV 的 u 方向被翻转。这时候算出来的 b 会反向，TBN 变成左手系，法线贴图光照就错了。
			//因为累加后的 B 会被平均，方向模糊，符号判断不可靠。
			float w = (b.dot(faceN.cross(t)) < 0.0f) ? -1.0f : 1.0f;
			

			//累加：
			//一个顶点通常被 5~6 个三角形共享。每个三角形算出的 T、B 是"从这个三角形看"的切线方向。
			//最终顶点的 T、B 应该是所有相邻三角形的平均，因为顶点只有一个 TBN 基。
			for (int i = 0; i < 3; i++)
			{
				tangents[f.v[i]] = tangents[f.v[i]] + t;
				bitangents[f.v[i]] = bitangents[f.v[i]] + b;
				tangentW[f.v[i]] = tangentW[f.v[i]] + w;
			}

			

		}
		// 顶点归一化 + 正交化
		for (int i = 0; i < nv; ++i)
		{
			Vec3 N = vertexNormals[i]; ;
			Vec3 T = tangents[i];

			// 兜底：没有任何带 UV 的面用到这个顶点
			if (T.dot(T) < 1e-12f) 
			{
				Vec3 axis = (fabsf(N.x) < 0.9f) ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
				T = axis.cross(N).normalized();
				tangents[i] = T;
				bitangents[i] = N.cross(T);
				tangentW[i] = 1.0f;
				continue;
			}

			// Gram-Schmidt：去掉 T 在 N 方向的分量
			T = T - N * N.dot(T);

			// 极端情况：T 和 N 几乎平行
			if (T.dot(T) < 1e-12f) 
			{
				Vec3 axis = (fabsf(N.x) < 0.9f) ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
				T = axis.cross(N);
			}
			T = T.normalized();
			tangents[i] = T;

			// 手性取平均后定符号
			float w = (tangentW[i] < 0.0f) ? -1.0f : 1.0f;
			bitangents[i] = N.cross(T) * w;
			tangentW[i] = w;
		}
	}
};

struct AABox
{
	Vec3 Min, Max;
};

inline AABox BuildAABB(const Mesh& mesh)
{
	AABox box;

	// 用第一个顶点初始化：Min/Max 默认是 0，如果模型完全在正半轴（不少扫描件、
	// 导出的鞋模都是这样），从 0 开始累加会把原点也算进包围盒，视锥剔除和
	// 自动取景都会偏。
	if (mesh.vertices.empty()) return box;

	box.Min = box.Max = mesh.vertices[0];
	for (const auto& v : mesh.vertices)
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