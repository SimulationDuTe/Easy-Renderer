#pragma once

#include <cmath>

#include "Vec3.h"
#include "Matrix4.h"

struct BaseLight
{
	 Vec3 position = Vec3(0, 0, 1);   // 光的方向（注意：不是位置，是方向向量）
    Vec3 color = Vec3(1, 1, 1);      // 光颜色，0~1
    char type = 'f';                 // 光照类型：f=固定，o=环绕，c=变色
    float radius = 2.0f;             // 'o' 环绕模式的旋转半径
    float angularSpeed = 0.02f;      // 每帧弧度（教学简化，未按时间归一化）
    unsigned int frame = 0;          // 帧计数器，'o'/'c' 用它算角度

    //每帧根据样式计算变化
	void UpDate()
	{
        frame++;

        float angle = (float)frame * angularSpeed; //当前角度

        switch (type)
        {
        case 'o'://x，y绕z轴转
            position.x = std::sin(angle) * radius;
            position.y = std::cos(angle) * radius;
            position.z = -0.5f;//偏到相机一侧（-z），保证正面可见
            break;
        case 'c':// 颜色循环：RGB 三通道用不同频率的正弦波
            color.x = (std::sin(angle) + 1.0f) * 0.5f;
            color.y = (std::sin(angle * 0.7f) + 1.0f) * 0.5f;
            color.z = (std::sin(angle * 1.3f) + 1.0f) * 0.5f;
            break;
        case 'f':
        default:
            break;
        }

	}

    Vec3 Direction() const { return position.normalized(); }
};
