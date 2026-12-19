/* date = December 19th 2026 */

#define SCREENSHOT_PATH_MAX 260
#define SCREENSHOT_FOLDER   "../screenshots" // relative to bin/, the working directory
#define ENGINE_AUTO_SCREENSHOT_FRAME 60 // without --frames: enough for the meshes to be imported and on screen

/** Screenshots to PNG: F12 while playing, or automatic from the command line
 *  (--screenshot <path.png> [--frames N]: renders N frames, saves the image and quits). */
struct engine_screenshot_t
{
	char path[SCREENSHOT_PATH_MAX]; // read by the render thread while b_in_flight is 1
	volatile s32 b_in_flight;       // 1 from the request until the render thread has written the file

	b32 b_auto_requested;           // command line mode (--screenshot): asked already, quit once written
};

struct engine_t;

/** Engine thread, only while it owns the mailbox (input/update). Saves the internal image of this frame
 * as a PNG at path. Returns false if another screenshot is still being written. */
global_f b32
EngineRequestScreenshot(engine_t *engine, char *path);

/** Same, with the next free name: screenshots/shot_000.png, shot_001.png... */
global_f b32
EngineRequestScreenshotNextName(engine_t *engine);

/** Engine thread, at the end of a frame: --screenshot asks for it at the chosen frame, and quits once it is written. */
global_f void
EngineUpdateAutoScreenshot(engine_t *engine);
