/* date = January 22nd 2026 6:30 pm */

#include "core.h"

#include "renderer.h"

#include "engine_shared_data.h"



#include "component.h"
#include "mesh.h"
#include "actor.h"
#include "actor_manager.h"
#include "asset_manager.h"

////////// Main Engine API //////////

struct frame_pipeline_t;

struct managers_t
{
	actor_manager_t actor_manager;
};

#define SCREENSHOT_PATH_MAX 260
#define SCREENSHOT_FOLDER   "../screenshots" // relative to bin/, the working directory

/** Screenshots to PNG: F12 while playing, or automatic from the command line
 *  (engine.exe --screenshot <path.png> [--frames N]: renders N frames, saves the image and quits). */
struct engine_screenshot_t
{
	char path[SCREENSHOT_PATH_MAX]; // read by the render thread while b_in_flight is 1
	volatile s32 b_in_flight;       // 1 from the request until the render thread has written the file

	b32 b_auto;                     // command line mode
	b32 b_auto_requested;
	u32 auto_frame;
	const char *auto_path;          // points into the command line arguments, alive the whole run
};

struct engine_t
{
	window_t main_window;
	volatile bool is_running; // written by the engine thread, read by the render thread
	engine_shared_data_t shared_data;

	frame_pipeline_t *frame_pipeline;

	managers_t managers;

	engine_screenshot_t screenshot;
	
	b32 b_debug_grid; // engine thread only, copied into every frame_data_t
};

/** Reads the engine options from the command line. Call before EngineRun. */
global_f void
EngineParseCommandLine(engine_t *engine, s32 arg_num, char **args);

/** Engine thread, only while it owns the mailbox (input/update). Saves the internal image of this frame
 * as a PNG at path. Returns false if another screenshot is still being written. */
global_f b32
EngineRequestScreenshot(engine_t *engine, const char *path);

/** Same, with the next free name: screenshots/shot_000.png, shot_001.png... */
global_f b32
EngineRequestScreenshotNextName(engine_t *engine);
///////////////////////////
