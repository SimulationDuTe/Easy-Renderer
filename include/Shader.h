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
// 再用贴图法线做 Blinn-Phong。参考项目 TextureMapShader 的简化版。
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