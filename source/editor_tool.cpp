/* date = December 18th 2026 */

#if WITH_EDITOR

static const editor_tool_desc_t k_editor_tools[] =
{
	{ EditorTool_Telemetry, "telemetry", "Telemetry", TelemetryToolInit, TelemetryToolUpdate, 0,
	  (memory_sandbox_desc_t*)k_telemetry_sandboxes, ArrayCount(k_telemetry_sandboxes) },
	{ EditorTool_Animation, "animation", "Animation", AnimationToolStart, AnimationToolRun, AnimationToolCanClose,
	  (memory_sandbox_desc_t*)k_animation_tool_sandboxes, ArrayCount(k_animation_tool_sandboxes) },
	{ EditorTool_Widget,    "widget",    "Widget",    WidgetToolStart,    WidgetToolRun,    WidgetToolCanClose,
	  (memory_sandbox_desc_t*)k_widget_tool_sandboxes, ArrayCount(k_widget_tool_sandboxes) },
	{ EditorTool_DataAsset, "data_asset", "Data asset", DataAssetInspectorStart, DataAssetInspectorRun, DataAssetInspectorCanClose,
	  (memory_sandbox_desc_t*)k_data_asset_inspector_sandboxes, ArrayCount(k_data_asset_inspector_sandboxes) },
};
static_assert((ArrayCount(k_editor_tools)) == EditorTool_Num - 1, "Every tool has its row (all but None)");

/* The window of a tool: the same for all. */
struct editor_tool_window_t
{
	editor_ui_resources_t resources;
	ui_state_t ui;
	memory_manager_t memory; // the editor sandbox, divided with the tool's table
};

global editor_tool_window_t g_editor_tool_window;

global_f editor_tool_desc_t*
EditorToolDesc(u32 tool)
{
	for(u32 idx = 0;
		idx < (ArrayCount(k_editor_tools));
		++idx)
	{
		if(k_editor_tools[idx].tool == tool)
		{
			return (editor_tool_desc_t*)&k_editor_tools[idx];
		}
	}
	return 0;
}

internal_f editor_tool_desc_t*
EditorToolFindByName(char *name)
{
	for(u32 idx = 0;
		idx < (ArrayCount(k_editor_tools));
		++idx)
	{
		if(cstr_compare(k_editor_tools[idx].name, name))
		{
			return (editor_tool_desc_t*)&k_editor_tools[idx];
		}
	}
	return 0;
}

internal_f b32
EditorAsToolInit(engine_t *engine, editor_tool_window_t *window, editor_tool_desc_t *tool)
{
	// The editor sandbox, in this process, is what the tool asks for.
	memory_sandbox_desc_t sandboxes[enum_memory_sandbox_num];
	ConfigSandboxes(engine->config, sandboxes);
	sandboxes[enum_memory_sandbox_editor].size = (u32)MemoryManagerSizeFor(tool->sandboxes, tool->sandbox_count);
	EngineInitCore(engine, sandboxes, true);
	if(!MemoryManagerInit(&window->memory, EngineRequestMemory(enum_memory_sandbox_editor), tool->sandboxes, tool->sandbox_count))
	{
		LOG(LogEditor, Error, "The tool has no memory");
		return false;
	}
	WindowSetTitle(&engine->main_window, tool->title);
	if(!RendererInit())
	{
		LOG(LogEngine, Error, "The renderer could not be initialised");
		return false;
	}
	// The renderer draws a world with a camera: an empty one, behind the UI.
	g_engine_camera = push_struct(&g_memory.permanent, camera_t);
	CameraIsometricInit(g_engine_camera, { 0.0f, 0.0f, 0.0f });
	engine->exit_code = EngineExitCode_Ok;

	// The atlas goes to the renderer with a command, in the buffer of the first frame (EditorAsToolLoop keeps it): two
	// buffers at the start (this one and the first frame's) left the second frame without one while the render thread
	// was still on them (seen on macOS, where its first frame takes longer).
	RenderMailBoxAsignReserver(g_engine_reserver);
	b32 b_ui = EngineUIInit(&engine->ui) && EditorInitUI(&engine->ui, &window->resources, &window->ui);
	EngineUIUpload(&engine->ui);
	if(!b_ui)
	{
		LOG(LogEditor, Error, "The tool has no UI: nothing to show");
		return false;
	}

	engine->main_window.b_asks_to_close = (tool->can_close != 0);
	tool->init(engine, &window->memory);
	return true;
}

/** One frame of the tool. */
internal_f void
EditorAsToolLoop(engine_t *engine, editor_tool_window_t *window, editor_tool_desc_t *tool, f32 dt)
{
	if(g_engine_reserver->id < 0) // the first frame already has the one of the init
	{
		RenderMailBoxAsignReserver(g_engine_reserver);
	}
	EngineOpenFrame(engine);

	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(&engine->main_window, &width, &height);
	ui_input_t input = EditorUIInput(width, height);

	// Esc closes an open list first, and only then the window.
	b32 b_close = IsKeyJustPressed(InputKey_Escape) && !UIWantsKeyboard(&window->ui);
	b_close = b_close || engine->main_window.b_close_asked;
	engine->main_window.b_close_asked = false;
	if(b_close && (!tool->can_close || tool->can_close()))
	{
		engine->is_running = false;
	}
	if(IsKeyJustPressed(InputKey_F12))
	{
		EngineRequestScreenshotNextName(engine);
	}

	editor_tool_frame_t frame = {};
	frame.ui = &window->ui;
	frame.input = &input;
	frame.draw = EngineUIDraw(engine);
	frame.font = &window->resources.fonts[EditorFont_UI];
	frame.mono_font = &window->resources.fonts[EditorFont_Mono];
	frame.dt = dt;
	tool->update(&frame);

	EngineUpdateAutoScreenshot(engine);
	EngineUpdateAutoQuit(engine);
	EngineCloseFrame(engine);
}

global_f u32
EditorAsToolRun(engine_t *engine)
{
	char *name = CommandLineGet("tool");
	editor_tool_desc_t *tool = EditorToolFindByName(name);
	if(!tool)
	{
		LOG(LogCommandLine, Error, "--tool %s: there is no such tool", name);
		return EngineExitCode_BadCommandLine;
	}
	if(!EditorAsToolInit(engine, &g_editor_tool_window, tool))
	{
		return EngineExitCode_ToolFailed;
	}
	mythread_t render_thread;
	CreateRenderThread(&engine->shared_data, &render_thread, engine);

	config_Engine_t *config = CONFIG(&engine->shared_data, Engine);
	f32 dt = 1.0f / (f32)config->frame.target_fps;
	while(engine->is_running)
	{
		f64 frame_begin = PlatformNow();
		EditorAsToolLoop(engine, &g_editor_tool_window, tool, dt);
		PlatformWaitUntil(frame_begin + 1000.0 / (f64)config->frame.target_fps);
		dt = (f32)((PlatformNow() - frame_begin) / 1000.0);
		dt = (dt < 0.1f) ? dt : 0.1f; // a window being moved stops the loop
	}
	EngineStopRenderThread(engine, &render_thread);
	return (u32)engine->exit_code;
}

#endif // WITH_EDITOR
