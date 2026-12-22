/* date = December 20th 2026 */

/* Game modes (game_mode_types.h): the engine ticks the one in use, the game says what each one does. Subsystem GameModeManager,
 * engine thread only.
 *
 * Which one: the level's (level_t::game_mode, a name; game_mode "Battle" in the file), or the game's default if the level says
 * nothing or a name the game does not have. While the game runs, GameModeManagerRequest changes it at the start of the next frame.
 *
 * Its state: one block that the game takes from its own permanent memory, GAME_MODE_STATE_MAX_SIZE, and gives to the manager when it
 * registers its modes. Only one mode is in use at a time, so they all use the same block, one after the other: at each begin the
 * manager zeroes what that mode declared and passes it in game_mode_frame_t::state. What lasts between modes is in the game's own
 * state, not here.
 *
 * Its callbacks are code of the DLL: when the game stops they are forgotten (GameModeManagerForget), as its input listeners. */

struct game_mode_t
{
	b32 b_registered;
	u32 state_size;
	game_mode_callback_t begin;
	game_mode_callback_t update;
	game_mode_callback_t end;
};

struct game_mode_manager_t
{
	game_mode_t modes[GAME_MODE_TYPES_MAX]; // by type
	void *context;                          // what the game gave with them (its state)
	u8 *state_memory;                       // the block, the game's memory
	u32 state_size;
	arena_t *scratch;                       // the game's temporary memory, for its callbacks
	u32 active;                             // the one in use, 0 = none (the game does not run)
	u32 requested;                          // to be in use from the next update, 0 = none
	engine_shared_data_t *shared_data;
	camera_t *camera;                       // this frame's, for the callbacks (GameModeManagerSetDraw)
	debug_draw_list_t *world_overlay;
	debug_draw_list_t *debug_draw;
	b32 b_ui_has_mouse;                     // this frame's (GameModeManagerSetUIHasMouse)
};

/** A subsystem (subsystem.h): nothing registered, none in use. memory: not used. */
global_f b32
GameModeManagerInit(game_mode_manager_t *game_mode_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** What each of the game's modes does (from GameInit): a table, all at once, the block of the game's memory their states use, and
 * the game's temporary memory its callbacks get (game_mode_frame_t::scratch).
 * A row of a mode the game did not declare (GameModuleData), or whose state does not fit in the block, is left out (logged). Returns how
 * many were registered. */
global_f u32
GameModeManagerRegister(game_mode_manager_t *game_mode_manager, game_mode_callbacks_desc_t *callbacks, u32 count,
                        void *state_memory, u32 state_size, arena_t *scratch, void *context);

/** From the next update this one is in use (the one in use ends, this one begins). The same one again starts it over. False (logged)
 * if it is not registered. */
global_f b32
GameModeManagerRequest(game_mode_manager_t *game_mode_manager, u32 type);

/** Where the modes draw this frame: the camera and the lists of the frame being written. Every frame, before the game. */
global_f void
GameModeManagerSetDraw(game_mode_manager_t *game_mode_manager, camera_t *camera, debug_draw_list_t *world_overlay,
                       debug_draw_list_t *debug_draw);

/** Whether the mouse is a UI's this frame (the game's or the editor's): the modes do not take its clicks on the world. */
global_f void
GameModeManagerSetUIHasMouse(game_mode_manager_t *game_mode_manager, b32 b_ui_has_mouse);

/** The one in use, 0 = none. */
global_f u32
GameModeManagerActive(game_mode_manager_t *game_mode_manager);

/** The game started, or another level is in: the level's mode begins (by its name; 0 or one the game does not have: its default). */
global_f void
GameModeManagerStart(game_mode_manager_t *game_mode_manager, name_t level_game_mode);

/** One frame: first a mode that was requested, then the update of the one in use. */
global_f void
GameModeManagerUpdate(game_mode_manager_t *game_mode_manager, input_t *input, f32 dt);

/** The one in use ends; none in use after this. */
global_f void
GameModeManagerStop(game_mode_manager_t *game_mode_manager);

/** The game stopped: what it registered goes (its callbacks and its block are the DLL's). */
global_f void
GameModeManagerForget(game_mode_manager_t *game_mode_manager);
