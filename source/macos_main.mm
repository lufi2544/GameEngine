
/** This is the main entry point to the engine on macOS. The same as win32_main.cpp: only the system's headers go first. */

#include "macos_includes.h" // before the engine: mayorana.h defines words these headers use

#include "includes.h"


void InitGlobals()
{
	// Init globals
	g_engine = (engine_t*)push_size(&g_memory.permanent, sizeof(engine_t));
	g_engine->is_running = true;
	g_engine->view.b_debug_grid = false;
}

void InitFramework()
{
	mayorana_init();

	InitGlobals();
}

int main(int arg_num, char** args)
{
	// What Cocoa hands out "autoreleased" outside the frames' own pools (the window, the first events) is let go here.
	@autoreleasepool
	{
		InitFramework();
		if(!CommandLineInit(arg_num, args))
		{
			return EngineExitCode_BadCommandLine;
		}
		LogOpenFile(CommandLineGet("log"));
#if WITH_EDITOR
		if(CommandLineHas("tool"))
		{
			return EditorAsToolRun(g_engine);
		}
#endif
		return EngineRun(g_engine);
	}
}
