#pragma once
#include <cmath>
#include "Matrix4.h"
#include "Mesh.h"
#include <algorithm>

struct Plane
{
    Vec3 n;      // 单位法线，指向视锥内侧
    float d;     // 内侧：n·P + d >= 0
};

struct Frustum
{
    Plane planes[6];

    // 从 MVP 矩阵提取 6 个平面（平面在 M 所作用的那个空间里）
    void build(const Matrix4& m)
    {
        const float* r0 = m.matrix[0];
        const float* r1 = m.matrix[1];
        const float* r2 = m.matrix[2];
        const float* r3 = m.matrix[3];

        // 裁剪空间里的 6 个平面（列向量约定 + reversed-Z）
        float clip[6][4] = {
            {r0[0] + r3[0], r0[1] + r3[1], r0[2] + r3[2], r0[3] + r3[3]}, // left   = r0 + r3
            {r3[0] - r0[0], r3[1] - r0[1], r3[2] - r0[2], r3[3] - r0[3]}, // right  = r3 - r0
            {r1[0] + r3[0], r1[1] + r3[1], r1[2] + r3[2], r1[3] + r3[3]}, // bottom = r1 + r3
            {r3[0] - r1[0], r3[1] - r1[1], r3[2] - r1[2], r3[3] - r1[3]}, // top    = r3 - r1
            {r3[0] - r2[0], r3[1] - r2[1], r3[2] - r2[2], r3[3] - r2[3]}, // near   = r3 - r2  <- 反向-Z
            {r2[0] + r3[0], r2[1] + r3[1], r2[2] + r3[2], r2[3] + r3[3]}  // far    = r2 + r3  <- 方向-Z
        };

        // 转到 m 所作用的空间：
        // viewProj 把世界坐标变到裁剪空间。现在局部空间做剔除，平面方程也要变到局部空间。
        // 用转置矩阵变换平面。
        for (int i = 0; i < 6; ++i)
        {
            float a = clip[i][0], b = clip[i][1], c = clip[i][2], d = clip[i][3];

            float nx = m.matrix[0][0] * a + m.matrix[1][0] * b + m.matrix[2][0] * c + m.matrix[3][0] * d;
            float ny = m.matrix[0][1] * a + m.matrix[1][1] * b + m.matrix[2][1] * c + m.matrix[3][1] * d;
            float nz = m.matrix[0][2] * a + m.matrix[1][2] * b + m.matrix[2][2] * c + m.matrix[3][2] * d;
            float dd = m.matrix[0][3] * a + m.matrix[1][3] * b + m.matrix[2][3] * c + m.matrix[3][3] * d;

            float len = std::sqrtf(nx * nx + ny * ny + nz * nz);
            if (len < 1e-8f) len = 1.0f;   // 防退化矩阵

            planes[i].n = Vec3(nx / len, ny / len, nz / len);
            planes[i].d = dd / len;
        }
    }

    // 包围盒只要整体在任意一个平面外侧，就剔除
    bool cull(const AABox& b) const
    {
        for (int i = 0; i < 6; ++i)
        {
            const Vec3& n = planes[i].n;
            Vec3 p;
            p.x = (n.x >= 0.0f) ? b.Max.x : b.Min.x;   // 沿法线最靠外的角
            p.y = (n.y >= 0.0f) ? b.Max.y : b.Min.y;
            p.z = (n.z >= 0.0f) ? b.Max.z : b.Min.z;
            if (n.dot(p) + planes[i].d < 0.0f)
                return true;
        }
        return false;
    }
};