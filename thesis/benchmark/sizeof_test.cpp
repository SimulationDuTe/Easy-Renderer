// 打印两阶段并行交换区的实际尺寸，用于论文 6.3.2 节的内存流量估算。
// FaceOutput 的定义与 include/EasyRenderer.h 完全一致（此处独立复现以便单独编译）。
#include <cstdio>
#include <cstddef>

struct Vec3 { float x, y, z, w; Vec3(float a = 0, float b = 0, float c = 0, float d = 1) : x(a), y(b), z(c), w(d) {} };

static const int MAX_LIGHTS = 4;

struct FaceOutput
{
	bool  visible = false;
	Vec3  clip[3];
	float invW[3];
	Vec3  uv[3];
	Vec3  lightDir[3][MAX_LIGHTS];
	float atten[3][MAX_LIGHTS];
	Vec3  viewDir[3];
	int   numLights = 0;
	float mipLevel = 0.0f;
};

int main()
{
	const size_t sz = sizeof(FaceOutput);
	printf("sizeof(Vec3)       = %zu 字节\n", sizeof(Vec3));
	printf("sizeof(FaceOutput) = %zu 字节\n", sz);
	printf("场景 4（84 059 个三角形）  中间数组 = %.1f MB\n", 84059.0 * sz / 1048576.0);
	printf("场景 5（421 965 个三角形） 中间数组 = %.1f MB\n", 421965.0 * sz / 1048576.0);
	printf("场景 4 用 32 线程时每帧读取中间数组 = %.2f GB\n", 32.0 * 84059 * sz / 1073741824.0);
	return 0;
}
