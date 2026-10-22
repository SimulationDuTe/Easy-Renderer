#pragma once

#include <algorithm>
#include <cmath>

#include "Matrix4.h"
#include "Vec3.h"

// 环绕/自由双模式相机。
// 环绕模式：位置 = target + forward * distance
// 自由模式：位置 = 独立 position，WASD 移动，右键旋转朝向
class Camera
{
public:
    // 切换环绕 ↔ 自由。进入自由模式时从当前环绕位置出发
    void ToggleFreeMode()
    {
        // 从环绕切到自由：把当前位置固定下来，作为自由模式的起点
        if (!freeMode)
            position = OrbitPosition();
        freeMode = !freeMode;
    }

    // 是否处于自由模式
    bool IsFreeMode() const { return freeMode; }

    // 旋转视角（两种模式都有效）
    void Orbit(float deltaYaw, float deltaPitch)
    {
        yaw += deltaYaw;
        pitch += deltaPitch;
        // 限制俯仰角，防止相机翻转（±90° 时 lookAt 会退化）
        pitch = std::max(-1.5f, std::min(1.5f, pitch));
    }

    // 缩放距离（环绕模式有效）
    void Zoom(float factor)
    {
        distance *= factor;
        // 限制距离范围：太近穿模，太远看不清
        distance = std::max(0.5f, std::min(50.0f, distance));
    }

	// 调整 FOV（视场角）
	void AddFov(float delta) { fov = std::max(10.0f, std::min(120.0f, fov + delta)); }
	void SetFov(float f) { fov = std::max(10.0f, std::min(120.0f, f)); }   // ImGui 滑条直接设值
	float GetFov() const { return fov; }

    // 自由模式移动：前/右/上（单位向量方向）
    void Move(float forwardAmount, float rightAmount, float upAmount)
    {
        if (!freeMode) return;   // 环绕模式不支持自由移动
        // 沿前、右、上三个方向叠加位移
        position = position + GetForward() * forwardAmount
            + GetRight() * rightAmount
            + Vec3(0, 1, 0) * upAmount;
    }

    // 前方向（由 yaw/pitch 决定）
    Vec3 GetForward() const
    {
        // 球坐标 → 笛卡尔坐标
        float cosPitch = std::cosf(pitch); float sinPitch = std::sinf(pitch);
        float cosYaw = std::cosf(yaw); float sinYaw = std::sinf(yaw);
        //x：水平方向的左右分量
        //y: 垂直方向的上下分量
        //z:水平方向的前后分量
        //+target:从目标点出发，沿该方向走 distance，到达相机位置
        //* distance：把单位向量放大到相机距离
        return Vec3(cosPitch * sinYaw, sinPitch, cosYaw * cosPitch);    
    }

    // 右方向（世界上方向 × 前方向）
    Vec3 GetRight() const
    {
        return GetForward().cross(Vec3(0, 1, 0)).normalized();
    }

    // 相机位置：自由模式用 position，环绕模式用 target + forward * distance
    Vec3 GetPosition() const
    {
        return freeMode ? position : OrbitPosition();

    }

    // 视图矩阵
    Matrix4 GetViewMatrix() const
    {
        // 自由模式：看向"当前位置 + 前方向"
        // 环绕模式：看向 target
        Vec3 lookTarget = freeMode ? position + GetForward() : target;
        return Matrix4::LookAt(GetPosition(), lookTarget, Vec3(0, 1, 0));
    }

    // —— 场景配置（sceneN.txt 的 camera 行）用的设置接口 ——
    // 角度单位是弧度，由 Scene 解析时从“度”转换过来。
    void SetOrbit(const Vec3& t, float dist, float yawRad, float pitchRad, float fovDeg)
    {
        target = t;
        distance = std::max(0.5f, std::min(50.0f, dist));
        yaw = yawRad;
        pitch = std::max(-1.5f, std::min(1.5f, pitchRad));
        fov = std::max(10.0f, std::min(120.0f, fovDeg));
    }

    // 进入自由模式并给定位姿（裁剪等功能测试时也用它把相机放进模型内部）
    void SetFreePose(const Vec3& pos, float yawRad, float pitchRad)
    {
        freeMode = true;
        position = pos;
        yaw = yawRad;
        pitch = std::max(-1.5f, std::min(1.5f, pitchRad));
    }

    Vec3 GetTarget() const { return target; }
    float GetDistance() const { return distance; }
    float GetYaw() const { return yaw; }
    float GetPitch() const { return pitch; }

private:
    // 环绕模式的相机位置：目标点 + 前方向 × 距离
    Vec3 OrbitPosition() const
    {
        return target - GetForward() * distance;
    }

    bool freeMode = false;              // 是否自由模式
    Vec3 target = Vec3(0, 0, 0);        // 环绕模式看向的目标点
    Vec3 position = Vec3(0, 0, 5);      // 自由模式的相机位置
    float yaw = 0.0f;                   // 水平角
    float pitch = 0.0f;                 // 俯仰角
    float distance = 5.0f;              // 环绕模式到目标的距离
    float fov = 60.0f;                  // 视场角
};