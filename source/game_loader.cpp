/* date = December 18th 2026 */

internal_f GAME_INIT(GameInitStub)
{
}

internal_f GAME_UPDATE(GameUpdateStub)
{
}

internal_f GAME_SHUTDOWN(GameShutdownStub)
{
}

struct game_function_desc_t
{
	enum_game_function function;
	char *name; // exported by game.dll
	void *stub;
};

static const game_function_desc_t k_game_functions[] =
{
	{ GameFunction_Init,     "GameInit",     (void*)GameInitStub     },
	{ GameFunction_Update,   "GameUpdate",   (void*)GameUpdateStub   },
	{ GameFunction_Shutdown, "GameShutdown", (void*)GameShutdownStub },
};
static_assert((ArrayCount(k_game_functions)) == GameFunction_Num, "Every game function has its row");

internal_f void
GameLoaderUseStubs(game_loader_t *loader)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_game_functions);
		++idx)
	{
		loader->functions[k_game_functions[idx].function] = k_game_functions[idx].stub;
	}
}

global_f void
GameLoaderInit(game_loader_t *loader, arena_t *memory)
{
	*loader = {};
	GameLoaderUseStubs(loader);

	u64 available = memory->size - memory->used;
	if(available > GAME_TRANSIENT_SIZE)
	{
		loader->memory.transient = push_arena(memory, GAME_TRANSIENT_SIZE);
		// The rest, all of it: push_size and not push_arena, which never gives the last byte (it asks for used + size < size).
		u64 permanent_size = memory->size - memory->used;
		loader->memory.permanent.data = (u8*)push_size(memory, permanent_size);
		loader->memory.permanent.size = permanent_size;
	}
	else
	{
		LOG(LogGameLoader, Error, "The game's sandbox has %llu bytes: it needs more than %u", available,
		    (u32)GAME_TRANSIENT_SIZE);
	}

	engine_api_t *api = &loader->api;
	api->version = GAME_API_VERSION;
	api->LogIsEnabled = LogIsEnabled;
	api->LogWrite = LogWrite;
}

global_f void
GameLoaderUnload(game_loader_t *loader)
{
	if(loader->library)
	{
		PlatformLibraryUnload(loader->library);
		loader->library = 0;
	}
	GameLoaderUseStubs(loader);
}

global_f b32
GameLoaderIsLoaded(game_loader_t *loader)
{
	return loader->library != 0;
}

global_f b32
GameLoaderLoad(game_loader_t *loader, char *path)
{
	GameLoaderUnload(loader);
	loader->path[0] = 0;

	u32 length = cstr_size(path);
	if(length >= GAME_PATH_MAX)
	{
		LOG(LogGameLoader, Error, "The game's path is longer than %u: %s", GAME_PATH_MAX - 1, path);
		return false;
	}
	bytes_copy(loader->path, path, length + 1);

	if(!loader->memory.permanent.data)
	{
		LOG(LogGameLoader, Error, "%s is not loaded: the game has no memory (GameLoaderInit)", path);
		return false;
	}

	platform_library_t *library = PlatformLibraryLoad(path);
	if(!library)
	{
		LOG(LogGameLoader, Error, "%s could not be loaded: it is not there or it is not a DLL (build.bat dll)", path);
		return false;
	}

	game_api_version_t *api_version = (game_api_version_t*)PlatformLibraryFunction(library, (char*)"GameApiVersion");
	if(!api_version)
	{
		LOG(LogGameLoader, Error, "%s exports no GameApiVersion: it is not a game", path);
		PlatformLibraryUnload(library);
		return false;
	}
	u32 version = api_version();
	if(version != GAME_API_VERSION)
	{
		LOG(LogGameLoader, Error, "%s was built for game API %u and the engine has %u: build both again", path, version,
		    (u32)GAME_API_VERSION);
		PlatformLibraryUnload(library);
		return false;
	}

	// All or nothing: a DLL without one of them stays out.
	void *functions[GameFunction_Num];
	for(u32 idx = 0;
		idx < ArrayCount(k_game_functions);
		++idx)
	{
		void *function = PlatformLibraryFunction(library, k_game_functions[idx].name);
		if(!function)
		{
			LOG(LogGameLoader, Error, "%s exports no %s", path, k_game_functions[idx].name);
			PlatformLibraryUnload(library);
			return false;
		}
		functions[k_game_functions[idx].function] = function;
	}

	loader->library = library;
	bytes_copy(loader->functions, functions, sizeof(functions));
	LOG(LogGameLoader, Log, "%s loaded", path);
	return true;
}

global_f void
GameLoaderGameInit(game_loader_t *loader)
{
	((game_init_t*)loader->functions[GameFunction_Init])(&loader->memory, &loader->api);
}

global_f void
GameLoaderGameUpdate(game_loader_t *loader, input_t *input, f32 dt)
{
	((game_update_t*)loader->functions[GameFunction_Update])(&loader->memory, &loader->api, input, dt);
}

global_f void
GameLoaderGameShutdown(game_loader_t *loader)
{
	((game_shutdown_t*)loader->functions[GameFunction_Shutdown])(&loader->memory, &loader->api);
}
