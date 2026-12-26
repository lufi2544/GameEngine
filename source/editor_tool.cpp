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
	background->background_color = ui->theme.background;
}

/** A stretch of an arrow, across or down. */
internal_f void
EditorToolDrawStretch(ui_draw_list_t *draw, f32 x0, f32 y0, f32 x1, f32 y1, ui_color_t color)
{
	ui_rect_t rect = { (x0 < x1) ? x0 : x1, (y0 < y1) ? y0 : y1, ((x0 < x1) ? x1 : x0) + 2.0f, ((y0 < y1) ? y1 : y0) + 2.0f };
	UIDrawRect(draw, rect, color);
}

global_f char*
EditorToolShownName(char *name, char *text, u32 text_size)
{
	// What the code marks a yes or no with says nothing here.
	char *from = ((name[0] == 'b') && (name[1] == '_') && name[2]) ? (name + 2) : name;
	u32 length = 0;
	for(u32 idx = 0;
		from[idx] && (length + 2 < text_size);
		++idx)
	{
		// "hit.b_critical": the second word has its mark too.
		if((from[idx] == '.') && (from[idx + 1] == 'b') && (from[idx + 2] == '_') && from[idx + 3])
		{
			text[length++] = ' ';
			idx += 2;
			continue;
		}
		// A word begins with a capital, but for the ones of a word that is all of them ("HUDShow", "HUD Show").
		char before = (idx > 0) ? from[idx - 1] : 0;
		b32 b_capital = (from[idx] >= 'A') && (from[idx] <= 'Z');
		b32 b_after_capital = (before >= 'A') && (before <= 'Z');
		b32 b_small_next = (from[idx + 1] >= 'a') && (from[idx + 1] <= 'z');
		if(b_capital && (idx > 0) && (before != '_') && (before != '.') && (!b_after_capital || b_small_next))
		{
			text[length++] = ' ';
		}
		text[length++] = ((from[idx] == '_') || (from[idx] == '.')) ? ' ' : from[idx];
	}
	text[length] = 0;
	return text;
}

global_f void
EditorToolButtonRoom(ui_state_t *ui, char *text, f32 width, f32 *x, u32 *row_count)
{
	f32 needed = FontTextWidth(UI_STACK_TOP(ui, font), text, UIDisplayLength(text)) + 2.0f * UI_STACK_TOP(ui, text_padding) + 4.0f;
	if((*x > 4.0f) && (*x + needed > width))
	{
		UIRowEnd(ui);
		UISpacer(ui, 4.0f);
		UIRowBegin(ui, "");
		UISpacer(ui, 4.0f);
		*x = 4.0f;
		++*row_count;
	}
	*x += needed;
}

global_f void
EditorToolSetTextCut(ui_state_t *ui, ui_box_t *box, char *text, f32 width)
{
	u32 length = cstr_size(text);
	if(FontTextWidth(box->font, text, length) <= width)
	{
		UIBoxSetText(ui, box, text, length);
		return;
	}
	f32 left = width - FontTextWidth(box->font, (char*)"...", 3);
	while((length > 0) && (FontTextWidth(box->font, text, length) > left))
	{
		--length;
	}
	char cut[UI_EDIT_MAX];
	text_format(cut, sizeof(cut), "%.*s...", (s32)length, text);
	UIBoxSetText(ui, box, cut, cstr_size(cut));
}

global_f void
EditorToolBuildText(ui_state_t *ui, font_t *font, char *text, f32 width, ui_color_t color)
{
	u32 left = cstr_size(text);
	while(left > 0)
	{
		u32 length = FontFitWords(font, text, left, width);
		ui_box_t *line = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, line, text, length);
		line->text_color = color;
		text += length;
		left -= length;
	}
}

/** The head of a wire that ends here, coming from the left. */
internal_f void
EditorToolDrawHead(ui_draw_list_t *draw, editor_tool_point_t end, ui_color_t color, u32 head)
{
	for(u32 idx = 0;
		idx < head;
		++idx)
	{
		f32 half = (f32)idx * 0.75f + 1.0f;
		UIDrawRect(draw, ui_rect_t{ end.x + (f32)(head - 1 - idx), end.y + 1.0f - half, end.x + (f32)(head - idx), end.y + 1.0f + half }, color);
	}
}

global_f void
EditorToolDrawRoute(ui_draw_list_t *draw, editor_tool_point_t *points, u32 point_count, ui_color_t color, u32 head)
{
	for(u32 idx = 0;
		idx + 1 < point_count;
		++idx)
	{
		EditorToolDrawStretch(draw, points[idx].x, points[idx].y, points[idx + 1].x, points[idx + 1].y, color);
	}

	EditorToolDrawHead(draw, points[point_count - 1], color, head);
}

#define EDITOR_TOOL_CURVE_SKIP 24   // points left out in a row, at most
#define EDITOR_TOOL_CURVE_DRAWN 64  // points of the line drawn at once

global_f void
EditorToolDrawCurve(ui_draw_list_t *draw, editor_tool_point_t *points, u32 point_count, f32 thickness, ui_color_t color, u32 head, f32 off)
{
	// Its middle is where the one of the head is.
	ui_point_t line[EDITOR_TOOL_CURVE_DRAWN];
	u32 line_count = 0;
	line[line_count++] = { points[0].x, points[0].y + 1.0f };
	u32 at = 0;
	while(at + 1 < point_count)
	{
		// The farthest point that a straight stretch reaches with the ones between on it.
		u32 next = at + 1;
		for(u32 far = at + 2;
			(far < point_count) && (far - at <= EDITOR_TOOL_CURVE_SKIP);
			++far)
		{
			ui_point_t direction = UIDrawDirection(points[at], points[far]);
			b32 b_on = true;
			f32 along_before = 0.0f;
			for(u32 between = at + 1;
				b_on && (between <= far);
				++between)
			{
				f32 x = points[between].x - points[at].x;
				f32 y = points[between].y - points[at].y;
				f32 along = x * direction.x + y * direction.y;
				b_on = (F32Abs(x * direction.y - y * direction.x) <= off) && (along >= along_before);
				along_before = along;
			}
			if(!b_on)
			{
				break;
			}
			next = far;
		}

		// Two in the same place are one.
		b32 b_same = (F32Abs(points[next].x - points[at].x) < 0.01f) && (F32Abs(points[next].y - points[at].y) < 0.01f);
		at = next;
		if(!b_same)
		{
			line[line_count++] = { points[at].x, points[at].y + 1.0f };
		}
		if(line_count == ArrayCount(line))
		{
			UIDrawLine(draw, line, line_count, thickness, color);
			line[0] = line[line_count - 1];
			line_count = 1;
		}
	}
	if(line_count > 1)
	{
		UIDrawLine(draw, line, line_count, thickness, color);
	}
	EditorToolDrawHead(draw, points[point_count - 1], color, head);
}

global_f void
EditorToolDrawArrow(ui_draw_list_t *draw, f32 x0, f32 y0, f32 x1, f32 y1, f32 lane, ui_color_t color)
{
	f32 end = x1 - 8.0f;
	if(end - x0 >= 16.0f)
	{
		f32 middle = F32Round((x0 + end) * 0.5f);
		editor_tool_point_t points[] = { { x0, y0 }, { middle, y0 }, { middle, y1 }, { end, y1 } };
		EditorToolDrawRoute(draw, points, ArrayCount(points), color);
		return;
	}
	f32 out = x0 + 12.0f;
	f32 in = end - 8.0f;
	editor_tool_point_t points[] = { { x0, y0 }, { out, y0 }, { out, lane }, { in, lane }, { in, y1 }, { end, y1 } };
	EditorToolDrawRoute(draw, points, ArrayCount(points), color);
}

global_f ui_box_t*
EditorToolCanvas(ui_state_t *ui, char *key, ui_rect_t rect, ui_box_draw_t custom_draw)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip |
	                           UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, key);
	box->fixed_position[UIAxis_X] = rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0;
	box->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0, 1.0f);
	box->background_color = ui->theme.field_background;
	box->border_color = ui->theme.border;
	box->custom_draw = custom_draw;
	return box;
}

global_f u32
EditorFilePanelBuild(ui_state_t *ui, editor_file_panel_t *panel)
{
	u32 action = EditorFileAction_None;
	ui_rect_t rect = { panel->margin, panel->margin, panel->width - panel->margin, panel->margin };
	UIPanelBegin(ui, panel->title, rect);
	UIRowBegin(ui, "");

	// Which one.
	UILabel(ui, !NameIsNone(panel->file) ? EditorFileName(NameText(panel->file)) : (char*)"(none)");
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
	}
	UISpacer(ui, 16.0f);

	// How it is: changed in its text...
	if(panel->text_name)
	{
		char said[PLATFORM_MAX_PATH];
		text_format(said, sizeof(said), "From %s: change it there", panel->text_name);
		UILabel(ui, said);
		if(EditorToolButton(ui, (char*)"Open the text", true))
		{
			action = EditorFileAction_OpenText;
		}
	}

	// ... or here.
	if(panel->error[0])
	{
		u32 flags = UIBoxFlag_DrawText | (panel->b_error_button ? (UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects) : 0);
		ui_box_t *error = UIBuildBox(ui, flags, (char*)(panel->b_error_button ? "###file_error" : ""));
		error->background_color = ui->theme.panel_background;
		UIBoxSetText(ui, error, panel->error, cstr_size(panel->error));
		error->text_color = panel->error_color;
		if(panel->b_error_button && UISignalFromBox(ui, error).b_clicked)
		{
			action = EditorFileAction_Error;
		}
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
	{ EditorTool_Telemetry, "telemetry", "Telemetry", TelemetryToolInit, TelemetryToolUpdate,
	  (memory_sandbox_desc_t*)k_telemetry_sandboxes, ArrayCount(k_telemetry_sandboxes), false },
	{ EditorTool_Projects, PROJECT_SELECTOR_TOOL, "Projects", ProjectSelectorToolInit, ProjectSelectorToolUpdate,
	  (memory_sandbox_desc_t*)k_project_selector_sandboxes, ArrayCount(k_project_selector_sandboxes), true },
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

	// The atlas goes to the renderer with a command.
	RenderMailBoxAsignReserver(g_engine_reserver);
	b32 b_ui = EngineUIInit(&engine->ui) && EditorInitUI(&engine->ui, &window->resources, &window->ui);
	EngineUIUpload(&engine->ui);
	if(!b_ui)
	{
		LOG(LogEditor, Error, "The tool has no UI: nothing to show");
		return false;
	}

	tool->init(engine, &window->memory);
	RenderMailBoxReturnReserver(g_engine_reserver);
	return true;
}

/** One frame of the tool. */
internal_f void
EditorAsToolLoop(engine_t *engine, editor_tool_window_t *window, editor_tool_desc_t *tool, f32 dt)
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
	frame.dt = dt;
	tool->update(&frame);

	EngineUpdateAutoScreenshot(engine);
	EngineUpdateAutoQuit(engine);
	EngineCloseFrame(engine);
}

global_f u32
EditorAsToolRun(engine_t *engine, char *name)
{
	editor_tool_desc_t *tool = EditorToolFindByName(name);
	if(!tool)
	{
		LOG(LogCommandLine, Error, "%s: there is no such tool (--tool)", name);
		return EngineExitCode_BadCommandLine;
	}
	if(CommandLineHas("trace"))
	{
		LOG(LogTrace, Warning, "--trace does nothing with --tool: a tool records no telemetry");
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
