/* date = December 18th 2026 */

/* The engine's side of game_api.h: loads game.dll (--game), gives it its memory (the sandbox `game`) and the
 * engine_api_t, and starts, calls and stops it. Engine thread only.
 *
 * Hot reload: the engine never loads the DLL that is built, but a copy of it (in loaded/), so the linker can write a new
 * one while the engine runs. At the start of every frame GameLoaderHotReload looks at the DLL's date: when it changes,
 * and build.bat has finished writing it (no <dll>.lock), a copy of the new one is loaded next to the old one. Only if it
 * is a good one does the game stop, with its old code, and the new code take its place: a build that does not load
 * changes nothing. The game never goes on with the memory of the old code (a struct that changed would be read wrong):
 * whoever runs it starts it again, with its memory empty.
 *
 * Without code (GameLoaderLoad failed) the game is stubs that do nothing. */

#define GAME_LIBRARY_NAME    "game" PLATFORM_LIBRARY_EXTENSION // what build.bat / build_linux.sh makes, the default of --game
#define GAME_PATH_MAX        260
#define GAME_TRANSIENT_SIZE  Megabyte(16) // of the sandbox; the rest is the permanent memory
#define GAME_LOADED_FOLDER   "loaded"     // the copies that are loaded, relative to bin/
#define GAME_LOCK_WARNING_MS 10000.0      // a lock that is there for longer is probably from a build that was killed

enum enum_game_function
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
	platform_library_t *library;       // 0: the stubs
	char path[GAME_PATH_MAX];          // loaded/game_<pid>_<0 or 1>, with the extension of the platform
	void *functions[GameFunction_Num]; // enum_game_function: the DLL's, or the stubs
};

struct game_loader_t
{
	char path[GAME_PATH_MAX];      // the DLL that is built (--game), whose date is watched ("" = none)
	char lock_path[GAME_PATH_MAX]; // <path>.lock: there while build.bat writes the DLL
	u64 write_time;                // the date of `path` when it was last copied
	game_code_t code;              // what runs
	u32 copy_index;                // 0 or 1, of code.path: the next copy takes the other name
	b32 b_running;                 // between GameInit and GameShutdown
	u32 failed_count;              // builds that were new and did not load: whoever tells the user sees this change
	f64 lock_seen_ms;              // since when a new DLL waits for its lock to go (0 = it does not)
	b32 b_lock_warned;
	b32 b_copy_warned;             // the new DLL can not be copied yet, already logged: tried again every frame
	actor_manager_t *actors;       // what engine_api_t moves while the game runs
	game_memory_t memory;
	engine_api_t api;
};

/** Takes the game's memory from `memory` (all of it, for good) and fills the engine_api_t. The stubs until a load. */
global_f void
GameLoaderInit(game_loader_t *loader, arena_t *memory, actor_manager_t *actors);

/** The first load: the DLL at `path` from now on (a copy of it). It does not start the game. Deletes the copies that
 * engines no longer running left behind. False (logged): it could not, and the game is the stubs. */
global_f b32
GameLoaderLoad(game_loader_t *loader, char *path);

/** Start of a frame: true if the DLL was built again and its new code is in. If the game was running it is stopped now,
 * and the level is as it left it: whoever runs it puts the level back before starting it again. */
global_f b32
GameLoaderHotReload(game_loader_t *loader);

/** Stops the game, back to the stubs, and the copy deleted. */
global_f void
GameLoaderUnload(game_loader_t *loader);

global_f b32
GameLoaderIsLoaded(game_loader_t *loader);

/** A frame of the game, while the engine owns the mailbox. The first one after a stop starts it before: its memory
 * emptied and GameInit. */
global_f void
GameLoaderUpdate(game_loader_t *loader, input_t *input, f32 dt);

/** Another level is in place (its actors are there). Nothing if the game is not running: it will start with it. */
global_f void
GameLoaderLevelLoaded(game_loader_t *loader);

/** GameShutdown. Nothing if the game is not running. */
global_f void
GameLoaderStop(game_loader_t *loader);
