/* date = December 18th 2026 */

#if WITH_EDITOR

static const editor_tool_desc_t k_editor_tools[] =
{
	{ EditorTool_Telemetry, "telemetry", "Telemetry", TelemetryToolInit, TelemetryToolUpdate },
};
static_assert((ArrayCount(k_editor_tools)) == EditorTool_Num - 1, "Every tool has its row (all but None)");

/* The window of a tool: the same for all. */
struct editor_tool_window_t
{
	editor_ui_resources_t resources;
	ui_state_t ui;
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
	EngineInitCore(engine);
	WindowSetTitle(&engine->main_window, tool->title);
	if(!RendererInit())
	{
		LOG(LogEngine, Error, "The renderer could not be initialised");
		return false;
	}
	// The renderer draws a world with a camera: an empty one, behind the UI.
	g_engine_camera = push_struct(&g_memory.permanent, camera_t);
	CameraIsometricInit(g_engine_camera, { 0.0f, 0.0f, 0.0f });
	engine->lighting = LightingDefault();
	engine->exit_code = EngineExitCode_Ok;

	// The atlas goes to the renderer with a command: before the first frame, like in EngineInit.
	RenderMailBoxAsignReserver(g_engine_reserver);
	b32 b_ui = EditorInitUI(&window->resources, &window->ui);
	RenderMailBoxReturnReserver(g_engine_reserver);
	if(!b_ui)
	{
		LOG(LogEditor, Error, "The tool has no UI: nothing to show");
		return false;
	}

	tool->init();
	return true;
}

/** One frame of the tool. */
internal_f void
EditorAsToolLoop(engine_t *engine, editor_tool_window_t *window, editor_tool_desc_t *tool)
{
	RenderMailBoxAsignReserver(g_engine_reserver);
	EngineOpenFrame(engine);

	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(&engine->main_window, &width, &height);
	ui_input_t input = EditorUIInput(width, height);

	// Esc closes an open list first, and only then the window.
	if(IsKeyJustPressed(InputKey_Escape) && !UIWantsKeyboard(&window->ui))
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

	f64 frame_ms = 1000.0 / (f64)MAX_FPS;
	while(engine->is_running)
	{
		f64 frame_begin = PlatformNow();
		EditorAsToolLoop(engine, &g_editor_tool_window, tool);
		PlatformWaitUntil(frame_begin + frame_ms);
	}
	EngineStopRenderThread(engine, &render_thread);
	return (u32)engine->exit_code;
}

#endif // WITH_EDITOR
