#include <SDL3/SDL_main.h>

#include "Engine.h"

//程序入口：只负责创建 Engine 并启动，所有具体逻辑都在各子系统中
int SDL_main(int argc, char* argv[])
{
	Engine engine;
	if (!engine.StartUp(1200,720))
	{
		printf("Engine could not initialize successfully. Shutting down.\n");
		return 1;
	}

	engine.Run();
	return 0;
}