#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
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
	// 与 Matrix4::perspective 的 near 保持一致：裁剪与世界空间都用它
	static constexpr float kNearZ = 0.1f;

	// 世界空间顶点。裁剪需要位置、法线、切线和 UV 一起插值，
	// 所以先把它们从 Mesh 里取出来，组成一个方便裁的临时结构。
	struct WorldVertex
	{
		Vec3 pos, normal, tangent, uv;
	};

	// 阶段 1 的输出：每个三角形一份
	struct FaceOutput
	{
		bool visible = false; //可见性
		Vec3 clip[3];      // 屏幕空间坐标（已透视除法 + 视口变换）
		float invW[3];     // 透视校正用
		Vec3 uv[3];        // varying
		Vec3 lightDir[3][PBRShader::MAX_LIGHTS];   // varying：每个顶点 × 每个光源
		float atten[3][PBRShader::MAX_LIGHTS];     // 点光源距离衰减
		Vec3 viewDir[3];   // varying
		Vec3 worldPos[3];  // varying：世界坐标，CPU 阴影射线要用

		int numLights = 0;
		float mipLevel = 0.0f;   // 该三角形的 mip LOD：阶段 1 算好，阶段 2 交给 shader
	};

	// samples = MSAA 子采样点数（1 = 关闭抗锯齿）
	bool StartUp(int W, int H, int samples = 4)
	{
		mWidth = W;
		mHeight = H;

		//多重采样的颜色/深度平面，以及解析后交给窗口呈现的普通帧缓冲
		msaa.Resize(W, H, samples);
		resolved = std::make_unique<ColorBuffer>(W, H);

		return true;
	}

	// 运行时改 MSAA 档位（不需要重建窗口，只需重建采样平面）
	void SetSampleCount(int samples)
	{
		if (mWidth <= 0 || mHeight <= 0) return;
		if (samples == msaa.Samples()) return;
		msaa.Resize(mWidth, mHeight, samples);

		// 面板是在一帧渲染完之后才改档位的，而本帧稍后还要解析呈现一次。
		// 刚重建的平面是未初始化的，先清成背景色，免得闪一帧黑屏。
		msaa.Clear(0xFF404040, 0.0f);
	}

	int SampleCount() const { return msaa.Samples(); }

	// 每帧开始：清屏 + 用相机算 viewProj
	void BeginFrame(const Camera& camera, const std::vector<BaseLight>& lights, int w, int h)
	{
		Matrix4 view = camera.GetViewMatrix();
		Matrix4 projection = Matrix4::perspective(camera.GetFov(), (float)w / h, kNearZ, 100.0f);
		shader.viewProj = projection * view;
		shader.cameraPos = camera.GetPosition();

		shader.lights = lights.data();
		shader.numLights = (int)std::min(lights.size(), (size_t)PBRShader::MAX_LIGHTS);

		// 裁剪要用的相机基（世界空间），每帧算一次，逐三角形复用
		mCamPos = shader.cameraPos;
		mCamForward = camera.GetForward().normalized();

		// 天空里的太阳：固定光源时跟随它的方向；环绕/变色光会转，太阳保持默认，
		// 免得太阳一会儿跑到地平线以下，整片天变成土黄色。
		if (!lights.empty() && lights[0].type == 'f')
			shader.env.sunDir = lights[0].Direction();

		ClearBackground(camera, w, h);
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

		const int faceCount = (int)model.mesh.Faces.size();//获取有多少个三角形
		std::vector<FaceOutput> faceOut(faceCount);//建同等大小数组，存每个三角形的变换结果

		// 近平面裁剪会把一个三角形变成两个。绝大多数三角形不需要拆，所以第二个
		// 结果放进“溢出桶”，按线程各一个，只有真的发生裁剪时才占内存。
		const int maxThreads = std::max(1, omp_get_max_threads());
		std::vector<std::vector<FaceOutput>> clipped(maxThreads);

		// --------------- 阶段 1：顶点变换只做一次（并行）---------
		//开一个并行区域，创建 N 个线程，大括号内的代码，每个线程独立执行。
		#pragma omp parallel
		{
			PBRShader local = shader;  //每个线程拷贝一次
			std::vector<FaceOutput>& extra = clipped[omp_get_thread_num()];

			//omp for: 把 for 循环的迭代分给各线程  schedule(dynamic)：动态调度。
			#pragma omp for schedule(dynamic)
			for (int fi = 0; fi < faceCount; ++fi)
			{
				const Face& f = model.mesh.Faces[fi];

				// 三个顶点的世界空间属性
				WorldVertex wv[3];
				bool badVertex = false;

				for (int i = 0; i < 3; i++)
				{
					//顶点索引保护
					if (f.v[i] < 0 || f.v[i] >= (int)model.mesh.vertices.size())
					{
						printf("BAD v[%d]=%d, size=%zu\n", i, f.v[i], model.mesh.vertices.size());
						badVertex = true;
						break;
					}
					//顶点，模型空间->世界空间
					wv[i].pos = model.modelMatrix * model.mesh.vertices[f.v[i]];

					//法线,模型空间 → 世界空间（忽略平移）
					if (f.vn[i] >= 0)//是否有顶点法线
					{
						wv[i].normal = model.modelMatrix.TransFormDir(model.mesh.Normals[f.vn[i]]);
					}
					else//没有顶点法线：用面法线代替
					{
						Vec3 e0 = model.mesh.vertices[f.v[1]] - model.mesh.vertices[f.v[0]];
						Vec3 e1 = model.mesh.vertices[f.v[2]] - model.mesh.vertices[f.v[0]];
						wv[i].normal = model.modelMatrix.TransFormDir(e0.cross(e1).normalized());
					}

					//切线：模型空间 → 世界空间（用于法线贴图）
					//顶点的世界空间切线。切线 = 沿着纹理 U 方向的表面切向量
					if (f.v[i] >= 0 && f.v[i] < (int)model.mesh.tangents.size())
						wv[i].tangent = model.modelMatrix.TransFormDir(model.mesh.tangents[f.v[i]]);
					else
						wv[i].tangent = wv[i].normal; // 没切线时退化用法线

					// UV：不需要变换，直接取
					if (f.vt[i] >= 0)
						wv[i].uv = model.mesh.Textures[f.vt[i]];
					else
						wv[i].uv = Vec3(0, 0, 0);         // 没 UV 时默认 (0,0)
				}
				if (badVertex) continue;

				//背面剔除：
				//模型按逆时针（CCW）绕序导出时，正面三角形的 N 指向观察者，此时 N · V > 0；
				//背面三角形 N 背离观察者，N · V ≤ 0 → 剔掉。
				Vec3 e0 = wv[1].pos - wv[0].pos;
				Vec3 e1 = wv[2].pos - wv[0].pos;
				Vec3 faceNormal = e0.cross(e1);//只关心方向，无需归一化,e0-e1正面法线
				Vec3 toCamera = mCamPos - wv[0].pos;
				if (toCamera.dot(faceNormal) <= 0.0f) continue;//背对相机，剔除

				// ---- 近平面裁剪 ----
				// 相机贴近或进入模型时，三角形会跨过近平面；不裁的话透视除法会让
				// 顶点翻到屏幕另一侧，出现大面积闪烁/破面。
				WorldVertex poly[4];
				const int polyCount = ClipNearPlane(wv, poly, mCamPos, mCamForward, kNearZ);
				if (polyCount < 3) continue;

				// 凸多边形按扇形拆成 polyCount-2 个三角形
				for (int t = 2; t < polyCount; ++t)
				{
					WorldVertex tri[3] = { poly[0], poly[t - 1], poly[t] };
					FaceOutput out;
					if (!BuildFace(tri, local, model, w, h, out)) continue;

					if (t == 2) faceOut[fi] = out;
					else        extra.push_back(out);
				}
			}
		}


		// --------- 阶段 2：分带光栅化（并行，无竞争） ---------
		const int numBands = omp_get_max_threads();//将cpu最多能开的线程数存入numBands

		//把屏幕切成numBands条横带，numBands个线程各画一条，谁先画完谁领下一条。
		#pragma omp parallel for schedule(dynamic)
		for (int bands = 0; bands < numBands; ++bands)
		{
			int yStart = bands * h / numBands; //把屏幕高度 h 平均分成 numBands 段，取第 band 段
			int yEnd = (bands + 1) * h / numBands;

			PBRShader local = shader;   // 每个线程拷贝一次

			// 把一个阶段 1 的结果交给本线程的着色器并光栅化
			auto drawFace = [&](const FaceOutput& out)
			{
				local.varyingUV[0] = out.uv[0];
				local.varyingUV[1] = out.uv[1];
				local.varyingUV[2] = out.uv[2];
				local.varyingWorldPos[0] = out.worldPos[0];
				local.varyingWorldPos[1] = out.worldPos[1];
				local.varyingWorldPos[2] = out.worldPos[2];
				local.numLights = out.numLights;

				for (int i = 0; i < 3; ++i)
				{
					local.varyingViewDir[i] = out.viewDir[i];
					for (int l = 0; l < out.numLights && l < PBRShader::MAX_LIGHTS; ++l)
					{
						local.varyingLightDir[i][l] = out.lightDir[i][l];
						local.varyingAtten[i][l] = out.atten[i][l];
					}
				}

				local.mipLevel = out.mipLevel;   // 把该三角形的 LOD 交给本线程 shader
				Rasterizer::DrawTriangleBand(msaa, fmt, out.clip, out.invW, local, yStart, yEnd);
			};

			//遍历模型的所有三角形
			for (int fi = 0; fi < faceCount; ++fi)
			{
				if (!faceOut[fi].visible) continue;
				drawFace(faceOut[fi]);
			}

			// 被近平面裁出来的第二个三角形（通常为空）
			for (const std::vector<FaceOutput>& bucket : clipped)
				for (const FaceOutput& out : bucket)
					drawFace(out);
		}

	}


	// 交给窗口呈现的帧缓冲。
	// 关掉抗锯齿时（1x）直接返回采样平面，不做多余的一次全屏拷贝。
	ColorBuffer& GetFramebuffer()
	{
		if (msaa.Samples() <= 1)
			return msaa.Color(0);

		msaa.Resolve(*resolved);
		return *resolved;
	}

	// 暴露 shader，给 ImGui 面板改渲染开关用
	PBRShader& GetShader() { return shader; }



private:
	// 帧缓冲里用的打包格式（SDL_PIXELFORMAT_XRGB8888）：0xFFRRGGBB
	static uint32_t PackColor(const Vec3& c)
	{
		auto byte = [](float v)
		{
			return (uint32_t)std::min(255.0f, std::max(0.0f, v));
		};
		return 0xFF000000u | (byte(c.x) << 16) | (byte(c.y) << 8) | byte(c.z);
	}

	// 清深度并填背景。
	// 开天空时按每像素的视线方向采样环境（和模型受到的间接光同一套函数），
	// 输出前同样做曝光 + 色调映射 + Gamma，保证背景与模型在同一个颜色空间里。
	void ClearBackground(const Camera& camera, int w, int h)
	{
		msaa.ClearDepth(0.0f);

		if (!shader.enableSky)
		{
			msaa.ClearColor(0xFF404040);
			return;
		}

		const int samples = msaa.Samples();
		const float tanHalf = std::tan(camera.GetFov() * 0.5f * PI / 180.0f);
		const float aspect = (h > 0) ? (float)w / (float)h : 1.0f;

		const Vec3 forward = camera.GetForward().normalized();
		const Vec3 right = camera.GetRight().normalized();
		const Vec3 up = right.cross(forward).normalized();

		const bool tonemap = shader.enableTonemap;
		const float exposure = shader.exposure;
		const bool gamma = shader.enableGamma;
		const Environment env = shader.env;

		#pragma omp parallel for schedule(static)
		for (int y = 0; y < h; ++y)
		{
			const float ndcY = 1.0f - 2.0f * (y + 0.5f) / (float)h;

			for (int x = 0; x < w; ++x)
			{
				const float ndcX = 2.0f * (x + 0.5f) / (float)w - 1.0f;

				// 小孔相机的视线方向：前 + 右×tx + 上×ty
				Vec3 dir = forward
					+ right * (ndcX * tanHalf * aspect)
					+ up * (ndcY * tanHalf);

				const Vec3 c = EncodeOutput(env.Sample(dir), tonemap, exposure, gamma);
				const uint32_t packed = PackColor(c);

				for (int s = 0; s < samples; ++s)
					msaa.Color(s)(x, y) = packed;
			}
		}
	}

	// 世界空间直线插值。裁剪产生的新顶点必须带着法线/切线/UV 一起插，
	// 否则边缘会出现纹理和光照的断裂。
	static WorldVertex LerpVertex(const WorldVertex& a, const WorldVertex& b, float t)
	{
		WorldVertex r;
		r.pos = a.pos + (b.pos - a.pos) * t;
		r.normal = a.normal + (b.normal - a.normal) * t;
		r.tangent = a.tangent + (b.tangent - a.tangent) * t;
		r.uv = a.uv + (b.uv - a.uv) * t;
		return r;
	}

	// 只裁近平面（Sutherland–Hodgman 的单平面版本）。
	// 返回 0 = 整个在相机背后，3 = 原样保留，4 = 四边行（后续拆两个三角形）。
	static int ClipNearPlane(const WorldVertex in[3], WorldVertex out[4],
		const Vec3& camPos, const Vec3& forward, float nearZ)
	{
		// 有符号距离：相机前方为正
		float d[3];
		for (int i = 0; i < 3; ++i)
			d[i] = (in[i].pos - camPos).dot(forward) - nearZ;

		if (d[0] >= 0.0f && d[1] >= 0.0f && d[2] >= 0.0f)
		{
			for (int i = 0; i < 3; ++i) out[i] = in[i];
			return 3;
		}
		if (d[0] < 0.0f && d[1] < 0.0f && d[2] < 0.0f) return 0;

		int n = 0;
		for (int i = 0; i < 3; ++i)
		{
			const int j = (i + 1) % 3;

			// 当前点在平面内 → 保留
			if (d[i] >= 0.0f) out[n++] = in[i];

			// 这条边跨过平面 → 插入交点
			if ((d[i] >= 0.0f) != (d[j] >= 0.0f))
			{
				const float t = d[i] / (d[i] - d[j]);
				out[n++] = LerpVertex(in[i], in[j], t);
			}
		}
		return n;
	}

	// 对一个（已经裁好的）三角形做顶点变换 + 视口变换，填出一份阶段 1 结果。
	// 返回 false 表示三角形退化到相机背后（w <= 0），应当丢弃。
	bool BuildFace(const WorldVertex tri[3], PBRShader& local, const Model& model,
		int w, int h, FaceOutput& out)
	{
		//顶点着色器
		for (int i = 0; i < 3; ++i)
			out.clip[i] = local.Vertex(tri[i].pos, tri[i].normal, tri[i].uv, tri[i].tangent, i);

		//透视校正：透视除法前存 1/w （PerspectiveDivision 会把 w 设成 1，必须提前存）
		for (int i = 0; i < 3; ++i)
		{
			if (out.clip[i].w <= 1e-6f) return false;
			out.invW[i] = 1.0f / out.clip[i].w;
		}

		//透视除法 + 视口变换：裁剪空间 → 屏幕坐标
		//NDC-> [-1, 1]
		//屏幕坐标范围是 [0, W]、[0, H]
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
		const float sx0 = out.clip[0].x, sy0 = out.clip[0].y;
		const float sx1 = out.clip[1].x, sy1 = out.clip[1].y;
		const float sx2 = out.clip[2].x, sy2 = out.clip[2].y;
		const float screenArea = fabsf((sx1 - sx0) * (sy2 - sy0) - (sx2 - sx0) * (sy1 - sy0)) * 0.5f;

		// UV 空间三角形面积
		const Vec3 duv0 = tri[1].uv - tri[0].uv;
		const Vec3 duv1 = tri[2].uv - tri[0].uv;
		const float uvArea = fabsf(duv0.x * duv1.y - duv1.x * duv0.y) * 0.5f;

		// 该三角形覆盖的 texel 面积 = uvArea × 贴图宽 × 贴图高
		const float texW = model.tex ? (float)model.tex->Width() : 1.0f;
		const float texH = model.tex ? (float)model.tex->Height() : 1.0f;
		const float texelArea = uvArea * texW * texH;

		// LOD = 0.5 * log2(texelArea / screenArea)
		// 屏幕像素比 texel 少（模型缩小）时 LOD > 0，需要更粗糙的 mip
		float lod = 0.0f;
		if (screenArea > 1e-8f && texelArea > 1e-8f)
			lod = 0.5f * log2f(texelArea / screenArea);
		out.mipLevel = std::max(0.0f, lod);

		//保存 varying（阶段 2 的 Fragment 要用）
		out.numLights = local.numLights;
		for (int i = 0; i < 3; ++i)
		{
			out.uv[i] = local.varyingUV[i];
			out.worldPos[i] = tri[i].pos;
			out.viewDir[i] = local.varyingViewDir[i];
			for (int l = 0; l < local.numLights && l < PBRShader::MAX_LIGHTS; ++l)
			{
				out.lightDir[i][l] = local.varyingLightDir[i][l];
				out.atten[i][l] = local.varyingAtten[i][l];
			}
		}

		out.visible = true;
		return true;
	}

	int mWidth = 0;
	int mHeight = 0;
	MSAABuffer msaa;                          // 多重采样平面（颜色 + 深度，每个子采样点一套）
	std::unique_ptr<ColorBuffer> resolved;    // MSAA 解析结果
	PBRShader shader;

	Vec3 mCamPos;                             // 本帧相机位置（裁剪用）
	Vec3 mCamForward;                         // 本帧相机朝向（裁剪用）
};
