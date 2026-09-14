#pragma once

#include <vector>
#include <string>

#include "Vec3.h"
#include "../vendored/stb_image/stb_image.h"

class texture
{
public:
	texture() = default;
	texture(const std::string& path) { Load(path); }
	
	//加载模型
	bool Load(const std::string& path)
	{
		stbi_set_flip_vertically_on_load(true);
		int w, h, ch;
		unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
		if (!data)
		{
			printf("Failed to load texture: %s\n", path.c_str());
			width = height = 0;
			pixels.clear();
			return false;
		}
		width = w; height = h;
		pixels.assign(data, data + w * h * 4);
		stbi_image_free(data);
		return true;
	}
	
	//采样 U,V->[0,1]，双线性过滤，返回颜色 (0-255)
	Vec3 sample(float u, float v) const
	{
		//纹理加载失败时兜底，防止对 0 取模崩溃
		if (width == 0 || height == 0) return Vec3(255, 0, 255);

		//环绕模式处理UV坐标
		//把 u, v 映射到 [0, 1)。
		//先取“不大于原数的最大整数”，然后用原数减去
		u = u - floorf(u);
		v = v - floorf(v);

		//连续的浮点坐标
		//fx -> [0, width)，fy -> [0, height)
		float fx = u * width;
		float fy = v * height;

		//左上角纹素整数坐标 + 小数部分（偏移）
		int x0 = (int)fx;
		int y0 = (int)fy;
		float tx = fx - x0;//[0,1)
		float ty = fy - y0;

		//右下角纹素整数坐标
		//取模：现无缝环绕，避免越界，如 x0+1 = width 时回到 0
		int x1 = (x0 + 1) % width;
		int y1 = (y0 + 1) % height;

		//取纹素颜色
		Vec3 c00 = Coloring(x0, y0);//左上角
		Vec3 c10 = Coloring(x1, y0);//右上角
		Vec3 c01 = Coloring(x0, y1);//左下角
		Vec3 c11 = Coloring(x1, y1);//右下角

		//先横向两次插值，再纵向一次
		/*	= c00 + tx * (c10 - c00);
			= c00 + tx * c10 - tx * c00;
			= c00 * (1.0f - tx) + c10 * tx;*/
		Vec3 top = c00 * (1.0f - tx) + c10 * tx;
		Vec3 bottom = c01 * (1.0f - tx) + c11 * tx;
		
		//最后再纵向插值
		return top * (1.0f - ty) + bottom * ty;
	}

	//辅助函数，取第 (x, y) 个纹素的颜色
	Vec3 Coloring(int x, int y) const
	{
		int idx = (y * width + x) * 4;//y*width是跳过前面 y 整行（每行 width 个像素），x当前行第 x 个像素,4是字节偏移
		return Vec3(pixels[idx], pixels[idx + 1], pixels[idx + 2]);
	}

private:

	int width = 0, height = 0;
	std::vector<unsigned char> pixels;
};


