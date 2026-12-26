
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
	config_Engine_t *config = (config_Engine_t*)ConfigGet(engine->config, ConfigCategory_Engine);
	RenderMailBoxInit(g_render_mailbox, &g_memory.permanent, config->limits.max_render_commands);
	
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
	if(ContentIsCooked())
	{
		WindowSetTitle(&engine->main_window, PathsExecutableName()); // the game's name
	}
	else if(engine->project)
	{
		WindowSetTitle(&engine->main_window, NameText(engine->project->file.name));
	}
	WindowManagerInit(&engine->window_manager, &engine->main_window);
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		engine->frame_pipeline->buffers[idx].b_shown = true;
	}
}


/** What the engine and a tool (editor_tool.h) both need first. sandboxes: k_memory_sandboxes, or a tool's copy of it.
 * b_tool: only the subsystems a tool uses. */
internal_f void 
EngineInitCore(engine_t *engine, memory_sandbox_desc_t *sandboxes, b32 b_tool)
{
	PlatformInit();
	ComponentTypesInit();
	engine->shared_data.mesh_import_data.pending_importing_meshes = 0;
	EngineInitFramePipeline(engine);
	if(!EngineMemoryInit(&g_memory.permanent, sandboxes))
	{
		// The configuration asks for more than there is: the default sizes, which fit.
		LOG(LogConfig, Error, "The memory the configuration asks for does not fit (see above): the default sizes");
		EngineMemoryInit(&g_memory.permanent, (memory_sandbox_desc_t*)k_memory_sandboxes);
	}
	SubsystemCollectionInit(&engine->shared_data, b_tool, engine->config);
}

global_f void 
EngineInit(engine_t *engine)
{		
	memory_sandbox_desc_t sandboxes[enum_memory_sandbox_num];
	ConfigSandboxes(engine->config, sandboxes); // the sizes of the configuration
	EngineInitCore(engine, sandboxes, false);
    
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
	
	engine->b_game_reloaded = false;
	
	// The application can already send render commands on init (mesh imports), they go in their own
	// buffer that the render thread processes before the first frame.
	engine->exit_code = EngineExitCode_Ok;
	engine->screenshot.b_in_flight = 0;
	engine->screenshot.b_auto_requested = false;
	engine->view.selected_entity_id = ENTITY_ID_NONE;
	engine->view.isolated_entity_id = ENTITY_ID_NONE;
	engine->view.camera = 0;
	engine->view.render_view = RenderView_Normal;
	RenderViewFindByName(CommandLineGet("view"), &engine->view.render_view); // the command line only accepts valid names
	engine->perf = {};
	engine->perf.b_open = cstr_compare(CommandLineGet("perf"), (char*)"on");
    
	// Without its code there is no game to run (nor to Play in the editor): it says why and quits. It only loads it: the
	// game starts with its first frame (EngineGameUpdate), which in the editor is Play. The first thing: the actor assets and the
	// level name the game's components too (GameModuleData, game_module_data.h).
	char library[PLATFORM_MAX_PATH];
	b32 b_game_loaded = ProjectLibraryPath(engine->project, library, sizeof(library)) &&
	                    GameModuleLoad(SUBSYSTEM(&engine->shared_data, GameModule), library);
	if(!b_game_loaded)
	{
		engine->exit_code = EngineExitCode_GameLoadFailed;
		engine->is_running = false;
	}
	// Before the level: its components name assets, and what they come from is in the registry.
	EngineScanAssets(engine);
	engine->quit.b_unsaved_changes = false;
	engine->quit.b_armed = false;
	engine->quit.b_keyboard_captured = false;
	engine->quit.seconds_since_ms = 0.0;
    
	// Init owns the mailbox like a frame: the UI atlas and the level (meshes, sprites) send render commands. The atlas is the
	// engine's: the editor adds its fonts to it, and then it goes up, once.
	RenderMailBoxAsignReserver(g_engine_reserver);
	EngineUIInit(&engine->ui);
	EditorInit(engine);
	EngineUIUpload(&engine->ui);
	// The first level: the configuration's, or --level.
	char start_level[PLATFORM_MAX_PATH];
	char *level_path = CommandLineGet("level");
	if(!CommandLineHas("level") && ConfigStartLevelPath(engine->config, start_level, sizeof(start_level)))
	{
		level_path = NameText(NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), start_level));
	}
	if(b_game_loaded && !EngineLoadLevel(engine, level_path))
	{
		engine->exit_code = EngineExitCode_LevelLoadFailed;
	}
	AddonShapesUpload(SUBSYSTEM(&engine->shared_data, AddonShapes)); // seen from the first frame
	RenderMailBoxReturnReserver(g_engine_reserver);
}

global_f void 
EngineShutDown(engine_t *engine)
{
	GameModuleUnload(SUBSYSTEM(&engine->shared_data, GameModule));
	// A build still running goes on and finishes: game.dll is there for the next start.
	PlatformProcessClose(engine->game_build.process);
	engine->game_build.process = 0;
}

volatile u32 engine_frame = 0;

global_f void 
RenderThreadLoop(void* data)
{
	
	TraceNameThread((char*)TRACE_THREAD_RENDER);
	arena_t* renderer_memory = RendererGetMemory();
	// A proxy per actor at most. The configuration is the engine thread's, but its Restart fields do not change while it runs.
	u32 max_actors = ((config_Engine_t*)ConfigGet(g_engine->config, ConfigCategory_Engine))->limits.max_actors;
	g_scene = (scene_t*)push_size(renderer_memory, sizeof(scene_t));
	g_scene->scene_proxies = (scene_proxy_t*)push_size(renderer_memory, sizeof(scene_proxy_t) * max_actors);
	g_scene->current_scene_proxies = 0;
	g_scene->max_scene_proxies = max_actors;
	g_scene->sprite_proxies = (sprite_proxy_t*)push_size(renderer_memory, sizeof(sprite_proxy_t) * max_actors);
	g_scene->current_sprite_proxies = 0;
	g_scene->max_sprite_proxies = max_actors;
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
        
		// What this thread works, without the waits (the engine before, the screen inside RendererUpdate): the overlay's Render.
		f64 work_begin = PlatformNow();
		RenderMailBoxProcessCommands();
		
		RendererUpdate(&g_engine->shared_data);
		PerfOverlayRenderWork(&g_engine->perf, (f32)(PlatformNow() - work_begin) - RendererFrameWaitMs());
		
		g_engine->frame_pipeline->render_index ^= 1;
		
		PlatformEventSignal(g_engine->frame_pipeline->engine_event);		
	}
}

global_f frame_data_t*
EngineWindowFrame(engine_t *engine, u32 window)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return (window == WINDOW_MAIN) ? &pipeline->buffers[pipeline->game_index] : &pipeline->child_buffers[pipeline->game_index][window - 1];
}

global_f debug_draw_list_t*
EngineDebugDraw(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].debug_draw;
}

global_f debug_draw_list_t*
EngineWorldOverlay(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].world_overlay;
}

global_f ui_draw_list_t*
EngineUIDraw(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].ui_draw;
}

global_f ui_draw_list_t*
EngineGameUIDraw(engine_t *engine)
{
	frame_pipeline_t *pipeline = engine->frame_pipeline;
	return &pipeline->buffers[pipeline->game_index].game_ui_draw;
}

global_f b32
EngineLoadLevel(engine_t *engine, char *path)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	TRACE(EngineLoadLevel);
	return LiveLevelLoad(&screen_level->live, path, &g_memory.transient, &engine->shared_data,
						 SUBSYSTEM(&engine->shared_data, ActorManager), g_engine_camera, &screen_level->lighting, &screen_level->game_mode);
}

/** A level_desc_t with room for every actor that can live (limits.max_actors), in arena. 0 (logged) if there is no room. */
internal_f level_desc_t*
EngineLevelDesc(engine_t *engine, arena_t *arena)
{
	return LevelDescCreate(arena, CONFIG(&engine->shared_data, Engine)->limits.max_actors);
}

/** A change to this level starts (or replaces the one under way). */
internal_f void
EngineStartLevelChange(engine_t *engine, level_desc_t *level, live_level_t live)
{
	level_change_t *change = &SUBSYSTEM(&engine->shared_data, Level)->change;
	if(!LevelDescCopy(change->level, level))
	{
		return; // it says why
	}
	change->live = live;
	change->b_active = true;
}

global_f b32
EngineRequestLevel(engine_t *engine, char *path, char **reason)
{
	// Read aside: a change under way keeps its level if this one is broken.
	SCRATCH_ARENA(&g_memory.transient);
	level_desc_t *level = EngineLevelDesc(engine, temp_arena);
	char *error = SUBSYSTEM(&engine->shared_data, Level)->change.error;
	if(!level)
	{
		if(reason)
		{
			*reason = "there is no memory for another level";
		}
		return false; // it says why
	}
	if(!LevelFileLoad(temp_arena, path, &engine->shared_data, level, error))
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
	live.path = NameText(NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), path));
	EngineStartLevelChange(engine, level, live);
	return true;
}

global_f void
EngineNewLevel(engine_t *engine)
{
	SCRATCH_ARENA(&g_memory.transient);
	level_desc_t *level = EngineLevelDesc(engine, temp_arena);
	if(!level)
	{
		return; // it says why
	}
	level->camera.view_height = CONFIG(&engine->shared_data, Engine)->camera.view_height_default;
	CameraUpdate(&level->camera);
	level->lighting = LightingDefault();
	EngineStartLevelChange(engine, level, {});
}

global_f void
EngineRestoreLevel(engine_t *engine, level_desc_t *level, live_level_t *live)
{
	EngineStartLevelChange(engine, level, *live);
}

global_f b32
EngineReadLevelWithNewGameModuleData(engine_t *engine, level_desc_t *level, live_level_t *live)
{
	TRACE(EngineReadLevelWithNewGameModuleData);
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, LEVEL_FILE_MAX_SIZE);
	LevelFileWrite(&writer, level); // with the types in use: the old ones
	GameModuleApplyPendingData(SUBSYSTEM(&engine->shared_data, GameModule));
	level_desc_t *again = !writer.b_error ? EngineLevelDesc(engine, temp_arena) : 0; // it says why
	if(!again)
	{
		// Its bytes are the old types': with the new ones they would be read wrong. Nothing of it stays, and nothing is saved over its file.
		LOG(LogLevel, Error, "The level could not be kept to read it with the game's new types: it is empty now");
		level->actor_count = 0;
		live->state = LiveLevel_Failed;
		EngineRestoreLevel(engine, level, live);
		return false;
	}
	serializer_reader_t reader = SerializerReaderBegin(SerializerWriterResult(&writer), SUBSYSTEM(&engine->shared_data, StringTable));
	b32 b_read = LevelFileRead(&reader, again);
	if(!b_read)
	{
		// The actors after the mistake are not there: saved over its file, they would be lost.
		LOG(LogLevel, Error, "The level could not be read with the game's new types: %s", reader.error);
		live->state = LiveLevel_Failed;
	}
	else if(again->warning_count > 0)
	{
		LOG(LogLevel, Warning, "The level read with the game's new types: %u values are not in them any more (see above)",
		    again->warning_count);
	}
	EngineRestoreLevel(engine, again, live);
	return b_read;
}

/** Start of a frame, with the mailbox: the next step of the change of level, if there is one (level_change_t). */
internal_f void
EngineUpdateLevelChange(engine_t *engine)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	TRACE(EngineUpdateLevelChange);
	level_change_t *change = &screen_level->change;
	actor_manager_t *actor_manager = SUBSYSTEM(&engine->shared_data, ActorManager);
    
	if(change->b_unload)
	{
		change->b_unload = false;
		// The new level is loaded: the asset manager lets go of what nobody holds now (what both levels use stays).
		u32 unloaded = AssetManagerUnloadUnused(&engine->shared_data);
		LOG(LogLevel, Log, "Assets unloaded: %u", unloaded);
	}
	if(!NameIsNone(change->requested))
	{
		// What the game asked for last frame: from here on, a change like any other (a broken file: logged, and the level stays).
		char *path = NameText(change->requested);
		change->requested = NAME_NONE;
		if(!EngineRequestLevel(engine, path))
		{
			PlayerControllerLevelChanged(SUBSYSTEM(&engine->shared_data, PlayerController)); // whoever covered the screen uncovers the one there is
		}
	}
	if(!change->b_active)
	{
		return;
	}
    
	if(!change->b_emptied)
	{
		EditorLevelChanging(engine); // it lets go of the actors it points to
		SCRATCH_ARENA(&g_memory.transient);
		u32 alive_count = 0;
		actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
		for(u32 idx = alive_count; // the newest first, as it was
			idx > 0;
			--idx)
		{
			// The ones that are not of a level stay as they are.
			if(!(ActorManagerActorFlags(actor_manager, alive[idx - 1]) & ActorFlag_Persistent))
			{
				ActorManagerDestroyActor(actor_manager, alive[idx - 1]);
			}
		}
		screen_level->live = {};
		engine->view.selected_entity_id = ENTITY_ID_NONE;
		engine->view.isolated_entity_id = ENTITY_ID_NONE;
		change->b_emptied = true;
		return;
	}
    
	if(actor_manager->quarantine_count > 0)
	{
		return;
	}
	if(change->b_unload_before)
	{
		change->b_unload_before = false;
		AssetManagerUnloadUnused(&engine->shared_data);
	}
	b32 b_made = LiveLevelMake(&screen_level->live, change->live.path, change->level, actor_manager, g_engine_camera,
	                           &screen_level->lighting, &screen_level->game_mode);
	if(b_made && (change->live.state != LiveLevel_None))
	{
		screen_level->live.state = change->live.state;
	}
	change->b_active = false;
	change->b_emptied = false;
	change->b_unload = true;
	LOG(LogLevel, Log, "Level: %s, %u actors", screen_level->live.path ? screen_level->live.path : "new", ActorManagerLiveCount(actor_manager));
	GameModuleLevelLoaded(SUBSYSTEM(&engine->shared_data, GameModule));
}

global_f b32
EngineSaveLevelAs(engine_t *engine, char *name, char **reason)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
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
		text_format(path, sizeof(path), "%s%s.level", LevelsDir(), name);
		char *file_name = path + cstr_size(LevelsDir());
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
		else if(!PlatformCreateDirectory(LevelsDir()))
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
	live.path = NameText(NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), path));
	live.state = LiveLevel_Loaded;
	if(!LiveLevelSave(&live, &g_memory.transient, SUBSYSTEM(&engine->shared_data, ActorManager), g_engine_camera,
	                  &screen_level->lighting, screen_level->game_mode, reason))
	{
		return false;
	}
	if(!EngineSaveAddonShapes(engine, reason))
	{
		return false;
	}
	screen_level->live = live;
	engine->quit.b_unsaved_changes = false;
	engine->quit.b_armed = false;
	EngineScanAssets(engine);
	return true;
}

global_f b32
EngineScanAssets(engine_t *engine)
{
	TRACE(EngineScanAssets);
	return AssetRegistryScan(SUBSYSTEM(&engine->shared_data, AssetRegistry), AssetsDir(), &engine->shared_data);
}

global_f u32
EngineReloadAnimations(engine_t *engine, u32 *failed)
{
	TRACE(EngineReloadAnimations);
	*failed = 0;
	if(!AnimationsManagerChanged(SUBSYSTEM(&engine->shared_data, AnimationsManager)))
	{
		return 0;
	}
	EngineScanAssets(engine);
	return AnimationsManagerReload(SUBSYSTEM(&engine->shared_data, AnimationsManager), SUBSYSTEM(&engine->shared_data, AssetRegistry), SUBSYSTEM(&engine->shared_data, ActorManager), failed);
}

global_f u32
EngineImportAssets(engine_t *engine)
{
	return AssetRegistryImport(SUBSYSTEM(&engine->shared_data, AssetRegistry), AssetsDir(), &engine->shared_data);
}

global_f b32
EngineSaveAddonShapes(engine_t *engine, char **reason)
{
	if(AddonShapesSave(SUBSYSTEM(&engine->shared_data, AddonShapes)))
	{
		return true;
	}
	if(reason)
	{
		*reason = "what is painted could not be written (see the log)";
	}
	return false;
}

global_f name_t
EngineNewAddonShape(engine_t *engine, char *name, addon_shape_t *copy_from, char **reason)
{
	name_t file = AddonShapesNew(SUBSYSTEM(&engine->shared_data, AddonShapes), AddonsDir(), name, copy_from, reason);
	if(!NameIsNone(file))
	{
		EngineScanAssets(engine);
	}
	return file;
}

global_f name_t
EngineSaveActorAsset(engine_t *engine, actor_t *actor, char **reason)
{
	level_actor_desc_t desc;
	if(!LevelActorCapture(actor, &desc))
	{
		if(reason)
		{
			*reason = "it cannot be put in a file (see the log)";
		}
		return NAME_NONE; // it says why
	}
	name_t path = ActorAssetSaveNew(&engine->shared_data, ActorsDir(), &desc, reason);
	if(!NameIsNone(path))
	{
		EngineSaveAddonShapes(engine, 0); // the type names its shapes: they have to be as they are seen
		EngineScanAssets(engine);
	}
	return path;
}

global_f b32
EngineUpdateActorAsset(engine_t *engine, name_t path, actor_t *actor)
{
	level_actor_desc_t desc;
	if(!LevelActorCapture(actor, &desc) ||
	   !ActorAssetSave(NameText(path), &desc))
	{
		LOG(LogAssetFile, Error, "Could NOT save %s", NameText(path));
		return false;
	}
	LOG(LogAssetFile, Log, "Saved %s", NameText(path));
	return true;
}

global_f b32
EngineSaveLevel(engine_t *engine, char **reason)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	if(!LiveLevelSave(&screen_level->live, &g_memory.transient, SUBSYSTEM(&engine->shared_data, ActorManager),
					  g_engine_camera, &screen_level->lighting, screen_level->game_mode, reason) ||
	   !EngineSaveAddonShapes(engine, reason))
	{
		return false;
	}
	engine->quit.b_unsaved_changes = false;
	engine->quit.b_armed = false;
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

/** Command line mode without screenshot: quits at --frames, or --seconds after the first frame. (With a screenshot it quits once the
 * image is written.) */
internal_f void
EngineUpdateAutoQuit(engine_t *engine)
{
	if(CommandLineHas("screenshot"))
	{
		return;
	}
	u32 quit_frame = 0;
	if(CommandLineGetU32("frames", &quit_frame) && (engine_frame >= quit_frame))
	{
		engine->is_running = false;
	}
	u32 seconds = 0;
	if(CommandLineGetU32("seconds", &seconds))
	{
		f64 now = PlatformNow();
		if(engine->quit.seconds_since_ms == 0.0)
		{
			engine->quit.seconds_since_ms = now;
		}
		if(now - engine->quit.seconds_since_ms >= (f64)seconds * 1000.0)
		{
			engine->is_running = false;
		}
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
    
	SCRATCH_ARENA(&g_memory.transient);
	level_desc_t *level = EngineLevelDesc(engine, temp_arena);
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	b32 b_ok = level && LevelCapture(SUBSYSTEM(&engine->shared_data, ActorManager), g_engine_camera, &screen_level->lighting,
	                                 screen_level->game_mode, level) &&
		LevelFileSave(temp_arena, path, level, 0); // whole: what is alive, as it is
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
CreateRenderThread(mythread_t *render_thread)
{	
	// TODO Review the thread memory
	string_t render_thread_name = STRING_V(&g_memory.threads, "render_thread");	
	start_thread(render_thread, &g_memory.threads, render_thread_name, RenderThreadLoop, 0);
}

#if !defined(BUILD_RELEASE)
#error "BUILD_RELEASE must be 0 or 1: build.bat defines it (debug / release)"
#endif

#if BUILD_RELEASE
#define GAME_BUILD_MODE "release"
#else
#define GAME_BUILD_MODE "debug"
#endif

/** Where what a build writes goes. */
internal_f void
EngineGameBuildOutputPath(game_build_t *build, char *path, u32 path_size)
{
	PathsJoin(path, path_size, LogsDir(), build->b_cook ? (char*)GAME_COOK_OUTPUT_FILE : (char*)GAME_BUILD_OUTPUT_FILE);
}

/** Runs it from the engine's folder, without waiting. */
internal_f b32
EngineStartGameBuild(engine_t *engine, b32 b_cook, char *command)
{
	game_build_t *build = &engine->game_build;
	if(build->process)
	{
		LOG(LogBuild, Warning, "The game is already being %s", build->b_cook ? (char*)"cooked" : (char*)"built");
		return false;
	}
	build->b_cook = b_cook;
    
	PlatformCreateDirectory(LogsDir());
	char output_path[PLATFORM_MAX_PATH];
	EngineGameBuildOutputPath(build, output_path, sizeof(output_path));
	build->process = PlatformProcessStart(command, EngineDir(), output_path);
	if(!build->process)
	{
		build->result = GameBuild_Failed;
		++build->finished_count;
		return false;
	}
	return true;
}

global_f b32
EngineBuildGame(engine_t *engine)
{
	char command[PLATFORM_MAX_PATH];
	text_format(command, sizeof(command), (char*)PLATFORM_BUILD_GAME_COMMAND(GAME_BUILD_MODE), PathsProjectFolder());
	if(!EngineStartGameBuild(engine, false, command))
	{
		return false;
	}
	LOG(LogBuild, Log, "Building the code of %s (" GAME_BUILD_MODE ")...", PathsProjectFolder());
	return true;
}

global_f b32
EngineCookGame(engine_t *engine)
{
	char command[PLATFORM_MAX_PATH];
	text_format(command, sizeof(command), (char*)PLATFORM_COOK_COMMAND, PathsProjectFolder());
	if(!EngineStartGameBuild(engine, true, command))
	{
		return false;
	}
	LOG(LogBuild, Log, "Cooking %s...", PathsProjectFolder());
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
EngineLogGameBuildOutput(game_build_t *build)
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t output = {};
	char output_path[PLATFORM_MAX_PATH];
	EngineGameBuildOutputPath(build, output_path, sizeof(output_path));
	if(!PlatformReadFile(temp_arena, output_path, &output))
	{
		LOG(LogBuild, Warning, "could not read %s", output_path);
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
			// The cook, "[cook] FAILED: ...", and the editor that cooks, "[LogCook] Error: ...".
			u32 verbosity = LogVerbosity_Log;
			if(EngineTextContains(line, length, (char*)": error") || EngineTextContains(line, length, (char*)": fatal error") ||
			   EngineTextContains(line, length, (char*)"[cook] FAILED") || EngineTextContains(line, length, (char*)"] Error: "))
			{
				verbosity = LogVerbosity_Error;
			}
			else if(EngineTextContains(line, length, (char*)": warning") || EngineTextContains(line, length, (char*)"] Warning: "))
			{
				verbosity = LogVerbosity_Warning;
			}
			// Not the memory that editor asks for when it starts: it says nothing of the cook.
			if(!EngineTextContains(line, length, (char*)"Mayorana Log:"))
			{
				LogWrite(LogBuild, verbosity, (char*)"%.*s", (s32)length, line);
			}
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
    
	EngineLogGameBuildOutput(build);
	build->result = (exit_code == 0) ? GameBuild_Succeeded : GameBuild_Failed;
	++build->finished_count;
	if(build->b_cook)
	{
		if(build->result == GameBuild_Succeeded)
		{
			LOG(LogBuild, Log, "The game is cooked");
		}
		else
		{
			LOG(LogBuild, Error, "The game was not cooked (exit code %u): what there was in cooked/ is as it was", exit_code);
		}
		return;
	}
	if(build->result == GameBuild_Succeeded)
	{
		LOG(LogBuild, Log, "The game is built");
	}
	else
	{
		LOG(LogBuild, Error, "The game did not build (exit code %u): the game keeps running the last one", exit_code);
	}
}

/** Its shapes and its UI, from zero. */
internal_f void
EngineClearFrame(frame_data_t *frame)
{
	DebugDrawClear(&frame->debug_draw);
	DebugDrawClear(&frame->world_overlay);
	UIDrawClear(&frame->ui_draw);
	UIDrawClear(&frame->game_ui_draw);
	frame->pick.b_enabled = false;
	frame->view = RenderView_Normal;
	frame->selected_entity_id = ENTITY_ID_NONE;
	frame->isolated_entity_id = ENTITY_ID_NONE;
}

/** This frame's data, which the render thread is done with, from zero, and this frame's input read. */
global_f void
EngineOpenFrame(engine_t *engine)
{
	frame_data_t *write = &engine->frame_pipeline->buffers[engine->frame_pipeline->game_index];
	write->frame_number = ++engine_frame;
    
	// The render thread is done with these buffers (SyncWithRenderThread waited for it): start their shapes from zero.
	EngineClearFrame(write);
	write->b_scene = true; // but with a tab of the editor's that has none
	for(u32 idx = 0;
		idx < WINDOW_CHILDREN_MAX;
		++idx)
	{
		frame_data_t *child = EngineWindowFrame(engine, idx + 1);
		EngineClearFrame(child);
		child->frame_number = write->frame_number;
		child->b_shown = false; // whoever has something in it says so
		child->b_scene = false;
	}
	WindowManagerUpdate(&engine->window_manager);
	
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
	write->camera = engine->view.camera ? *engine->view.camera : *g_engine_camera;
	write->lighting = SUBSYSTEM(&engine->shared_data, Level)->lighting;
	write->b_debug_grid = engine->view.b_debug_grid;
	write->view = engine->view.render_view;
	write->selected_entity_id = engine->view.selected_entity_id;
	write->isolated_entity_id = engine->view.isolated_entity_id;
	write->b_measure_gpu = engine->perf.b_open;
	write->b_vsync = CONFIG(&engine->shared_data, Engine)->frame.b_vsync;
	if(engine->perf.b_open && engine->ui.b_ready)
	{
		// Last: on top of the editor's UI.
		u32 width = 0;
		u32 height = 0;
		WindowGetClientSize(&engine->main_window, &width, &height);
		PerfOverlayDraw(&engine->perf, &write->ui_draw, &engine->ui.fonts[EngineFont_Mono], width, height);
	}
    
	RenderMailBoxReturnReserver(g_engine_reserver);
	PerfOverlayFrameEnd(&engine->perf, PlatformNow(), RendererGPUFrameMs()); // before waiting for the render thread: not work
	SyncWithRenderThread(engine->frame_pipeline);
}

/** Start of an engine frame: the frame data the render thread is done with is prepared, and this frame's input read.
 * From here until EngineEndFrame the engine thread owns the mailbox (it can send render commands). */
internal_f void
EngineBeginFrame(engine_t *engine)
{
	engine->perf.budget_ms = 1000.0f / (f32)CONFIG(&engine->shared_data, Engine)->frame.target_fps;
	PerfOverlayFrameBegin(&engine->perf, PlatformNow());
	TRACE(EngineBeginFrame);
	// The engine thread owns the geometry arena, so the reset happens here and never while the
	// render thread could still read a mesh being imported.
	MeshImporterTryFreeGeometryMemory(&engine->shared_data);
    
	// Destroyed actor ids that waited long enough can be reused (the render thread is done with them).
	ActorManagerBeginFrame(SUBSYSTEM(&engine->shared_data, ActorManager));
	
	RenderMailBoxAsignReserver(g_engine_reserver);
	EngineUpdateLevelChange(engine);
	EngineUpdateGameBuild(engine);
	if(g_trace.b_full && g_trace.recording)
	{
		EngineStopTrace(engine);
	}
	// The game's code, if it was built again. In the cooked game nobody builds it.
	if(!ContentIsCooked() && GameModuleHotReload(SUBSYSTEM(&engine->shared_data, GameModule)))
	{
		// The new code has other TRACEs in the same numbers.
		EngineStopTrace(engine);
		TraceForgetGameNames();
		engine->b_game_reloaded = true;
	}
	
	EngineOpenFrame(engine);
	EditorApplyScript(engine);
}

/** The game's UI opens its frame, at the start of a frame of the game: with what it drew last frame it knows whether the mouse is its
 * own. Returns whether the mouse is a UI's this frame (the game's, or the editor's: then the game's does not get it at all). b_no_mouse = it is nobody's. */
internal_f b32
EngineBeginGameUI(engine_t *engine, u32 view_width, u32 view_height, b32 b_no_mouse)
{
	engine_ui_t *ui = &engine->ui;
	if(!ui->b_game_ready)
	{
		return ui->b_game_mouse_blocked || b_no_mouse;
	}
	ui_input_t input = {};
	input.mouse_x = -100000.0f; // nowhere: nothing of it is under the mouse
	input.mouse_y = -100000.0f;
	if(!ui->b_game_mouse_blocked && !b_no_mouse)
	{
		s32 mouse_x = 0;
		s32 mouse_y = 0;
		InputMousePosition(&mouse_x, &mouse_y);
		input.mouse_x = (f32)mouse_x;
		input.mouse_y = (f32)mouse_y;
		input.b_left_down = IsMouseButtonPressed(MouseButton_Left);
		input.b_left_pressed = IsMouseButtonJustPressed(MouseButton_Left);
		input.b_left_released = IsMouseButtonJustReleased(MouseButton_Left);
		input.wheel = InputMouseWheel();
	}
	input.window_width = (f32)view_width;
	input.window_height = (f32)view_height;
	UIBeginFrame(&ui->game, &input, EngineGameUIDraw(engine));
	UIPushFont(&ui->game, &ui->fonts[EngineFont_Mono]);
	return ui->b_game_mouse_blocked || b_no_mouse || UIWantsMouse(&ui->game);
}

/** After the game's logic: what the game shows is built (its widgets: every one ticks, the shown ones are built, each one its
 * children) and the frame of its UI closes: its list goes to the renderer with the frame. */
internal_f void
EngineProcessGameUI(engine_t *engine, u32 view_width, u32 view_height, f32 dt)
{
	TRACE(EngineProcessGameUI);
	engine_ui_t *ui = &engine->ui;
	if(ui->b_game_ready)
	{
		// The fade, over the world and under the widgets.
		player_controller_t *player_controller = SUBSYSTEM(&engine->shared_data, PlayerController);
		if(player_controller && (player_controller->fade.amount > 0.0f))
		{
			player_fade_t *fade = &player_controller->fade;
			ui_color_t color = UI_COLOR(F32Clamp(fade->color.x, 0.0f, 1.0f) * 255.0f, F32Clamp(fade->color.y, 0.0f, 1.0f) * 255.0f,
			                            F32Clamp(fade->color.z, 0.0f, 1.0f) * 255.0f, F32Clamp(fade->amount, 0.0f, 1.0f) * 255.0f);
			UIDrawRect(EngineGameUIDraw(engine), { 0.0f, 0.0f, (f32)view_width, (f32)view_height }, color);
		}
		WidgetManagerProcess(SUBSYSTEM(&engine->shared_data, WidgetManager), &ui->game, g_engine_camera,
		                     SUBSYSTEM(&engine->shared_data, ActorManager), view_width, view_height, ui->game_top, dt);
		UIEndFrame(&ui->game);
	}
}

global_f void
EngineGameBetweenLevels(engine_t *engine)
{
	if(!SUBSYSTEM(&engine->shared_data, GameModule)->b_running)
	{
		return;
	}
	u32 view_width = 0;
	u32 view_height = 0;
	WindowGetClientSize(&engine->main_window, &view_width, &view_height);
	EngineBeginGameUI(engine, view_width, view_height, true);
	EngineProcessGameUI(engine, view_width, view_height, 0.0f);
}

global_f void
EngineGameUpdate(engine_t *engine, f32 dt)
{
	TRACE(EngineGameUpdate);
	u32 view_width = 0;
	u32 view_height = 0;
	WindowGetClientSize(&engine->main_window, &view_width, &view_height);
	// The game's UI first: a click over it is not the world's (nor an action of the game).
	player_controller_t *player_controller = SUBSYSTEM(&engine->shared_data, PlayerController);
	b32 b_leaving = PlayerControllerIsLeaving(player_controller); // on the way to another level nobody moves the player
	b32 b_no_keys = engine->quit.b_keyboard_captured || b_leaving;
	b32 b_ui_has_mouse = EngineBeginGameUI(engine, view_width, view_height, b_leaving);
	// The game's input broadcasts (devices -> actions -> the game's listeners), then its frame.
	InputManagerUpdate(SUBSYSTEM(&engine->shared_data, InputManager), SUBSYSTEM(&engine->shared_data, EventManager), &g_input,
	                   b_no_keys, b_ui_has_mouse);
	ActionManagerUpdate(SUBSYSTEM(&engine->shared_data, ActionManager), SUBSYSTEM(&engine->shared_data, EventManager));
	PlayerControllerEnsureCamera(player_controller, SUBSYSTEM(&engine->shared_data, ActorManager), g_engine_camera);
	// "Up the screen" and the ground under the mouse, for the game.
	PlayerControllerSetView(player_controller, g_engine_camera, view_width, view_height, g_input.mouse.x, g_input.mouse.y);
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(&engine->shared_data, GameModeManager);
	GameModeManagerSetDraw(game_mode_manager, g_engine_camera, EngineWorldOverlay(engine), EngineDebugDraw(engine));
	GameModeManagerSetUIHasMouse(game_mode_manager, b_ui_has_mouse);
	{
		TRACE(GameUpdate);
		GameModuleUpdate(SUBSYSTEM(&engine->shared_data, GameModule), &g_input, dt);
	}
	BlueprintManagerUpdate(SUBSYSTEM(&engine->shared_data, BlueprintManager), dt); // after the game: what it said happens in this frame
	PlayerControllerUpdateTravel(&engine->shared_data, dt);
	EngineProcessGameUI(engine, view_width, view_height, dt);
	actor_manager_t *actor_manager = SUBSYSTEM(&engine->shared_data, ActorManager);
	AnimationsManagerUpdate(SUBSYSTEM(&engine->shared_data, AnimationsManager), actor_manager, dt); // after: what the game asks for is seen now
	// What is seen: the camera in use, after whoever moved. Its keys, only if they are the game's (the editor may be typing).
	PlayerControllerUpdateCamera(player_controller, actor_manager, &CONFIG(&engine->shared_data, Engine)->camera, b_no_keys ? 0 : &g_input,
	                             !engine->ui.b_game_mouse_blocked && !b_leaving, dt, g_engine_camera);
}

global_f void
EngineGameStop(engine_t *engine)
{
	GameModuleStop(SUBSYSTEM(&engine->shared_data, GameModule));
}

/** Who updates this frame: the editor in the editor build, the game otherwise. */
internal_f void
EngineUpdateFrame(engine_t *engine, f32 dt_seconds)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	TRACE(EngineUpdateFrame);
	if(!ContentIsCooked()) // what is in game.pack does not change
	{
		ConfigUpdate(engine->config, dt_seconds, &g_memory.transient); // a file that changed: its Live fields at once
		GameplayTagsUpdate(SUBSYSTEM(&engine->shared_data, GameplayTags), dt_seconds); // the list of tags, written by hand
		AssetManagerUpdate(SUBSYSTEM(&engine->shared_data, AssetManager), dt_seconds); // the reflected assets whose file changed
	}
	if(EditorRunFrame(engine, dt_seconds))
	{
		return;
	}
	if(screen_level->change.b_emptied)
	{
		EngineGameBetweenLevels(engine);
		return; // between two levels: there is no world to update
	}
	if(engine->b_game_reloaded)
	{
		// New code: the game starts again, with the level as it is in its file (if it can not be read, logged, with the
		// level as it is). If another level is already on its way, that one.
		engine->b_game_reloaded = false;
		GameModuleApplyPendingData(SUBSYSTEM(&engine->shared_data, GameModule)); // the level comes from its file
		EngineScanAssets(engine); // the actor assets, with the game's types as they are now
		if(!screen_level->change.b_active && screen_level->live.path && EngineRequestLevel(engine, screen_level->live.path))
		{
			return;
		}
	}
	EngineGameUpdate(engine, dt_seconds);
	if(SUBSYSTEM(&engine->shared_data, GameModule)->b_quit_asked)
	{
		engine->is_running = false;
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
	AddonShapesUpload(SUBSYSTEM(&engine->shared_data, AddonShapes));
    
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
	CreateRenderThread(&render_thread);
	
	
	config_Engine_t *config = CONFIG(&engine->shared_data, Engine);
	f32 dt_seconds = 1.0f / (f32)config->frame.target_fps;
	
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
            
			TRACE_WAIT(WaitForFrameTime); // at most frame.target_fps frames a second (the configuration: it may change)
			PlatformWaitUntil(frame_begin + 1000.0 / (f64)config->frame.target_fps);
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