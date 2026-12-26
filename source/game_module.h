/* date = December 18th 2026 */

/* The engine's side of game_api.h: loads game.dll (--game), gives it its memory (the sandbox `game`) and the
 * engine_api_t, and starts, calls and stops it. Engine thread only.
 *
 * Hot reload: the engine never loads the DLL that is built, but a copy of it (in loaded/), so the linker can write a new
 * one while the engine runs. At the start of every frame GameModuleHotReload looks at the DLL's date: when it changes,
 * and build.bat has finished writing it (no <dll>.lock), a copy of the new one is loaded next to the old one. Only if it
 * is a good one does the game stop, with its old code, and the new code take its place: a build that does not load
 * changes nothing. The game never goes on with the memory of the old code (a struct that changed would be read wrong):
 * whoever runs it starts it again, with its memory empty.
 *
 * Without code (GameModuleLoad failed) there is nothing to call. */

#define GAME_PATH_MAX        260
#define GAME_LOCK_WARNING_MS 10000.0      // a lock that is there for longer is probably from a build that was killed

/* What game.dll has to export: GameFunction_Init is its GameInit (the name comes from here). */
MY_ENUM()
enum enum_game_function : u32
{
	GameFunction_Init,
	GameFunction_Update,
	GameFunction_LevelLoaded,
	GameFunction_Shutdown,

	GameFunction_Num
};

/* One loaded copy of the DLL. */
struct game_code_t
{
	platform_library_t *library;       // 0: no game
	char path[GAME_PATH_MAX];          // loaded/game_<pid>_<0 or 1>.dll; the library itself in the cooked game
	b32 b_copy;                        // path is a copy: deleted when it is let go of
	void *functions[GameFunction_Num]; // enum_game_function: the DLL's, 0 without one
	perf_budget_table_t perf_budgets;  // what it declares (GamePerfBudgets), copied: none without a game
	game_config_function_t *config_function; // GameConfig: asked when the game starts. 0 = it has none
	game_import_text_function_t *import_text_function; // GameImportText: asked by the editor. 0 = it has none
};

struct game_module_t
{
	char path[GAME_PATH_MAX];      // the DLL that is built (--game), whose date is watched ("" = none)
	char lock_path[GAME_PATH_MAX]; // <path>.lock: there while build.bat writes the DLL
	u64 write_time;                // the date of `path` when it was last copied
	game_code_t code;              // what runs
	u32 copy_index;                // 0 or 1, of code.path: the next copy takes the other name
	b32 b_running;                 // between GameInit and GameShutdown
	b32 b_quit_asked;              // the game wants to be over (GameModuleAskQuit): whoever runs it does it after this frame
	u32 failed_count;              // builds that were new and did not load: whoever tells the user sees this change
	f64 lock_seen_ms;              // since when a new DLL waits for its lock to go (0 = it does not)
	b32 b_lock_warned;
	b32 b_copy_warned;             // the new DLL can not be copied yet, already logged: tried again every frame
	engine_shared_data_t *shared_data; // what the game gets on every call (the subsystems)
	game_memory_t memory;
	engine_api_t api;
	game_module_data_registry_t module_data; // what the DLL declared (game_module_data.h): in its memory, added to the engine's tables
};

/** A subsystem (subsystem.h): takes the game's memory (the game sandbox, all of it, for good) and fills the engine_api_t
 * for the engine's actor manager. No code until a load. memory (its own sandbox): the two copies of what the DLL declares. */
global_f b32
GameModuleInit(game_module_t *game_module, arena_t *memory, engine_shared_data_t *shared_data);

/** What the game left in the input when it stopped (GameModuleStop): its listeners (EventOwner_Game), its action sets and the
 * controller's set. Nobody is possessed by then (that is said before GameShutdown). Then the actors spawned for it go. */
global_f void
GameModuleForgetInput(engine_shared_data_t *shared_data);

/** The game wants to be over: the engine quits after this frame, the editor stops it. Nothing if it does not run. */
global_f void
GameModuleAskQuit(game_module_t *game_module);

/** The first load: the DLL at `path` from now on (a copy of it). It does not start the game. Deletes the copies that
 * engines no longer running left behind. False (logged): it could not, and there is no game. */
global_f b32
GameModuleLoad(game_module_t *game_module, char *path);

/** Only the types of the game at path (GameModuleData, game_module_data.h), in use: for whoever needs to know them without running the game (a
 * tool of the editor). Its code is not kept: a copy is loaded, its types copied, and let go of. False (logged) if it cannot be loaded,
 * is not built for this engine or its types are not valid. */
global_f b32
GameModuleReadTypes(game_module_t *game_module, char *path);

/** True if a reload brought other types, still waiting: whoever runs the game reads its level again with them
 * (GameModuleApplyPendingData first). */
global_f b32
GameModuleHasPendingData(game_module_t *game_module);

/** The types that wait are the ones in use from now on, in the engine's tables. Nothing if none wait. */
global_f void
GameModuleApplyPendingData(game_module_t *game_module);

/** Start of a frame: true if the DLL was built again and its new code is in. While other types wait (GameModuleHasPendingData) it
 * waits too: a new build would replace them while the code that declared them runs. If the game was running it is stopped now,
 * and the level is as it left it: whoever runs it puts the level back before starting it again. */
global_f b32
GameModuleHotReload(game_module_t *game_module);

/** Stops the game, lets go of its code and deletes the copy. */
global_f void
GameModuleUnload(game_module_t *game_module);

global_f b32
GameModuleIsLoaded(game_module_t *game_module);

/** The game's configuration (config.h, category Game): what its GameConfig says, read from data/game.config. When the game starts,
 * before GameInit (its types are in use then). False if it declares none, or it is wrong (logged): then CONFIG(shared_data, Game) is 0. */
global_f b32
GameModuleDeclareConfig(game_module_t *game_module);

/** The performance budgets the loaded game declares (perf_budget.h): b_declared false if it has none (or there is no game). */
global_f perf_budget_table_t*
GameModulePerfBudgets(game_module_t *game_module);

/** A text to the assets it says (text_import_t), by the game's code: also when it is not running. False if something is wrong in the text, or
 * the game does not read any (import->error). */
global_f b32
GameModuleImportText(engine_shared_data_t *shared_data, text_import_t *import);

/** A frame of the game, while the engine owns the mailbox. The first one after a stop starts it before: its memory
 * emptied and GameInit. */
global_f void
GameModuleUpdate(game_module_t *game_module, input_t *input, f32 dt);

/** Another level is in place (its actors are there). Nothing if the game is not running: it will start with it. */
global_f void
GameModuleLevelLoaded(game_module_t *game_module);

/** GameShutdown. Nothing if the game is not running. */
global_f void
GameModuleStop(game_module_t *game_module);
