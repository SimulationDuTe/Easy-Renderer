#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>

#include "Engine.h"

// AssetArchive 会引入 windows.h，放在项目头文件之后，避免 Win32 宏污染
#include "AssetArchive.h"

//程序入口：先准备资源工作目录，再创建 Engine 并启动，所有具体逻辑都在各子系统中
int main(int argc, char* argv[])
{
	// 单文件 exe：首次运行把内嵌资源释放到用户目录，并把工作目录切过去。
	// 之后每次启动命中缓存戳，直接复用。
	if (!AssetArchive::EnsureAssets())
	{
		std::string text = "资源释放失败，具体原因：\n\n";
		text += AssetArchive::LastError();
		text += "\n完整信息也写到了 exe 同目录的 EasyRenderer.log。";
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "EasyRenderer", text.c_str(), nullptr);
		return 1;
	}

	Engine engine;
	if (!engine.StartUp(1200,720))
	{
		// 已经是窗口子系统，没有控制台可打印，错误只能走消息框
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "EasyRenderer",
			"引擎初始化失败：请确认资源文件完整，或显卡驱动可用。", nullptr);
		return 1;
	}

	engine.Run();
	return 0;
}