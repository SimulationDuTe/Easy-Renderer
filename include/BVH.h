#pragma once

// 射线求交 + BVH 加速结构，供 CPU 阴影射线使用。
//
// 为什么建在模型空间：模型会自转（TransformParameters.rotation.y 每帧都在变），
// 如果 BVH 建在世界空间就得每帧重建。建在模型空间之后，只要把射线乘上
// 「世界 → 模型」的逆矩阵变换进去，BVH 就一直有效。
//
// 关键细节：变换射线方向时**不做归一化**。这样参数 t 仍然是世界空间的尺度，
// 可以直接拿世界空间的距离当 tMax 用。模型变换是旋转 + 等比缩放 + 平移，
// 不会破坏这个性质（非等比缩放会，本项目用不到）。

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Vec3.h"
#include "Matrix4.h"
#include "LoadProgress.h"   // 只为构建进度上报；BVH 其余部分与它无关

// 轴对齐包围盒
struct BVHBox
{
	Vec3 min = Vec3(1e30f, 1e30f, 1e30f);
	Vec3 max = Vec3(-1e30f, -1e30f, -1e30f);

	void Expand(const Vec3& p)
	{
		min.x = std::min(min.x, p.x); min.y = std::min(min.y, p.y); min.z = std::min(min.z, p.z);
		max.x = std::max(max.x, p.x); max.y = std::max(max.y, p.y); max.z = std::max(max.z, p.z);
	}
};

// 中位数划分的 BVH。构建 O(n log n)，查询 O(log n)。
// 没有做 SAH（表面积启发式）—— 对阴影射线这种"命中即返回"的查询，
// 中位数划分已经够用，而构建快得多（42 万面能在加载线程里一两秒建完）。
class BVH
{
public:
	static constexpr int kLeafSize = 4;
	static constexpr int kMaxDepth = 48;
	static constexpr int kStackSize = 64;

	// positions：模型空间顶点；indices：每 3 个一组构成一个三角形
	void Build(const std::vector<Vec3>& positions, const std::vector<uint32_t>& indices)
	{
		Clear();

		// 先把三角形顶点拷成扁平数组：遍历时局部性好，也让 BVH 不依赖 Mesh 的生命周期。
		// 索引越界的直接丢掉（OBJ 里确实可能有坏索引）。
		mTriVerts.reserve((indices.size() / 3) * 3);
		for (size_t t = 0; t + 2 < indices.size(); t += 3)
		{
			const uint32_t i0 = indices[t + 0];
			const uint32_t i1 = indices[t + 1];
			const uint32_t i2 = indices[t + 2];
			if (i0 >= positions.size() || i1 >= positions.size() || i2 >= positions.size()) continue;

			mTriVerts.push_back(positions[i0]);
			mTriVerts.push_back(positions[i1]);
			mTriVerts.push_back(positions[i2]);
		}

		const size_t triCount = mTriVerts.size() / 3;
		if (triCount == 0) return;

		mTotalTris = (int64_t)triCount;
		mBuiltTris = 0;

		mIndices.resize(triCount);
		mCentroids.resize(triCount);
		for (size_t i = 0; i < triCount; ++i)
		{
			mIndices[i] = static_cast<uint32_t>(i);
			mCentroids[i] = (mTriVerts[i * 3 + 0] + mTriVerts[i * 3 + 1] + mTriVerts[i * 3 + 2]) / 3.0f;
		}

		mNodes.reserve(triCount * 2 / kLeafSize + 1);
		BuildNode(0, static_cast<int>(triCount), 0);
	}

	void Clear()
	{
		mNodes.clear();
		mIndices.clear();
		mCentroids.clear();
		mTriVerts.clear();
	}

	bool Empty() const { return mNodes.empty(); }
	size_t TriangleCount() const { return mTriVerts.size() / 3; }
	size_t NodeCount() const { return mNodes.size(); }

	// 有没有东西挡住 origin → origin+dir*t（t ∈ (0, tMax)）。
	// dir 不需要归一化；返回 true 就立刻停（any-hit），这是阴影查询最省的形式。
	bool AnyHit(const Vec3& origin, const Vec3& dir, float tMax) const
	{
		if (mNodes.empty()) return false;

		// 方向分量为 0 时用一个极小的数替代，避免 1/0 产生 inf 再和 0 相乘变 NaN
		const Vec3 invDir(
			1.0f / (dir.x != 0.0f ? dir.x : 1e-30f),
			1.0f / (dir.y != 0.0f ? dir.y : 1e-30f),
			1.0f / (dir.z != 0.0f ? dir.z : 1e-30f));

		int stack[kStackSize];
		int sp = 0;
		stack[sp++] = 0;

		while (sp > 0)
		{
			const Node& n = mNodes[stack[--sp]];
			if (!SlabHit(n.box, origin, invDir, tMax)) continue;

			if (n.count > 0)
			{
				for (int i = 0; i < n.count; ++i)
					if (HitTriangle(mIndices[n.start + i], origin, dir, tMax))
						return true;
			}
			else
			{
				if (n.child0 >= 0 && sp < kStackSize) stack[sp++] = n.child0;
				if (n.child1 >= 0 && sp < kStackSize) stack[sp++] = n.child1;
			}
		}
		return false;
	}

private:
	struct Node
	{
		BVHBox  box;
		int32_t child0 = -1;
		int32_t child1 = -1;
		int32_t start = 0;
		int32_t count = 0;   // > 0 表示叶子节点
	};

	static float AxisOf(const Vec3& v, int axis)
	{
		return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
	}

	int BuildNode(int start, int count, int depth)
	{
		const int nodeIndex = static_cast<int>(mNodes.size());
		mNodes.emplace_back();

		BVHBox box, centroidBox;
		for (int i = 0; i < count; ++i)
		{
			const uint32_t t = mIndices[start + i];
			box.Expand(mTriVerts[t * 3 + 0]);
			box.Expand(mTriVerts[t * 3 + 1]);
			box.Expand(mTriVerts[t * 3 + 2]);
			centroidBox.Expand(mCentroids[t]);
		}
		mNodes[nodeIndex].box = box;

		if (count <= kLeafSize || depth >= kMaxDepth)
		{
			mNodes[nodeIndex].start = start;
			mNodes[nodeIndex].count = count;

			// 上报构建进度。42 万面这种规模构建要一秒上下，不报的话进度条会顿住。
			// 叶子是按深度优先顺序生成的，所以进度整体是单调前进的。
			mBuiltTris += count;
			LoadProgress::SetItemFraction((double)mBuiltTris / (double)mTotalTris);

			return nodeIndex;
		}

		// 沿"质心包围盒"最长的轴做中位数划分
		const Vec3 extent = centroidBox.max - centroidBox.min;
		int axis = 0;
		if (extent.y > extent.x) axis = 1;
		if (extent.z > AxisOf(extent, axis)) axis = 2;

		const int mid = start + count / 2;
		std::nth_element(mIndices.begin() + start, mIndices.begin() + mid,
			mIndices.begin() + start + count,
			[this, axis](uint32_t a, uint32_t b)
			{
				return AxisOf(mCentroids[a], axis) < AxisOf(mCentroids[b], axis);
			});

		const int c0 = BuildNode(start, mid - start, depth + 1);
		const int c1 = BuildNode(mid, start + count - mid, depth + 1);

		// 递归过程中 mNodes 可能重新分配，所以这里按下标重新访问，不能留引用
		mNodes[nodeIndex].child0 = c0;
		mNodes[nodeIndex].child1 = c1;
		mNodes[nodeIndex].count = 0;
		return nodeIndex;
	}

	// 射线与 AABB 的 slab 测试
	static bool SlabHit(const BVHBox& b, const Vec3& o, const Vec3& invDir, float tMax)
	{
		const float tx1 = (b.min.x - o.x) * invDir.x, tx2 = (b.max.x - o.x) * invDir.x;
		const float ty1 = (b.min.y - o.y) * invDir.y, ty2 = (b.max.y - o.y) * invDir.y;
		const float tz1 = (b.min.z - o.z) * invDir.z, tz2 = (b.max.z - o.z) * invDir.z;

		const float tNear = std::max(std::max(std::min(tx1, tx2), std::min(ty1, ty2)), std::min(tz1, tz2));
		const float tFar = std::min(std::min(std::max(tx1, tx2), std::max(ty1, ty2)), std::max(tz1, tz2));

		return tFar >= std::max(tNear, 0.0f) && tNear <= tMax;
	}

	// Möller–Trumbore。阴影射线要能打到背面，所以不做背面剔除。
	bool HitTriangle(uint32_t tri, const Vec3& o, const Vec3& d, float tMax) const
	{
		const Vec3& v0 = mTriVerts[tri * 3 + 0];
		const Vec3& v1 = mTriVerts[tri * 3 + 1];
		const Vec3& v2 = mTriVerts[tri * 3 + 2];

		const Vec3 e1 = v1 - v0;
		const Vec3 e2 = v2 - v0;
		const Vec3 pv = d.cross(e2);
		const float det = e1.dot(pv);
		if (std::fabs(det) < 1e-12f) return false;   // 射线与三角形平行（或三角形退化）

		const float invDet = 1.0f / det;
		const Vec3 tv = o - v0;
		const float u = tv.dot(pv) * invDet;
		if (u < 0.0f || u > 1.0f) return false;

		const Vec3 qv = tv.cross(e1);
		const float v = d.dot(qv) * invDet;
		if (v < 0.0f || u + v > 1.0f) return false;

		const float t = e2.dot(qv) * invDet;
		return t > 1e-6f && t < tMax;
	}

	std::vector<Node>     mNodes;
	std::vector<uint32_t> mIndices;     // 三角形下标，被 BVH 划分重排
	std::vector<Vec3>     mCentroids;   // 每个三角形的质心
	std::vector<Vec3>     mTriVerts;    // 扁平顶点数组：每个三角形 3 个

	// 构建进度（只在 Build 期间有意义）
	int64_t mBuiltTris = 0;
	int64_t mTotalTris = 1;
};

// 一个参与阴影求交的对象：模型空间的 BVH + 世界→模型的逆矩阵
struct ShadowObject
{
	const BVH* bvh = nullptr;
	Matrix4    invModel;
};

// 阴影求交用的场景
struct ShadowScene
{
	std::vector<ShadowObject> objects;

	// 射线有没有被挡住。dir 不用归一化（见文件头说明）
	bool Occluded(const Vec3& origin, const Vec3& dir, float tMax) const
	{
		for (const ShadowObject& o : objects)
		{
			if (!o.bvh || o.bvh->Empty()) continue;

			// 把射线变换进模型空间。方向不做归一化，t 因此保持世界空间尺度
			const Vec3 lo = o.invModel.TransformPoint(origin);
			const Vec3 ld = o.invModel.TransFormDir(dir);

			if (o.bvh->AnyHit(lo, ld, tMax)) return true;
		}
		return false;
	}
};
