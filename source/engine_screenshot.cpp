/* date = December 19th 2026 */

/* engine_screenshot.h. */

/** Render thread: the image of the requested frame is ready. */
internal_f void
EngineScreenshotCallback(image_t *image, void *user_data)
{
	engine_screenshot_t *shot = (engine_screenshot_t*)user_data;

	// The renderer arena is owned by the render thread, which is the one running this, so it is safe as scratch.
	if(ImageWritePNG(RendererGetMemory(), image, shot->path))
	{
		LOG(LogEngine, Log, "Screenshot saved: %s", shot->path);
	}
	else
	{
		LOG(LogEngine, Error, "Screenshot could NOT be saved: %s", shot->path);
	}

	// Last thing: from here on the engine thread may reuse shot->path.
	PlatformAtomicExchange(&shot->b_in_flight, 0);
}

global_f b32
EngineRequestScreenshot(engine_t *engine, char *path)
{
	engine_screenshot_t *shot = &engine->screenshot;

	u32 path_size = cstr_size(path);
	if(path_size == 0 || path_size >= SCREENSHOT_PATH_MAX)
	{
		LOG(LogEngine, Warning, "EngineRequestScreenshot: invalid path");
		return false;
	}

	// Only one screenshot at a time: the render thread reads shot->path until it is done.
	if(PlatformAtomicCompareExchange(&shot->b_in_flight, 1, 0) != 0)
	{
		LOG(LogEngine, Warning, "EngineRequestScreenshot: previous screenshot still being written, ignored");
		return false;
	}

	bytes_copy(shot->path, (void*)path, path_size);
	shot->path[path_size] = 0;

	RendererRequestScreenshot(EngineScreenshotCallback, shot);
	return true;
}

global_f b32
EngineRequestScreenshotNextName(engine_t *engine)
{
	PlatformCreateDirectory(ScreenshotsDir());

	// ScreenshotsDir() "shot_NNN.png", the first number that is not taken.
	char path[SCREENSHOT_PATH_MAX];
	if(!PathsJoin(path, sizeof(path) - 8, ScreenshotsDir(), (char*)"shot_")) // 8: "NNN.png" and its 0
	{
		return false;
	}
	u32 prefix_size = cstr_size(path);

	for(u32 number = 0;
		number < 1000;
		++number)
	{
		char *at = path + prefix_size;
		*at++ = (char)('0' + (number / 100) % 10);
		*at++ = (char)('0' + (number / 10) % 10);
		*at++ = (char)('0' + number % 10);
		bytes_copy(at, (void*)".png", 5); // with the terminating 0

		if(!PlatformFileExists(path))
		{
			return EngineRequestScreenshot(engine, path);
		}
	}

	LOG(LogEngine, Warning, "EngineRequestScreenshotNextName: 1000 screenshots already in %s", ScreenshotsDir());
	return false;
}

global_f void
EngineUpdateAutoScreenshot(engine_t *engine)
{
	char *path = CommandLineGet("screenshot");
	if(!path)
	{
		return;
	}

	engine_screenshot_t *shot = &engine->screenshot;
	if(!shot->b_auto_requested)
	{
		u32 frame = ENGINE_AUTO_SCREENSHOT_FRAME;
		CommandLineGetU32("frames", &frame);

		// Meshes are imported in the background: an image taken before they are all in would miss some, and the
		// same scene would not always give the same image.
		b32 b_meshes_loaded = !SUBSYSTEM(&engine->shared_data, Level)->change.b_active &&
			(PlatformAtomicLoad(&engine->shared_data.mesh_import_data.pending_importing_meshes) == 0);
		if((engine_frame >= frame) && b_meshes_loaded)
		{
			shot->b_auto_requested = EngineRequestScreenshot(engine, path);
		}
	}
	else if(PlatformAtomicLoad(&shot->b_in_flight) == 0)
	{
		engine->is_running = false;
	}
}
