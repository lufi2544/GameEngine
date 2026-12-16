
#include "mesh.cpp"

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
	
	
	engine->main_window = CreateAWindow(200, 200, 1080, 1920);
}


internal_f void
EngineInitSharedData(engine_t *engine)
{
	engine->shared_data.mesh_import_data.pending_importing_meshes = 0;
	engine->shared_data.mesh_import_data.last_frame_importing_meshes = 0;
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
		
	//// RENDERER
	////////		
	if(RendererInit())
	{
		MAYORANA_LOG("Renderer Init successfully");
	}
	else
	{
		MAYORANA_LOG("Windows: Renderer NOT INITALIZED! ");		
	}		
	
	// TODO Maybe application layer and move this to the engine shared data layer
	
    g_engine_camera  = (camera_t*)push_size(&g_memory.permanent, sizeof(camera_t));
	
	// Mesh array init

	ActorManagerInit(&engine->managers.actor_manager);
	
	// The application can already send render commands on init (mesh imports), they go in their own
	// buffer that the render thread processes before the first frame.
	RenderMailBoxAsignReserver(g_engine_reserver);
	ApplicationInit(&engine->shared_data);
	RenderMailBoxReturnReserver(g_engine_reserver);
}

global_f void
EngineUpdate(engine_t *engine, f32 dt_seconds)
{
	ApplicationUpdate(&engine->shared_data, dt_seconds);
}

global_f void 
EngineRender(engine_t *engine)
{
	RendererUpdate(&engine->shared_data);
}


global_f void 
EngineShutDown(engine_t *engine)
{
	
}

global_f void
EngineInput()
{
	HandleInput();
}

volatile u32 engine_frame = 0;
volatile u32 render_frame = 0;

global_f void 
RenderThreadLoop(void* data)
{
	
	arena_t* renderer_memory = RendererGetMemory();
	g_scene = (scene_t*)push_size(renderer_memory, sizeof(scene_t));
	g_scene->scene_proxies = (scene_proxy_t*)push_size(renderer_memory, sizeof(scene_proxy_t) * MAX_ACTORS);
	g_scene->current_scene_proxies = 0;
	g_scene->max_scene_proxies = MAX_ACTORS;
	
	
	/* One render frame per engine frame. The render thread sleeps on render_event until the engine
	 * hands it a frame, so it does not spin. When it is done it signals engine_event.
	 * While the render thread draws frame N the engine thread is already updating frame N+1. */
	while(true)
	{
		PlatformEventWait(g_engine->frame_pipeline->render_event);
		if(!g_engine->is_running)
		{
			break;
		}
		
		RenderMailBoxProcessCommands();
		
		EngineRender(g_engine);
		
		++render_frame;
		g_engine->frame_pipeline->render_index ^= 1;
		
		PlatformEventSignal(g_engine->frame_pipeline->engine_event);		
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

/** One engine frame: input + update, then the frame is handed to the render thread. */
global_f void
EngineRunLoop(engine_t *engine, f32 dt_seconds)
{					
	// The engine thread owns the geometry arena, so the reset happens here and never while the
	// render thread could still read a mesh being imported.
	MeshImporterTryFreeGeometryMemory(&engine->shared_data);
	
	RenderMailBoxAsignReserver(g_engine_reserver);
	
	frame_data_t* write = &engine->frame_pipeline->buffers[engine->frame_pipeline->game_index];
	write->frame_number = ++engine_frame;
	
	PlatformUpdate();
	
	EngineInput();
	EngineUpdate(engine, dt_seconds);
	
	RenderMailBoxReturnReserver(g_engine_reserver);
	SyncWithRenderThread(engine->frame_pipeline);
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
	
	f64 frame_begin = PlatformNow();
	while(engine->is_running)
	{
		EngineRunLoop(engine, dt_seconds);
		
		PlatformWaitUntil(frame_begin + target_ms_frame);
		
		f64 frame_end = PlatformNow();
		dt_seconds = (f32)((frame_end - frame_begin) / 1000.0);
		if(dt_seconds > max_dt_seconds)
		{
			dt_seconds = max_dt_seconds;
		}
		frame_begin = frame_end;
	}
				
	EngineShutDown(engine);	
	
	// is_running is false now: wake the render thread in case it is waiting, so it can exit and be joined.
	PlatformEventSignal(engine->frame_pipeline->render_event);
	
	// TODO scope the render thread somewhere else.
	end_thread(&render_thread, true);
	
	return 0;
}