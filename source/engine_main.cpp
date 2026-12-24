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

/** Finds out whether this is the cooked game, first of all: it is if its pack is there. Then what it reads comes from the pack, and what it
 * writes goes to the user's folder, under its own name (the game's own folder may be read only).
 * False if it cannot start: its pack is broken, or there is neither a pack nor data/. A broken pack never falls back to data/. */
internal_f b32
EngineMainFindPack()
{
	// No pack, but the folders: the game while it is made.
	if(!PlatformFileExists((char*)PLATFORM_PACK_FILE) && PlatformFileExists(AssetsDir()))
	{
		return true;
	}

	// The user's folder also when the pack turns out to be broken: the log that says it has to be written somewhere.
	char user_dir[PLATFORM_MAX_PATH];
	char game_dir[PLATFORM_MAX_PATH];
	if(PlatformUserDir(user_dir, sizeof(user_dir)) && PathsJoin(game_dir, sizeof(game_dir), user_dir, PathsExecutableName()))
	{
		PathsSetUserDir(game_dir);
	}
	return ContentOpenPack((char*)PLATFORM_PACK_FILE);
}

/** The game that was given ended badly and there is no console: said in a message, with where the log is. Not when it runs by itself (the
 * tests). */
internal_f void
EngineMainShowError(int exit_code)
{
	if((exit_code != EngineExitCode_Ok) && !cstr_compare(CommandLineGet("window"), (char*)"minimized"))
	{
		char text[PLATFORM_MAX_PATH + 128];
		text_format(text, sizeof(text), "The game could not start (error %d).\n\nWhat happened is in:\n%s", exit_code, CommandLineGet("log"));
		PlatformShowMessage(PathsExecutableName(), text);
	}
}

/** What main returns: the engine's exit code (enum_engine_exit_code). */
global_f int
EngineMain(int arg_num, char **args)
{
	InitFramework();
	PathsInit(); // the working folder is bin/, wherever it was opened from: every relative path starts there (paths.h)
	b32 b_content = WITH_EDITOR || EngineMainFindPack(); // before the command line: where the log goes. The editor works with data/
	if(!CommandLineInit(arg_num, args))
	{
		return EngineExitCode_BadCommandLine;
	}
	LogOpenFile(CommandLineGet("log"));
	if(!b_content)
	{
		EngineMainShowError(EngineExitCode_PackFailed);
		return EngineExitCode_PackFailed;
	}
	g_engine->config = ConfigBoot(&g_memory.permanent, CommandLineGet("config")); // before any memory of the engine: it says how big it is (config.h)
#if WITH_EDITOR
	if(CommandLineHas("cook"))
	{
		return CookMain(g_engine, CommandLineGet("cook"));
	}
	if(CommandLineHas("tool"))
	{
		return EditorAsToolRun(g_engine);
	}
#endif
	int exit_code = (int)EngineRun(g_engine);
	if(ContentIsCooked())
	{
		EngineMainShowError(exit_code);
	}
	return exit_code;
}
