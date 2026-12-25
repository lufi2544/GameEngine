/* date = December 20th 2026 */

/* Game modes (game_mode_types.h): the engine ticks the one in use, the game says what each one does. Subsystem GameModeManager,
 * engine thread only.
 *
 * A level is played with a GameMode asset (level_t::game_mode, its path), which says the rules it has by their name:
 *
 *     data/game_modes/battle.asset    asset GameMode { mode "Battle" blueprint "../data/blueprints/battle.asset" }
 *
 * Its blueprint is told what happens to the mode (MY_FUNCTION(Event, GameMode=Battle); of any of them, OnModeBegin and OnModeEnd): it is of no
 * actor, and what it was doing and its properties go when the mode ends.
 *
 * Several can have the same rules. Which one: the level's; without it (or if it is not right), the configuration's (game.game_mode);
 * without that one, the rules the game says are its default, with no asset. While the game runs, GameModeManagerRequestAsset changes it
 * at the start of the next frame.
 *
 * Its state: one block that the game takes from its own permanent memory, as big as the biggest (GameModuleRegister, generated), and gives to the manager when it
 * registers its modes. Only one mode is in use at a time, so they all use the same block, one after the other: at each begin the
 * manager zeroes what that mode declared and passes it in game_mode_frame_t::state. What lasts between modes is in the game's own
 * state, not here.
 *
 * Its callbacks are code of the DLL: when the game stops they are forgotten (GameModeManagerForget), as its input listeners. */

/* asset GameMode, a Data Asset: what a level is played with. */
MY_STRUCT()
struct game_mode_asset_t
{
	MY_PROPERTY(Required)
	name_t mode;            // the rules, one of the modes the game declares (GameModuleData): "Battle"

	MY_PROPERTY()
	soft_asset_t blueprint; // a Blueprint: what else happens while it is in use; none: nothing
};

struct game_mode_t
{
	b32 b_registered;
	u32 state_size;
	game_mode_callback_t begin;
	game_mode_callback_t update;
	game_mode_callback_t end;
};

/* What the game registers when it starts (GameModeManagerRegister) and what it puts in use: all of it goes when it stops
 * (GameModeManagerForget). */
struct game_mode_registered_t
{
	game_mode_t modes[GAME_MODE_TYPES_MAX]; // by type
	u8 *state_memory;                       // the block, the game's memory
	u32 state_size;
	game_memory_t *memory;                  // the game's, for its callbacks
	u32 active;                             // the one in use, 0 = none (the game does not run)
	soft_asset_t active_asset;              // the GameMode asset it is in use by, none = none (its rules alone)
	u32 requested;                          // to be in use from the next update, 0 = none
	soft_asset_t requested_asset;           // ... and by which asset
};

struct game_mode_manager_t
{
	game_mode_registered_t registered;
	engine_shared_data_t *shared_data;
	camera_t *camera;                       // this frame's, for the callbacks (GameModeManagerSetDraw)
	debug_draw_list_t *world_overlay;
	debug_draw_list_t *debug_draw;
	b32 b_ui_has_mouse;                     // this frame's (GameModeManagerSetUIHasMouse)

	// The modes there are, added (a module's: what the game declares, in its memory; GameModeManagerAddModes): number and name each.
	game_mode_type_desc_t *mode_types;      // in the order they were declared
	u32 mode_count;
	u32 mode_default;                       // the one used when no asset says it, 0 = none
};

/** A subsystem (subsystem.h): nothing registered, none in use. memory: not used. */
global_f b32
GameModeManagerInit(game_mode_manager_t *game_mode_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** What each of the game's modes does (from GameInit): a table, all at once, the block of the game's memory their states use, and
 * that memory, which its callbacks get (game_mode_frame_t::memory).
 * A row of a mode the game did not declare (GameModuleData), or whose state does not fit in the block, is left out (logged). Returns how
 * many were registered. */
MY_GAME_API()
global_f u32
GameModeManagerRegister(game_mode_manager_t *game_mode_manager, game_mode_callbacks_desc_t *callbacks, u32 count,
                        void *state_memory, u32 state_size, game_memory_t *memory);

/** From the next update these rules are in use, by no asset (the one in use ends, this one begins). The same one again starts it over.
 * False (logged) if it is not registered. */
MY_GAME_API()
global_f b32
GameModeManagerRequest(game_mode_manager_t *game_mode_manager, u32 type);

/** The same with a GameMode asset: its rules, and it is the asset in use. False (logged) if it is not right. */
MY_GAME_API()
global_f b32
GameModeManagerRequestAsset(game_mode_manager_t *game_mode_manager, soft_asset_t asset);

/** Where the modes draw this frame: the camera and the lists of the frame being written. Every frame, before the game. */
global_f void
GameModeManagerSetDraw(game_mode_manager_t *game_mode_manager, camera_t *camera, debug_draw_list_t *world_overlay,
                       debug_draw_list_t *debug_draw);

/** Whether the mouse is a UI's this frame (the game's or the editor's): the modes do not take its clicks on the world. */
global_f void
GameModeManagerSetUIHasMouse(game_mode_manager_t *game_mode_manager, b32 b_ui_has_mouse);

/** The one in use, 0 = none. */
MY_GAME_API()
global_f u32
GameModeManagerActive(game_mode_manager_t *game_mode_manager);

/** The GameMode asset in use, SOFT_ASSET_NONE = none. */
global_f soft_asset_t
GameModeManagerActiveAsset(game_mode_manager_t *game_mode_manager);

/** The blueprint of the GameMode asset in use, if its rules are these (0 = whichever they are). SOFT_ASSET_NONE = none. What the events of a
 * game mode ask. */
MY_GAME_API()
global_f soft_asset_t
GameModeManagerActiveBlueprint(game_mode_manager_t *game_mode_manager, u32 type);

/** The state of this mode, if it is the one in use and has one; 0 if not (the block is another's). */
global_f void*
GameModeManagerActiveState(game_mode_manager_t *game_mode_manager, u32 type);

/** The game started, or another level is in: the level's mode begins, by the path of its GameMode asset (none, or one that is not right:
 * the default). */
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

/** The modes there are from now on (number and name each, checked by whoever adds them), in their order, and the default. Not copied:
 * whoever adds them keeps them while they are added. */
global_f void
GameModeManagerAddModes(game_mode_manager_t *game_mode_manager, game_mode_type_desc_t *mode_types, u32 count, u32 default_mode);

/** No modes: nothing to start. */
global_f void
GameModeManagerRemoveAddedModes(game_mode_manager_t *game_mode_manager);

/** A mode's name by its number, 0 if there is no such mode. */
global_f char*
GameModeManagerModeName(game_mode_manager_t *game_mode_manager, u32 type);

/** By the name an asset says ("Battle"): its number, 0 if there is none. */
global_f u32
GameModeManagerFindModeByName(game_mode_manager_t *game_mode_manager, name_t name);

/** The rules the game says are its default, 0 if there are none. */
global_f u32
GameModeManagerDefaultMode(game_mode_manager_t *game_mode_manager);

/** The modes in their order: idx < GameModeManagerModeCount(), each one's number. For lists (the editor). */
global_f u32
GameModeManagerModeCount(game_mode_manager_t *game_mode_manager);

global_f u32
GameModeManagerModeAt(game_mode_manager_t *game_mode_manager, u32 idx);
