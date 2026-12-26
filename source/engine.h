/* date = January 22nd 2026 6:30 pm */

#include "core.h"

#include "renderer.h"

#include "engine_shared_data.h"



#include "actor_types.h" // handles, actor_t: apart, for game.dll
#include "config_types.h"  // the configuration's categories and CONFIG(shared_data, Engine): game.dll includes it too
#include "engine_config.h" // engine_config_t: what data/engine.config says
#include "config.h"
#include "component.h"
#include "mesh.h"
#include "sprite.h"
#include "actor.h"
#include "actor_manager.h"
#include "level_file.h" // live_level_t
#include "actor_difference.h" // an actor of a level as its type plus what it has different
#include "assets.h"     // asset_registry_t
#include "asset_manager.h"
#include "blueprint_types.h" // what a function has to be for the blueprints to call it: game.dll declares its own
#include "engine_api.h"
#include "game_api.h"
#include "game_module.h"
#include "level.h"
#include "event_manager.h"
#include "input_manager.h"
#include "action_manager.h"
#include "player_controller.h"
#include "engine_view.h"
#include "engine_hotkeys.h"
#include "engine_screenshot.h"
#include "engine_trace.h"
#include "perf_overlay.h"
#include "ui.h"        // the game's UI state lives in engine_ui_t
#include "engine_ui.h"

////////// Main Engine API //////////

struct frame_pipeline_t;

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
	EngineExitCode_PackFailed = 8,      // the cooked game: its game.pack is broken, or there is neither it nor data/
	EngineExitCode_CookFailed = 9,      // --cook: something could not be cooked (the log: what), there is no pack
	EngineExitCode_ProjectFailed = 10,  // --project: there is none like that, or it does not read (project.h). Or no project was given
	EngineExitCode_ScriptFailed = 7,    // --script: badly written, or something in it was not as it says (the log: which line)
};


/* Building game.dll while the engine runs (EngineBuildGame): build.bat dll in the mode of this executable, without
 * waiting for it. Or cooking the game (EngineCookGame): one at a time, both compile it. When it ends its output goes to the log (LogBuild) and the hot reload takes the new DLL. */
#define GAME_BUILD_OUTPUT_FILE "build_game.log" // in LogsDir(): what the last build wrote, whole (built from EngineDir())
#define GAME_COOK_OUTPUT_FILE  "cook_game.log"  // ... and the last cook. What it says of the assets, whole, is in cook.log (cook.sh)

enum enum_game_build_result
{
	GameBuild_None = 0,  // none has finished yet
	GameBuild_Succeeded,
	GameBuild_Failed,    // it did not compile, or could not start
};

struct game_build_t
{
	platform_process_t *process; // the build running, 0 = none
	b32 b_cook;                  // it is, or the last one was, the cook
	u32 result;                  // enum_game_build_result, of the last one that finished
	u32 finished_count;          // builds that finished: whoever waits for one sees this change
};

struct engine_t
{
	project_t *project;       // the game that is open (project.h); 0 = none: a tool by itself, or the cooked game
	config_t *config;         // read first (ConfigBoot, config.h): what it gives the subsystems
	window_t main_window;
	window_manager_t window_manager; // that one and its children
	volatile bool is_running; // written by the engine thread, read by the render thread
	engine_shared_data_t shared_data;

	frame_pipeline_t *frame_pipeline;

	s32 exit_code; // enum_engine_exit_code, returned by EngineRun

	engine_view_t view;             // what is seen, copied into every frame (engine_view.h)
	engine_quit_t quit;             // Esc, unsaved changes and the keyboard (engine_hotkeys.h)
	engine_screenshot_t screenshot; // engine_screenshot.h
	engine_trace_t trace;           // recording telemetry (engine_trace.h)
	perf_overlay_t perf;            // the performance overlay, F3 (perf_overlay.h)
	engine_ui_t ui;                 // the UI atlas and the engine's fonts, in both builds (engine_ui.h)

	b32 b_game_reloaded;     // new code came in and the game stopped: whoever runs it (editor or engine) puts the level back
	game_build_t game_build; // building game.dll from the editor (EngineBuildGame). Engine thread only
};

/** Engine thread, during input / update: the UI drawing list of the frame being built (ui_draw.h), in pixels.
 * Emptied at the start of every frame, like the debug shapes. */
global_f ui_draw_list_t*
EngineUIDraw(engine_t *engine);

/** This frame's list of the game's UI (frame_data_t::game_ui_draw): under the editor's and the engine's. */
global_f ui_draw_list_t*
EngineGameUIDraw(engine_t *engine);

/** What the render thread will draw in this window (window_manager.h) with this frame. A child's is empty and not shown until whoever has
 * something in it says so (b_shown), every frame. */
global_f frame_data_t*
EngineWindowFrame(engine_t *engine, u32 window);

/** Engine thread, during input / update: the debug drawing list of the frame being built (debug_draw.h).
 * Emptied at the start of every frame: draw again every frame what has to stay on screen. */
global_f debug_draw_list_t*
EngineDebugDraw(engine_t *engine);

/** This frame's world overlay (frame_data_t::world_overlay): shapes drawn with the scene's depth. */
global_f debug_draw_list_t*
EngineWorldOverlay(engine_t *engine);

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

/** New game code with other types (game_module_data.h): `level` (bytes laid out as the old ones say) written as text with the old
 * ones, the new ones in use, and read again with them; then restored like EngineRestoreLevel. What the game's components had
 * goes by name: a member that is gone is a warning, a new one has its default value. False (logged) if it could not be written
 * or read: the new types are in use anyway, and the level is restored as it was read until then (empty if it was not), with live's state Failed:
 * it cannot be saved over its file, that is whole. */
global_f b32
EngineReadLevelWithNewGameModuleData(engine_t *engine, level_desc_t *level, live_level_t *live);

/** Engine thread: what is on screen -> a new file, <LevelsDir()><name>.level, which is then the level being
 * edited. Never over a file that exists. False: reason (optional) says why. */
global_f b32
EngineSaveLevelAs(engine_t *engine, char *name, char **reason = 0);

/** Engine thread: finds the project's assets again (AssetsDir()) into the AssetRegistry subsystem. At start, and when the editor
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
global_f name_t
EngineNewAddonShape(engine_t *engine, char *name, addon_shape_t *copy_from, char **reason = 0);

/** Writes what was painted since the last time. With the level: EngineSaveLevel and EngineSaveLevelAs do it. */
global_f b32
EngineSaveAddonShapes(engine_t *engine, char **reason);

/** Engine thread: the actor -> a new actor asset named after it (ActorAssetSaveNew, in ActorsDir()), and it
 * is in the AssetRegistry. Returns its path, NAME_NONE if it could not be saved (reason, optional: why). The actor does not change. */
global_f name_t
EngineSaveActorAsset(engine_t *engine, actor_t *actor, char **reason = 0);

/** Engine thread: the actor -> this actor asset, written over. The actors made from it do not change. */
global_f b32
EngineUpdateActorAsset(engine_t *engine, name_t path, actor_t *actor);

/** Engine thread, while it owns the mailbox: the live actors and camera -> the file of the Level's live. Refused if the level
 * did not load cleanly (LiveLevelSave; reason, optional: why). Clears b_unsaved_changes when it saves. */
global_f b32
EngineSaveLevel(engine_t *engine, char **reason = 0);

/** Engine thread: a frame of play while there is no world (the last level has gone, the next one is not there yet): only what the game has on screen. Nothing
 * if no game runs. */
global_f void
EngineGameBetweenLevels(engine_t *engine);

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
 * LogsDir() GAME_BUILD_OUTPUT_FILE and, when it ends, the log. */
global_f b32
EngineBuildGame(engine_t *engine);

/** Engine thread: starts cooking the project that is open (cook.sh), in the background, with what its files say now. The same as
 * EngineBuildGame, with GAME_COOK_OUTPUT_FILE. */
global_f b32
EngineCookGame(engine_t *engine);

/** Engine thread: frame_data_t::frame_number of the frame being built (1 for the first one). */
global_f u32
EngineFrameNumber(engine_t *engine);

/** Engine thread, during input / update: asks which entity is drawn at pixel (x, y) of the drawing area in this
 * frame (the last call of the frame wins). The answer arrives 1-3 frames later: RendererGetPickResult. */
global_f void
EngineRequestPick(engine_t *engine, s32 x, s32 y);

///////////////////////////
