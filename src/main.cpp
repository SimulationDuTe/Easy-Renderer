#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>

#include <cctype>
#include <filesystem>
#include <string>

#include "Engine.h"

// AssetArchive 会引入 windows.h，放在项目头文件之后，避免 Win32 宏污染
#include "AssetArchive.h"

namespace
{
	// 第一个参数是模型文件就当模型路径（方便出图、批量看模型）：
	//   EasyRenderer.exe models\chest.obj
	//   EasyRenderer.exe models\helmet.glb
	//
	// 注意：这里的 argv 已经是 UTF-8。SDL3 在 Windows 上是用 GetCommandLineW +
	// WideCharToMultiByte(CP_UTF8) 重新组出来的，不是 CRT 那套本地代码页的 argv，
	// 所以不能再按 ACP 转一次（转了中文路径反而会坏）。
	bool LooksLikeModel(const std::string& path)
	{
		const size_t dot = path.find_last_of('.');
		if (dot == std::string::npos || dot + 1 >= path.size()) return false;

		std::string ext = path.substr(dot + 1);
		for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

		return ext == "obj" || ext == "glb" || ext == "gltf";
	}
}

//程序入口：先准备资源工作目录，再创建 Engine 并启动，所有具体逻辑都在各子系统中
int main(int argc, char* argv[])
{
	// 相对路径必须在切工作目录之前定死，否则单文件运行时会跑到资源缓存目录里去找
	std::string startupModel;
	if (argc >= 2 && argv[1])
	{
		const std::string arg = argv[1];
		if (LooksLikeModel(arg))
		{
			std::error_code ec;
			const std::filesystem::path absolute = std::filesystem::absolute(PathUtil::FromUtf8(arg), ec);
			startupModel = ec ? arg : PathUtil::ToUtf8(absolute);
		}
	}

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
	if (!engine.StartUp(1200, 720, startupModel))
	{
		// 已经是窗口子系统，没有控制台可打印，错误只能走消息框
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "EasyRenderer",
			"引擎初始化失败：请确认资源文件完整，或显卡驱动可用。", nullptr);
		return 1;
	}

	engine.Run();
	return 0;
}
