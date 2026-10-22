#pragma once

#include <SDL3/SDL.h>

#include <vector>

#include "Scene.h"
#include "EasyRenderer.h"

// 高层渲染：每帧把可见模型排成队列，再交给 EasyRenderer 画。
// 对应参考项目 renderManager。

class RenderManager
{
public:
	bool StartUp(int w, int h, int samples = 4)
	{
		return renderer.StartUp(w, h, samples);
	}

	// 运行时切换 MSAA 档位（1 = 关闭）
	void SetSampleCount(int samples) { renderer.SetSampleCount(samples); }
	int SampleCount() const { return renderer.SampleCount(); }

	void Render(Scene& scene, int w, int h, const SDL_PixelFormatDetails* fmt)
	{
		renderer.BeginFrame(scene.camera, scene.lights, w, h);

		// 重建阴影求交场景。
		// BVH 建在模型空间（不受变换影响，加载时建一次就够），所以每帧只需要
		// 刷新「世界 → 模型」的逆矩阵 —— 模型自转、切场景都不用重建 BVH。
		// 注意要包括所有模型，不只是可见的：视野外的物体同样会投下阴影。
		shadowScene.objects.clear();
		shadowScene.objects.reserve(scene.models.size());
		for (const Model& model : scene.models)
		{
			ShadowObject so;
			so.bvh = &model.bvh;
			so.invModel = model.modelMatrix.InverseAffine();
			shadowScene.objects.push_back(so);
		}
		renderer.GetShader().shadowScene = &shadowScene;

		//构建渲染队列（视锥剔除）
		std::vector<const Model*> queue;
		for (auto& model : scene.models)
			if (renderer.IsVisible(model))
				queue.push_back(&model);

		//以此传给EasyRenderer绘制
		for (const Model* model : queue)
		{
			renderer.DrawModel(*model, w, h, fmt);
		}
	}

	ColorBuffer& GetFramebuffer() { return renderer.GetFramebuffer(); }

	// 暴露 shader，给 ImGui 面板改渲染开关用
	PBRShader& GetShader() { return renderer.GetShader(); }

private:
	EasyRenderer renderer;
	ShadowScene shadowScene;   // 只读共享给各光栅化线程，出函数前一直有效
};