/* date = December 20th 2026 */

/* What the engine and game.dll agree on about game modes (game_mode.h): only types, game.dll includes it too.
 *
 * A game mode is the rules of a part of the game (exploring, a fight...). The game says which ones there are (GameModuleData: a number
 * and a name each, so the editor lists them without running game code) and, when it starts, what each one does (its callbacks and
 * the size of its state: GameModeManagerRegister). The engine ticks the one in use. */

#define GAME_MODE_TYPES_MAX 16 // a game mode's number: 1 .. GAME_MODE_TYPES_MAX - 1 (0 = none)

struct camera_t;          // camera.h: the game passes it on (DebugDrawLine), it does not read it
struct debug_draw_list_t; // debug_draw_types.h
struct game_memory_t;     // game_api.h

/* One of the game's modes, as GameModuleData declares it. */
struct game_mode_type_desc_t
{
	u32 type;   // the game's enum, from 1
	char *name; // what a level says: game_mode "Battle"
};

/* What a game mode's callbacks get. */
struct game_mode_frame_t
{
	engine_shared_data_t *shared_data;
	input_t *input;  // this frame's (update only; 0 in begin and end)
	f32 dt;          // 0 in begin and end
	u32 type;        // the game mode this is
	game_memory_t *memory; // the game's: permanent until it stops, transient until the end of the callback (SCRATCH_ARENA(&frame->memory->transient))
	// Where it draws this frame (engine_api: DebugDrawTriangle, DebugDrawLine), 0 outside a frame of the game:
	camera_t *camera;                 // the frame's camera (lines face it)
	debug_draw_list_t *world_overlay; // painted on the world, behind what stands on it (the tiles of a board)
	debug_draw_list_t *debug_draw;    // on top of everything (to debug)
	b32 b_ui_has_mouse;               // the mouse is a UI's this frame (the game's or the editor's): a click is not on the world
};

// state: its struct, in the block the game gave to the manager, all zero at its begin.
typedef void (*game_mode_callback_t)(game_mode_frame_t *frame, void *state);

/* What one game mode does: a row of the table the game registers (GameModeManagerRegister). Generated from its state,
 * MY_STRUCT(GameMode=Battle, Callbacks=(Begin, Update, End)), with the enum and the names: somebody writes BattleModeOnUpdate(frame, battle). */
struct game_mode_callbacks_desc_t
{
	u32 type;
	u32 state_size;              // how much of the block its state takes
	game_mode_callback_t begin;  // it starts: its state is zero. 0 = nothing
	game_mode_callback_t update; // every frame while it is the one in use
	game_mode_callback_t end;    // it ends: another mode, another level, the game stops
};
