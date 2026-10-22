#pragma once

#include "Vec3.h"
#include "Matrix4.h"
#include "texture.h"
#include "Gamma.h"
#include "Environment.h"
#include "Light.h"
#include "BVH.h"

#include <algorithm>
#include <cmath>


struct Shader
{
	virtual ~Shader(){}

	//顶点着色器:变换顶点 + 计算 per-vertex 数据，返回裁剪空间坐标
	virtual Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) = 0;

	//片段着色器:计算像素颜色，返回颜色值
	virtual Vec3 Fragment(float u, float v) = 0;
};

struct FlatShader : public Shader
{
	Matrix4 viewProj;
	Vec3 lightDir, cameraPos, baseColor;
	float ambientStrength = 0.1f, diffuseStrength = 1.0f, specularStrength = 0.5f, shininess = 32.0f;
	Vec3 specColor = Vec3(255, 255, 255);

	Vec3 faceColor;   // 每个三角形只算一次

	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override
	{
		if (index == 0)   // 三个顶点共享一个结果 = 整面同色
		{
			Vec3 viewDir = (cameraPos - pos).normalized();
			Vec3 halfDir = (viewDir + lightDir).normalized();
			Vec3 ambient = baseColor * ambientStrength;
			Vec3 diffuse = baseColor * std::max(0.0f, normal.dot(lightDir)) * diffuseStrength;
			float spec = std::powf(std::max(0.0f, normal.dot(halfDir)), shininess);
			faceColor = ambient + diffuse + specColor * spec * specularStrength;
		}
		return viewProj * pos;
	}

	Vec3 Fragment(float u, float v) override
	{
		return faceColor;
	}
};


struct GouraudShader : public Shader
{
	//uniform（每帧设置一次)
	Matrix4 viewProj;//
	Vec3 lightDir; //光源方向
	Vec3 cameraPos; //相机位置
	Vec3 baseColor;
	//环境光强度
	float ambientStrength = 0.1f;
	//高光强度
	float specularStrength = 0.8f;
	//高光颜色
	Vec3 specColor = Vec3(255, 255, 255);
	//漫反射强度
	float diffuseStrength = 0.3f;
	//光泽
	float shininess = 32.0f;//通过powf，将高光收窄

	//varing 每个顶点的属性（每个顶点都要计算一次）
	Vec3 varyingColor[3];

	//顶点着色器
	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override//必须是世界坐标和世界法线
	{
		Vec3 viewDir = (cameraPos - pos).normalized();
		Vec3 halfDir = (lightDir + viewDir).normalized();

		Vec3 ambient = baseColor * ambientStrength;
		Vec3 diffuse = baseColor * diffuseStrength * std::max(0.0f, normal.dot(lightDir));
		float spec = std::powf(std::max(0.0f, normal.dot(halfDir)), shininess);
		Vec3 specular = specColor * specularStrength * spec;

		varyingColor[index] = specular + diffuse + ambient;
		return viewProj * pos;
	}


	Vec3 Fragment(float u, float v) override
	{
		// 重心坐标插值：w0=1-u-v, w1=u, w2=v
		return varyingColor[0] * (1 - u - v) + varyingColor[1] * u + varyingColor[2] * v;
	}
};


struct PhongShader : public Shader
{
	//uniform
	Matrix4 viewProj;//
	Vec3 lightDir; //光源方向
	Vec3 cameraPos; //相机位置
	Vec3 baseColor;
	//环境光强度
	float ambientStrength = 0.1f;
	//高光强度
	float specularStrength = 0.8f;
	//高光颜色
	Vec3 specColor = Vec3(255, 255, 255);
	//漫反射强度
	float diffuseStrength = 0.3f;
	//光泽
	float shininess = 32.0f;//通过powf，将高光收窄


	//varying:法线和位置
	Vec3 varyingNormal[3], varyingPos[3];

	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override
	{
		varyingNormal[index] = normal;
		varyingPos[index] = pos;
		return viewProj * pos;//返回世界坐标
	}

	Vec3 Fragment(float u, float v) override
	{
		//插值法线和位置
		Vec3 normal = (varyingNormal[0] * (1 - u - v) + varyingNormal[1] * u + varyingNormal[2] * v).normalized();
		Vec3 pos = varyingPos[0] * (1 - u - v) + varyingPos[1] * u + varyingPos[2] * v;

		//半程向量
		Vec3 viewDir = (cameraPos - pos).normalized();
		Vec3 halfDir = (viewDir + lightDir).normalized();

		Vec3 ambient = ambientStrength * baseColor;
		Vec3 diffuse = diffuseStrength * baseColor * std::max(0.0f, normal.dot(lightDir));
		float spec = std::powf(std::max(0.0f, normal.dot(halfDir)), shininess);
		Vec3 specular = specularStrength * specColor * spec;

		return ambient + diffuse + specular;
	}

};


struct TextureShader : Shader
{
	Matrix4 viewProj;
	texture* texture;
	Vec3 lightDir, cameraPos;
	float ambientStrength = 0.1f, diffuseStrength = 1.0f, specularStrength = 0.5f, shininess = 32.0f;
	Vec3 specColor = Vec3(255, 255, 255);

	Vec3 varyingUV[3], varyingNormal[3], varyingPos[3];

	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override
	{
		varyingUV[index] = uv;
		varyingNormal[index] = normal;
		varyingPos[index] = pos;
		return viewProj * pos;
	}

	Vec3 Fragment(float u, float v) override
	{
		//插值UV，法线，位置
		Vec3 uv = varyingUV[0] * (1 - u - v) + varyingUV[1] * u + varyingUV[2] * v;
		Vec3 normal = (varyingNormal[0] * (1 - u - v) + varyingNormal[1] * u + varyingNormal[2] * v).normalized();
		Vec3 pos = varyingPos[0] * (1 - u - v) + varyingPos[1] * u + varyingPos[2] * v;

		//采样纹理
		Vec3 albedo = texture->sample(uv.x, uv.y);

		//半程向量(用来计算这个表面有没有把光反射进你的眼睛)
		Vec3 viewDir = (cameraPos - pos).normalized();
		Vec3 halfDir = (viewDir + lightDir).normalized();

		//光照
		Vec3 ambient = albedo * ambientStrength;
		Vec3 diffuse = albedo * std::max(0.0f, normal.dot(lightDir)) * diffuseStrength;
		float spec = std::powf(std::max(0.0f, normal.dot(halfDir)), shininess);
		Vec3 specular = specColor * spec * specularStrength;

		return specular + diffuse + ambient;
	}
};


// 切线空间法线贴图着色器：把光方向/视线方向变换到切线空间，
// 再用贴图法线做 Blinn-Phong。
struct NormalMapShader : Shader
{
	Matrix4 viewProj;
	texture* albedoT = nullptr;
	texture* normalT = nullptr;
	Vec3 lightDir, cameraPos;
	float ambientStrength = 0.1f, diffuseStrength = 1.0f, specularStrength = 0.5f, shininess = 32.0f;
	Vec3 specColor = Vec3(255, 255, 255);

	// per-vertex varying
	Vec3 varyingUV[3], varyingLightDir[3], varyingViewDir[3];

	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override
	{
		// pos/normal/tangent 都是世界空间
		Vec3 N = normal.normalized();
		Vec3 T = tangent.normalized();
		T = (T - N * N.dot(T)).normalized();   // Gram-Schmidt：让 T 垂直于 N
		Vec3 B = N.cross(T);

		Vec3 L = lightDir;                        // 世界空间光方向
		Vec3 V = (cameraPos - pos).normalized();  // 世界空间视线方向

		// 把世界方向转到切线空间：切空间坐标 = 世界向量分别点乘 T/B/N
		varyingLightDir[index] = Vec3(T.dot(L), B.dot(L), N.dot(L));
		varyingViewDir[index] = Vec3(T.dot(V), B.dot(V), N.dot(V));
		varyingUV[index] = uv;

		return viewProj * pos;
	}

	Vec3 Fragment(float u, float v) override
	{
		// 透视校正后的重心坐标插值
		Vec3 uv = varyingUV[0] * (1 - u - v) + varyingUV[1] * u + varyingUV[2] * v;
		Vec3 L = (varyingLightDir[0] * (1 - u - v) + varyingLightDir[1] * u + varyingLightDir[2] * v).normalized();
		Vec3 V = (varyingViewDir[0] * (1 - u - v) + varyingViewDir[1] * u + varyingViewDir[2] * v).normalized();

		//1) albedo 是颜色贴图：sRGB 解码到线性，光照必须在纯线性空间做
		Vec3 albedoSrgb = albedoT ? albedoT->sample(uv.x, uv.y) : Vec3(255, 255, 255);
		Vec3 albedo = Vec3(SrgbToLinear(albedoSrgb.x),SrgbToLinear(albedoSrgb.y), SrgbToLinear(albedoSrgb.z));


		//2) 法线贴图存的是方向，不是颜色，绝不能解码
		// 法线贴图 [0,255] → [-1,1]，y 方向如果看着不对就取反
		Vec3 n = normalT ? normalT->sample(uv.x, uv.y) : Vec3(128, 128, 255);
		Vec3 normal = Vec3(n.x / 127.5f - 1.0f, n.y / 127.5f - 1.0f, n.z / 127.5f - 1.0f).normalized();

		Vec3 halfDir = (L + V).normalized();

		// 3) 光照计算全程线性
		Vec3 ambient = albedo * ambientStrength;
		Vec3 diffuse = albedo * std::max(0.0f, normal.dot(L)) * diffuseStrength;
		float spec = std::powf(std::max(0.0f, normal.dot(halfDir)), shininess);
		Vec3 specular = specColor * spec * specularStrength;

		Vec3 linearColor = ambient + diffuse + specular;
		
		// 4) 写帧缓冲前编码回 sRGB
		return Vec3(LinearToSrgb(linearColor.x), LinearToSrgb(linearColor.y), LinearToSrgb(linearColor.z));
		/*return normal * 127.5f + Vec3(127.5f, 127.5f, 127.5f);*///法线贴图测试
	}
};

// Cook-Torrance PBR（金属度/粗糙度工作流），在切线空间做直接光。
struct PBRShader : Shader
{
	static const int MAX_LIGHTS = 4;   // 最多 4 个光源（

	Matrix4 viewProj;
	texture* albedoT = nullptr;
	texture* normalT = nullptr;
	texture* roughT = nullptr;
	texture* metalT = nullptr;
	texture* aoT = nullptr;

	const BaseLight* lights = nullptr;  // 指向 Scene 的光源数组（只读）
	int numLights = 0;
	Vec3 cameraPos;
	float ambientStrength = 0.02f;
	float mipLevel = 0.0f;   // 当前三角形的 mip LOD，由 EasyRenderer 在阶段 2 画之前设置

	// ImGui 面板控制的渲染开关
	bool enableNormalMap = true;
	bool enableAO = true;
	bool enableGamma = true;
	bool enableMipmap = true;

	// 色调映射与环境光
	bool enableTonemap = true;   // ACES 电影色调映射（关闭则直接 clamp/编码）
	bool enableEnv = true;       // 程序化环境光：漫反射半球光 + 镜面反射
	bool enableSky = true;       // 用同一套环境渐变当背景天空
	float exposure = 1.0f;       // 曝光，1.0 为中性
	Environment env;             // 环境颜色/太阳方向/强度

	Vec3 varyingUV[3], varyingLightDir[3][MAX_LIGHTS], varyingViewDir[3];
	float varyingAtten[3][MAX_LIGHTS];   // 点光源的距离衰减（方向光恒为 1）
	Vec3 varyingWorldPos[3];             // 世界坐标：CPU 阴影射线需要它

	// —— 阴影（CPU 射线求交）——
	static constexpr float kShadowOffset = 0.003f;  // 射线起点沿法线外移，避免打到自身
	const ShadowScene* shadowScene = nullptr;       // 场景里所有模型的 BVH（只读）
	bool  shadowEnabled = false;
	int   shadowSamples = 4;        // 每像素射线数：1 = 硬阴影
	float shadowSoftness = 0.03f;   // 光源角度半径（弧度），越大半影越宽
	int   shadowMaxLights = 1;      // 只让前 N 个光源投阴影，用来控制开销

	Vec3 Vertex(const Vec3& pos, const Vec3& normal, const Vec3& uv, const Vec3& tangent, int index) override
	{
		// pos/normal/tangent 都是世界空间
		Vec3 N = normal.normalized();
		Vec3 T = tangent.normalized();
		T = (T - N * N.dot(T)).normalized();   // Gram-Schmidt：让 T 垂直于 N
		Vec3 B = N.cross(T);

		
		Vec3 V = (cameraPos - pos).normalized();  // 世界空间视线方向
		

		// 把世界方向转到切线空间：切空间坐标 = 世界向量分别点乘 T/B/N
		for (int l = 0; l < numLights && l < MAX_LIGHTS; ++l)
		{
			if (lights[l].type == 'p')
			{
				// 点光源：方向 = 片元指向光源，带距离衰减
				Vec3 toLight = lights[l].position - pos;
				float dist2 = toLight.dot(toLight);
				float atten = 1.0f / (1.0f + 0.09f * dist2);
				Vec3 L = toLight.normalized();
				varyingLightDir[index][l] = Vec3(T.dot(L), B.dot(L), N.dot(L));
				varyingAtten[index][l] = atten;
			}
			else
			{
				// 方向光：position 就是方向，无衰减
				Vec3 L = lights[l].Direction();
				varyingLightDir[index][l] = Vec3(T.dot(L), B.dot(L), N.dot(L));
				varyingAtten[index][l] = 1.0f;
			}
		}
		varyingViewDir[index] = Vec3(T.dot(V), B.dot(V), N.dot(V));
		varyingUV[index] = uv;
		varyingWorldPos[index] = pos;   // 世界坐标，Fragment 里做阴影求交要用

		return viewProj * pos;
	}

	// —— BRDF 三件套（全部 0~1）——
	// 微表面理论：把表面看成无数微小镜面，镜面反射 = D·G·F / 归一化项
	//   D 法线分布：有多少微面朝向"能把光弹进眼睛"的方向 H
	//   G 几何遮蔽：微面之间互相挡了多少光
	//   F 菲涅尔：光打到微面，反射 vs 折射的比例


	//NdotH 是"法线 N"和"半程向量 H"夹角的余弦。
	//roughness:粗糙度, 小 -> 表面光滑，小镜面几乎都朝一个方向 -> 高光又小又亮（像镜子）。
	static float DistributionGGX(float NdotH, float roughness)
	{
		// GGX 法线分布：roughness 越小，高光越集中越亮
		float a = roughness * roughness; // α = r²，Disney 参数 remap，让滑条视觉均匀
		float a2 = a * a; //α²，公式里出现两处，先存下
		//方括号项：(N·H)^2(α^2-1)+1，下面要平方，单独存
		float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
		// D = α² / (π·[方括号]²)
		return a2 / (PI * d * d);
	}


	//Ndot：法线和某方向的夹角余弦
	//光斜着射到表面时，有些小镜面会被旁边的小镜面挡住，或者挡住射向眼睛的光。
	static float GeometrySchlickGGX(float Ndot, float roughness)
	{
		// 单侧遮蔽：Ndot=1(正对)返回1，Ndot=0(掠射)返回0
		float r = roughness + 1.0f; 
		float k = (r * r) / 8.0f;   // 直接光用的 k
		// Schlick-GGX 分式，满足上面两个边界
		return Ndot / (Ndot * (1.0f - k) + k);
	}

	// Smith 模型：进光路径、出光路径独立被挡，各自算一次再相乘
	// 光从 L 方向进来，从 V 方向出去，能反射多少？
	//NdotV：法线N和视线方向V的点积
	//NdotL法线N和光线方向L的点积
	static float GeometrySmith(float NdotV, float NdotL, float roughness)
	{
		return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
	}


	//菲涅尔效应：视角越斜，反射越强。
	//cosTheta 就是看的角度。正着看时 cosTheta≈1，斜着看时 cosTheta≈0。
	//F0 是正着看时的反射率。
	// 非金属：约 0.04（4 % ，很弱）。
	// 金属：用 albedo（金属反射很强，颜色就是它反射的光）。
	// 斜着看时，反射率往 1 冲（全反射）。
	static Vec3 FresnelSchlick(float cosTheta, const Vec3& F0)
	{
		float x = std::max(0.0f, 1.0f - cosTheta);// clamp 防浮点误差让 x 变负
		float x2 = x * x;
		float x5 = x2 * x2 * x;   // (1-cos)^5，手写比 powf 快
		// 从 F0 出发往 1 插值，权重 x^5；RGB 三分量分别算
		return F0 + (Vec3(1, 1, 1) - F0) * x5;
	}

	// （旧版多光源 Fragment 已删除，统一使用下面的 SIMD + mipmap 版本）


	// —— CPU 射线阴影的采样辅助 ——

	// 圆盘上第 i 个采样点。黄金角螺旋：确定性、低差异，
	// 静态画面不会像随机采样那样噪点乱跳，也不会有明显条带。
	static void DiskSample(int i, int n, float& dx, float& dy)
	{
		const float r = sqrtf(((float)i + 0.5f) / (float)n);
		const float a = (float)i * 2.39996323f;   // 黄金角（弧度）
		dx = r * cosf(a);
		dy = r * sinf(a);
	}

	// 由方向造一组正交基，用来在垂直于光的方向上做圆盘抖动
	static void OrthoBasis(const Vec3& w, Vec3& u, Vec3& v)
	{
		const Vec3 helper = (fabsf(w.y) < 0.99f) ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
		u = helper.cross(w).normalized();
		v = w.cross(u);
	}

	// 光源 l 对 P 点的可见度：1 = 完全照亮，0 = 全黑
	float ShadowVisibility(const Vec3& P, const Vec3& geoN, int l) const
	{
		const BaseLight& light = lights[l];
		const Vec3 origin = P + geoN * kShadowOffset;   // 沿法线外移，避免射线打到自身

		const int samples = (shadowSamples < 1) ? 1 : shadowSamples;
		const float soft = (samples > 1) ? shadowSoftness : 0.0f;

		float lit = 0.0f;
		for (int s = 0; s < samples; ++s)
		{
			float dx = 0.0f, dy = 0.0f;
			if (soft > 0.0f) DiskSample(s, samples, dx, dy);

			Vec3 dir;
			float tMax;

			if (light.type == 'p')
			{
				// 点光源：朝光源位置打，tMax 就是到光源的距离 ——
				// 比光源更远的东西不该挡光，否则会凭空多出阴影
				const Vec3 toLight = light.position - origin;
				const float dist = sqrtf(toLight.dot(toLight));
				if (dist <= 1e-5f) { lit += 1.0f; continue; }

				const Vec3 w = toLight / dist;
				Vec3 u, v;
				OrthoBasis(w, u, v);
				dir = (w + u * (dx * soft) + v * (dy * soft)).normalized();
				tMax = dist - kShadowOffset;
			}
			else
			{
				// 方向光的 position 存的就是方向；在小锥内抖动方向，模拟有限大小的光源
				const Vec3 w = light.Direction();
				Vec3 u, v;
				OrthoBasis(w, u, v);
				dir = (w + u * (dx * soft) + v * (dy * soft)).normalized();
				tMax = 1e6f;
			}

			if (!shadowScene->Occluded(origin, dir, tMax)) lit += 1.0f;
		}

		return lit / (float)samples;
	}

	Vec3 Fragment(float u, float v) override
	{
		// 透视校正插值
		// u,v 是重心坐标；三个顶点数据按 (1-u-v),u,v 加权平均到当前像素
		Vec3 uv = varyingUV[0] * (1 - u - v) + varyingUV[1] * u + varyingUV[2] * v;
		// V-线性插值后长度会变短，必须重新归一化
		Vec3 V = (varyingViewDir[0] * (1 - u - v) + varyingViewDir[1] * u + varyingViewDir[2] * v).normalized();

		// albedo：颜色贴图 → sRGB 解码 → 0~1 线性。
		// 开启 mipmap 用三线性 sampleMip，关闭则退回 mip0 双线性 sample。
		Vec3 albedoSrgb;
		if (albedoT)
			albedoSrgb = enableMipmap ? albedoT->sampleMip(uv.x, uv.y, mipLevel) : albedoT->sample(uv.x, uv.y);
		else
			albedoSrgb = Vec3(255, 255, 255);
		Vec3 albedo = Vec3(SrgbToLinear(albedoSrgb.x), SrgbToLinear(albedoSrgb.y), SrgbToLinear(albedoSrgb.z)) / 255.0f;

		// 法线贴图：方向，不解码。关闭开关时用 (128,128,255) = 切线空间 (0,0,1)
		Vec3 nrm = (enableNormalMap && normalT) ? normalT->sample(uv.x, uv.y) : Vec3(128, 128, 255);
		// [0,255] → [-1,1]：除以 127.5（255 的一半）再减 1；归一化防 8bit 量化误差
		Vec3 N = Vec3(nrm.x / 127.5f - 1.0f, nrm.y / 127.5f - 1.0f, nrm.z / 127.5f - 1.0f).normalized();

		// 粗糙度/金属度/AO：单通道数据，只取 r 分量；默认值分别是"中等粗糙"、"非金属"、"无遮挡"
		float roughness = roughT ? roughT->sample(uv.x, uv.y).x / 255.0f : 0.5f;
		float metallic = metalT ? metalT->sample(uv.x, uv.y).x / 255.0f : 0.0f;
		float ao = (enableAO && aoT) ? aoT->sample(uv.x, uv.y).x / 255.0f : 1.0f;
		roughness = std::max(roughness, 0.05f);   // 防止除零和纯黑：α=0 时 GGX 会炸

		// NdotV：法线·视线，只算一次（所有光源共用）
		float NdotV = std::max(N.dot(V), 0.0f);

		// F0：非金属 0.04，金属用 albedo（金属反射自己的颜色）
		// 用 metallic 线性插值，统一处理金属/非金属/混合材质
		Vec3 F0 = Vec3(0.04f, 0.04f, 0.04f);
		F0 = F0 * (1.0f - metallic) + albedo * metallic;

		// 实际生效的光源数（防止越界 MAX_LIGHTS）
		const int n = std::min(numLights, MAX_LIGHTS);

		// 1) 插值每个光源的切线空间方向和衰减
		Vec3 L[MAX_LIGHTS];
		float Atten[MAX_LIGHTS];
		for (int l = 0; l < n; ++l)
		{
			// L-线性插值，再归一化（插值后长度会变短）
			L[l] = (varyingLightDir[0][l] * (1 - u - v)
				+ varyingLightDir[1][l] * u
				+ varyingLightDir[2][l] * v).normalized();
			Atten[l] = varyingAtten[0][l] * (1 - u - v)
			         + varyingAtten[1][l] * u
			         + varyingAtten[2][l] * v;
		}

		// 1.5) 阴影：先算好每个光源的可见度。
		// 这一段含分支、循环和 BVH 遍历，没法塞进下面的 SIMD 循环，
		// 所以单独算完存进数组，再让 SIMD 循环直接读取相乘。
		float visibility[MAX_LIGHTS];
		for (int l = 0; l < n; ++l) visibility[l] = 1.0f;

		// 片元的世界坐标与几何法线：阴影与环境光都要用。
		// 注意法线朝向要用“世界空间”的视线判断，不能拿切线空间的 V 去点乘。
		const Vec3 P = varyingWorldPos[0] * (1 - u - v)
		             + varyingWorldPos[1] * u
		             + varyingWorldPos[2] * v;
		const Vec3 toEye = cameraPos - P;
		Vec3 geoN = (varyingWorldPos[1] - varyingWorldPos[0])
			.cross(varyingWorldPos[2] - varyingWorldPos[0]).normalized();
		if (geoN.dot(toEye) < 0.0f) geoN = geoN * -1.0f;

		if (shadowEnabled && shadowScene && !shadowScene->objects.empty())
		{
			const int limit = std::min(n, shadowMaxLights);
			for (int l = 0; l < limit; ++l)
			{
				// 背对光源的片元本来就不受这个光源照亮，不值得为它发一条射线
				if (N.dot(L[l]) <= 0.0f) continue;
				visibility[l] = ShadowVisibility(P, geoN, l);
			}
		}

		// 2) SIMD 循环：迭代互不依赖，结果写数组
		// 关键点：所有中间量都写成按 l 索引的数组，而不是累加进一个标量
		// 这样每个 l 的迭代只写自己的槽位，编译器才能安全向量化
		Vec3  F[MAX_LIGHTS];
		float Dv[MAX_LIGHTS];
		float Gv[MAX_LIGHTS];
		float NdotL[MAX_LIGHTS];
		float invDenom[MAX_LIGHTS];
		Vec3  specular[MAX_LIGHTS];
		Vec3  kD[MAX_LIGHTS];
		Vec3  radiance[MAX_LIGHTS];

#pragma omp simd
		for (int l = 0; l < n; ++l)
		{
			// 半程向量：L 和 V 的角平分线，微面法线朝向它才能把光从 L 弹到 V
			Vec3 H = (L[l] + V).normalized();

			// 法线·光照方向 / 法线·半程向量，都 clamp 到非负
			NdotL[l] = std::max(0.0f, N.dot(L[l]));
			float NdotH = std::max(0.0f, N.dot(H));

			// Cook-Torrance 三件套：F 是入射角余弦 = H·V（微面法线近似 H）
			F[l] = FresnelSchlick(std::max(H.dot(V), 0.0f), F0);
			Dv[l] = DistributionGGX(NdotH, roughness);
			Gv[l] = GeometrySmith(NdotV, NdotL[l], roughness);

				// 除法改倒数乘法，给编译器 rcp 机会
				// 分母是几何归一化项，max 防掠射角除零

				// 镜面：F·D·G / (4·NdotV·NdotL)；
				invDenom[l] = 1.0f / std::max(4.0f * NdotV * NdotL[l], 0.001f);
				specular[l] = F[l] * (Dv[l] * Gv[l]) * invDenom[l];

				// 能量守恒：被镜面反射掉的 F 不能再做漫反射；(1-metallic) 让金属没有漫反射
				kD[l] = (Vec3(1, 1, 1) - F[l]) * (1.0f - metallic);


				// BRDF × NdotL × 光源颜色：diffuse 是 kD*albedo/π（/π 保证半球积分守恒），
				// 加 specular 后乘余弦定律 NdotL，再乘光色
				//(diffuse+specular) 是 BRDF；×NdotL 是余弦定律（斜射变暗）；×lightColor 是光源颜色
				radiance[l] = (kD[l] * albedo / PI + specular[l]) * NdotL[l] * lights[l].color * Atten[l] * visibility[l];
		}

		// 3) 求和单独做：累加不放进 SIMD 循环
		// 归约是迭代间依赖（Lo 被反复读写），放进去会破坏向量化前提，
		// 所以单独拆出来，让上面的循环保持"纯写数组"的形态
		Vec3 Lo(0, 0, 0);
		for (int l = 0; l < n; ++l)
			Lo = Lo + radiance[l];

		// 环境光 + AO：AO 只衰减环境光，不影响直接光
		Vec3 color = Lo + albedo * ambientStrength * ao;

		// 4) 程序化环境光：一块“天空 + 地面”的半球光，替代原来那点常数环境光。
		//    漫反射按法线方向取环境色，镜面按反射方向取；粗糙度越大越接近平均值。
		//    环境里带太阳，所以金属即使没有直射光也能反射出天光，不会发黑。
		if (enableEnv)
		{
			const Vec3 Vw = toEye.normalized();
			const float NdotVw = std::max(geoN.dot(Vw), 0.0f);
			const Vec3 Fenv = FresnelSchlick(NdotVw, F0);

			const Vec3 kDenv = (Vec3(1, 1, 1) - Fenv) * (1.0f - metallic);
			const Vec3 diffuseEnv = albedo * env.Sample(geoN) * kDenv * ao;

			const Vec3 R = Environment::Reflect(Vw * -1.0f, geoN);
			Vec3 specEnv = env.Sample(R);
			// 近似“预过滤”：把镜面反射往环境平均值拉，粗糙表面不会照出锐利天空
			specEnv = specEnv + (env.Average() - specEnv) * (roughness * roughness);
			const Vec3 specularEnv = specEnv * Fenv;

			color = color + diffuseEnv + specularEnv;
		}

		// 输出：曝光 → 色调映射（可选）→ Gamma 编码（可选）
		return EncodeOutput(color, enableTonemap, exposure, enableGamma);
	}


};
