/* date = December 18th 2026 */

/* The engine's side of game_api.h: loads game.dll (--game), gives it its memory (the sandbox `game`) and the
 * engine_api_t, and calls it. Engine thread only.
 *
 * Hot reload: the engine never loads the DLL that is built, but a copy of it (loaded/game_<pid>.dll), so the linker can
 * write a new one while the engine runs. At the start of every frame GameLoaderHotReload looks at the DLL's date: when
 * it changes, and build.bat has finished writing it (no <dll>.lock), the copy is swapped for the new one between two
 * frames and the new code goes on with the same memory.
 *
 * Without a DLL that loads (missing, not a library, built for another GAME_API_VERSION, an export missing), the game is
 * stubs that do nothing: the engine goes on. Whoever loads decides what that means (EngineInit: exit code 4). A reload
 * that does not load: stubs until the next build that does. */

#define GAME_PATH_MAX       260
#define GAME_TRANSIENT_SIZE Megabyte(16) // of the sandbox; the rest is the permanent memory
#define GAME_LOADED_FOLDER  "loaded"     // the copies that are loaded, relative to bin/

enum enum_game_function
{
	GameFunction_Init,
	GameFunction_Update,
	GameFunction_Shutdown,

	GameFunction_Num
};

struct game_loader_t
{
	char path[GAME_PATH_MAX];          // the DLL that is built (--game), whose date is watched ("" = none)
	char loaded_path[GAME_PATH_MAX];   // its copy, the one loaded (loaded/game_<pid>.dll: one per running engine)
	char lock_path[GAME_PATH_MAX];     // <path>.lock: there while build.bat writes the DLL
	u64 write_time;                    // the date of `path` when it was last copied
	u32 state_size;                    // GameStateSize of the last DLL that loaded (0 = none yet)
	platform_library_t *library;       // 0: the stubs
	void *functions[GameFunction_Num]; // enum_game_function: the DLL's, or the stubs
	game_memory_t memory;
	engine_api_t api;
};

/** Takes the game's memory from `memory` (all of it, for good) and fills the engine_api_t. The stubs until a load. */
global_f void
GameLoaderInit(game_loader_t *loader, arena_t *memory);

/** The first load: the DLL at `path` from now on (a copy of it), in place of the one there is. Deletes the copies that
 * engines no longer running left behind. False (logged): it could not, and the game is the stubs. */
global_f b32
GameLoaderLoad(game_loader_t *loader, char *path);

/** Start of a frame, while the engine owns the mailbox: if the DLL was built again, its new code. If the state's size
 * changed, the memory goes back to zero and GameInit runs again (logged). */
global_f void
GameLoaderHotReload(game_loader_t *loader);

/** Back to the stubs, and the copy deleted. The memory stays as it is. */
global_f void
GameLoaderUnload(game_loader_t *loader);

global_f b32
GameLoaderIsLoaded(game_loader_t *loader);

/** The game's GameInit / GameUpdate / GameShutdown (game_api.h), or its stub. */
global_f void
GameLoaderGameInit(game_loader_t *loader);

global_f void
GameLoaderGameUpdate(game_loader_t *loader, input_t *input, f32 dt);

global_f void
GameLoaderGameShutdown(game_loader_t *loader);
