
#include "mesh.cpp"

#define ENGINE_WINDOW_WIDTH  1920 // whole window, borders included
#define ENGINE_WINDOW_HEIGHT 1080

global_f void
EngineInitFramePipeline(engine_t *engine)
{
	engine->frame_pipeline = (frame_pipeline_t*)push_size(&g_memory.permanent, sizeof(frame_pipeline_t));
	engine->frame_pipeline->game_index = 0;
	engine->frame_pipeline->render_index = 0;	
	engine->frame_pipeline->engine_event = PlatformEventCreate(&g_memory.permanent);
	engine->frame_pipeline->render_event = PlatformEventCreate(&g_memory.permanent);
	
	g_render_mailbox = (render_mailbox_t*)push_size(&g_memory.permanent, sizeof(render_mailbox_t));
	RenderMailBoxInit(g_render_mailbox, &g_memory.permanent);
	
	g_engine_reserver = (reserver_t*)push_size(&g_memory.permanent, sizeof(reserver_t));
	g_engine_reserver->id = -1;
	
	
	// --width/--height fix the drawing area (render tests compare images: same size on every screen). Without them,
	// the usual window.
	u32 window_width = ENGINE_WINDOW_WIDTH;
	u32 window_height = ENGINE_WINDOW_HEIGHT;
	u32 client_width = 0;
	u32 client_height = 0;
	b32 b_has_width = CommandLineGetU32("width", &client_width);
	b32 b_has_height = CommandLineGetU32("height", &client_height);
	if(b_has_width && b_has_height && (client_width > 0) && (client_height > 0))
	{
		WindowSizeForClientSize(client_width, client_height, &window_width, &window_height);
	}
	else if(b_has_width || b_has_height)
	{
		LOG(LogEngine, Warning, "--width and --height go together and above 0: using the usual window");
	}
	engine->main_window = CreateAWindow(200, 200, window_height, window_width);
}


internal_f void
EngineInitSharedData(engine_t *engine)
{
	engine->shared_data.mesh_import_data.pending_importing_meshes = 0;
	engine->shared_data.memory = &g_memory;	
}


// TODO Review the distinction of this initialization
internal_f void 
EngineInitCore(engine_t *engine)
{
	PlatformInit();
	EngineInitSharedData(engine);
	EngineInitFramePipeline(engine);
	EngineMemoryInit(&engine->shared_data.memory->permanent);
	
	StringTableInit(&engine->shared_data.string_table);			
}

global_f void 
EngineInit(engine_t *engine)
{		
	EngineInitCore(engine);		

	// Before all that takes time: with --trace the start of the engine is recorded too.
	TraceInit(EngineRequestMemory(enum_memory_sandbox_trace));
	TraceNameThread((char*)TRACE_THREAD_ENGINE);
	engine->trace = {};
	if(CommandLineHas("trace"))
	{
		EngineStartTrace(engine, CommandLineGet("trace"));
	}
	TRACE(EngineInit);
		
	//// RENDERER
	////////		
	if(RendererInit())
	{
		LOG(LogEngine, Log, "Renderer initialised");
	}
	else
	{
		LOG(LogEngine, Error, "The renderer could not be initialised");		
	}		
	
	// TODO Maybe application layer and move this to the engine shared data layer
	
    g_engine_camera  = (camera_t*)push_size(&g_memory.permanent, sizeof(camera_t));
	
	// Mesh array init

	ActorManagerInit(&engine->managers.actor_manager);
	GameLoaderInit(&engine->game, EngineRequestMemory(enum_memory_sandbox_game), &engine->managers.actor_manager);
	engine->b_game_reloaded = false;
	
	// The application can already send render commands on init (mesh imports), they go in their own
	// buffer that the render thread processes before the first frame.
	engine->exit_code = EngineExitCode_Ok;
	engine->screenshot.b_in_flight = 0;
	engine->screenshot.b_auto_requested = false;
	engine->selected_entity_id = ENTITY_ID_NONE;
	engine->isolated_entity_id = ENTITY_ID_NONE;
	engine->view = RenderView_Normal;
	RenderViewFindByName(CommandLineGet("view"), &engine->view); // the command line only accepts valid names

	engine->lighting = LightingDefault();
	engine->level = {};
	engine->level_change = {};
	engine->level_change.level = push_struct(&g_memory.permanent, level_desc_t);
	// Before the level: its components name assets, and what they come from is in the registry.
	AssetRegistryInit(&engine->assets);
	g_assets = &engine->assets;
	EngineScanAssets(engine);
	AssetManagerInit(&engine->asset_manager, &engine->shared_data);
	g_asset_manager = &engine->asset_manager;
	AddonShapesInit(&engine->addon_shapes, EngineRequestMemory(enum_memory_sandbox_addons), &g_memory.transient,
	                &engine->shared_data.string_table);
	g_addon_shapes = &engine->addon_shapes;
	AnimationsInit(&engine->animations, EngineRequestMemory(enum_memory_sandbox_animation), &g_memory.transient,
	               &engine->shared_data.string_table);
	g_animations = &engine->animations;
	engine->b_unsaved_changes = false;
	engine->b_quit_armed = false;
	engine->b_keyboard_captured = false;

	// Init owns the mailbox like a frame: the editor (UI atlas) and the level (meshes, sprites) send render commands.
	RenderMailBoxAsignReserver(g_engine_reserver);
	EditorInit(engine);
	if(!EngineLoadLevel(engine, CommandLineGet("level")))
	{
		engine->exit_code = EngineExitCode_LevelLoadFailed;
	}
	AddonShapesUpload(&engine->addon_shapes); // seen from the first frame
	// Without its code there is no game to run (nor to Play in the editor): it says why and quits. It only loads it: the
	// game starts with its first frame (EngineGameUpdate), which in the editor is Play.
	if(!GameLoaderLoad(&engine->game, CommandLineGet("game")))
	{
		engine->exit_code = EngineExitCode_GameLoadFailed;
		engine->is_running = false;
	}
	RenderMailBoxReturnReserver(g_engine_reserver);
}

global_f void 
EngineRender(engine_t *engine)
{
	RendererUpdate(&engine->shared_data);
}


global_f void 
EngineShutDown(engine_t *engine)
{
	GameLoaderUnload(&engine->game);
	// A build still running goes on and finishes: game.dll is there for the next start.
	PlatformProcessClose(engine->game_build.process);
	engine->game_build.process = 0;
}

volatile u32 engine_frame = 0;
volatile u32 render_frame = 0;

global_f void 
RenderThreadLoop(void* data)
{
	
	TraceNameThread((char*)TRACE_THREAD_RENDER);
	arena_t* renderer_memory = RendererGetMemory();
	g_scene = (scene_t*)push_size(renderer_memory, sizeof(scene_t));
	g_scene->scene_proxies = (scene_proxy_t*)push_size(renderer_memory, sizeof(scene_proxy_t) * MAX_ACTORS);
	g_scene->current_scene_proxies = 0;
	g_scene->max_scene_proxies = MAX_ACTORS;
	g_scene->sprite_proxies = (sprite_proxy_t*)push_size(renderer_memory, sizeof(sprite_proxy_t) * MAX_ACTORS);
	g_scene->current_sprite_proxies = 0;
	g_scene->max_sprite_proxies = MAX_ACTORS;
	g_scene->light_proxies = (light_proxy_t*)push_size(renderer_memory, sizeof(light_proxy_t) * MAX_LIGHTS);
	g_scene->current_light_proxies = 0;
	g_scene->max_light_proxies = MAX_LIGHTS;
	g_scene->addon_proxies = push_array(renderer_memory, ADDON_PROXIES_MAX, addon_proxy_t);
	g_scene->current_addon_proxies = 0;
	g_scene->max_addon_proxies = ADDON_PROXIES_MAX;
	
	
	/* One render frame per engine frame. The render thread sleeps on render_event until the engine
	 * hands it a frame, so it does not spin. When it is done it signals engine_event.
	 * While the render thread draws frame N the engine thread is already updating frame N+1. */
	while(true)
	{
		{
			TRACE_WAIT(WaitForEngine);
			PlatformEventWait(g_engine->frame_pipeline->render_event);
		}
		if(!g_engine->is_running)
		{
			/* The engine thread may be waiting in SyncWithRenderThread for the frame we are skipping.
			 * Signal it anyway, otherwise it waits forever and the game never quits. If nobody is
			 * waiting, the event stays signaled and costs nothing. */
			PlatformEventSignal(g_engine->frame_pipeline->engine_event);
			break;
		}
		
		frame_pipeline_t *pipeline = g_engine->frame_pipeline;
		TRACE_FRAME(pipeline->buffers[pipeline->render_index].frame_number);

		RenderMailBoxProcessCommands();
		
		EngineRender(g_engine);
		
		++render_frame;
		g_engine->frame_pipeline->render_index ^= 1;
		
		PlatformEventSignal(g_engine->frame_pipeline->engine_event);		
	}
}

///////
/// Telemetry

global_f b32
EngineStartTrace(engine_t *engine, char *path)
{
	engine_trace_t *trace = &engine->trace;
	trace->path[0] = 0;
	if(path)
	{
		if(cstr_size(path) >= TRACE_PATH_MAX)
		{
			LOG(LogTrace, Error, "Not recording: the path is too long");
			++trace->failed_count;
			return false;
		}
		text_format(trace->path, sizeof(trace->path), "%s", path);
	}
	if(!StartTrace())
	{
		++trace->failed_count;
		return false;
	}
	++trace->started_count;
	LOG(LogTrace, Log, "Recording telemetry (F9 stops)");
	return true;
}

global_f b32
EngineStopTrace(engine_t *engine)
{
	engine_trace_t *trace = &engine->trace;
	if(!StopTrace())
	{
		return false;
	}
	trace->b_was_full = g_trace.b_full;
	if(trace->b_was_full)
	{
		LOG(LogTrace, Warning, "No more room for telemetry: it stopped by itself");
	}

	if(!trace->path[0])
	{
		// trace_NNN.trace, the first number that is not taken.
		PlatformCreateDirectory(TRACE_FOLDER);
		b32 b_free = false;
		for(u32 number = 0;
			!b_free && (number < 1000);
			++number)
		{
			text_format(trace->path, sizeof(trace->path), "%s/trace_%03u%s", TRACE_FOLDER, number, TRACE_FILE_EXTENSION);
			b_free = !PlatformFileExists(trace->path);
		}
		if(!b_free)
		{
			LOG(LogTrace, Error, "Trace NOT saved: there are already 1000 in %s", TRACE_FOLDER);
			++trace->failed_count;
			return false;
		}
	}
	if(!TraceFileWrite(trace->path))
	{
		++trace->failed_count;
		return false;
	}
	text_format(trace->saved_path, sizeof(trace->saved_path), "%s", trace->path);
	++trace->saved_count;
	LOG(LogTrace, Log, "Trace saved: %s", trace->saved_path);
	return true;
}

///////
/// Screenshots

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

global_f debug_draw_list_t*
EngineDebugDraw(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].debug_draw;
}

global_f ui_draw_list_t*
EngineUIDraw(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].ui_draw;
}

global_f b32
EngineLoadLevel(engine_t *engine, char *path)
{
	TRACE(EngineLoadLevel);
	return LiveLevelLoad(&engine->level, path, &engine->shared_data.memory->transient, &engine->shared_data.string_table,
						 &engine->managers.actor_manager, g_engine_camera, &engine->lighting);
}

/** A change to this level starts (or replaces the one under way). */
internal_f void
EngineStartLevelChange(engine_t *engine, level_desc_t *level, live_level_t live)
{
	level_change_t *change = &engine->level_change;
	bytes_copy(change->level, level, sizeof(level_desc_t));
	change->live = live;
	change->b_active = true;
}

global_f b32
EngineRequestLevel(engine_t *engine, char *path, char **reason)
{
	// Read aside: a change under way keeps its level if this one is broken.
	SCRATCH_ARENA(&engine->shared_data.memory->transient);
	level_desc_t *level = push_struct(temp_arena, level_desc_t);
	char *error = engine->level_change.error;
	if(!LevelFileLoad(temp_arena, path, &engine->shared_data.string_table, level, error))
	{
		LOG(LogLevel, Error, "Could not load %s: %s. The level does not change", path, error);
		if(reason)
		{
			*reason = error;
		}
		return false;
	}

	// The path lives as long as the level: in the string table, whoever asked.
	live_level_t live = {};
	live.path = StringTableRequestString(&engine->shared_data.string_table, path)->to_cstr();
	EngineStartLevelChange(engine, level, live);
	return true;
}

global_f void
EngineNewLevel(engine_t *engine)
{
	SCRATCH_ARENA(&engine->shared_data.memory->transient);
	level_desc_t *level = push_struct(temp_arena, level_desc_t);
	level->actor_count = 0;
	level->warning_count = 0;
	CameraIsometricInit(&level->camera, { 0.0f, 0.0f, 0.0f });
	level->lighting = LightingDefault();
	EngineStartLevelChange(engine, level, {});
}

global_f void
EngineRestoreLevel(engine_t *engine, level_desc_t *level, live_level_t *live)
{
	EngineStartLevelChange(engine, level, *live);
}

/** Start of a frame, with the mailbox: the next step of the change of level, if there is one (level_change_t). */
internal_f void
EngineUpdateLevelChange(engine_t *engine)
{
	TRACE(EngineUpdateLevelChange);
	level_change_t *change = &engine->level_change;
	actor_manager_t *actors = &engine->managers.actor_manager;

	if(change->b_unload)
	{
		change->b_unload = false;
		u32 unloaded = AssetManagerUnloadUnused(g_asset_manager, g_assets, actors);
		LOG(LogLevel, Log, "Meshes and textures unloaded: %u", unloaded);
		AddonShapesUnloadUnused(&engine->addon_shapes, actors);
		AnimationsUnloadUnused(&engine->animations, actors);
	}
	if(!change->b_active)
	{
		return;
	}

	if(!change->b_emptied)
	{
		EditorLevelChanging(engine); // it lets go of the actors it points to
		while(ActorManagerLiveCount(actors) > 0)
		{
			ActorManagerDestroyActor(actors, ActorManagerLiveActor(actors, ActorManagerLiveCount(actors) - 1));
		}
		engine->level = {};
		engine->selected_entity_id = ENTITY_ID_NONE;
		engine->isolated_entity_id = ENTITY_ID_NONE;
		change->b_emptied = true;
		return;
	}

	if(actors->quarantine_count > 0)
	{
		return;
	}
	b32 b_made = LiveLevelMake(&engine->level, change->live.path, change->level, actors, g_engine_camera,
	                           &engine->lighting);
	if(b_made && (change->live.state != LiveLevel_None))
	{
		engine->level.state = change->live.state;
	}
	change->b_active = false;
	change->b_emptied = false;
	change->b_unload = true;
	LOG(LogLevel, Log, "Level: %s, %u actors", engine->level.path ? engine->level.path : "new", ActorManagerLiveCount(actors));
	GameLoaderLevelLoaded(&engine->game);
}

global_f b32
EngineSaveLevelAs(engine_t *engine, char *name, char **reason)
{
	char *unused_reason;
	reason = reason ? reason : &unused_reason;
	*reason = 0;

	char path[PLATFORM_MAX_PATH];
	u32 name_length = cstr_size(name);
	if((name_length == 0) || (name_length > PLATFORM_MAX_PATH / 2))
	{
		*reason = "the level needs a name, the file is called like it";
	}
	else
	{
		text_format(path, sizeof(path), "%s/%s.level", ASSETS_LEVELS_FOLDER, name);
		char *file_name = path + cstr_size(ASSETS_LEVELS_FOLDER) + 1;
		for(u32 idx = 0;
			idx < name_length;
			++idx)
		{
			file_name[idx] = AssetFileIsNameChar(file_name[idx]) ? file_name[idx] : '_';
		}
		if(PlatformFileExists(path))
		{
			*reason = "there is already a level with that name";
		}
		else if(!PlatformCreateDirectory(ASSETS_LEVELS_FOLDER))
		{
			*reason = "the folder could not be made";
		}
	}
	if(*reason)
	{
		LOG(LogLevel, Error, "NOT saved as \"%s\": %s", name, *reason);
		return false;
	}

	live_level_t live;
	live.path = StringTableRequestString(&engine->shared_data.string_table, path)->to_cstr();
	live.state = LiveLevel_Loaded;
	if(!LiveLevelSave(&live, &engine->shared_data.memory->transient, &engine->managers.actor_manager, g_engine_camera,
	                  &engine->lighting, reason))
	{
		return false;
	}
	if(!EngineSaveAddonShapes(engine, reason))
	{
		return false;
	}
	engine->level = live;
	engine->b_unsaved_changes = false;
	engine->b_quit_armed = false;
	EngineScanAssets(engine);
	return true;
}

global_f b32
EngineScanAssets(engine_t *engine)
{
	TRACE(EngineScanAssets);
	return AssetRegistryScan(&engine->assets, ASSETS_ROOT, &engine->shared_data.string_table,
	                         &engine->shared_data.memory->transient);
}

global_f u32
EngineReloadAnimations(engine_t *engine, u32 *failed)
{
	TRACE(EngineReloadAnimations);
	*failed = 0;
	if(!AnimationsChanged(&engine->animations))
	{
		return 0;
	}
	EngineScanAssets(engine);
	return AnimationsReload(&engine->animations, &engine->assets, &engine->managers.actor_manager, failed);
}

global_f u32
EngineImportAssets(engine_t *engine)
{
	return AssetRegistryImport(&engine->assets, ASSETS_ROOT, &engine->shared_data.string_table,
	                           &engine->shared_data.memory->transient);
}

global_f b32
EngineSaveAddonShapes(engine_t *engine, char **reason)
{
	if(AddonShapesSave(&engine->addon_shapes))
	{
		return true;
	}
	if(reason)
	{
		*reason = "what is painted could not be written (see the log)";
	}
	return false;
}

global_f string_t*
EngineNewAddonShape(engine_t *engine, char *name, addon_shape_t *copy_from, char **reason)
{
	string_t *file = AddonShapesNew(&engine->addon_shapes, (char*)ASSETS_ADDONS_FOLDER, name, copy_from, reason);
	if(file)
	{
		EngineScanAssets(engine);
	}
	return file;
}

global_f string_t*
EngineSaveActorAsset(engine_t *engine, actor_t *actor, char **reason)
{
	level_actor_desc_t desc;
	if(!LevelActorCapture(actor, &desc))
	{
		if(reason)
		{
			*reason = "it cannot be put in a file (see the log)";
		}
		return 0; // it says why
	}
	string_t *path = ActorAssetSaveNew(&engine->shared_data.memory->transient, (char*)ASSETS_ACTORS_FOLDER,
	                                   &engine->shared_data.string_table, &desc, reason);
	if(path)
	{
		EngineSaveAddonShapes(engine, 0); // the type names its shapes: they have to be as they are seen
		EngineScanAssets(engine);
	}
	return path;
}

global_f b32
EngineUpdateActorAsset(engine_t *engine, string_t *path, actor_t *actor)
{
	level_actor_desc_t desc;
	if(!LevelActorCapture(actor, &desc) ||
	   !ActorAssetSave(&engine->shared_data.memory->transient, path->to_cstr(), &desc))
	{
		LOG(LogAssetFile, Error, "Could NOT save %s", path->to_cstr());
		return false;
	}
	LOG(LogAssetFile, Log, "Saved %s", path->to_cstr());
	return true;
}

global_f b32
EngineSaveLevel(engine_t *engine, char **reason)
{
	if(!LiveLevelSave(&engine->level, &engine->shared_data.memory->transient, &engine->managers.actor_manager,
					  g_engine_camera, &engine->lighting, reason) ||
	   !EngineSaveAddonShapes(engine, reason))
	{
		return false;
	}
	engine->b_unsaved_changes = false;
	engine->b_quit_armed = false;
	return true;
}

global_f u32
EngineFrameNumber(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return pipeline->buffers[pipeline->game_index].frame_number;
}

global_f void
EngineRequestPick(engine_t *engine, s32 x, s32 y)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	pick_request_t *pick = &pipeline->buffers[pipeline->game_index].pick;
	pick->b_enabled = true;
	pick->x = x;
	pick->y = y;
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
	PlatformCreateDirectory(SCREENSHOT_FOLDER);

	// SCREENSHOT_FOLDER "/shot_NNN.png", the first number that is not taken.
	char path[SCREENSHOT_PATH_MAX];
	char *prefix = SCREENSHOT_FOLDER "/shot_";
	u32 prefix_size = cstr_size(prefix);
	bytes_copy(path, (void*)prefix, prefix_size);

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

	LOG(LogEngine, Warning, "EngineRequestScreenshotNextName: 1000 screenshots already in %s", SCREENSHOT_FOLDER);
	return false;
}

#define ENGINE_AUTO_SCREENSHOT_FRAME 60 // without --frames: enough for the meshes to be imported and on screen

/** Command line mode: asks for the screenshot at the chosen frame, and quits once it is written. */
internal_f void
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
		b32 b_meshes_loaded = !engine->level_change.b_active &&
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

/** Command line mode without screenshot: quits at --frames. (With a screenshot it quits once the image is written.) */
internal_f void
EngineUpdateAutoQuit(engine_t *engine)
{
	u32 quit_frame = 0;
	if(!CommandLineHas("screenshot") && CommandLineGetU32("frames", &quit_frame) && (engine_frame >= quit_frame))
	{
		engine->is_running = false;
	}
}

/** Engine thread, after the last frame: --dump saves what is alive now as a level file. */
internal_f void
EngineDumpLevel(engine_t *engine)
{
	char *path = CommandLineGet("dump");
	if(!path)
	{
		return;
	}

	SCRATCH_ARENA(&engine->shared_data.memory->transient);
	level_desc_t *level = push_struct(temp_arena, level_desc_t);
	b32 b_ok = LevelCapture(&engine->managers.actor_manager, g_engine_camera, &engine->lighting, level) &&
		LevelFileSave(temp_arena, path, level);
	if(!b_ok)
	{
		LOG(LogEngine, Error, "--dump: could not write %s", path);
		// A failed dump is the more important error unless the level itself failed to load.
		if(engine->exit_code == EngineExitCode_Ok)
		{
			engine->exit_code = EngineExitCode_DumpFailed;
		}
	}
}

/** Engine thread: hands the frame to the render thread, keeping it at most one frame behind. */
global_f void
SyncWithRenderThread(frame_pipeline_t *pipeline)
{	
	// Wait until the render thread has finished the previous frame (none on the first frame).
	local bool b_frame_in_flight = false;
	if(b_frame_in_flight)
	{
		TRACE_WAIT(WaitForRender);
		PlatformEventWait(pipeline->engine_event);
	}
	
	pipeline->game_index ^= 1;
	
	PlatformEventSignal(pipeline->render_event);
	b_frame_in_flight = true;
}

global_f void
CreateRenderThread(engine_shared_data_t *shared_data, mythread_t *render_thread, engine_t *engine)
{	
	// TODO Review the thread memory
	string_t render_thread_name = STRING_V(&shared_data->memory->threads, "render_thread");	
	start_thread(render_thread, &engine->shared_data.memory->threads, render_thread_name, RenderThreadLoop, 0);
}

#if !defined(BUILD_RELEASE)
#error "BUILD_RELEASE must be 0 or 1: build.bat defines it (debug / release)"
#endif

#if BUILD_RELEASE
#define GAME_BUILD_MODE "release"
#else
#define GAME_BUILD_MODE "debug"
#endif

global_f b32
EngineBuildGame(engine_t *engine)
{
	game_build_t *build = &engine->game_build;
	if(build->process)
	{
		LOG(LogBuild, Warning, "game.dll is already being built");
		return false;
	}

	PlatformCreateDirectory(GAME_BUILD_LOGS_FOLDER);
	// The variable emptied: if whoever started the engine has it set, cmd does not run what is in the current folder.
	char *command = (char*)"cmd /c \"set NoDefaultCurrentDirectoryInExePath=&& .\\build.bat dll " GAME_BUILD_MODE "\"";
	build->process = PlatformProcessStart(command, (char*)GAME_BUILD_FOLDER, (char*)GAME_BUILD_OUTPUT_PATH);
	if(!build->process)
	{
		build->result = GameBuild_Failed;
		++build->finished_count;
		return false;
	}
	LOG(LogBuild, Log, "Building game.dll (" GAME_BUILD_MODE ")...");
	return true;
}

/** True if text (length chars, not ended by 0) has what (ended by 0) somewhere. */
internal_f b32
EngineTextContains(char *text, u32 length, char *what)
{
	u32 what_length = cstr_size(what);
	for(u32 start = 0;
		start + what_length <= length;
		++start)
	{
		if(bytes_compare(text + start, what, what_length))
		{
			return true;
		}
	}
	return false;
}

/** Every line of the build's output to the log: the compiler's errors as errors, its warnings as warnings. */
internal_f void
EngineLogGameBuildOutput()
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t output = {};
	if(!PlatformReadFile(temp_arena, (char*)GAME_BUILD_OUTPUT_PATH, &output))
	{
		LOG(LogBuild, Warning, "could not read %s", GAME_BUILD_OUTPUT_PATH);
		return;
	}

	char *text = (char*)output.data;
	u32 line_start = 0;
	for(u32 at = 0;
		at <= output.size;
		++at)
	{
		if(at < output.size && text[at] != '\n')
		{
			continue;
		}
		u32 length = at - line_start;
		if(length > 0 && text[line_start + length - 1] == '\r')
		{
			--length;
		}
		if(length > 0)
		{
			char *line = text + line_start;
			// MSVC writes "file(line): error C2065: ...", "LINK : fatal error LNK1168: ...", "...: warning C4244: ...".
			u32 verbosity = LogVerbosity_Log;
			if(EngineTextContains(line, length, (char*)": error") || EngineTextContains(line, length, (char*)": fatal error"))
			{
				verbosity = LogVerbosity_Error;
			}
			else if(EngineTextContains(line, length, (char*)": warning"))
			{
				verbosity = LogVerbosity_Warning;
			}
			LogWrite(LogBuild, verbosity, (char*)"%.*s", (s32)length, line);
		}
		line_start = at + 1;
	}
}

/** Engine thread, every frame: has the build running finished? Its output to the log; the hot reload, right after,
 * takes the new game.dll. */
internal_f void
EngineUpdateGameBuild(engine_t *engine)
{
	game_build_t *build = &engine->game_build;
	u32 exit_code = 0;
	if(!PlatformProcessPoll(build->process, &exit_code))
	{
		return;
	}
	PlatformProcessClose(build->process);
	build->process = 0;

	EngineLogGameBuildOutput();
	build->result = (exit_code == 0) ? GameBuild_Succeeded : GameBuild_Failed;
	++build->finished_count;
	if(build->result == GameBuild_Succeeded)
	{
		LOG(LogBuild, Log, "game.dll built");
	}
	else
	{
		LOG(LogBuild, Error, "game.dll did not build (exit code %u): the game keeps running the last one", exit_code);
	}
}

/** This frame's data, which the render thread is done with, from zero, and this frame's input read. */
global_f void
EngineOpenFrame(engine_t *engine)
{
	frame_data_t *write = &engine->frame_pipeline->buffers[engine->frame_pipeline->game_index];
	write->frame_number = ++engine_frame;

	// The render thread is done with this buffer (SyncWithRenderThread waited for it): start its shapes from zero.
	DebugDrawClear(&write->debug_draw);
	UIDrawClear(&write->ui_draw);
	write->pick.b_enabled = false;
	
	// The "just pressed / released" events are per frame: cleared before this frame's messages are read.
	InputBeginFrame();
	{
		TRACE(PlatformUpdate);
		PlatformUpdate();
	}
}

/** This frame's state copied for the render thread, and the frame handed over. The mailbox is returned. */
global_f void
EngineCloseFrame(engine_t *engine)
{
	// The render thread draws this frame later, while we already update the next one: it gets its own
	// copy of the camera, so a camera moved during the next update never shows up half way in this frame.
	frame_data_t *write = &engine->frame_pipeline->buffers[engine->frame_pipeline->game_index];
	write->camera = *g_engine_camera;
	write->lighting = engine->lighting;
	write->b_debug_grid = engine->b_debug_grid;
	write->view = engine->view;
	write->selected_entity_id = engine->selected_entity_id;
	write->isolated_entity_id = engine->isolated_entity_id;

	RenderMailBoxReturnReserver(g_engine_reserver);
	SyncWithRenderThread(engine->frame_pipeline);
}

/** Start of an engine frame: the frame data the render thread is done with is prepared, and this frame's input read.
 * From here until EngineEndFrame the engine thread owns the mailbox (it can send render commands). */
internal_f void
EngineBeginFrame(engine_t *engine)
{
	TRACE(EngineBeginFrame);
	// The engine thread owns the geometry arena, so the reset happens here and never while the
	// render thread could still read a mesh being imported.
	MeshImporterTryFreeGeometryMemory(&engine->shared_data);

	// Destroyed actor ids that waited long enough can be reused (the render thread is done with them).
	ActorManagerBeginFrame(&engine->managers.actor_manager);
	
	RenderMailBoxAsignReserver(g_engine_reserver);
	EngineUpdateLevelChange(engine);
	EngineUpdateGameBuild(engine);
	if(g_trace.b_full && g_trace.recording)
	{
		EngineStopTrace(engine);
	}
	if(GameLoaderHotReload(&engine->game))
	{
		// The new code has other TRACEs in the same numbers.
		EngineStopTrace(engine);
		TraceForgetGameNames();
		engine->b_game_reloaded = true;
	}
	
	EngineOpenFrame(engine);
}

/** Keys that belong to the engine, the same in the game and the editor. */
internal_f void
EngineHotkeys(engine_t *engine)
{
	// While something is being typed into, Esc cancels the typing and G is a letter: not the engine's. The flag is
	// from the last frame, which is enough: typing starts with a click, a frame before the first key. F2 and F12 are
	// not text and keep working.
	b32 b_keyboard_free = !engine->b_keyboard_captured;

	// Esc quits. With unsaved changes, the first Esc only warns: a second one quits without saving.
	if(b_keyboard_free && IsKeyJustPressed(InputKey_Escape))
	{
		if(engine->b_unsaved_changes && !engine->b_quit_armed)
		{
			engine->b_quit_armed = true;
			LOG(LogEngine, Warning, "Unsaved changes: Esc again quits WITHOUT saving (Ctrl+S saves)");
		}
		else
		{
			engine->is_running = false;
		}
	}
	if(!engine->b_unsaved_changes)
	{
		engine->b_quit_armed = false;
	}

	if(IsKeyJustPressed(InputKey_F12))
	{
		EngineRequestScreenshotNextName(engine);
	}

	// F9: records telemetry, and again stops and saves it. Not text: also while typing.
	if(IsKeyJustPressed(InputKey_F9))
	{
		if(g_trace.recording)
		{
			EngineStopTrace(engine);
		}
		else
		{
			EngineStartTrace(engine, 0);
		}
	}

	// F2: next render view (normal -> ids -> normal).
	if(IsKeyJustPressed(InputKey_F2))
	{
		engine->view = (engine->view + 1) % RenderView_Num;
	}
	
	// G: debug grid overlay on / off.
	if(b_keyboard_free && IsKeyJustPressed(InputKey_G))
	{
		engine->b_debug_grid = !engine->b_debug_grid;
	}
}

global_f void
EngineGameUpdate(engine_t *engine, f32 dt)
{
	TRACE(EngineGameUpdate);
	{
		TRACE(GameUpdate);
		GameLoaderUpdate(&engine->game, &g_input, dt);
	}
	AnimationsUpdate(&engine->animations, &engine->managers.actor_manager, dt); // after: what the game asks for is seen now
	CameraControlUpdate(g_engine_camera, &g_input, dt);
}

global_f void
EngineGameStop(engine_t *engine)
{
	GameLoaderStop(&engine->game);
}

/** Who updates this frame: the editor in the editor build, the game otherwise. */
internal_f void
EngineUpdateFrame(engine_t *engine, f32 dt_seconds)
{
	TRACE(EngineUpdateFrame);
	if(EditorRunFrame(engine, dt_seconds))
	{
		return;
	}
	if(engine->level_change.b_emptied)
	{
		return; // between two levels: there is no world to update
	}
	if(engine->b_game_reloaded)
	{
		// New code: the game starts again, with the level as it is in its file (if it can not be read, logged, with the
		// level as it is). If another level is already on its way, that one.
		engine->b_game_reloaded = false;
		if(!engine->level_change.b_active && engine->level.path && EngineRequestLevel(engine, engine->level.path))
		{
			return;
		}
	}
	EngineGameUpdate(engine, dt_seconds);
}

struct engine_memory_counter_t
{
	u32 sandbox; // enum_memory_sandbox
	u32 name;    // TRACE_NAME
	char *text;
};

// Not here: the game's, which is all given to the DLL from the start (what it uses of it is counted apart), and the trace's,
// whose buffers are always whole.
static const engine_memory_counter_t k_engine_memory_counters[] =
{
	{ enum_memory_sandbox_renderer,     TRACE_NAME("Memory renderer KB")     },
	{ enum_memory_sandbox_string_table, TRACE_NAME("Memory string table KB") },
	{ enum_memory_sandbox_geometry,     TRACE_NAME("Memory geometry KB")     },
	{ enum_memory_sandbox_actors,       TRACE_NAME("Memory actors KB")       },
	{ enum_memory_sandbox_ai,           TRACE_NAME("Memory ai KB")           },
	{ enum_memory_sandbox_editor,       TRACE_NAME("Memory editor KB")       },
	{ enum_memory_sandbox_ui,           TRACE_NAME("Memory ui KB")           },
	{ enum_memory_sandbox_addons,       TRACE_NAME("Memory addons KB")       },
	{ enum_memory_sandbox_animation,    TRACE_NAME("Memory animation KB")    },
};
static_assert((ArrayCount(k_engine_memory_counters)) == enum_memory_sandbox_num - 2, "Every sandbox but the game's and the trace's is counted");

/** What there is in this frame, for the telemetry (the renderer adds what it draws). */
internal_f void
EngineTraceCounters(engine_t *engine)
{
	if(!g_trace.recording)
	{
		return;
	}
	TRACE_COUNTER(Actors, ActorManagerLiveCount(&engine->managers.actor_manager));
	TRACE_COUNTER(Memory game KB, (engine->game.memory.permanent.used + engine->game.memory.transient.used) / Kilobyte(1));
	for(u32 idx = 0;
		idx < (ArrayCount(k_engine_memory_counters));
		++idx)
	{
		engine_memory_counter_t counter = k_engine_memory_counters[idx];
		TraceCounter(counter.name, counter.text, EngineMemoryTaken((enum_memory_sandbox)counter.sandbox) / Kilobyte(1));
	}
}

/** End of an engine frame: command line automation, this frame's state copied for the render thread, and the
 * frame handed over. */
internal_f void
EngineEndFrame(engine_t *engine)
{
	TRACE(EngineEndFrame);
	EngineUpdateAutoScreenshot(engine);
	EngineUpdateAutoQuit(engine);
	EngineTraceCounters(engine);
	AddonShapesUpload(&engine->addon_shapes);

	EngineCloseFrame(engine);
}

/** After the last frame: the render thread leaves its loop and ends. */
global_f void
EngineStopRenderThread(engine_t *engine, mythread_t *render_thread)
{
	// is_running is false now: wake the render thread in case it is waiting, so it can exit and be joined.
	PlatformEventSignal(engine->frame_pipeline->render_event);
	
	// TODO scope the render thread somewhere else.
	end_thread(render_thread, true);
}

/** One engine frame. */
global_f void
EngineRunLoop(engine_t *engine, f32 dt_seconds)
{
	EngineBeginFrame(engine);
	EngineHotkeys(engine);
	EngineUpdateFrame(engine, dt_seconds);
	EngineEndFrame(engine);
}


global_f u32 
EngineRun(engine_t *engine)
{	
	EngineInit(engine);		
		
	mythread_t render_thread;
	CreateRenderThread(&engine->shared_data, &render_thread, engine);
	
	
	f64 target_ms_frame = 1000.0 / (f64)MAX_FPS;
	f32 dt_seconds = (f32)(target_ms_frame / 1000.0);
	
	// dt is measured begin to begin, so it includes the wait. It is clamped so a breakpoint or a
	// window drag (Windows stops the message loop) does not make the game jump a huge step.
	f32 max_dt_seconds = 0.1f;

	// --time-step: each frame is this long for the game, whatever it took, so that frame N is always the same.
	u32 time_step_ms = 0;
	b32 b_fixed_step = CommandLineGetU32("time-step", &time_step_ms);
	if(b_fixed_step)
	{
		dt_seconds = (f32)time_step_ms / 1000.0f;
	}
	
	f64 frame_begin = PlatformNow();
	while(engine->is_running)
	{
		{
			TRACE_FRAME(engine_frame + 1); // the number EngineBeginFrame gives it
			EngineRunLoop(engine, dt_seconds);

			TRACE_WAIT(WaitForFrameTime); // there are at most MAX_FPS frames in a second
			PlatformWaitUntil(frame_begin + target_ms_frame);
		}
		
		f64 frame_end = PlatformNow();
		dt_seconds = (f32)((frame_end - frame_begin) / 1000.0);
		if(dt_seconds > max_dt_seconds)
		{
			dt_seconds = max_dt_seconds;
		}
		if(b_fixed_step)
		{
			dt_seconds = (f32)time_step_ms / 1000.0f;
		}
		frame_begin = frame_end;
	}
				
	EngineDumpLevel(engine);
	EngineShutDown(engine);	
	
	EngineStopRenderThread(engine, &render_thread);

	// --trace, or somebody quit while recording.
	if(g_trace.recording && !EngineStopTrace(engine) && (engine->exit_code == EngineExitCode_Ok))
	{
		engine->exit_code = EngineExitCode_TraceFailed;
	}
	
	return (u32)engine->exit_code;
}