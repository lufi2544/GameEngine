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
		// Only once unloaded: Windows does not let a DLL in use be deleted.
		PlatformDeleteFile(loader->loaded_path);
	}
	GameLoaderUseStubs(loader);
}

global_f b32
GameLoaderIsLoaded(game_loader_t *loader)
{
	return loader->library != 0;
}

/* Copies of other engines: game_<pid>.dll of one that is running is loaded, Windows does not let it go, and it stays;
 * the ones of an engine that crashed are deleted. */
internal_f void
GameLoaderDeleteOldCopies()
{
	SCRATCH_ARENA(&g_memory.transient);

	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, (char*)GAME_LOADED_FOLDER, &list))
	{
		return;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		if(list.entries[idx].b_directory)
		{
			continue;
		}
		char path[GAME_PATH_MAX];
		text_format(path, sizeof(path), (char*)"%s/%s", GAME_LOADED_FOLDER, list.entries[idx].name);
		PlatformDeleteFile(path);
	}
}

/* The DLL at loader->path, through its copy at loader->loaded_path, in place of the one there is. Its GameStateSize in
 * `out_state_size`. False (logged): the stubs. */
internal_f b32
GameLoaderLoadCopy(game_loader_t *loader, u32 *out_state_size)
{
	GameLoaderUnload(loader);
	char *path = loader->path;

	if(!loader->memory.permanent.data)
	{
		LOG(LogGameLoader, Error, "%s is not loaded: the game has no memory (GameLoaderInit)", path);
		return false;
	}

	if(!PlatformCopyFile(path, loader->loaded_path))
	{
		LOG(LogGameLoader, Error, "%s could not be copied to %s: it is not there (build.bat dll)", path,
		    loader->loaded_path);
		return false;
	}

	platform_library_t *library = PlatformLibraryLoad(loader->loaded_path);
	if(!library)
	{
		LOG(LogGameLoader, Error, "%s could not be loaded: it is not a DLL", path);
		PlatformDeleteFile(loader->loaded_path);
		return false;
	}

	game_api_version_t *api_version = (game_api_version_t*)PlatformLibraryFunction(library, (char*)"GameApiVersion");
	game_state_size_t *state_size = (game_state_size_t*)PlatformLibraryFunction(library, (char*)"GameStateSize");
	b32 b_ok = true;
	if(!api_version)
	{
		LOG(LogGameLoader, Error, "%s exports no GameApiVersion: it is not a game", path);
		b_ok = false;
	}
	else if(api_version() != GAME_API_VERSION)
	{
		LOG(LogGameLoader, Error, "%s was built for game API %u and the engine has %u: build both again", path,
		    api_version(), (u32)GAME_API_VERSION);
		b_ok = false;
	}
	else if(!state_size)
	{
		LOG(LogGameLoader, Error, "%s exports no GameStateSize", path);
		b_ok = false;
	}

	// All or nothing: a DLL without one of them stays out.
	void *functions[GameFunction_Num];
	for(u32 idx = 0;
		b_ok && idx < ArrayCount(k_game_functions);
		++idx)
	{
		void *function = PlatformLibraryFunction(library, k_game_functions[idx].name);
		if(!function)
		{
			LOG(LogGameLoader, Error, "%s exports no %s", path, k_game_functions[idx].name);
			b_ok = false;
		}
		functions[k_game_functions[idx].function] = function;
	}

	if(!b_ok)
	{
		PlatformLibraryUnload(library);
		PlatformDeleteFile(loader->loaded_path);
		return false;
	}

	loader->library = library;
	bytes_copy(loader->functions, functions, sizeof(functions));
	*out_state_size = state_size();
	return true;
}

global_f b32
GameLoaderLoad(game_loader_t *loader, char *path)
{
	GameLoaderUnload(loader);
	loader->path[0] = 0;
	loader->write_time = 0;

	u32 length = cstr_size(path);
	if(length >= GAME_PATH_MAX - 5) // ".lock"
	{
		LOG(LogGameLoader, Error, "The game's path is longer than %u: %s", GAME_PATH_MAX - 6, path);
		return false;
	}
	bytes_copy(loader->path, path, length + 1);
	text_format(loader->lock_path, sizeof(loader->lock_path), (char*)"%s.lock", path);
	text_format(loader->loaded_path, sizeof(loader->loaded_path), (char*)"%s/game_%u.dll", GAME_LOADED_FOLDER,
	            PlatformProcessId());

	PlatformCreateDirectory(GAME_LOADED_FOLDER);
	GameLoaderDeleteOldCopies();

	// The date before the copy: a build that ends in between is seen as new, and loaded again next frame.
	PlatformFileWriteTime(path, &loader->write_time);
	if(!GameLoaderLoadCopy(loader, &loader->state_size))
	{
		return false;
	}
	LOG(LogGameLoader, Log, "%s loaded", path);
	return true;
}

global_f void
GameLoaderHotReload(game_loader_t *loader)
{
	if(!loader->path[0])
	{
		return;
	}

	u64 write_time = 0;
	if(!PlatformFileWriteTime(loader->path, &write_time) ||
	   write_time == loader->write_time ||
	   PlatformFileExists(loader->lock_path))
	{
		return;
	}
	loader->write_time = write_time;

	u32 state_size = 0;
	if(!GameLoaderLoadCopy(loader, &state_size))
	{
		LOG(LogGameLoader, Error, "%s was built again and did not load: the game does nothing until the next build",
		    loader->path);
		return;
	}
	LOG(LogGameLoader, Log, "%s reloaded", loader->path);

	if(state_size != loader->state_size)
	{
		// The old bytes are another struct now: the game starts again rather than read them as the new one.
		LOG(LogGameLoader, Warning, "The game's state went from %u to %u bytes: its memory is reset and GameInit runs again",
		    loader->state_size, state_size);
		loader->state_size = state_size;

		game_memory_t *memory = &loader->memory;
		bytes_set(memory->permanent.data, 0, (u32)memory->permanent.size);
		reset_arena(&memory->permanent);
		bytes_set(memory->transient.data, 0, (u32)memory->transient.size);
		reset_arena(&memory->transient);
		GameLoaderGameInit(loader);
	}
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
