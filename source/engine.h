/* date = January 22nd 2026 6:30 pm */

#include "core.h"

#include "renderer.h"

#include "engine_shared_data.h"



#include "component.h"
#include "mesh.h"
#include "sprite.h"
#include "actor.h"
#include "actor_manager.h"
#include "level_file.h" // live_level_t
#include "assets.h"     // asset_registry_t
#include "asset_manager.h"
#include "engine_api.h"
#include "game_api.h"
#include "game_module.h"
#include "subsystem.h"
#include "level.h"

////////// Main Engine API //////////

struct frame_pipeline_t;

#define SCREENSHOT_PATH_MAX 260
#define SCREENSHOT_FOLDER   "../screenshots" // relative to bin/, the working directory

/** Screenshots to PNG: F12 while playing, or automatic from the command line
 *  (--screenshot <path.png> [--frames N]: renders N frames, saves the image and quits). */
struct engine_screenshot_t
{
	char path[SCREENSHOT_PATH_MAX]; // read by the render thread while b_in_flight is 1
	volatile s32 b_in_flight;       // 1 from the request until the render thread has written the file

	b32 b_auto_requested;           // command line mode (--screenshot): asked already, quit once written
};

/* Process exit codes: what the tests (and scripts) launching the game check. */
enum enum_engine_exit_code
{
	EngineExitCode_Ok = 0,
	EngineExitCode_LevelLoadFailed = 1, // the starting level could not be loaded (the game ran with an empty map)
	EngineExitCode_DumpFailed = 2,      // --dump could not be written
	EngineExitCode_BadCommandLine = 3,  // unknown or malformed argument: the game does not start
	EngineExitCode_GameLoadFailed = 4,  // the game (--game, game.dll) could not be loaded: nothing runs
	EngineExitCode_TraceFailed = 5,     // --trace could not be written
	EngineExitCode_ToolFailed = 6,      // --tool could not start (no GPU, no UI)
};


/* Building game.dll while the engine runs (EngineBuildGame): build.bat dll in the mode of this executable, without
 * waiting for it. When it ends its output goes to the log (LogBuild) and the hot reload takes the new DLL. */
#define GAME_BUILD_FOLDER      ".."                      // engine/, where build.bat is (relative to bin/)
#define GAME_BUILD_LOGS_FOLDER "../logs"
#define GAME_BUILD_OUTPUT_PATH "../logs/build_game.log"  // what the last build wrote, whole

enum enum_game_build_result
{
	GameBuild_None = 0,  // none has finished yet
	GameBuild_Succeeded,
	GameBuild_Failed,    // it did not compile, or could not start
};

struct game_build_t
{
	platform_process_t *process; // the build running, 0 = none
	u32 result;                  // enum_game_build_result, of the last one that finished
	u32 finished_count;          // builds that finished: whoever waits for one sees this change
};

/* Recording telemetry (trace.h): F9, or --trace <path> for the whole run. Engine thread only. */
struct engine_trace_t
{
	char path[TRACE_PATH_MAX];       // where this recording goes, "" = the next free name in TRACE_FOLDER
	char saved_path[TRACE_PATH_MAX]; // where the last one went
	u32 started_count;               // whoever tells the user sees these change
	u32 saved_count;
	u32 failed_count;                // could not be saved, or not even started
	b32 b_was_full;                  // the last one stopped by itself: no more room
};

struct engine_t
{
	window_t main_window;
	volatile bool is_running; // written by the engine thread, read by the render thread
	engine_shared_data_t shared_data;

	frame_pipeline_t *frame_pipeline;

	subsystem_collection_t subsystems; // SUBSYSTEM(engine, X): actors, assets, the game module... (subsystem.h)

	engine_screenshot_t screenshot;
	engine_trace_t trace;
	s32 exit_code; // enum_engine_exit_code, returned by EngineRun
	
	b32 b_debug_grid; // engine thread only, copied into every frame_data_t
	u32 view;               // enum_render_view (F2, --view), engine thread only, copied into every frame_data_t
	u32 selected_entity_id; // outlined on screen; written by the editor. Engine thread only, copied every frame
	u32 isolated_entity_id; // only this entity is drawn and picked (the editor's isolated view), with the grid;
	                        // ENTITY_ID_NONE = everything. Written by the editor, copied every frame

	b32 b_game_reloaded;     // new code came in and the game stopped: whoever runs it (editor or engine) puts the level back
	game_build_t game_build; // building game.dll from the editor (EngineBuildGame). Engine thread only
	b32 b_unsaved_changes;   // written by whoever edits (the editor): Esc asks twice before quitting
	b32 b_quit_armed;        // the first Esc with unsaved changes was pressed
	b32 b_keyboard_captured; // written by whoever types (the editor's UI) at the end of its frame: the next frame the
	                         // engine keys that are text or editing (Esc, G) are not the engine's
};

/** Engine thread, during input / update: the UI drawing list of the frame being built (ui_draw.h), in pixels.
 * Emptied at the start of every frame, like the debug shapes. */
global_f ui_draw_list_t*
EngineUIDraw(engine_t *engine);

/** Engine thread, during input / update: the debug drawing list of the frame being built (debug_draw.h).
 * Emptied at the start of every frame: draw again every frame what has to stay on screen. */
global_f debug_draw_list_t*
EngineDebugDraw(engine_t *engine);

/** Engine thread: the level file -> actors and camera (the Level subsystem's live). At start, into an empty world; later,
 * EngineRequestLevel.
 * False if it failed: the map is then empty or incomplete and the level cannot be saved. */
global_f b32
EngineLoadLevel(engine_t *engine, char *path);

/** Engine thread, during input / update: this level in place of the one on screen, from the next frame on (see
 * level_change_t). The last request wins. False if its file cannot be read: nothing changes and reason (optional) says why,
 * valid until the next request. */
global_f b32
EngineRequestLevel(engine_t *engine, char *path, char **reason = 0);

/** The same, to an empty level without a file. */
global_f void
EngineNewLevel(engine_t *engine);

/** The same, to a copy of a level that was live (LevelCapture) and of what the Level's live was then: the editor's Stop. */
global_f void
EngineRestoreLevel(engine_t *engine, level_desc_t *level, live_level_t *live);

/** Engine thread: what is on screen -> a new file, <ASSETS_LEVELS_FOLDER>/<name>.level, which is then the level being
 * edited. Never over a file that exists. False: reason (optional) says why. */
global_f b32
EngineSaveLevelAs(engine_t *engine, char *name, char **reason = 0);

/** Engine thread: finds the project's assets again (ASSETS_ROOT) into the AssetRegistry subsystem. At start, and when the editor
 * asks (Refresh). */
global_f b32
EngineScanAssets(engine_t *engine);

/** The animations in use whose file changed (the animation tool saved it) are read again: AnimationsManagerReload. The assets are
 * scanned first: the new one may use a sheet that has just been imported. */
global_f u32
EngineReloadAnimations(engine_t *engine, u32 *failed);

/** Engine thread: an .asset for every file that has none (AssetRegistryImport), and they are in the AssetRegistry. */
global_f u32
EngineImportAssets(engine_t *engine);

/** A new addon shape asset in data/addons/ (AddonShapesNew), already in the registry. */
global_f string_t*
EngineNewAddonShape(engine_t *engine, char *name, addon_shape_t *copy_from, char **reason = 0);

/** Writes what was painted since the last time. With the level: EngineSaveLevel and EngineSaveLevelAs do it. */
global_f b32
EngineSaveAddonShapes(engine_t *engine, char **reason);

/** Engine thread: the actor -> a new actor asset named after it (ActorAssetSaveNew, in ASSETS_ACTORS_FOLDER), and it
 * is in the AssetRegistry. Returns its path, 0 if it could not be saved (reason, optional: why). The actor does not change. */
global_f string_t*
EngineSaveActorAsset(engine_t *engine, actor_t *actor, char **reason = 0);

/** Engine thread: the actor -> this actor asset, written over. The actors made from it do not change. */
global_f b32
EngineUpdateActorAsset(engine_t *engine, string_t *path, actor_t *actor);

/** Engine thread, while it owns the mailbox: the live actors and camera -> the file of the Level's live. Refused if the level
 * did not load cleanly (LiveLevelSave; reason, optional: why). Clears b_unsaved_changes when it saves. */
global_f b32
EngineSaveLevel(engine_t *engine, char **reason = 0);

/** Engine thread: a frame of play: the game's update (GameUpdate, with this frame's input; the first one after
 * EngineGameStop starts the game before, from zero) and the engine's own logic that runs while playing (the camera moves with the input: engine logic, the game has nothing to do with it).
 * The engine build every frame, the editor in Play. */
global_f void
EngineGameUpdate(engine_t *engine, f32 dt);

/** Engine thread: the game stops (GameShutdown), nothing if it was not running. The editor's Stop. */
global_f void
EngineGameStop(engine_t *engine);

/** Engine thread: starts building game.dll (build.bat dll, debug or release like this executable), in the background.
 * False if one is already running or it could not start (then it counts as finished and failed). Its output:
 * GAME_BUILD_OUTPUT_PATH and, when it ends, the log. */
global_f b32
EngineBuildGame(engine_t *engine);

/** Engine thread: starts recording telemetry, to path (0 = the next free name in TRACE_FOLDER). */
global_f b32
EngineStartTrace(engine_t *engine, char *path);

/** Engine thread: stops recording and saves it: engine->trace.saved_path. False if nobody was recording, or it could
 * not be saved. */
global_f b32
EngineStopTrace(engine_t *engine);

/** Engine thread: frame_data_t::frame_number of the frame being built (1 for the first one). */
global_f u32
EngineFrameNumber(engine_t *engine);

/** Engine thread, during input / update: asks which entity is drawn at pixel (x, y) of the drawing area in this
 * frame (the last call of the frame wins). The answer arrives 1-3 frames later: RendererGetPickResult. */
global_f void
EngineRequestPick(engine_t *engine, s32 x, s32 y);

/** Engine thread, only while it owns the mailbox (input/update). Saves the internal image of this frame
 * as a PNG at path. Returns false if another screenshot is still being written. */
global_f b32
EngineRequestScreenshot(engine_t *engine, char *path);

/** Same, with the next free name: screenshots/shot_000.png, shot_001.png... */
global_f b32
EngineRequestScreenshotNextName(engine_t *engine);
///////////////////////////
