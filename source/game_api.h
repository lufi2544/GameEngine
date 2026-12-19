/* date = December 18th 2026 */

/* The border between the engine (editor.exe, engine.exe) and the game (game.dll), Handmade style.
 *
 * The game is a DLL the engine loads (game_loader.h). It does not include the engine: global_f is static and everything
 * is one translation unit, so a DLL that included it would get its own copy of every global (g_engine, g_log,
 * g_memory...), empty. What it can do is in two things the engine hands over on every call:
 *   - game_memory_t: the only memory the game has. Its state goes at the start of `permanent`;
 *   - engine_api_t (engine_api.h): the engine functions it may call.
 *
 * A game starts (GameInit) and stops (GameShutdown) as many times as the engine wants: Play and Stop in the editor, and
 * new code (a reload stops the game, it never goes on with the memory of the old code). Every start finds its memory
 * empty. While nobody plays, no game code runs: the level being edited is the editor's.
 *
 * Rules for the game's code (source/game/):
 *   - never g_memory nor SCRATCH_ARENA (in the DLL they are an empty copy): its own arenas only;
 *   - no state in globals of the DLL: a start does not set them back. It goes in game_memory_t;
 *   - the input only through the input_t of GameUpdate (InputIsKeyPressed(input, key)...): g_input and its wrappers
 *     (IsKeyPressed(key)) are in input.h, which the DLL does not include;
 *   - the engine's functions only through engine_api_t.
 *
 * Whoever includes this has included mayorana.h, math_lib.h, input_keys.h and engine_api.h before. */

// Of both sides: what the DLL exports here and engine_api_t. A DLL built against another version is refused.
#define GAME_API_VERSION 6

struct game_memory_t
{
	arena_t permanent; // the game's state at the start (game_state_t). All zero when the game starts
	arena_t transient; // whatever the game wants: it empties it itself (reset_arena). NOT zero when the game starts
};

/* What both sides must agree on, as each one was built: the DLL's has to be the same as the engine's. The sizes catch a
 * struct that changed without GAME_API_VERSION + 1 (not all: two members swapped have the same size). */
struct game_api_info_t
{
	u32 version;
	u32 memory_size;
	u32 api_size;
	u32 input_size;
	u32 transform_size;
};

global_f game_api_info_t
GameApiInfoOfThisBuild()
{
	game_api_info_t info = {};
	info.version = GAME_API_VERSION;
	info.memory_size = sizeof(game_memory_t);
	info.api_size = sizeof(engine_api_t);
	info.input_size = sizeof(input_t);
	info.transform_size = sizeof(transform_t);
	return info;
}

/* What game.dll exports (with GAME_EXPORT, by these names). Engine thread only. Each signature is written once: it gives
 * the DLL's function, the pointer type and the engine's stub. */

// GameApiInfoOfThisBuild(), from the DLL's side.
#define GAME_API_INFO(name) void name(game_api_info_t *info)
// The game starts: the level is loaded, its actors are there and can be moved.
#define GAME_INIT(name) void name(game_memory_t *memory, engine_api_t *api)
// One frame of the game. input = this frame's input (input_keys.h), only to read.
#define GAME_UPDATE(name) void name(game_memory_t *memory, engine_api_t *api, input_t *input, f32 dt)
// Another level took the place of the one on screen while the game runs: the actors it knew are gone, the new ones are
// there. Not for the level the game starts with (GameInit).
#define GAME_LEVEL_LOADED(name) void name(game_memory_t *memory, engine_api_t *api)
// The game stops (only if it had started). The actors are no longer the game's: engine_api_t refuses to touch them.
#define GAME_SHUTDOWN(name) void name(game_memory_t *memory, engine_api_t *api)

typedef GAME_API_INFO(game_api_info_function_t);
typedef GAME_INIT(game_init_t);
typedef GAME_UPDATE(game_update_t);
typedef GAME_LEVEL_LOADED(game_level_loaded_t);
typedef GAME_SHUTDOWN(game_shutdown_t);

// With g++ and clang everything else stays inside the .so because it is built with -fvisibility=hidden (build_linux.sh).
#ifdef _MSC_VER
#define GAME_EXPORT extern "C" __declspec(dllexport)
#else
#define GAME_EXPORT extern "C" __attribute__((visibility("default")))
#endif // _MSC_VER
