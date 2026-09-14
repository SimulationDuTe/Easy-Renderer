#pragma once

#include <algorithm>
#include <cstdio>
#include <memory>

#include <SDL3/SDL.h>

#include "Buffer.h"
#include "Vec3.h"
#include "Matrix4.h"
#include "Camera.h"
#include "Mesh.h"
#include "OBJLoader.h"
#include "Frustum.h"
#include "Rasterizer.h"
#include "Shader.h"
#include "texture.h"

// 核心渲染器：持有帧/深度缓冲、着色器、模型数据，执行整条软光栅化管线。
class EasyRenderer
{
public:
	// 供 InputManager 修改相机的唯一入口
	Camera& GetCamera() { return camera; }
	const Camera& GetCamera() const { return camera; }

	bool StartUp(int W, int H)
	{
		//创建帧缓冲区和深度缓冲区
		frameBuffer = std::make_unique<ColorBuffer>(W, H);
		zBuffer = std::make_unique<DepthBuffer>(W, H);

		//光照方向（现固定）
		shader.lightDir = Vec3(0.0f, 0.0f, 1.0f).normalized();

		//加载模型
		if (!loadOBJ(mesh,"scenes/diablo3_pose.obj"))
		{
			printf("Failed to load OBJ\n");
			return false;
		}
		box = BuildAABB(mesh);

		// 加载纹理
		tex = std::make_unique<texture>("scenes/diablo3_pose_diffuse.png");
		shader.texture = tex.get();
		return true;
	}

	// 渲染一帧：
	void Render(int w, int h, const SDL_PixelFormatDetails* fmt)
	{
		//每帧更新相机矩阵和 shader uniform
		Matrix4 view = camera.GetViewMatrix();
		Matrix4 projection = Matrix4::perspective(60.0f, (float)w / h, 0.1f, 100.0f);
		shader.viewProj = projection * view;
		shader.cameraPos = camera.GetPosition();


		frameBuffer->clear(0xFF404040);   // 颜色清深灰
		zBuffer->clear(0.0f);             // 深度清最远

		angle += 0.01f; // 每帧旋转角度增量


		/*
		局部坐标
		↓ 模型矩阵 (旋转)
		世界坐标		← 光照
		↓ 视图矩阵 (平移 -5)
		相机坐标
		↓ 投影矩阵 (透视)
		裁剪坐标 (x, y, z, w)   ← w = -z_camera
		↓ 透视除法 (x/w, y/w, z/w)
		NDC 坐标 (范围 [-1, 1])
		↓ 视口变换
		屏幕坐标 (x ∈ [0, W], y ∈ [0, H], z ∈ [0, 1])
		↓ DrawTriangle
		帧缓冲像素
		*/

		// 模型矩阵：绕 Y 轴旋转
		Matrix4 model = Matrix4::RotationY(angle);

		Matrix4 mvp = shader.viewProj * model;   // mvp:局部 → 裁剪

		// 视锥剔除：平面在局部空间，AABB 也是局部空间
		Frustum frustum;

		frustum.build(mvp);                    

		if (frustum.cull(box)) return;

		//遍历所有面
		for (auto& f : mesh.Faces)
		{
			Vec3 worldPos[3], worldNormal[3], worldUV[3], clip[3];
			for (int i = 0; i < 3; ++i)
			{
				//顶点：
				worldPos[i] = model * mesh.vertices[f.v[i]];

				//法线
				if (f.vn[i] >= 0)
				{
					worldNormal[i] = model.TransFormDir(mesh.Normals[f.vn[i]]);
				}
				else
				{
					//没有法线时用默认（面法线）代替
					Vec3 e1 = mesh.vertices[f.v[1]] - mesh.vertices[f.v[0]];
					Vec3 e2 = mesh.vertices[f.v[2]] - mesh.vertices[f.v[0]];
					worldNormal[i] = model.TransFormDir(e1.cross(e2).normalized());
				}

				//纹理
				if (f.vt[i] >= 0)
					worldUV[i] = mesh.Textures[f.vt[i]];
				else
					worldUV[i] = Vec3(0, 0, 0);
			}

			//背面剔除：
			//模型按逆时针（CCW）绕序导出时，正面三角形的 N 指向观察者，此时 N · V > 0；
			//背面三角形 N 背离观察者，N · V ≤ 0 → 剔掉。
			Vec3 e0 = worldPos[1] - worldPos[0];
			Vec3 e1 = worldPos[2] - worldPos[0];
			Vec3 faceNormal = e0.cross(e1);
			Vec3 toCamera = shader.cameraPos - worldPos[0];//计算面到相机的向量
			if (toCamera.dot(faceNormal) <= 0.0f) continue;


			//顶点着色器;
			for (int i = 0; i < 3; ++i)
				clip[i] = shader.Vertex(worldPos[i], worldNormal[i], worldUV[i], i);

			//透视除法之前，保存每顶点 1/w（PerspectiveDivision 会把 w 设成 1，必须提前存）
			float invW[3];
			for (int i = 0; i < 3; i++)
				invW[i] = 1 / clip[i].w;//屏幕空间里线性变化的是 1/w

			//透视除法 + 视口变换
			//NDC-> [-1, 1]
			//屏幕幕坐标范围是 [0, 1]（或 [0, W]、[0, H]）
			//+1 把 [-1, 1] 平移到 [0, 2]，*0.5 再缩放到 [0, 1]。两步合起来就是从 NDC 映射到 [0, 1]
			for (int i = 0; i < 3; i++)
			{
				clip[i].PerspectiveDivision();
				clip[i].x = (clip[i].x + 1) * 0.5f * w;
				clip[i].y = (1 - clip[i].y) * 0.5f * h;//y是反的
				clip[i].z = (clip[i].z + 1) * 0.5f;
			}
			Rasterizer::DrawTriangle(*frameBuffer, *zBuffer, fmt, clip, invW, shader);
		}
	}

	ColorBuffer& GetFramebuffer() { return *frameBuffer; }

	//更换纹理
	bool SetTexture(const std::string& path)
	{
		// 复用同一个 texture 对象 → shader.texture 指针不用改，天然安全
		return tex->Load(path);
	}

private:
	Camera camera; // 环绕相机：字段私有，外部通过 GetCamera + Orbit/Zoom 操作

	//Buffer 的构造函数需要 w/h，而 w/h 在 StartUp 时才知道。
	std::unique_ptr<ColorBuffer> frameBuffer;//帧缓冲区
	std::unique_ptr<DepthBuffer> zBuffer;//深度缓冲区
	TextureShader shader;
	Mesh mesh;
	AABox box;
	std::unique_ptr <texture> tex;

	float angle = 0.0f;

};