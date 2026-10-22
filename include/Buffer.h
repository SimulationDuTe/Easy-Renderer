#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include <algorithm>
#include <stdexcept>

template<typename T>
class Buffer 
{
public:
	Buffer(int w, int h)
		:mWidth(w), mHeight(h)
	{
		mData.resize(w * h);
	}

	//读和写 (x, y) 处的元素（y 向下，左上角原点，匹配 SDL）
	T& operator()(int x, int y) {
		return mData[y * mWidth + x];
	}

	// 常量版本：只能读
	const T& operator()(int x, int y) const {
		return mData[y * mWidth + x];
	}


	//整体清成某个值
	void clear(const T& value)
	{
		std::fill(mData.begin(), mData.end(), value);
	}

	//获取宽度和高度
	int Width() const { return mWidth; }
	int Height() const { return mHeight; }

	//获取底层数据指针
	T* data() { return mData.data(); }

	// 常量版本：只读访问底层数据
	const T* data() const { return mData.data(); }

private:
	int mWidth = 0;
	int mHeight = 0;
	std::vector<T> mData;

};

//两种常用实例
using ColorBuffer = Buffer<uint32_t>;
using DepthBuffer = Buffer<float>;

// 多重采样缓冲（MSAA）：每个像素有 N 个子采样点，各自独立的颜色和深度平面。
//
// 为什么要分开存深度：只有每个子采样点都有自己的深度，边缘处"近的三角形只盖住
// 一部分子采样点"才能被正确保留下来，解析时才会真正出现平滑过渡。如果只存一个
// 每像素深度，MSAA 就退化成"要么整像素被覆盖、要么完全没有"。
//
// MSAA 便宜的地方在于：覆盖和深度测试按子采样点做（很便宜），
// 但片段着色器每个像素只跑一次（很贵），然后把结果写进所有通过测试的子采样点。
class MSAABuffer
{
public:
	static constexpr int kMaxSamples = 4;

	void Resize(int w, int h, int samples)
	{
		mWidth = w;
		mHeight = h;
		mSamples = (samples < 1) ? 1 : (samples > kMaxSamples ? kMaxSamples : samples);

		for (int i = 0; i < mSamples; ++i)
		{
			mColor[i] = std::make_unique<ColorBuffer>(w, h);
			mDepth[i] = std::make_unique<DepthBuffer>(w, h);
		}
	}

	int Width() const { return mWidth; }
	int Height() const { return mHeight; }
	int Samples() const { return mSamples; }

	ColorBuffer& Color(int i) { return *mColor[i]; }
	DepthBuffer& Depth(int i) { return *mDepth[i]; }

	void Clear(uint32_t color, float depth)
	{
		for (int i = 0; i < mSamples; ++i)
		{
			mColor[i]->clear(color);
			mDepth[i]->clear(depth);
		}
	}

	// 只清颜色 / 只清深度：天空背景需要逐像素填色，深度仍然一次性清掉
	void ClearColor(uint32_t color)
	{
		for (int i = 0; i < mSamples; ++i) mColor[i]->clear(color);
	}

	void ClearDepth(float depth)
	{
		for (int i = 0; i < mSamples; ++i) mDepth[i]->clear(depth);
	}

	// 解析（resolve）：把 N 个子采样点按通道平均成一张普通颜色缓冲。
	// 颜色是打包的 XRGB8888，按 8 位通道直接求和平均，比逐个解包快。
	// 档位只有 2 和 4，都是 2 的幂，所以用移位代替每像素 3 次整数除法。
	// 注意：这里是在伽马编码空间取平均（和 GPU 的 MSAA resolve 一样），
	// 严格说应该在线性空间平均再编码回去，对本项目的观感影响可以忽略。
	void Resolve(ColorBuffer& out) const
	{
		const uint32_t shift = (mSamples >= 4) ? 2u : 1u;

		for (int y = 0; y < mHeight; ++y)
		{
			for (int x = 0; x < mWidth; ++x)
			{
				uint32_t r = 0, g = 0, b = 0;
				for (int i = 0; i < mSamples; ++i)
				{
					const uint32_t p = (*mColor[i])(x, y);
					r += (p >> 16) & 0xFFu;
					g += (p >> 8) & 0xFFu;
					b += p & 0xFFu;
				}
				out(x, y) = 0xFF000000u | ((r >> shift) << 16) | ((g >> shift) << 8) | (b >> shift);
			}
		}
	}

private:
	int mWidth = 0;
	int mHeight = 0;
	int mSamples = 1;
	std::unique_ptr<ColorBuffer> mColor[kMaxSamples];
	std::unique_ptr<DepthBuffer> mDepth[kMaxSamples];
};
