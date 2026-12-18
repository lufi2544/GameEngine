/* date = December 18th 2026 */

/* The border between the engine (editor.exe, engine.exe) and the game (game.dll), Handmade style.
 *
 * The game is a DLL the engine loads (game_loader.h). It does not include the engine: global_f is static and everything
 * is one translation unit, so a DLL that included it would get its own copy of every global (g_engine, g_log,
 * g_memory...), empty. What it can do is in two things the engine hands over on every call:
 *   - game_memory_t: the only memory the game has. Its state goes at the start of `permanent`. The engine never moves
 *     it nor empties it: after a reload the new code goes on with the same bytes (unless the state's size changed:
 *     GameStateSize);
 *   - engine_api_t (engine_api.h): the engine functions it may call.
 *
 * Rules for the game's code (source/game/):
 *   - never g_memory nor SCRATCH_ARENA (in the DLL they are an empty copy): its own arenas only;
 *   - the input only through the input_t of GameUpdate (InputIsKeyPressed(input, key)...): g_input and its wrappers
 *     (IsKeyPressed(key)) are in input.h, which the DLL does not include;
 *   - nothing in game memory that points into the DLL (functions, string literals): a reload moves the code;
 *   - the engine's functions only through engine_api_t.
 *
 * Whoever includes this has included mayorana.h, input_keys.h and engine_api.h before. */

// Of both sides: what the DLL exports here and engine_api_t. A DLL built against another version is refused.
#define GAME_API_VERSION 2

struct game_memory_t
{
	arena_t permanent; // the game's state at the start (game_state_t); never emptied by the engine
	arena_t transient; // whatever the game wants: it empties it itself (reset_arena)
};

/* What game.dll exports (with GAME_EXPORT, by these names). Engine thread only. Init and Update run while the engine
 * owns the mailbox (the game can move actors); Shutdown runs after the last frame, without it: it must not touch actors
 * or send anything to the renderer. Each signature is written once: it gives the DLL's function, the pointer type and
 * the engine's stub. */

// The GAME_API_VERSION the DLL was built with.
#define GAME_API_VERSION_FUNCTION(name) u32 name()
// sizeof the game's state (game_state_t). A reload that changes it can not go on with the old bytes: the engine warns,
// sets the memory to zero and calls GameInit again.
#define GAME_STATE_SIZE_FUNCTION(name) u32 name()
// Once, when the engine starts: the level is already loaded. Memory is all zero the first time.
#define GAME_INIT(name) void name(game_memory_t *memory, engine_api_t *api)
// One frame of the game. input = this frame's input (input_keys.h), only to read.
#define GAME_UPDATE(name) void name(game_memory_t *memory, engine_api_t *api, input_t *input, f32 dt)
// The engine quits (only if Init ran). No actors nor render commands here.
#define GAME_SHUTDOWN(name) void name(game_memory_t *memory, engine_api_t *api)

typedef GAME_API_VERSION_FUNCTION(game_api_version_t);
typedef GAME_STATE_SIZE_FUNCTION(game_state_size_t);
typedef GAME_INIT(game_init_t);
typedef GAME_UPDATE(game_update_t);
typedef GAME_SHUTDOWN(game_shutdown_t);

#define GAME_EXPORT extern "C" __declspec(dllexport)
