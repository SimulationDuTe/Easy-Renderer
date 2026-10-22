// 打印两阶段并行交换区的实际尺寸，用于论文 6.3.2 节的内存流量估算。
// FaceOutput 的定义与 include/EasyRenderer.h 完全一致（此处独立复现以便单独编译）。
//
// 注意：从「复用中间场地 + 光照数据按实际灯数存放」这次优化之后，FaceOutput
// 不再内联 lightDir/atten（它们搬到了按灯数步长的共享场地），结构体从 456 字节
// 降到 168 字节。这里同时打印几何部分和每个面的光照部分，方便算总流量。
#include <cstdio>
#include <cstddef>

struct Vec3 { float x, y, z, w; Vec3(float a = 0, float b = 0, float c = 0, float d = 1) : x(a), y(b), z(c), w(d) {} };

static const int MAX_LIGHTS = 4;
static const int FLOATS_PER_FACE_LIGHT = 12;   // 3 顶点 × 方向 xyz(9) + 3 个衰减

struct FaceOutput
{
	bool  visible = false;
	int   numLights = 0;
	float mipLevel = 0.0f;
	Vec3  clip[3];
	float invW[3];
	float uv[3][2];
	float viewDir[3][3];
	float worldPos[3][3];
};

int main()
{
	const size_t sz = sizeof(FaceOutput);
	printf("sizeof(Vec3)       = %zu 字节\n", sizeof(Vec3));
	printf("sizeof(FaceOutput) = %zu 字节（几何部分，不含光照场地）\n", sz);

	for (int lights = 1; lights <= MAX_LIGHTS; ++lights)
	{
		const size_t perFace = sz + (size_t)lights * FLOATS_PER_FACE_LIGHT * sizeof(float);
		printf("  %d 盏灯：每面合计 %3zu 字节\n", lights, perFace);
	}

	// 三角形数与 scenes/sceneN.txt 实际加载的一致（由 OBJ 的 f 行统计）
	const int s4Tris = 47190, s5Tris = 421965;
	printf("\n场景 4（%d 个三角形），3 盏灯（默认配置）：中间数组 = %.1f MB\n",
		s4Tris, s4Tris * (double)(sz + 3 * FLOATS_PER_FACE_LIGHT * sizeof(float)) / 1048576.0);
	printf("场景 5（%d 个三角形），3 盏灯（默认配置）：中间数组 = %.1f MB\n",
		s5Tris, s5Tris * (double)(sz + 3 * FLOATS_PER_FACE_LIGHT * sizeof(float)) / 1048576.0);
	printf("\n优化前（内联固定 4 盏灯的 lightDir/atten）每面 456 字节：\n");
	printf("  场景 4 = %.1f MB，场景 5 = %.1f MB\n",
		s4Tris * 456.0 / 1048576.0, s5Tris * 456.0 / 1048576.0);
	printf("  32 线程时场景 4 每帧读取中间数组 = %.2f GB\n", 32.0 * s4Tris * 456 / 1073741824.0);
	return 0;
}
