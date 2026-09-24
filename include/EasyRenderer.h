#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

#include <omp.h>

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

		return true;
	}

	// 每帧开始：清屏 + 用相机算 viewProj
	void BeginFrame(const Camera& camera, const std::vector<BaseLight>& lights, int w, int h)
	{
		Matrix4 view = camera.GetViewMatrix();
		Matrix4 projection = Matrix4::perspective(camera.GetFov(), (float)w / h, 0.1f, 100.0f);
		shader.viewProj = projection * view;
		shader.cameraPos = camera.GetPosition();

		shader.lights = lights.data();
		shader.numLights = (int)std::min(lights.size(), (size_t)PBRShader::MAX_LIGHTS);

		frameBuffer->clear(0xFF404040);
		zBuffer->clear(0.0f);
	}


	// 模型可见性（视锥剔除），供 RenderManager 建队列
	bool IsVisible(const Model& model)
	{
		Matrix4 mvp = shader.viewProj * model.modelMatrix;
		Frustum frustum;
		frustum.build(mvp);
		return !frustum.cull(model.box);
	}
		

	//阶段 1 的输出：每个三角形一份
	struct FaceOutput
	{
		bool visible = false; //可见性
		Vec3 clip[3];      // 屏幕空间坐标（已透视除法 + 视口变换）
		float invW[3];     // 透视校正用
		Vec3 uv[3];        // varying
		Vec3 lightDir[3][PBRShader::MAX_LIGHTS];   // varying：每个顶点 × 每个光源
		float atten[3][PBRShader::MAX_LIGHTS];     // 点光源距离衰减
		Vec3 viewDir[3];   // varying

		int numLights = 0;
		float mipLevel = 0.0f;   // 该三角形的 mip LOD：阶段 1 算好，阶段 2 交给 shader
	};

	// 画一个模型
	void DrawModel(const Model& model, int w, int h, const SDL_PixelFormatDetails* fmt)
	{
		// 每个模型用自己的贴图
		shader.albedoT = model.tex.get();//基础色
		shader.normalT = model.normalTex.get();//法线
		shader.roughT = model.roughTex.get();//粗糙度
		shader.metalT = model.metalTex.get();//金属度
		shader.aoT = model.aoTex.get();//AO

		const int faceCount = (int)model.mesh.Faces.size();//获取有多少个三角形
		std::vector<FaceOutput> faceOut(faceCount);//建同等大小数组，存每个三角形的变换结果
		// --------------- 阶段 1：顶点变换只做一次（并行）---------
		//开一个并行区域，创建 N 个线程，大括号内的代码，每个线程独立执行。
		#pragma omp parallel
		{
			PBRShader local = shader;  //每个线程拷贝一次

			//omp for: 把 for 循环的迭代分给各线程  schedule(dynamic)：动态调度。
			#pragma omp for schedule(dynamic)
			for (int fi = 0; fi < faceCount; ++fi)
			{
				const Face& f = model.mesh.Faces[fi];
				FaceOutput& out = faceOut[fi];//引用绑定

				// 三个顶点的属性
				Vec3 WorldPos[3], WorldNormal[3], WorldUV[3], WorldTangent[3];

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
				Vec3 toCamera = local.cameraPos - WorldPos[0];
				if (toCamera.dot(faceNormal) <= 0.0f) continue;//背对相机，剔除

				//顶点着色器
				for (int i = 0; i < 3; ++i)
					out.clip[i] = local.Vertex(WorldPos[i], WorldNormal[i], WorldUV[i], WorldTangent[i], i);

				//透视校正：透视除法前存 1/w （PerspectiveDivision 会把 w 设成 1，必须提前存）
				for (int i = 0; i < 3; i++)
					out.invW[i] = 1.0f / out.clip[i].w;

				//透视除法 + 视口变换：裁剪空间 → 屏幕坐标 
				//NDC-> [-1, 1]
				//屏幕幕坐标范围是 [0, 1]（或 [0, W]、[0, H]）
				//+1 把 [-1, 1] 平移到 [0, 2]; *0.5 再缩放到 [0, 1]; 两步合起来就是从 NDC 映射到 [0, 1]
				for (int i = 0; i < 3; ++i)
				{
					out.clip[i].PerspectiveDivision();              //x,y,z 除以 w
					out.clip[i].x = (out.clip[i].x + 1) * 0.5f * w;		//NDC → 屏幕 x
					out.clip[i].y = (1 - out.clip[i].y) * 0.5f * h;		//NDC → 屏幕 y（y 轴翻转）
					out.clip[i].z = (out.clip[i].z + 1) * 0.5f;			//NDC → 深度 [0,1]
				}

				// ---- 计算该三角形的 mip LOD ----
				// 屏幕空间三角形面积（像素）
				float sx0 = out.clip[0].x, sy0 = out.clip[0].y;
				float sx1 = out.clip[1].x, sy1 = out.clip[1].y;
				float sx2 = out.clip[2].x, sy2 = out.clip[2].y;
				float screenArea = fabsf((sx1 - sx0) * (sy2 - sy0) - (sx2 - sx0) * (sy1 - sy0)) * 0.5f;

				// UV 空间三角形面积
				Vec3 duv0 = WorldUV[1] - WorldUV[0];
				Vec3 duv1 = WorldUV[2] - WorldUV[0];
				float uvArea = fabsf(duv0.x * duv1.y - duv1.x * duv0.y) * 0.5f;

				// 该三角形覆盖的 texel 面积 = uvArea × 贴图宽 × 贴图高
				float texelArea = uvArea * model.tex->Width() * model.tex->Height();

				// LOD = 0.5 * log2(texelArea / screenArea)
				// 屏幕像素比 texel 少（模型缩小）时 LOD > 0，需要更粗糙的 mip
				float lod = 0.0f;
				if (screenArea > 1e-8f && texelArea > 1e-8f)
					lod = 0.5f * log2f(texelArea / screenArea);
				out.mipLevel = std::max(0.0f, lod);

				//保存 varying（阶段 2 的 Fragment 要用）
				for (int i = 0; i < 3; ++i)
				{
					out.uv[i] = local.varyingUV[i];

					out.numLights = local.numLights;

					for (int l = 0; l < local.numLights && l < PBRShader::MAX_LIGHTS; ++l)
						for (int i = 0; i < 3; ++i)
						{
							out.lightDir[i][l] = local.varyingLightDir[i][l];
							out.atten[i][l] = local.varyingAtten[i][l];
						}

					out.viewDir[i] = local.varyingViewDir[i];
				}

				out.visible = true;
			}
		}


		// --------- 阶段 2：分带光栅化（并行，无竞争） ---------
		const int numBands = omp_get_max_threads();//将cpu最多能开的线程数存入numBands

		//下面这个 for 循环，拆给多个线程并行跑，用动态调度。
		//动态调度好处：线程们谁先干完谁先领下一个
		#pragma omp parallel for schedule(dynamic)


		//把屏幕切成numBands条横带，numBands个线程各画一条，谁先画完谁领下一条。
		for (int bands = 0; bands < numBands; ++bands)
		{
			int yStart = bands * h / numBands; //把屏幕高度 h 平均分成 numBands 段，取第 band 段
			int yEnd = (bands + 1) * h / numBands;

			PBRShader local = shader;   // 每个线程拷贝一次

			//遍历模型的所有三角形
			for (int fi = 0; fi < faceCount; ++fi)
			{
				const FaceOutput& out = faceOut[fi];
				if (!out.visible) continue;

				// 把该三角形的 varying 交给本线程 shader
				for (int i = 0; i < 3; ++i)
				{
					local.varyingUV[i] = out.uv[i];
					local.numLights = out.numLights;
					for (int l = 0; l < out.numLights && l < PBRShader::MAX_LIGHTS; ++l)
						for (int i = 0; i < 3; ++i)
						{
							local.varyingLightDir[i][l] = out.lightDir[i][l];
							local.varyingAtten[i][l] = out.atten[i][l];
						}
					local.varyingViewDir[i] = out.viewDir[i];
				}

				local.mipLevel = out.mipLevel;   // 把该三角形的 LOD 交给本线程 shader
				Rasterizer::DrawTriangleBand(*frameBuffer, *zBuffer, fmt, out.clip, out.invW, local, yStart, yEnd);
			}

		}

	}
	

	ColorBuffer& GetFramebuffer() { return *frameBuffer; }

	// 暴露 shader，给 ImGui 面板改渲染开关用
	PBRShader& GetShader() { return shader; }



private:
	//Buffer 的构造函数需要 w/h，而 w/h 在 StartUp 时才知道。
	std::unique_ptr<ColorBuffer> frameBuffer;//帧缓冲区
	std::unique_ptr<DepthBuffer> zBuffer;//深度缓冲区
	PBRShader shader;
};