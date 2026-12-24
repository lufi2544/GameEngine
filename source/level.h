/* date = December 19th 2026 */

/* The level on screen, as a subsystem (subsystem.h): which file it is, the change to another one in progress and its
 * ambient light. Loading, saving and changing it is the engine's (EngineLoadLevel, EngineRequestLevel...): this is its
 * state. Engine thread only. */

/* Another level in place of the one on screen (EngineRequestLevel, EngineNewLevel, EngineRestoreLevel), in steps, each at
 * the start of a frame:
 *   1. the actors of now are destroyed;
 *   2. ACTOR_REUSE_DELAY_FRAMES later, when the render thread is done with them and their ids are free, the new ones
 *      are made. Until then the world is empty (b_emptied): neither the game nor the editor work on it;
 *   3. the frame after, the meshes and textures nobody uses any more are unloaded (what both levels use stays). A frame
 *      of its own: the commands of a full level and of unloading another one might not fit together in the mailbox.
 * The new level is read whole before 1: if its file is broken, the one on screen stays. */
struct level_change_t
{
	level_desc_t *level;    // what comes (its sandbox, allocated once)
	live_level_t live;      // its path; state: LiveLevel_None = what loading it says
	b32 b_active;
	b32 b_emptied;
	b32 b_unload;
	b32 b_unload_before;    // what the level of now uses is let go of before making the new one, also what both use: it is read again
	name_t requested;       // the path of the one the game asked for (LevelRequestChange): read at the start of the next frame; none = nothing asked
	char error[SERIALIZER_ERROR_MAX]; // why the last request was refused
};

struct level_t
{
	live_level_t live;       // the level on screen: EngineLoadLevel / EngineSaveLevel
	level_change_t change;
	lighting_t lighting;     // its ambient light, copied into every frame
	name_t game_mode;     // the game mode it is played with, by name (game_mode.h); none = the game's default
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h): no level, the default light; the level_desc_t of a change, from memory. False (logged) if
 * it does not fit. shared_data: not used. */
global_f b32
LevelInit(level_t *level, arena_t *memory, engine_shared_data_t *shared_data);

/** Another level, by its name ("city"), in place of the one on screen: for the game (engine_api.h), which has no engine_t. Its file is looked
 * for in the asset registry: false (logged) if there is no level called that. Only noted: the engine reads it at the start of the next
 * frame (EngineUpdateLevelChange), and the game is told when it is there (GameLevelLoaded). If the file is broken, the log says why and
 * the level on screen stays. Asked twice in a frame, the last one. */
MY_GAME_API()
global_f b32
LevelRequestChange(engine_shared_data_t *shared_data, char *name);

/** Forgets what the game asked for and nobody has read yet (the game stops: its level is no longer wanted). */
global_f void
LevelForgetRequest(engine_shared_data_t *shared_data);
