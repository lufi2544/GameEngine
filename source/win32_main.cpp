
/** This is the main entry point to the engine on Windows.  */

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

#include "win32_crt.cpp"
