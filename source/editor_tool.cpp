/* date = December 18th 2026 */

#if WITH_EDITOR

/////////////////////
//// What the tools that edit an asset have in common

internal_f void*
EditorCopiesAt(editor_copies_t *history, u32 position)
{
	return history->copies + (u64)history->copy_size * ((history->first + position) % history->max);
}

global_f void
EditorCopiesInit(editor_copies_t *history, arena_t *memory, u32 copy_size, u32 max)
{
	*history = {};
	history->copies = (u8*)push_size(memory, (u64)copy_size * max);
	history->copy_size = copy_size;
	history->max = max;
}

global_f void
EditorCopiesStart(editor_copies_t *history, void *now)
{
	history->first = 0;
	history->count = 1;
	history->position = 0;
	history->saved = 0;
	bytes_copy(EditorCopiesCurrent(history), now, history->copy_size);
}

global_f void*
EditorCopiesCurrent(editor_copies_t *history)
{
	return EditorCopiesAt(history, history->position);
}

global_f void
EditorCopiesPush(editor_copies_t *history, void *now)
{
	// What was undone cannot be done again after another change.
	history->count = history->position + 1;
	if(history->saved > (s32)history->position)
	{
		history->saved = -1;
	}
	// Full: the oldest goes.
	if(history->count == history->max)
	{
		history->first = (history->first + 1) % history->max;
		--history->count;
		history->saved = (history->saved > 0) ? (history->saved - 1) : -1;
	}
	history->position = history->count++;
	bytes_copy(EditorCopiesCurrent(history), now, history->copy_size);
}

global_f b32
EditorCopiesCanStep(editor_copies_t *history, s32 step)
{
	return (step < 0) ? (history->position > 0) : (history->position + 1 < history->count);
}

global_f void
EditorNoticeSay(editor_notice_t *notice, u32 verbosity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	EditorNoticeSet(notice, verbosity, format, args);
	va_end(args);
}

global_f b32
EditorNoticeMayDiscard(editor_notice_t *notice, b32 b_dirty)
{
	if(!b_dirty || (notice->b_discard_warning && (notice->seconds_left > 0.0f)))
	{
		return true;
	}
	EditorNoticeSay(notice, LogVerbosity_Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
	notice->b_discard_warning = true;
	return false;
}

global_f b32
EditorNoticeMayClose(editor_notice_t *notice, b32 b_dirty)
{
	if(!b_dirty || (notice->b_quit_warning && (notice->seconds_left > 0.0f)))
	{
		return true;
	}
	EditorNoticeSay(notice, LogVerbosity_Warning, "Unsaved changes: again closes WITHOUT saving (Ctrl+S saves)");
	notice->b_quit_warning = true;
	return false;
}

global_f b32
EditorToolButton(ui_state_t *ui, char *text, b32 b_enabled)
{
	ui_signal_t signal = UIButton(ui, text);
	if(!b_enabled)
	{
		signal.box->text_color = ui->theme.text_weak;
	}
	return signal.b_clicked && b_enabled;
}

global_f void
EditorToolBackground(ui_state_t *ui, ui_input_t *input)
{
	ui_box_t *background = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	background->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	background->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	background->background_color = UI_COLOR(17, 17, 21, 255);
}

global_f name_t
EditorToolStartAsset(engine_shared_data_t *shared_data, u32 asset_type)
{
	if(CommandLineHas("asset"))
	{
		return NameFromText(SUBSYSTEM(shared_data, StringTable), CommandLineGet("asset"));
	}
	asset_registry_t *asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(asset_registry->assets[idx].type == asset_type)
		{
			return asset_registry->assets[idx].path;
		}
	}
	return NAME_NONE;
}

global_f u32
EditorFilePanelBuild(ui_state_t *ui, editor_file_panel_t *panel, name_t *out_open)
{
	u32 action = EditorFileAction_None;
	ui_rect_t rect = { panel->margin, panel->margin, panel->width - panel->margin, panel->margin };
	UIPanelBegin(ui, panel->title, rect);
	UIRowBegin(ui, "");

	// Which one: every asset of its class.
	char *current = !NameIsNone(panel->file) ? EditorFileName(NameText(panel->file)) : (char*)"(none)";
	if(UIDropdownBegin(ui, "File###file", current, cstr_size(current)))
	{
		name_t picked = EditorDrawAssetItems(ui, panel->asset_registry, panel->asset_type, panel->file, 0);
		if(!NameIsNone(picked) && !NameEquals(picked, panel->file))
		{
			*out_open = picked;
			action = EditorFileAction_Open;
		}
		UIDropdownEnd(ui);
	}
	UISpacer(ui, 8.0f);

	// What can be done with it.
	struct file_button_t
	{
		u32 action;
		char *text;
		b32 b_enabled;
	};
	file_button_t buttons[] =
	{
		{ EditorFileAction_Save, "Save (Ctrl+S)", panel->b_dirty },
		{ EditorFileAction_Undo, "Undo",          EditorCopiesCanStep(panel->history, -1) },
		{ EditorFileAction_Redo, "Redo",          EditorCopiesCanStep(panel->history, 1) },
	};
	for(u32 idx = 0;
		idx < ArrayCount(buttons);
		++idx)
	{
		if(EditorToolButton(ui, buttons[idx].text, buttons[idx].b_enabled))
		{
			action = buttons[idx].action;
		}
		UISpacer(ui, panel->button_spacing);
	}
	UISpacer(ui, 16.0f);

	// A new one.
	if(UITextField(ui, panel->new_label, panel->new_name, cstr_size(panel->new_name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(panel->new_name, panel->new_name_capacity, "%.*s", (int)length, text);
	}
	UISpacer(ui, 4.0f);
	if(EditorToolButton(ui, "Create", panel->new_name[0] != 0))
	{
		action = EditorFileAction_New;
	}
	UISpacer(ui, 12.0f + panel->button_spacing);

	// How it is.
	if(panel->error[0])
	{
		ui_box_t *error = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, error, panel->error, cstr_size(panel->error));
		error->text_color = panel->error_color;
	}
	else if(panel->b_dirty)
	{
		UILabel(ui, "Not saved");
	}
	UIRowEnd(ui);
	UIPanelEnd(ui);
	return action;
}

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
	CreateRenderThread(&render_thread);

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
