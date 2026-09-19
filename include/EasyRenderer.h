#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "Buffer.h"
#include "Vec3.h"
#include "Matrix4.h"
#include "Camera.h"
#include "Model.h"
#include "Frustum.h"
#include "Rasterizer.h"
#include "Shader.h"

// 低层渲染器：只负责"画三角形"，不持有 Scene/Camera。
class EasyRenderer
{
public:
	bool StartUp(int W, int H)
	{
		//创建帧缓冲区和深度缓冲区
		frameBuffer = std::make_unique<ColorBuffer>(W, H);
		zBuffer = std::make_unique<DepthBuffer>(W, H);

		//光照方向（现固定）
		shader.lightDir = Vec3(0.0f, 0.0f, 1.0f).normalized();
		shader.lightColor = Vec3(3.0f, 3.0f, 3.0f);   // HDR 光强，别再用 1.0
		shader.ambientStrength = 0.1f;                 // 临时提亮背光面

		return true;
	}

	// 每帧开始：清屏 + 用相机算 viewProj
	void BeginFrame(const Camera& camera, int w, int h)
	{
		Matrix4 view = camera.GetViewMatrix();
		Matrix4 projection = Matrix4::perspective(60.0f, (float)w / h, 0.1f, 100.0f);
		shader.viewProj = projection * view;
		shader.cameraPos = camera.GetPosition();

		frameBuffer->clear(0xFF404040);// 颜色清深灰
		zBuffer->clear(0.0f);			// 深度清最远
	}


	// 模型可见性（视锥剔除），供 RenderManager 建队列
	bool IsVisible(const Model& model)
	{
		Matrix4 mvp = shader.viewProj * model.modelMatrix;
		Frustum frustum;
		frustum.build(mvp);
		return !frustum.cull(model.box);
	}
		

	// 画一个模型
	void DrawModel(const Model& model, int w, int h, const SDL_PixelFormatDetails* fmt)
	{
		// 每个模型用自己的贴图
		shader.albedoT = model.tex.get();//基础色
		shader.normalT = model.normalTex.get();//法线
		shader.roughT = model.roughTex.get();//粗糙度
		shader.metalT = model.metalTex.get();//金属度
		shader.aoT = model.aoTex.get();//AO

		//遍历所有三角形
		for (auto& f : model.mesh.Faces)
		{
			// 三个顶点的属性
			Vec3 WorldPos[3], WorldNormal[3], WorldUV[3],WorldTangent[3], clip[3];

			//取数据，逐顶点变换到世界空间
			for (int i = 0; i < 3; i++)
			{

				//顶点，模型空间->世界空间
				 // 顶点索引保护
				if (f.v[i] < 0 || f.v[i] >= (int)model.mesh.vertices.size())
				{
					printf("BAD v[%d]=%d, size=%zu\n", i, f.v[i], model.mesh.vertices.size());
					continue;
				}
				//变换
				WorldPos[i] = model.modelMatrix * model.mesh.vertices[f.v[i]];

				//法线,模型空间 → 世界空间（忽略平移）
				if (f.vn[i] >= 0)//是否有顶点法线
				{
					WorldNormal[i] = model.modelMatrix.TransFormDir(model.mesh.Normals[f.vn[i]]);
				}
				else//没有顶点法线：用面法线代替
				{
					Vec3 e0 = model.mesh.vertices[f.v[1]] - model.mesh.vertices[f.v[0]];
					Vec3 e1 = model.mesh.vertices[f.v[2]] - model.mesh.vertices[f.v[0]];
					WorldNormal[i] = model.modelMatrix.TransFormDir(e0.cross(e1).normalized());
				}

				//切线：模型空间 → 世界空间（用于法线贴图）
				//顶点的世界空间切线。切线 = 沿着纹理 U 方向的表面切向量
				if (f.v[i] >= 0 && f.v[i] < (int)model.mesh.tangents.size())
					WorldTangent[i] = model.modelMatrix.TransFormDir(model.mesh.tangents[f.v[i]]);
				else
					WorldTangent[i] = WorldNormal[i]; // 没切线时退化用法线

				// UV：不需要变换，直接取
				if (f.vt[i] >= 0)
					WorldUV[i] = model.mesh.Textures[f.vt[i]];
				else
					WorldUV[i] = Vec3(0, 0, 0);         // 没 UV 时默认 (0,0)

			}
			//背面剔除：
			//模型按逆时针（CCW）绕序导出时，正面三角形的 N 指向观察者，此时 N · V > 0；
			//背面三角形 N 背离观察者，N · V ≤ 0 → 剔掉。
			Vec3 e0 = WorldPos[1] - WorldPos[0];
			Vec3 e1 = WorldPos[2] - WorldPos[0];
			Vec3 faceNormal = e0.cross(e1);//只关心方向，无需归一化,e0-e1正面法线
			Vec3 toCamera = shader.cameraPos - WorldPos[0];
			if (toCamera.dot(faceNormal) <= 0.0f) continue;//背对相机，剔除

			//顶点着色器
			for (int i = 0; i < 3; ++i)
				clip[i] = shader.Vertex(WorldPos[i], WorldNormal[i], WorldUV[i], WorldTangent[i], i);

			//透视校正：透视除法前存 1/w （PerspectiveDivision 会把 w 设成 1，必须提前存）
			float invW[3];
			for (int i = 0; i < 3; i++)
				invW[i] = 1.0f / clip[i].w;

			//透视除法 + 视口变换：裁剪空间 → 屏幕坐标 
			//NDC-> [-1, 1]
			//屏幕幕坐标范围是 [0, 1]（或 [0, W]、[0, H]）
			//+1 把 [-1, 1] 平移到 [0, 2]; *0.5 再缩放到 [0, 1]; 两步合起来就是从 NDC 映射到 [0, 1]
			for (int i = 0; i < 3; ++i)
			{
				clip[i].PerspectiveDivision();              //x,y,z 除以 w
				clip[i].x = (clip[i].x + 1) * 0.5f * w;		//NDC → 屏幕 x
				clip[i].y = (1 - clip[i].y) * 0.5f * h;		//NDC → 屏幕 y（y 轴翻转）
				clip[i].z = (clip[i].z + 1) * 0.5f;			//NDC → 深度 [0,1]
			}
		
			//光栅化：画三角形
			Rasterizer::DrawTriangle(*frameBuffer, *zBuffer, fmt, clip, invW, shader);
		}

	}

	ColorBuffer& GetFramebuffer() { return *frameBuffer; }



private:
	//Buffer 的构造函数需要 w/h，而 w/h 在 StartUp 时才知道。
	std::unique_ptr<ColorBuffer> frameBuffer;//帧缓冲区
	std::unique_ptr<DepthBuffer> zBuffer;//深度缓冲区
	PBRShader shader;
};