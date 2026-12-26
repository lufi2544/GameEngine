/* date = December 18th 2026 */

/** What game.dll exports for this one: GameFunction_LevelLoaded is "GameLevelLoaded". */
internal_f void
GameFunctionExportName(u32 function, char *out, u32 capacity)
{
	char *value_name = ReflectionFindType(MetaType_enum_game_function)->members[function].name;
	text_format(out, capacity, "Game%s", value_name + cstr_size((char*)"GameFunction_"));
}

/////////////
/// The code: copies of the DLL

/** No game: nothing to call. */
internal_f void
GameCodeForget(game_code_t *code)
{
	bytes_set(code->functions, 0, sizeof(code->functions));
	code->perf_budgets = {};
	code->config_function = 0;
	code->import_text_function = 0;
}

internal_f void
GameCodeDeleteCopy(game_code_t *code)
{
	if(code->b_copy)
	{
		PlatformDeleteFile(code->path);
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
		GameCodeDeleteCopy(code);
	}
	GameCodeForget(code);
}

/** The library was built for this engine: its GameApiInfo says the same version and the same structs. False (logged) if not. */
internal_f b32
GameCodeApiMatches(platform_library_t *library, char *path)
{
	game_api_info_function_t *api_info = (game_api_info_function_t*)PlatformLibraryFunction(library, (char*)"GameApiInfo");
	if(!api_info)
	{
		LOG(LogGameModule, Error, "%s exports no GameApiInfo: it is not a game, or a very old one", path);
		return false;
	}
	game_api_info_t theirs = {};
	game_api_info_t ours = GameApiInfoOfThisBuild();
	api_info(&theirs);
	if(theirs.version != ours.version)
	{
		LOG(LogGameModule, Error, "%s was built for game API %u and the engine has %u: build both again", path,
		    theirs.version, ours.version);
		return false;
	}
	if((theirs.api_fingerprint != ours.api_fingerprint) || (theirs.memory_size != ours.memory_size) || (theirs.api_size != ours.api_size) ||
	   (theirs.input_size != ours.input_size) || (theirs.transform_size != ours.transform_size) ||
	   (theirs.action_set_size != ours.action_set_size) || (theirs.game_module_data_size != ours.game_module_data_size) ||
	   (theirs.game_type_size != ours.game_type_size) ||
	   (theirs.member_definition_size != ours.member_definition_size) ||
	   (theirs.type_definition_size != ours.type_definition_size) || (theirs.game_mode_type_size != ours.game_mode_type_size) ||
	   (theirs.function_size != ours.function_size) || (theirs.text_import_size != ours.text_import_size))
	{
		LOG(LogGameModule, Error, "%s was built with other structs or functions than the engine (game_api.h, MY_GAME_API(), "
		    "input_keys.h, action_types.h): build both again", path);
		return false;
	}
	return true;
}

/** What the game in this library declares (GameModuleData), read aside. False (logged) if it does not say or it is not valid. */
internal_f b32
GameCodeReadTypes(game_module_data_registry_t *module_data, platform_library_t *library, char *path)
{
	game_module_data_function_t *types_function = (game_module_data_function_t*)PlatformLibraryFunction(library, (char*)"GameModuleData");
	if(!types_function)
	{
		LOG(LogGameModule, Error, "%s exports no GameModuleData", path);
		return false;
	}
	game_module_data_t types = {};
	types_function(&types);
	return GameModuleDataRead(module_data, &types, path);
}

/** The copy at code->path, already made: loaded and checked, and what it declares read into module_data (waiting). `path` is the DLL it
 * comes from, for the log. False (logged): the copy is deleted. */
internal_f b32
GameCodeLoad(game_module_data_registry_t *module_data, game_code_t *code, char *path)
{
	code->library = PlatformLibraryLoad(code->path);
	if(!code->library)
	{
		LOG(LogGameModule, Error, "%s could not be loaded as a library (error %u)", path, PlatformLastError());
		GameCodeDeleteCopy(code);
		return false;
	}

	b32 b_ok = GameCodeApiMatches(code->library, path);

	// All or nothing: a DLL without one of them stays out.
	for(u32 idx = 0;
		b_ok && idx < GameFunction_Num;
		++idx)
	{
		char name[64];
		GameFunctionExportName(idx, name, sizeof(name));
		void *function = PlatformLibraryFunction(code->library, name);
		if(!function)
		{
			LOG(LogGameModule, Error, "%s exports no %s", path, name);
			b_ok = false;
		}
		code->functions[idx] = function;
	}

	// Its types last: read aside (game_module_data.h), they are used only if the rest of it is good. A DLL whose types are not valid
	// stays out too.
	if(b_ok)
	{
		b_ok = GameCodeReadTypes(module_data, code->library, path);
	}

	// Its budgets, if it has them: wrong ones are said, and it plays without them.
	if(b_ok)
	{
		game_perf_budgets_function_t *budgets_function =
			(game_perf_budgets_function_t*)PlatformLibraryFunction(code->library, (char*)"GamePerfBudgets");
		perf_budgets_t budgets = {};
		if(budgets_function)
		{
			budgets_function(&budgets);
		}
		PerfBudgetTableRead(&code->perf_budgets, &budgets, path);
		code->config_function = (game_config_function_t*)PlatformLibraryFunction(code->library, (char*)"GameConfig");
		code->import_text_function = (game_import_text_function_t*)PlatformLibraryFunction(code->library, (char*)"GameImportText");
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
	if(!PlatformListDirectory(temp_arena, LoadedDir(), &list))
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
		text_format(path, sizeof(path), (char*)"%s%s", LoadedDir(), name);
		PlatformDeleteFile(path);
	}
}

/////////////
/// The game_module

global_f b32
GameModuleInit(game_module_t *game_module, arena_t *own_memory, engine_shared_data_t *shared_data)
{
	*game_module = {};
	game_module->shared_data = shared_data;

	// What the DLL will declare: two copies, from its own memory (the rest of its sandbox). Without it no game loads.
	if(own_memory)
	{
		GameModuleDataInit(&game_module->module_data, own_memory);
	}

	// The game's memory: the sandbox game, all of it (the engine gives it; the game never asks for memory).
	arena_t *memory = EngineRequestMemory(enum_memory_sandbox_game);
	GameCodeForget(&game_module->code);

	u64 transient_size = Megabyte(CONFIG(shared_data, Engine)->memory.game_transient);
	u64 available = memory->size - memory->used;
	if(available > transient_size)
	{
		game_module->memory.transient = push_arena(memory, transient_size);
		// The rest, all of it: push_size and not push_arena, which never gives the last byte (it asks for used + size < size).
		u64 permanent_size = memory->size - memory->used;
		game_module->memory.permanent.data = (u8*)push_size(memory, permanent_size);
		game_module->memory.permanent.size = permanent_size;
	}
	else
	{
		LOG(LogGameModule, Error, "The game's sandbox has %llu bytes: it needs more than %llu (memory.game_transient)", available,
		    transient_size);
	}

	// The engine's own functions, those marked MY_GAME_API().
	engine_api_t *api = &game_module->api;
#define ENGINE_API(type, name, parameters) api->name = name;
#include "generated/engine_api_functions_generated.h"
#undef ENGINE_API
	api->trace_recording = &g_trace.recording;
	return true;
}

global_f b32
GameModuleIsLoaded(game_module_t *game_module)
{
	return game_module->code.library != 0;
}

global_f b32
GameModuleDeclareConfig(game_module_t *game_module)
{
	config_t *config = SUBSYSTEM(game_module->shared_data, Config);
	if(!config)
	{
		return false;
	}
	game_config_desc_t desc = {};
	if(game_module->code.config_function)
	{
		game_module->code.config_function(&desc);
	}
	return ConfigDeclareGame(config, game_module->code.config_function ? &desc : 0, &g_memory.transient);
}

global_f perf_budget_table_t*
GameModulePerfBudgets(game_module_t *game_module)
{
	return &game_module->code.perf_budgets;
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
	text_format(out_path, GAME_PATH_MAX, (char*)"%sgame_%u_%u" PLATFORM_LIBRARY_EXTENSION, LoadedDir(), PlatformProcessId(),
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

	if(ContentIsCooked())
	{
		// Nobody builds it again: itself, and nothing is written (its folder may be read only).
		bytes_copy(game_module->code.path, path, length + 1);
		game_module->code.b_copy = false;
	}
	else
	{
		PlatformCreateDirectory(LoadedDir());
		GameModuleDeleteOldCopies();

		// The date before the copy: a build that ends in between is seen as new, and loaded again next frame.
		PlatformFileWriteTime(path, &game_module->write_time);
		game_module->copy_index = 0;
		GameModuleCopyPath(game_module->code.path, game_module->copy_index);
		game_module->code.b_copy = true;
		if(!PlatformCopyFile(path, game_module->code.path))
		{
			LOG(LogGameModule, Error, "%s could not be copied to %s (error %u): is it built? (build.bat dll)", path,
			    game_module->code.path, PlatformLastError());
			return false;
		}
	}
	if(!GameCodeLoad(&game_module->module_data, &game_module->code, path))
	{
		return false;
	}
	GameModuleDataApplyPending(&game_module->module_data, game_module->shared_data); // the first load: no level read with other ones
	LOG(LogGameModule, Log, "%s loaded", path);
	GameModuleDeclareConfig(game_module); // its types are in use: the editor shows its settings before Play
	return true;
}

global_f b32
GameModuleReadTypes(game_module_t *game_module, char *path)
{
	// A copy, let go of at once: the DLL itself is never held (the editor builds it again while a tool is open).
	char copy[GAME_PATH_MAX];
	text_format(copy, sizeof(copy), (char*)"%sgame_module_data_%u" PLATFORM_LIBRARY_EXTENSION, LoadedDir(), PlatformProcessId());
	PlatformCreateDirectory(LoadedDir());
	if(!PlatformCopyFile(path, copy))
	{
		LOG(LogGameModule, Error, "%s could not be copied to %s (error %u): is it built? (build.bat dll)", path, copy, PlatformLastError());
		return false;
	}
	platform_library_t *library = PlatformLibraryLoad(copy);
	if(!library)
	{
		LOG(LogGameModule, Error, "%s could not be loaded as a library (error %u)", path, PlatformLastError());
		PlatformDeleteFile(copy);
		return false;
	}
	b32 b_ok = GameCodeApiMatches(library, path) && GameCodeReadTypes(&game_module->module_data, library, path);
	if(b_ok)
	{
		GameModuleDataApplyPending(&game_module->module_data, game_module->shared_data); // copied: nothing points into the library
	}
	PlatformLibraryUnload(library);
	PlatformDeleteFile(copy);
	return b_ok;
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

	// Types of the last reload still wait for the level to be read again: a new build waits until then (write_time stays).
	if(GameModuleDataHasPending(&game_module->module_data))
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
	code.b_copy = true;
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

	if(!GameCodeLoad(&game_module->module_data, &code, game_module->path))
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
	// The same types: in use now. Other ones: the components in memory are laid out as the old ones say, so whoever runs the
	// game reads its level again with the new ones first (GameModuleDataApplyPending, game_module_data.h).
	if(GameModuleDataPendingIsSame(&game_module->module_data))
	{
		GameModuleDataApplyPending(&game_module->module_data, game_module->shared_data);
	}
	LOG(LogGameModule, Log, "%s reloaded%s", game_module->path, GameModuleDataHasPending(&game_module->module_data) ? " (its types changed)" : "");
	return true;
}

/////////////
/// The game

/** The player controller's actor: the one there is, or a new one as the configuration says. One for the whole game today; the day each game mode has its
 * own, this is where it is chosen. */
internal_f void
GameModuleEnsurePlayerController(game_module_t *game_module)
{
	engine_shared_data_t *shared_data = game_module->shared_data;
	config_Engine_t *config = CONFIG(shared_data, Engine);
	name_t asset = config ? config->player.controller : NAME_NONE;

	// The configuration has its own strings: the path, in the engine's.
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);
	asset = NameIsNone(asset) ? NAME_NONE : NameFromText(string_table, NameText(asset));
	PlayerControllerEnsureActor(SUBSYSTEM(shared_data, PlayerController), SUBSYSTEM(shared_data, ActorManager), asset);
}

/** The player is born at the level's player start (player_start.h). ACTOR_HANDLE_NONE if the level has none. */
internal_f actor_handle_t
GameModuleSpawnPlayer(game_module_t *game_module)
{
	engine_shared_data_t *shared_data = game_module->shared_data;
	return ActorManagerSpawnAtPlayerStart(SUBSYSTEM(shared_data, ActorManager), SUBSYSTEM(shared_data, StringTable));
}

/** The player controller possesses the one just born (logged if it has no Controllable: born, not possessed). */
internal_f void
GameModulePossess(game_module_t *game_module, actor_handle_t player)
{
	engine_shared_data_t *shared_data = game_module->shared_data;
	if(!ActorHandleIsNone(player))
	{
		PlayerControllerPossess(SUBSYSTEM(shared_data, PlayerController), SUBSYSTEM(shared_data, ActorManager), player);
	}
}

/** The level's game mode begins (game_mode.h): the one it names, or the game's default. */
internal_f void
GameModuleStartGameMode(game_module_t *game_module)
{
	engine_shared_data_t *shared_data = game_module->shared_data;
	level_t *screen_level = SUBSYSTEM(shared_data, Level);
	GameModeManagerStart(SUBSYSTEM(shared_data, GameModeManager), screen_level ? screen_level->game_mode : NAME_NONE);
}

global_f void
GameModuleForgetInput(engine_shared_data_t *shared_data)
{
	// Its functions are in the DLL: after a reload they would point to code that is not there any more.
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	EventManagerUnbindOwner(event_manager, EventOwner_Game);
	EventManagerDestroyOwner(event_manager, EventOwner_Game);
	ActionManagerClear(SUBSYSTEM(shared_data, ActionManager), event_manager);
	player_controller_t *player_controller = SUBSYSTEM(shared_data, PlayerController);
	if(player_controller)
	{
		player_controller->action_set = 0;
	}
}

global_f b32
GameModuleHasPendingData(game_module_t *game_module)
{
	return GameModuleDataHasPending(&game_module->module_data);
}

global_f void
GameModuleApplyPendingData(game_module_t *game_module)
{
	GameModuleDataApplyPending(&game_module->module_data, game_module->shared_data);
}

internal_f void
GameModuleStart(game_module_t *game_module)
{
	// What the last game left. Only what it used: the rest was never written.
	game_memory_t *memory = &game_module->memory;
	bytes_set(memory->permanent.data, 0, (u32)memory->permanent.used);
	reset_arena(&memory->permanent);
	reset_arena(&memory->transient);

	if(GameModuleDataHasPending(&game_module->module_data))
	{
		// Whoever runs it should have read the level again with them (they changed): its game components may read wrong.
		LOG(LogGameModule, Warning, "The game starts with types that changed and a level that was not read again with them");
		GameModuleDataApplyPending(&game_module->module_data, game_module->shared_data);
	}
	game_module->b_running = true;
	GameModuleEnsurePlayerController(game_module); // before: it is there for everybody
	actor_handle_t player = GameModuleSpawnPlayer(game_module); // before: the game sees it in GameInit
	GameModuleDeclareConfig(game_module); // before: the game reads it in GameInit
	game_init_t *init = (game_init_t*)game_module->code.functions[GameFunction_Init];
	if(init)
	{
		init(memory, game_module->shared_data, &game_module->api);
	}
	GameModulePossess(game_module, player); // after: the game is listening
	ComponentManagerBeginNew(SUBSYSTEM(game_module->shared_data, ComponentManager)); // who is in the level, before its mode looks at them
	GameModuleStartGameMode(game_module);  // the last: what it registered in GameInit, with the player there
}

global_f b32
GameModuleImportText(engine_shared_data_t *shared_data, text_import_t *import)
{
	game_module_t *game_module = SUBSYSTEM(shared_data, GameModule);
	if(!game_module || !game_module->code.import_text_function)
	{
		text_format(import->error, sizeof(import->error), "there is no game that can read it");
		return false;
	}
	return game_module->code.import_text_function(shared_data, &game_module->api, import);
}

global_f void
GameModuleUpdate(game_module_t *game_module, input_t *input, f32 dt)
{
	if(!game_module->b_running)
	{
		GameModuleStart(game_module);
	}
	game_update_t *update = (game_update_t*)game_module->code.functions[GameFunction_Update];
	if(update)
	{
		update(&game_module->memory, game_module->shared_data, &game_module->api, input, dt);
	}
	GameModeManagerUpdate(SUBSYSTEM(game_module->shared_data, GameModeManager), input, dt);
	ComponentManagerUpdate(SUBSYSTEM(game_module->shared_data, ComponentManager), dt); // after: they see what the mode decided
}

global_f void
GameModuleLevelLoaded(game_module_t *game_module)
{
	if(!game_module->b_running)
	{
		return;
	}
	// The mode of the last level ends first: it was about its actors.
	GameModeManagerStop(SUBSYSTEM(game_module->shared_data, GameModeManager));
	GameModuleEnsurePlayerController(game_module); // it came from the last level; if somebody destroyed it, another
	actor_handle_t player = GameModuleSpawnPlayer(game_module); // the last one went with the last level
	game_level_loaded_t *level_loaded = (game_level_loaded_t*)game_module->code.functions[GameFunction_LevelLoaded];
	if(level_loaded)
	{
		level_loaded(&game_module->memory, game_module->shared_data, &game_module->api);
	}
	GameModulePossess(game_module, player);
	ComponentManagerBeginNew(SUBSYSTEM(game_module->shared_data, ComponentManager));
	GameModuleStartGameMode(game_module);
	PlayerControllerLevelChanged(SUBSYSTEM(game_module->shared_data, PlayerController));
}

global_f void
GameModuleAskQuit(game_module_t *game_module)
{
	if(game_module && game_module->b_running)
	{
		game_module->b_quit_asked = true;
	}
}

global_f void
GameModuleStop(game_module_t *game_module)
{
	if(!game_module->b_running)
	{
		return;
	}
	game_module->b_running = false;
	game_module->b_quit_asked = false;
	engine_shared_data_t *shared_data = game_module->shared_data;
	// Its components and its mode end first, while the actors are still the game's: in the order of a change of level.
	ComponentManagerClear(SUBSYSTEM(shared_data, ComponentManager));
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(shared_data, GameModeManager);
	GameModeManagerStop(game_mode_manager);
	PlayerControllerUnpossess(SUBSYSTEM(shared_data, PlayerController));
	PlayerControllerForgetCamera(SUBSYSTEM(shared_data, PlayerController));
	// shared_data 0: the actors are no longer the game's (the level may already be the editor's again).
	game_shutdown_t *shutdown = (game_shutdown_t*)game_module->code.functions[GameFunction_Shutdown];
	if(shutdown)
	{
		shutdown(&game_module->memory, 0, &game_module->api);
	}
	GameModuleForgetInput(shared_data);
	GameModeManagerForget(game_mode_manager); // its callbacks are code of the DLL, as its listeners
	LevelForgetRequest(shared_data); // the editor puts its own level back: the one the game wanted does not come after it
	BlueprintManagerClear(SUBSYSTEM(shared_data, BlueprintManager)); // what they call is the game's
	WidgetManagerClear(SUBSYSTEM(shared_data, WidgetManager)); // its widgets are the game's (their names tables, code of the DLL)
	AssetManagerClearReflected(SUBSYSTEM(shared_data, AssetManager)); // the assets it asked for: its classes may be others next time
	ActorManagerDestroySpawned(SUBSYSTEM(shared_data, ActorManager)); // what was born for the game goes with it, the player controller's actor too
	player_controller_t *player_controller = SUBSYSTEM(shared_data, PlayerController);
	if(player_controller)
	{
		player_controller->actor = ACTOR_HANDLE_NONE;
		player_controller->travel = {}; // wherever it was going
	}
}
