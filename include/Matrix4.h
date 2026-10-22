#pragma once

#include <cmath>

#include "Vec3.h"

static constexpr float PI = 3.14159265358979323846f;

/*
给每个点添加第 4 个分量 w，通常设为 1，即 (x, y, z, 1)。然后用 4×4 矩阵的第 4 列存放平移量：
[1  0  0  dx]   [x]   [x + dx]
[0  1  0  dy] × [y] = [y + dy]
[0  0  1  dz]   [z]   [z + dz]
[0  0  0  1 ]   [1]   [1     ]
*/

struct Matrix4
{
	float matrix[4][4] = {}; // m[row][col]，默认全 0

	//单位矩阵(什么都不做的变换：I × v = v)
	//用于构建其他变换的起点（平移、旋转都从单位矩阵开始修改）。)
	static Matrix4 Identity()
	{
		Matrix4 r;
		for (int i = 0; i < 4; ++i)
			r.matrix[i][i] = 1.0f;
		return r;
	}

	//沿X轴旋转的变换矩阵
	/*
	[1    0     0    0]
    [0   cosθ  -sinθ  0]
	[0   sinθ   cosθ  0]
    [0    0     0    1]
	*/
	static Matrix4 RotationX(float angle)
	{
		Matrix4 r = Identity();
		float cosAngle = std::cos(angle);
		float sinAngle = std::sin(angle);
		r.matrix[1][1] =cosAngle, r.matrix[1][2] = -sinAngle;
		r.matrix[2][1] =sinAngle, r.matrix[2][2] = cosAngle;
		return r;
	}

	//沿Y轴旋转的变换矩阵
	/*
	[ cosθ  0  sinθ  0]
	[  0    1   0    0]
	[-sinθ  0  cosθ  0]
	[  0    0   0    1]
	*/
	static Matrix4 RotationY(float angle)
	{
		Matrix4 r = Identity();
		float cosAngle = std::cosf(angle);
		float sinAngle = std::sinf(angle);
		r.matrix[0][0] = cosAngle,r.matrix[0][2] = sinAngle;
		r.matrix[2][0] = -sinAngle, r.matrix[2][2] = cosAngle;
		return r;
	}

	//沿Z轴旋转的变换矩阵
	/*
	 [cosθ  -sinθ  0  0]
	 [sinθ   cosθ  0  0]
     [  0      0   1  0]
     [  0      0   0  1]
	*/
	static Matrix4 RotationZ(float angle)
	{
		Matrix4 r = Identity();
		float cosAngle = std::cosf(angle);
		float sinAngle = std::sinf(angle);
		r.matrix[0][0] = cosAngle, r.matrix[0][1] = -sinAngle;
		r.matrix[1][0] = sinAngle, r.matrix[1][1] = cosAngle;
		return r;
	}

	//平移矩阵
	/*
	[1  0  0  0]		[1  0  0  dx]
	[0  1  0  0]   ->   [0  1  0  dy]
	[0  0  1  0]		[0  0  1  dz]
	[0  0  0  1]		[0  0  0  1 ]
	第 4 列（索引 3）的前三个分量就是平移量 (dx, dy, dz)
	*/
	static Matrix4 Translation(float dx, float dy, float dz)
	{
		Matrix4 r = Identity();
		r.matrix[0][3] = dx;
		r.matrix[1][3] = dy;
		r.matrix[2][3] = dz;
		return r;
	}

	//缩放矩阵
	/*
	[sx  0   0   0]
	[ 0  sy  0   0]
	[ 0   0  sz  0]
	[ 0   0   0   1]
	*/
	static Matrix4 Scale(float sx, float sy, float sz)
	{
		Matrix4 r = Identity();
		r.matrix[0][0] = sx;
		r.matrix[1][1] = sy;
		r.matrix[2][2] = sz;
		return r;
	}


	//透视投影矩阵
	//参数：FOV,屏幕宽高比，近裁剪面，远裁剪面
	static Matrix4 perspective(float fovDeg, float aspect, float n, float f) {
		float t = 1.0f / tanf(fovDeg * 0.5f * (float)PI / 180.0f);  // 焦距
		Matrix4 r;
		r.matrix[0][0] = t / aspect;
		r.matrix[1][1] = t;
		r.matrix[2][2] = (f + n) / (f - n);// 透视投影矩阵的关键，z值映射到NDC的[-1,1],后视口变换 (z+1)*0.5 才到 [0,1],并且 z 越小越远
		r.matrix[2][3] = (2.0f * f * n) / (f - n);//适配方向z，无负号
		r.matrix[3][2] = -1.0f;   // ★ 关键：把 -z 塞进 w，透视除法的来源
		return r;
	}

	//矩阵 * 向量
	Vec3 operator*(const Vec3& v) const
	{
		return Vec3
		(
			matrix[0][0] * v.x + matrix[0][1] * v.y + matrix[0][2] * v.z + matrix[0][3] * v.w,
			matrix[1][0] * v.x + matrix[1][1] * v.y + matrix[1][2] * v.z + matrix[1][3] * v.w,
			matrix[2][0] * v.x + matrix[2][1] * v.y + matrix[2][2] * v.z + matrix[2][3] * v.w,
			matrix[3][0] * v.x + matrix[3][1] * v.y + matrix[3][2] * v.z + matrix[3][3] * v.w
		);
	}

	//矩阵 * 矩阵(先应用x,再用this)
	// 公式：r[i][j] = Σ(k=0→3) m[i][k] × o[k][j]
	//“右操作数先应用”：T × R：先旋转，再平移。
	//不满足交换律：A × B ≠ B × A
	//但满足结合律：(A × B) × C = A ×(B × C)
	Matrix4 operator*(const Matrix4& o) const
	{
		Matrix4 r;
		for (int i = 0; i < 4; i++) //遍历结果矩阵的行
			for (int j = 0; j < 4; j++) //遍历结果矩阵的列
				for (int k = 0; k < 4; k++)
					r.matrix[i][j] += matrix[i][k] * o.matrix[k][j];
		return r;
	}

	// 构造一个视图矩阵，把世界坐标系变换到相机坐标系
	//输入：
	// eye：相机在世界空间的位置
	// target：相机看向的点
	// up：世界上方向（通常是(0, 1, 0)）
	static Matrix4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& _up)
	{
		// forward：相机看向的方向
		Vec3 forward = (target - eye).normalized();
		//side:相机右方向
		////forward 和 up 是两个方向，它们张成一个平面（如果它们不平行）,这个平面包含视线方向，
		// 也包含世界上方向forward × up 垂直于这个平面但“右方向”不是凭空来的，它由右手定则决定。
		// 如果叉乘顺序反过来 up × forward，得到的就是左方向
		Vec3 side = forward.cross(_up).normalized();
		//up:相机上方向
		//同理
		Vec3 up = side.cross(forward).normalized();

		Matrix4 r;
		//旋转部分:
		//把世界的 s 方向对齐到相机 +x，u 对齐到 +y，-f 对齐到 +z。
		//为什么是 -f：相机看向 -z 方向，而 f 是相机看向的方向，所以相机空间的 +z 对应世界的 -f
		//平移部分：
		// 把相机位置 eye 移回到原点。
		//对应的矩阵就是相机坐标系的基向量组成的矩阵
		r.matrix[0][0] = side.x; r.matrix[0][1] = side.y; r.matrix[0][2] = side.z; r.matrix[0][3] = -side.dot(eye);
		r.matrix[1][0] = up.x; r.matrix[1][1] = up.y; r.matrix[1][2] = up.z; r.matrix[1][3] = -up.dot(eye);
		r.matrix[2][0] = -forward.x; r.matrix[2][1] = -forward.y; r.matrix[2][2] = -forward.z; r.matrix[2][3] = forward.dot(eye);
		r.matrix[3][3] = 1.0f;

		return r;
	}

	// —— 变换方向向量（法线、切线、光线方向等）——
	// 只应用旋转和缩放，忽略平移
	// 因为方向没有"位置"，平移对方向没有意义
	Vec3 TransFormDir(const Vec3& v) const
	{
		// 只用矩阵左上角 3×3 部分（旋转+缩放）
		// 不加第四列（平移）
		return Vec3(
			matrix[0][0] * v.x + matrix[0][1] * v.y + matrix[0][2] * v.z,
			matrix[1][0] * v.x + matrix[1][1] * v.y + matrix[1][2] * v.z,
			matrix[2][0] * v.x + matrix[2][1] * v.y + matrix[2][2] * v.z);
	}


	// —— 变换位置点（顶点坐标）——
	// 应用完整的变换：旋转 + 缩放 + 平移
	Vec3 TransformPoint(const Vec3& v) const
	{
		// 用完整 3×4 部分（旋转+缩放+平移）
		// 多加第四列：matrix[0][3]、matrix[1][3]、matrix[2][3] 是平移量
		return Vec3(
			matrix[0][0] * v.x + matrix[0][1] * v.y + matrix[0][2] * v.z + matrix[0][3],
			matrix[1][0] * v.x + matrix[1][1] * v.y + matrix[1][2] * v.z + matrix[1][3],
			matrix[2][0] * v.x + matrix[2][1] * v.y + matrix[2][2] * v.z + matrix[2][3]);
	}

	// —— 仿射逆矩阵 ——
	// 用于把射线从世界空间变换回模型空间（阴影求交用）。
	// 本项目所有变换都是"旋转 + 缩放 + 平移"，最后一行恒为 (0,0,0,1)，
	// 所以只需要对左上 3×3 求逆，平移部分取 -R⁻¹·t。
	Matrix4 InverseAffine() const
	{
		const float a = matrix[0][0], b = matrix[0][1], c = matrix[0][2];
		const float d = matrix[1][0], e = matrix[1][1], f = matrix[1][2];
		const float g = matrix[2][0], h = matrix[2][1], i = matrix[2][2];

		// 代数余子式
		const float c00 =  (e * i - f * h);
		const float c01 = -(d * i - f * g);
		const float c02 =  (d * h - e * g);

		const float det = a * c00 + b * c01 + c * c02;
		if (std::fabs(det) < 1e-20f) return Identity();   // 退化矩阵，返回单位阵兜底

		const float invDet = 1.0f / det;

		Matrix4 r;
		// 逆 = 伴随矩阵的转置 × 1/det
		r.matrix[0][0] = c00 * invDet;
		r.matrix[0][1] = -(b * i - c * h) * invDet;
		r.matrix[0][2] =  (b * f - c * e) * invDet;
		r.matrix[1][0] = c01 * invDet;
		r.matrix[1][1] =  (a * i - c * g) * invDet;
		r.matrix[1][2] = -(a * f - c * d) * invDet;
		r.matrix[2][0] = c02 * invDet;
		r.matrix[2][1] = -(a * h - b * g) * invDet;
		r.matrix[2][2] =  (a * e - b * d) * invDet;

		// 平移部分：-R⁻¹ · t
		const float tx = matrix[0][3], ty = matrix[1][3], tz = matrix[2][3];
		r.matrix[0][3] = -(r.matrix[0][0] * tx + r.matrix[0][1] * ty + r.matrix[0][2] * tz);
		r.matrix[1][3] = -(r.matrix[1][0] * tx + r.matrix[1][1] * ty + r.matrix[1][2] * tz);
		r.matrix[2][3] = -(r.matrix[2][0] * tx + r.matrix[2][1] * ty + r.matrix[2][2] * tz);
		r.matrix[3][3] = 1.0f;

		return r;
	}
};