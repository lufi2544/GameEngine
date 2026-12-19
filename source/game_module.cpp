/* date = December 18th 2026 */

internal_f GAME_INIT(GameInitStub)
{
}

internal_f GAME_UPDATE(GameUpdateStub)
{
}

internal_f GAME_LEVEL_LOADED(GameLevelLoadedStub)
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
	{ GameFunction_Init,        "GameInit",        (void*)GameInitStub        },
	{ GameFunction_Update,      "GameUpdate",      (void*)GameUpdateStub      },
	{ GameFunction_LevelLoaded, "GameLevelLoaded", (void*)GameLevelLoadedStub },
	{ GameFunction_Shutdown,    "GameShutdown",    (void*)GameShutdownStub    },
};
static_assert((ArrayCount(k_game_functions)) == GameFunction_Num, "Every game function has its row");

/////////////
/// engine_api_t: the actors

// The actors the game may touch: only while it runs, 0 otherwise. A global because the game calls these functions
// without saying who it is (there is one game).
global actor_manager_t *g_game_actors;

/** The live actor with this id, 0 (logged) if there is none or the game is not running. */
internal_f actor_t*
GameApiFindActor(u32 actor)
{
	if(!g_game_actors)
	{
		LOG(LogGameModule, Warning, "The game asked for actor %u while stopping: the actors are no longer its own", actor);
		return 0;
	}
	if((actor >= g_game_actors->max_actors) || !(g_game_actors->slots[actor].flags & ActorFlag_Alive))
	{
		LOG(LogGameModule, Warning, "The game asked for actor %u: there is none", actor);
		return 0;
	}
	return &g_game_actors->actors[actor];
}

internal_f u32
GameApiActorCount()
{
	return g_game_actors ? ActorManagerLiveCount(g_game_actors) : 0;
}

internal_f b32
GameApiActorAt(u32 index, u32 *out_actor)
{
	if(index >= GameApiActorCount())
	{
		return false;
	}
	*out_actor = ActorManagerLiveActor(g_game_actors, index)->id;
	return true;
}

internal_f b32
GameApiActorTransform(u32 actor, transform_t *out)
{
	actor_t *found = GameApiFindActor(actor);
	if(!found)
	{
		return false;
	}
	*out = found->transform;
	return true;
}

internal_f b32
GameApiActorSetTransform(u32 actor, transform_t *transform)
{
	actor_t *found = GameApiFindActor(actor);
	if(!found)
	{
		return false;
	}
	ActorSetTransform(found, transform);
	return true;
}

internal_f b32
GameApiActorSetAnimationState(u32 actor, u32 state)
{
	actor_t *found = GameApiFindActor(actor);
	if(!found)
	{
		return false;
	}
	if(!AnimationActorSetState(found, state))
	{
		LOG(LogGameModule, Warning, "The game asked for the animation state %u of actor %u: it has none", state, actor);
		return false;
	}
	return true;
}

internal_f b32
GameApiActorAnimationState(u32 actor, u32 *out_state, b32 *out_finished)
{
	actor_t *found = GameApiFindActor(actor);
	animation_component_t *component = found ? ACTOR_FIND_COMPONENT(found, Animation) : 0;
	if(!component || !AnimationsManagerAnimationOf(SUBSYSTEM(g_engine, AnimationsManager), component->handle))
	{
		return false; // not logged: it is how the game knows who has one
	}
	if(out_state)
	{
		*out_state = component->player.state;
	}
	if(out_finished)
	{
		*out_finished = component->player.b_finished;
	}
	return true;
}

internal_f f32
GameApiAddonAt(vec3_t position, u32 effect)
{
	return g_game_actors ? AddonAt(SUBSYSTEM(g_engine, AddonShapes), g_game_actors, position, effect) : 0.0f;
}

/////////////
/// The code: copies of the DLL

internal_f void
GameCodeUseStubs(game_code_t *code)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_game_functions);
		++idx)
	{
		code->functions[k_game_functions[idx].function] = k_game_functions[idx].stub;
	}
}

internal_f void
GameCodeUnload(game_code_t *code)
{
	if(code->library)
	{
		PlatformLibraryUnload(code->library);
		code->library = 0;
		// Only once unloaded: Windows does not let a DLL in use be deleted.
		PlatformDeleteFile(code->path);
	}
	GameCodeUseStubs(code);
}

/** The copy at code->path, already made: loaded and checked. `path` is the DLL it comes from, for the log. False
 * (logged): the copy is deleted. */
internal_f b32
GameCodeLoad(game_code_t *code, char *path)
{
	code->library = PlatformLibraryLoad(code->path);
	if(!code->library)
	{
		LOG(LogGameModule, Error, "%s could not be loaded as a library (error %u)", path, PlatformLastError());
		PlatformDeleteFile(code->path);
		return false;
	}

	b32 b_ok = true;
	game_api_info_function_t *api_info =
		(game_api_info_function_t*)PlatformLibraryFunction(code->library, (char*)"GameApiInfo");
	if(!api_info)
	{
		LOG(LogGameModule, Error, "%s exports no GameApiInfo: it is not a game, or a very old one", path);
		b_ok = false;
	}
	else
	{
		game_api_info_t theirs = {};
		game_api_info_t ours = GameApiInfoOfThisBuild();
		api_info(&theirs);
		if(theirs.version != ours.version)
		{
			LOG(LogGameModule, Error, "%s was built for game API %u and the engine has %u: build both again", path,
			    theirs.version, ours.version);
			b_ok = false;
		}
		else if((theirs.memory_size != ours.memory_size) || (theirs.api_size != ours.api_size) ||
		        (theirs.input_size != ours.input_size) || (theirs.transform_size != ours.transform_size))
		{
			LOG(LogGameModule, Error, "%s was built with other structs than the engine (game_api.h, engine_api.h, "
			    "input_keys.h): build both again", path);
			b_ok = false;
		}
	}

	// All or nothing: a DLL without one of them stays out.
	for(u32 idx = 0;
		b_ok && idx < ArrayCount(k_game_functions);
		++idx)
	{
		void *function = PlatformLibraryFunction(code->library, k_game_functions[idx].name);
		if(!function)
		{
			LOG(LogGameModule, Error, "%s exports no %s", path, k_game_functions[idx].name);
			b_ok = false;
		}
		code->functions[k_game_functions[idx].function] = function;
	}

	if(!b_ok)
	{
		GameCodeUnload(code);
	}
	return b_ok;
}

/* Copies of other engines: the ones of an engine that is running are loaded, Windows does not let them go, and they
 * stay; the ones of an engine that crashed are deleted. Only files called like a copy. */
internal_f void
GameModuleDeleteOldCopies()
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
		char *name = list.entries[idx].name;
		u32 length = cstr_size(name);
		u32 extension_length = sizeof(PLATFORM_LIBRARY_EXTENSION) - 1;
		if(list.entries[idx].b_directory || (length < 5 + extension_length) || !bytes_compare(name, (char*)"game_", 5) ||
		   !bytes_compare(name + length - extension_length, (char*)PLATFORM_LIBRARY_EXTENSION, extension_length))
		{
			continue;
		}
		char path[GAME_PATH_MAX];
		text_format(path, sizeof(path), (char*)"%s/%s", GAME_LOADED_FOLDER, name);
		PlatformDeleteFile(path);
	}
}

/////////////
/// The game_module

global_f b32
GameModuleInit(game_module_t *game_module, arena_t *own_memory, engine_t *engine)
{
	*game_module = {};
	game_module->actors = SUBSYSTEM(engine, ActorManager);
	arena_t *memory = EngineRequestMemory(enum_memory_sandbox_game);
	GameCodeUseStubs(&game_module->code);

	u64 available = memory->size - memory->used;
	if(available > GAME_TRANSIENT_SIZE)
	{
		game_module->memory.transient = push_arena(memory, GAME_TRANSIENT_SIZE);
		// The rest, all of it: push_size and not push_arena, which never gives the last byte (it asks for used + size < size).
		u64 permanent_size = memory->size - memory->used;
		game_module->memory.permanent.data = (u8*)push_size(memory, permanent_size);
		game_module->memory.permanent.size = permanent_size;
	}
	else
	{
		LOG(LogGameModule, Error, "The game's sandbox has %llu bytes: it needs more than %u", available,
		    (u32)GAME_TRANSIENT_SIZE);
	}

	engine_api_t *api = &game_module->api;
	api->LogIsEnabled = LogIsEnabled;
	api->LogWrite = LogWrite;
	api->ActorCount = GameApiActorCount;
	api->ActorAt = GameApiActorAt;
	api->ActorTransform = GameApiActorTransform;
	api->ActorSetTransform = GameApiActorSetTransform;
	api->ActorSetAnimationState = GameApiActorSetAnimationState;
	api->ActorAnimationState = GameApiActorAnimationState;
	api->AddonAt = GameApiAddonAt;
	api->trace_recording = &g_trace.recording;
	api->TraceBegin = TraceBegin;
	api->TraceEnd = TraceEnd;
	return true;
}

global_f b32
GameModuleIsLoaded(game_module_t *game_module)
{
	return game_module->code.library != 0;
}

global_f void
GameModuleUnload(game_module_t *game_module)
{
	GameModuleStop(game_module);
	GameCodeUnload(&game_module->code);
}

/** Where the copy with this index goes (0 or 1: the new one is loaded while the old one still is). */
internal_f void
GameModuleCopyPath(char *out_path, u32 copy_index)
{
	text_format(out_path, GAME_PATH_MAX, (char*)"%s/game_%u_%u" PLATFORM_LIBRARY_EXTENSION, GAME_LOADED_FOLDER, PlatformProcessId(),
	            copy_index);
}

global_f b32
GameModuleLoad(game_module_t *game_module, char *path)
{
	GameModuleUnload(game_module);
	game_module->path[0] = 0;
	game_module->write_time = 0;

	if(!game_module->memory.permanent.data)
	{
		LOG(LogGameModule, Error, "%s is not loaded: the game has no memory (GameModuleInit)", path);
		return false;
	}
	u32 length = cstr_size(path);
	if(length >= GAME_PATH_MAX - 5) // ".lock"
	{
		LOG(LogGameModule, Error, "The game's path is longer than %u: %s", GAME_PATH_MAX - 6, path);
		return false;
	}
	bytes_copy(game_module->path, path, length + 1);
	text_format(game_module->lock_path, sizeof(game_module->lock_path), (char*)"%s.lock", path);

	PlatformCreateDirectory(GAME_LOADED_FOLDER);
	GameModuleDeleteOldCopies();

	// The date before the copy: a build that ends in between is seen as new, and loaded again next frame.
	PlatformFileWriteTime(path, &game_module->write_time);
	game_module->copy_index = 0;
	GameModuleCopyPath(game_module->code.path, game_module->copy_index);
	if(!PlatformCopyFile(path, game_module->code.path))
	{
		LOG(LogGameModule, Error, "%s could not be copied to %s (error %u): is it built? (build.bat dll)", path,
		    game_module->code.path, PlatformLastError());
		return false;
	}
	if(!GameCodeLoad(&game_module->code, path))
	{
		return false;
	}
	LOG(LogGameModule, Log, "%s loaded", path);
	return true;
}

global_f b32
GameModuleHotReload(game_module_t *game_module)
{
	u64 write_time = 0;
	if(!game_module->path[0] ||
	   !PlatformFileWriteTime(game_module->path, &write_time) ||
	   (write_time == game_module->write_time))
	{
		return false;
	}

	if(PlatformFileExists(game_module->lock_path))
	{
		f64 now = PlatformNow();
		if(game_module->lock_seen_ms == 0.0)
		{
			game_module->lock_seen_ms = now;
		}
		else if(!game_module->b_lock_warned && (now - game_module->lock_seen_ms > GAME_LOCK_WARNING_MS))
		{
			LOG(LogGameModule, Warning, "%s is new but %s is still there: if no build is running, build again",
			    game_module->path, game_module->lock_path);
			game_module->b_lock_warned = true;
		}
		return false;
	}
	game_module->lock_seen_ms = 0.0;
	game_module->b_lock_warned = false;

	game_code_t code = {};
	u32 copy_index = 1 - game_module->copy_index;
	GameModuleCopyPath(code.path, copy_index);
	if(!PlatformCopyFile(game_module->path, code.path))
	{
		// Somebody has it open (an antivirus looks at every new file): write_time stays, so the next frame tries again.
		if(!game_module->b_copy_warned)
		{
			LOG(LogGameModule, Warning, "%s is new and can not be copied yet (error %u): trying until it can",
			    game_module->path, PlatformLastError());
			game_module->b_copy_warned = true;
		}
		return false;
	}
	game_module->b_copy_warned = false;
	game_module->write_time = write_time;

	if(!GameCodeLoad(&code, game_module->path))
	{
		LOG(LogGameModule, Error, "%s was built again and did not load: the game goes on with the code it had",
		    game_module->path);
		++game_module->failed_count;
		return false;
	}

	GameModuleStop(game_module); // with its old code
	GameCodeUnload(&game_module->code);
	game_module->code = code;
	game_module->copy_index = copy_index;
	LOG(LogGameModule, Log, "%s reloaded", game_module->path);
	return true;
}

/////////////
/// The game

internal_f void
GameModuleStart(game_module_t *game_module)
{
	// What the last game left. Only what it used: the rest was never written.
	game_memory_t *memory = &game_module->memory;
	bytes_set(memory->permanent.data, 0, (u32)memory->permanent.used);
	reset_arena(&memory->permanent);
	reset_arena(&memory->transient);

	game_module->b_running = true;
	g_game_actors = game_module->actors;
	((game_init_t*)game_module->code.functions[GameFunction_Init])(memory, &game_module->api);
}

global_f void
GameModuleUpdate(game_module_t *game_module, input_t *input, f32 dt)
{
	if(!game_module->b_running)
	{
		GameModuleStart(game_module);
	}
	((game_update_t*)game_module->code.functions[GameFunction_Update])(&game_module->memory, &game_module->api, input, dt);
}

global_f void
GameModuleLevelLoaded(game_module_t *game_module)
{
	if(!game_module->b_running)
	{
		return;
	}
	((game_level_loaded_t*)game_module->code.functions[GameFunction_LevelLoaded])(&game_module->memory, &game_module->api);
}

global_f void
GameModuleStop(game_module_t *game_module)
{
	if(!game_module->b_running)
	{
		return;
	}
	game_module->b_running = false;
	g_game_actors = 0; // the level may already be the editor's again
	((game_shutdown_t*)game_module->code.functions[GameFunction_Shutdown])(&game_module->memory, &game_module->api);
}
