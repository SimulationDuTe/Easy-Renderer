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
	bool StartUp(int w, int h)
	{
		return renderer.StartUp(w, h);
	}

	void Render(Scene& scene, int w, int h, const SDL_PixelFormatDetails* fmt)
	{
		renderer.BeginFrame(scene.camera, scene.lights, w, h);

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
};