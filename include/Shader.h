#pragma once

#include "Vec3.h"
#include "Matrix4.h"
#include "texture.h"
#include "Gamma.h"

#include <algorithm>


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
	Matrix4 viewProj;
	texture* albedoT = nullptr;
	texture* normalT = nullptr;
	texture* roughT = nullptr;
	texture* metalT = nullptr;
	texture* aoT = nullptr;

	Vec3 lightDir, cameraPos;
	Vec3 lightColor = Vec3(1, 1, 1);
	float ambientStrength = 0.02f;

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

	Vec3 Fragment(float u, float v) override
	{
		// u,v 是重心坐标；三个顶点数据按 (1-u-v),u,v 加权平均到当前像素
		Vec3 uv = varyingUV[0] * (1 - u - v) + varyingUV[1] * u + varyingUV[2] * v;
		// L/V 线性插值后长度会变短，必须重新归一化
		Vec3 L = (varyingLightDir[0] * (1 - u - v) + varyingLightDir[1] * u + varyingLightDir[2] * v).normalized();
		Vec3 V = (varyingViewDir[0] * (1 - u - v) + varyingViewDir[1] * u + varyingViewDir[2] * v).normalized();
	
		//albedo：颜色贴图 → sRGB 解码 → 0~1 线性
		//贴图是 sRGB 编码的，必须解码到线性空间才能参与光照
		//默认白色 = 最中性，不改变光照颜色；-> 因为 albedoT 是指针
		Vec3 albedoSrgb = albedoT ? albedoT->sample(uv.x, uv.y) : Vec3(255, 255, 255);
		//解码
		Vec3 albedo = Vec3(SrgbToLinear(albedoSrgb.x), SrgbToLinear(albedoSrgb.y), SrgbToLinear(albedoSrgb.z)) / 255.0f;

		// 法线贴图：方向，不解码
		// 默认 (128,128,255) 解码后 = (0,0,1)，即"朝外"，是没法线贴图时的正确默认
		Vec3 n = normalT ? normalT->sample(uv.x, uv.y) : Vec3(128, 128, 255); 
		// [0,255] → [-1,1]：除以 127.5（255 的一半）再减 1；归一化防 8bit 量化误差
		Vec3 N = Vec3(n.x / 127.5f - 1.0f, n.y / 127.5f - 1.0f, n.z / 127.5f - 1.0f).normalized();


		// 粗糙度/金属度：单通道数据，只取 r 分量；默认值分别是"中等粗糙"和"非金属"
		float roughness = roughT ? roughT->sample(uv.x, uv.y).x / 255.0f : 0.5f;
		float metallic = metalT ? metalT->sample(uv.x, uv.y).x / 255.0f : 0.0f;
		float ao = aoT ? aoT->sample(uv.x, uv.y).x / 255.0f : 1.0f;
		roughness = std::max(roughness, 0.05f);   // 防止除零和纯黑：α=0 时 GGX 会炸


		// 光照需要的几个夹角余弦；clamp 到 0：背面不参与光照，负值会让后续公式乱套
		float NdotV = std::max(0.0f, N.dot(V));
		float NdotL = std::max(0.0f, N.dot(L));
		Vec3 H = (L + V).normalized();   // 半程向量：L 和 V 的角平分线，微面法线朝向它才能把光从 L 弹到 V
		float NdotH = std::max(N.dot(H), 0.0f);


		// F0：非金属 0.04，金属用 albedo（金属反射自己的颜色）
		// 用 metallic 线性插值，统一处理金属/非金属/混合材质
		Vec3 F0 = Vec3(0.04f, 0.04f, 0.04f);
		F0 = F0 * (1.0f - metallic) + albedo * metallic;//线性插值
	
		// 三件套：F 是入射角余弦 = H·V（微面法线近似 H）
		Vec3 F = FresnelSchlick(std::max(H.dot(V), 0.0f), F0);
		float D = DistributionGGX(NdotH, roughness);
		float G = GeometrySmith(NdotV, NdotL, roughness);


		// Cook-Torrance 镜面项 + Lambert 漫反射项
		 // 镜面：F·D·G / (4·NdotV·NdotL)；分母是几何归一化项，max 防掠射角除零
		Vec3 specular = (F * (D * G)) / std::max(4.0f * NdotV * NdotL, 0.001f);
		// 能量守恒：被镜面反射掉的 F 不能再做漫反射；(1-metallic) 让金属没有漫反射
		Vec3 kD = (Vec3(1, 1, 1) - F) * (1.0f - metallic);
		// Lambert BRDF：除以 π 是为了半球积分能量守恒，不多不少
		Vec3 diffuse = kD * albedo / PI;
	
		// 直接光 + 简易环境光（以后 AO 乘在这里）
		// (diffuse+specular) 是 BRDF；×NdotL 是余弦定律（斜射变暗）；×lightColor 是光源颜色
		// + albedo*ambient 让背光面不死黑，模拟间接光
		Vec3 color = (diffuse + specular) * NdotL * lightColor
			+ albedo * ambientStrength * ao;// AO 只衰减环境光

		// 0~1 线性 → 0~255 sRGB
		// 光照全程在线性空间，最后编回 sRGB 才能正确显示（否则偏暗）
		return Vec3(LinearToSrgb(color.x * 255.0f),
					LinearToSrgb(color.y * 255.0f),
					LinearToSrgb(color.z * 255.0f));
	}

};
