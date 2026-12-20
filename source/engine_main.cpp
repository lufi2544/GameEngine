/* date = December 19th 2026 */

/* How the engine starts, the same on every platform. Each platform's main (win32_main.cpp, macos_main.mm) only adds what is
 * its own around it (macOS: Cocoa's autorelease pool; Windows: the release without the CRT) and calls EngineMain. A new step at
 * start goes here, never in one of them. */

internal_f void
InitGlobals()
{
	g_engine = (engine_t*)push_size(&g_memory.permanent, sizeof(engine_t));
	g_engine->is_running = true;
	g_engine->view.b_debug_grid = false;
}

internal_f void
InitFramework()
{
	mayorana_init();

	InitGlobals();
}

/** What main returns: the engine's exit code (enum_engine_exit_code). */
global_f int
EngineMain(int arg_num, char **args)
{
	InitFramework();
	PathsInit(); // the working folder is bin/, wherever it was opened from: every relative path starts there (paths.h)
	if(!CommandLineInit(arg_num, args))
	{
		return EngineExitCode_BadCommandLine;
	}
	LogOpenFile(CommandLineGet("log"));
	g_engine->config = ConfigBoot(&g_memory.permanent, CommandLineGet("config")); // before any memory of the engine: it says how big it is (config.h)
#if WITH_EDITOR
	if(CommandLineHas("tool"))
	{
		return EditorAsToolRun(g_engine);
	}
#endif
	return EngineRun(g_engine);
}
