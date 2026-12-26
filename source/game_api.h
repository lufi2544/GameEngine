/* date = December 18th 2026 */

/* The border between the engine (editor.exe, engine.exe) and the game (game.dll), Handmade style.
 *
 * The game is a DLL the engine loads (game_module.h). It does not include the engine: global_f is static and everything
 * is one translation unit, so a DLL that included it would get its own copy of every global (g_engine, g_log,
 * g_memory...), empty. What it can do is in three things the engine hands over on every call:
 *   - game_memory_t: the only memory the game has. Its state goes at the start of `permanent`;
 *   - engine_shared_data_t: the engine's subsystems (the actors, the animations...), the data the game works on, read
 *     directly (option E);
 *   - engine_api_t (engine_api.h): the engine's own functions it may call, by their own names (engine_api_game.h).
 *
 * A game starts (GameInit) and stops (GameShutdown) as many times as the engine wants: Play and Stop in the editor, and
 * new code (a reload stops the game, it never goes on with the memory of the old code). Every start finds its memory
 * empty. While nobody plays, no game code runs (but to read a text, GameImportText): the level being edited is the editor's.
 *
 * Rules for the game's code (projects/<project>/source/game/):
 *   - never g_memory nor SCRATCH_ARENA (in the DLL they are an empty copy): its own arenas only;
 *   - no state in globals of the DLL: a start does not set them back. It goes in game_memory_t;
 *   - the input only through the input_t of GameUpdate (InputIsKeyPressed(input, key)...): g_input and its wrappers
 *     (IsKeyPressed(key)) are in input.h, which the DLL does not include;
 *   - the engine's functions only through engine_api_t;
 *   - it reads the engine's structs, but changes them only through engine functions (actor->transform written by hand would
 *     not move what is drawn), and never pushes into the engine's memory;
 *   - an actor_t* is good during the call only: between frames it keeps an actor_handle_t and asks again with
 *     ActorManagerFindActor, which says 0 if that actor is gone (even if another one has its slot now). After GameLevelLoaded
 *     the handles from before name nobody: it looks for its actors again.
 *
 * Whoever includes this has included mayorana.h, math_lib.h, name.h, class_desc.h, asset_types.h, input_keys.h, engine_config.h, actor_types.h,
 * engine_shared_data.h, event_types.h, input_types.h, action_types.h, component_types.h, game_mode_types.h, blueprint_types.h and engine_api.h
 * before. */

// Of both sides: what the DLL exports here, engine_api_t and the structs the game reads (actor_t, shared_data...). A DLL built
// against another version is refused.
#define GAME_API_VERSION 49 // 49: widgets inside widgets (widget_t::inside); 48: WidgetManagerSpawn without an owner; 47: PlayerControllerGoToLevel; 46: actions that give something, properties of a widget; 45: the timelines of a widget (engine_api_t), widget_handle_t reflected; 44: blueprint_given_t::widget; 43: the actor of the player controller, engine_config_t::player; 42: what goes wrong in a blueprint (blueprint_manager_t), done_once; 41: objects (object_manager.h), the classes of asset of the engine; 40: blueprint_function_desc_t::category; 39: GameImportText, text_extension and text_folder of class_desc_t; 38: blueprint_function_desc_t::title; 37: blueprint_given_t::memory; 36: actor_handle_t is reflected; 35: the assets of a blueprint function (asset_types and loaded_count of its row, blueprint_given_t::assets); 34: the Data Asset of an event (blueprint_function_desc_t::asset_type); 33: what a blueprint function asks for by its pointers (blueprint_given_t, b_actor and game_mode of its row), an event is said to an actor and a blueprint; 32: the components' callbacks (engine_context.h), game modes with their state and the memory, api_fingerprint (from here on, a function more or less does not need another version); 31: blueprint functions that give a value (blueprint_function_desc_t::result); 30: blueprint functions, EventManagerCreateEvent and Broadcast, AssetRegistryAssetsOfType; 29: class_desc_t (was game_type_desc_t), enum_class_kind; 28: SpriteActorSetMirrored; 27: LevelRequestChange; 26: member_definition's array_count; 25: game_type_desc_t without defaults, GameTypeKind_DataAsset; 24: ActorManagerSpawnActor without a string table; 23: game_type_desc_t (one table of the game's types), AssetManagerGet; 22: member_definition's count_offset

struct game_memory_t
{
	arena_t permanent; // the game's state at the start (game_state_t). All zero when the game starts
	arena_t transient; // whatever the game wants: it empties it itself (reset_arena). NOT zero when the game starts
};

struct type_definition; // reflection_includes.h

/* The game's types (GameModuleData): the engine copies them when it loads the DLL, so nothing points into the DLL afterwards
 * (game_module_data.h). */
struct game_module_data_t
{
	class_desc_t *types; // its components and data assets (class_desc.h)
	u32 type_count;
	type_definition **reflection; // the game's all_type_definitions (game_reflection_generated.h), indexed by its meta_type
	u32 reflection_count;
	game_mode_type_desc_t *game_modes; // game_mode_types.h: its modes, by number and name
	u32 game_mode_count;
	u32 game_mode_default;             // the one a level that says nothing gets; 0 only if it has none
	blueprint_function_desc_t *functions; // blueprint_types.h: what its blueprints can call and hear. Only data: their code is registered in
	u32 function_count;                   // GameInit (BlueprintManagerRegister)
};

/* A text a person writes that becomes Data Assets (class_desc_t::text_extension), read by the game's code: it knows what the text means, and
 * nothing of files. The engine reads the file, writes the assets and says what is wrong (editor_text_import.h). */
#define TEXT_IMPORT_MESSAGE_MAX 256

struct text_import_asset_t
{
	name_t name; // of its file, without folder or extension
	u32 line;    // of the text, from 1: where it is
	void *data;  // its struct, whole; its source is the engine's to fill in
};

struct text_import_t
{
	// What comes in.
	u32 asset_type; // the class it makes: GameType_Dialog
	char *text;
	u32 size;
	arena_t *arena; // the engine's, for this call: what comes out goes in it

	// What comes out: all of it, or none and why.
	text_import_asset_t *assets;
	u32 count;
	u32 error_line; // from 1; 0 = of the whole text
	char error[TEXT_IMPORT_MESSAGE_MAX];
	u32 warning_line; // it is imported, but there is something to know
	char warning[TEXT_IMPORT_MESSAGE_MAX];
};

/* What both sides must agree on, as each one was built: the DLL's has to be the same as the engine's. The sizes catch a
 * struct that changed without GAME_API_VERSION + 1 (not all: two members swapped have the same size). */
struct game_api_info_t
{
	u32 version;
	u32 api_fingerprint; // the names and signatures of the engine's functions (MY_GAME_API())
	u32 memory_size;
	u32 api_size;
	u32 input_size;
	u32 transform_size;
	u32 action_set_size; // the game reads its registered sets (action_types.h)
	u32 game_module_data_size; // GameModuleData fills one
	u32 game_type_size;
	u32 member_definition_size; // its reflection's members (the engine copies them: game_module_data.h)
	u32 type_definition_size;   // ... and its types
	u32 game_mode_type_size;    // its game modes
	u32 function_size;          // its blueprint functions
	u32 text_import_size;
};

global_f game_api_info_t
GameApiInfoOfThisBuild()
{
	game_api_info_t info = {};
	info.version = GAME_API_VERSION;
	info.api_fingerprint = ENGINE_API_FINGERPRINT;
	info.memory_size = sizeof(game_memory_t);
	info.api_size = sizeof(engine_api_t);
	info.input_size = sizeof(input_t);
	info.transform_size = sizeof(transform_t);
	info.action_set_size = sizeof(action_set_t);
	info.game_module_data_size = sizeof(game_module_data_t);
	info.game_type_size = sizeof(class_desc_t);
	info.member_definition_size = sizeof(member_definition);
	info.type_definition_size = sizeof(type_definition);
	info.game_mode_type_size = sizeof(game_mode_type_desc_t);
	info.function_size = sizeof(blueprint_function_desc_t);
	info.text_import_size = sizeof(text_import_t);
	return info;
}

/* What game.dll exports (with GAME_EXPORT, by these names). Engine thread only. Each signature is written once: it gives
 * the DLL's function and the pointer type. */

// GameApiInfoOfThisBuild(), from the DLL's side.
#define GAME_API_INFO(name) void name(game_api_info_t *info)
// Its own types: the components it adds and their reflection. Only data, asked when the DLL is loaded (also in the editor, where
// no game code runs otherwise).
#define GAME_MODULE_DATA(name) void name(game_module_data_t *types)
// Optional: how long each part of a frame is expected to take and may take at most (perf_budget_types.h). Only data, asked when the DLL
// is loaded; a DLL without it has no budgets.
#define GAME_PERF_BUDGETS(name) void name(perf_budgets_t *budgets)
// Optional: its configuration (config.h, category Game): which of its types, its defaults and its fields. Asked when the game starts,
// before GameInit; read from data/game.config and reached with CONFIG(shared_data, Game).
#define GAME_CONFIG(name) void name(game_config_desc_t *config)
// Optional: a text to the assets it says. Asked by the editor, also when nobody plays: no state, the game may not have started. False if
// something is wrong in the text (import->error).
#define GAME_IMPORT_TEXT(name) b32 name(engine_shared_data_t *shared_data, engine_api_t *api, text_import_t *import)
// Each one gets: its memory, the engine's shared_data (the subsystems: SUBSYSTEM(shared_data, ActorManager)) and the engine
// functions (api; the DLL sets g_engine_api with it first thing: GAME_ENTRY(api), engine_api_game.h).
// The game starts: the level is loaded, its actors are there and can be moved.
#define GAME_INIT(name) void name(game_memory_t *memory, engine_shared_data_t *shared_data, engine_api_t *api)
// One frame of the game. input = this frame's input (input_keys.h), only to read.
#define GAME_UPDATE(name) void name(game_memory_t *memory, engine_shared_data_t *shared_data, engine_api_t *api, input_t *input, f32 dt)
// Another level took the place of the one on screen while the game runs: the actors it knew are gone (their handles name
// nobody), the new ones are there. Not for the level the game starts with (GameInit).
#define GAME_LEVEL_LOADED(name) void name(game_memory_t *memory, engine_shared_data_t *shared_data, engine_api_t *api)
// The game stops (only if it had started). The actors are no longer the game's: shared_data is 0, it reaches no subsystem
// (the log and the telemetry still work).
#define GAME_SHUTDOWN(name) void name(game_memory_t *memory, engine_shared_data_t *shared_data, engine_api_t *api)

typedef GAME_API_INFO(game_api_info_function_t);
typedef GAME_MODULE_DATA(game_module_data_function_t);
typedef GAME_PERF_BUDGETS(game_perf_budgets_function_t);
typedef GAME_CONFIG(game_config_function_t);
typedef GAME_IMPORT_TEXT(game_import_text_function_t);
typedef GAME_INIT(game_init_t);
typedef GAME_UPDATE(game_update_t);
typedef GAME_LEVEL_LOADED(game_level_loaded_t);
typedef GAME_SHUTDOWN(game_shutdown_t);

// How a library exports a function depends on the compiler (context/engine.md, "Al portar").
#ifdef _MSC_VER
#define GAME_EXPORT extern "C" __declspec(dllexport)
#else
#define GAME_EXPORT extern "C" __attribute__((visibility("default")))
#endif
