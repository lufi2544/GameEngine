/* date = December 25th 2026 */

/* project_selector.h. */

#if WITH_EDITOR

global project_selector_t g_project_selector; // the tool's: there is one in its process

global_f void
ProjectSelectorInit(project_selector_t *project_selector, arena_t *list_memory, arena_t *strings_memory)
{
	*project_selector = {};
	project_selector->list_memory = list_memory;
	project_selector->strings_memory = strings_memory;
	ProjectSelectorFind(project_selector, (char*)"");
}

global_f void
ProjectSelectorFind(project_selector_t *project_selector, char *folder)
{
	// Everything again, their texts too: the string table expects its memory zero.
	reset_arena(project_selector->list_memory);
	reset_arena(project_selector->strings_memory);
	bytes_set(project_selector->strings_memory->data, 0, (u32)project_selector->strings_memory->size);
	project_selector->string_table = {};
	StringTableInit(&project_selector->string_table, project_selector->strings_memory, 0);
	project_selector->projects = ProjectsFind(project_selector->list_memory, &project_selector->string_table, &project_selector->count);

	project_selector->picked = 0;
	for(u32 idx = 0;
		idx < project_selector->count;
		++idx)
	{
		if(cstr_compare(project_selector->projects[idx].folder, folder))
		{
			project_selector->picked = idx;
		}
	}
}

/** The picked one, 0 = there is none. */
internal_f project_t*
ProjectSelectorPicked(project_selector_t *project_selector)
{
	return (project_selector->picked < project_selector->count) ? &project_selector->projects[project_selector->picked] : 0;
}

/** The picked one, to be opened: one that does not read says why. */
internal_f void
ProjectSelectorOpen(project_selector_t *project_selector)
{
	project_t *project = ProjectSelectorPicked(project_selector);
	if(!project || project_selector->build)
	{
		return;
	}
	if(project->error[0])
	{
		EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "projects/%s cannot be opened: %s", project->folder, project->error);
		return;
	}
	bytes_copy(project_selector->open_folder, project->folder, cstr_size(project->folder) + 1);
}

/** What is typed under the list, done: a new project, or the picked one with this name. What could not be done says why, and it goes on
 * being asked. */
internal_f void
ProjectSelectorDoAsked(project_selector_t *project_selector)
{
	char folder[PROJECT_FOLDER_MAX];
	if(project_selector->ask == ProjectSelectorAsk_New)
	{
		project_t project;
		if(!ProjectCreate(&project, &project_selector->string_table, project_selector->name))
		{
			EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "%s", project.error);
			return;
		}
		bytes_copy(folder, project.folder, sizeof(folder));
		EditorNoticeSay(&project_selector->notice, LogVerbosity_Log, "%s is in projects/%s", project_selector->name, folder);
	}
	else
	{
		project_t *project = ProjectSelectorPicked(project_selector);
		char error[SERIALIZER_ERROR_MAX];
		if(!project || !ProjectRename(project, &project_selector->string_table, project_selector->name, error))
		{
			EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "%s", project ? error : (char*)"There is no project to rename");
			return;
		}
		bytes_copy(folder, project->folder, sizeof(folder));
		EditorNoticeSay(&project_selector->notice, LogVerbosity_Log, "Now it is %s, in projects/%s", project_selector->name, folder);
	}
	project_selector->ask = ProjectSelectorAsk_None;
	ProjectSelectorFind(project_selector, folder);
}

internal_f void
ProjectSelectorAskFor(project_selector_t *project_selector, u32 ask, char *name)
{
	project_selector->ask = ask;
	project_selector->b_ask_new = true;
	text_format(project_selector->name, sizeof(project_selector->name), "%s", name);
}

/////////////////////
//// Its window

/** A project: its name and, in grey, its folder; one that cannot be opened, in red and with why. */
internal_f void
ProjectSelectorBuildRow(project_selector_t *project_selector, ui_state_t *ui, font_t *font, u32 idx, f32 width)
{
	project_t *project = &project_selector->projects[idx];
	b32 b_broken = project->error[0] != 0;
	b32 b_picked = idx == project_selector->picked;
	char key[PROJECT_FOLDER_MAX + 16];
	text_format(key, sizeof(key), "###project_%s", project->folder);
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip | (b_picked ? UIBoxFlag_DrawBorder : 0), key);
	box->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(PROJECT_SELECTOR_ROW_HEIGHT, 1.0f);
	box->background_color = b_picked ? ui->theme.button_background : ui->theme.panel_background;
	box->border_color = ui->theme.accent;
	ui_signal_t signal = UISignalFromBox(ui, box);

	UIPushParent(ui, box);
	char *name = b_broken ? project->folder : NameText(project->file.name);
	char about[SERIALIZER_ERROR_MAX + PROJECT_FOLDER_MAX + 16];
	text_format(about, sizeof(about), b_broken ? (char*)"%s" : (char*)"projects/%s", b_broken ? project->error : project->folder);
	EditorBrowserTextAt(ui, { 8.0f, 0.0f, width, PROJECT_SELECTOR_ROW_HEIGHT }, name, cstr_size(name), b_broken ? ui->theme.text_weak : ui->theme.text);
	f32 x = 8.0f + F32Round(FontTextWidth(font, name, cstr_size(name))) + 20.0f;
	EditorBrowserTextAt(ui, { x, 0.0f, width, PROJECT_SELECTOR_ROW_HEIGHT }, about, cstr_size(about), b_broken ? EDITOR_TOOL_RED : ui->theme.text_weak);
	UIPopParent(ui);

	if(signal.b_clicked && !b_picked)
	{
		project_selector->picked = idx;
		project_selector->ask = ProjectSelectorAsk_None; // it was about another one
	}
	if(signal.b_double_clicked)
	{
		ProjectSelectorOpen(project_selector);
	}
}

/** The name of the new one, or the new name of the picked one, and the folder it will be in. */
internal_f void
ProjectSelectorBuildAsk(project_selector_t *project_selector, ui_state_t *ui)
{
	b32 b_new = project_selector->ask == ProjectSelectorAsk_New;
	b32 b_done = false;
	ui_signal_t field = UITextField(ui, b_new ? (char*)"Name of the new project###project_name" : (char*)"New name###project_name", project_selector->name,
	                                cstr_size(project_selector->name));
	if(project_selector->b_ask_new)
	{
		project_selector->b_ask_new = false;
		UISetFocus(ui, field.box, project_selector->name, cstr_size(project_selector->name));
	}

	// Enter does it; a click somewhere else only leaves what was written there.
	if(field.b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(project_selector->name, sizeof(project_selector->name), "%.*s", (s32)length, text);
		b_done = ui->input.b_enter_pressed;
	}

	// Its folder as it is typed.
	char typed[PROJECT_NAME_MAX];
	text_format(typed, sizeof(typed), "%s", project_selector->name);
	if(ui->focus_key && (ui->focus_key == field.box->key))
	{
		text_format(typed, sizeof(typed), "%.*s", (s32)ui->edit_length, ui->edit_text);
	}
	char folder[PROJECT_FOLDER_MAX];
	char where[PROJECT_FOLDER_MAX + 32];
	text_format(where, sizeof(where), ProjectFolderFromName(typed, folder) ? (char*)"Its folder: projects/%s" : (char*)"It needs some letter or number", folder);
	UILabel(ui, where).box->text_color = ui->theme.text_weak;

	UIRowBegin(ui, "");
	b_done = UIButton(ui, b_new ? (char*)"Create###project_do" : (char*)"Rename###project_do").b_clicked || b_done;
	b32 b_cancel = UIButton(ui, "Cancel###project_cancel").b_clicked || ui->input.b_escape_pressed;
	UIRowEnd(ui);
	if(b_done)
	{
		ProjectSelectorDoAsked(project_selector);
	}
	else if(b_cancel)
	{
		project_selector->ask = ProjectSelectorAsk_None;
	}
}

/** The arrows pick, Enter opens: while nothing is being typed. */
internal_f void
ProjectSelectorUpdateKeys(project_selector_t *project_selector, ui_state_t *ui, ui_input_t *input)
{
	if(UIWantsKeyboard(ui) || (project_selector->ask != ProjectSelectorAsk_None) || (project_selector->count == 0))
	{
		return;
	}
	if(IsKeyJustPressed(InputKey_Up) && (project_selector->picked > 0))
	{
		--project_selector->picked;
	}
	if(IsKeyJustPressed(InputKey_Down) && (project_selector->picked + 1 < project_selector->count))
	{
		++project_selector->picked;
	}
	if(input->b_enter_pressed)
	{
		ProjectSelectorOpen(project_selector);
	}
}

global_f void
ProjectSelectorUpdate(project_selector_t *project_selector, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt)
{
	project_selector->open_folder[0] = 0;
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);
	EditorToolBackground(ui, input);
	ProjectSelectorUpdateKeys(project_selector, ui, input);

	// In the middle, as tall as what it has; with many, the list scrolls.
	f32 width = (input->window_width > PROJECT_SELECTOR_WIDTH + 32.0f) ? PROJECT_SELECTOR_WIDTH : (input->window_width - 32.0f);
	f32 left = F32Floor((input->window_width - width) * 0.5f);
	f32 top = F32Floor(input->window_height * 0.15f);
	UIPanelBegin(ui, "Projects", { left, top, left + width, top });
	f32 inside = width - 2.0f * ui->theme.panel_padding;
	f32 content = (f32)project_selector->count * PROJECT_SELECTOR_ROW_HEIGHT;
	f32 most = F32Floor(input->window_height * 0.5f);
	if(project_selector->count == 0)
	{
		UILabel(ui, "There is none yet: make the first one");
	}
	else
	{
		ui_box_t *list = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###projects_list");
		list->pref_size[UIAxis_X] = UIPixels(inside, 1.0f);
		list->pref_size[UIAxis_Y] = UIPixels((content < most) ? content : most, 1.0f);
		list->child_layout_axis = UIAxis_Y;
		UIPushParent(ui, list);
		for(u32 idx = 0;
			idx < project_selector->count;
			++idx)
		{
			ProjectSelectorBuildRow(project_selector, ui, font, idx, inside - ((content > most) ? UI_SCROLLBAR_WIDTH : 0.0f));
		}
		UIPopParent(ui);
	}
	UISeparator(ui);

	// What can be done; or what it needs to do it.
	project_t *picked = ProjectSelectorPicked(project_selector);
	b32 b_good = picked && !picked->error[0];
	if(project_selector->build)
	{
		char building[PROJECT_FOLDER_MAX + 64];
		text_format(building, sizeof(building), "Building the code of projects/%s, and then it opens...", project_selector->build_folder);
		UILabel(ui, building).box->text_color = ui->theme.accent;
	}
	else if(project_selector->ask != ProjectSelectorAsk_None)
	{
		ProjectSelectorBuildAsk(project_selector, ui);
	}
	else
	{
		UIRowBegin(ui, "");
		if(EditorToolButton(ui, (char*)"Open###project_open", b_good))
		{
			ProjectSelectorOpen(project_selector);
		}
		if(UIButton(ui, "New project...###project_new").b_clicked)
		{
			ProjectSelectorAskFor(project_selector, ProjectSelectorAsk_New, (char*)"");
		}
		if(EditorToolButton(ui, (char*)"Rename...###project_rename", b_good))
		{
			ProjectSelectorAskFor(project_selector, ProjectSelectorAsk_Rename, NameText(picked->file.name));
		}
		UIRowEnd(ui);
	}
	UIPanelEnd(ui);

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&project_selector->notice, ui, dt, draw, font, left, left + width, input->window_height - 16.0f);
}

/////////////////////
//// As a tool

global_f void
ProjectSelectorToolInit(engine_t *engine, memory_manager_t *memory)
{
	ProjectSelectorInit(&g_project_selector, MemoryManagerRequest(memory, ProjectSelectorSandbox_List), MemoryManagerRequest(memory, ProjectSelectorSandbox_Strings));
	g_project_selector.engine = engine;
}

/** Starts building this project's code. False if it could not. */
internal_f b32
ProjectSelectorStartBuild(project_selector_t *project_selector, char *folder)
{
	char command[PLATFORM_MAX_PATH];
	char output[PLATFORM_MAX_PATH];
	PlatformCreateDirectory(LogsDir());
	if(!PathsJoin(output, sizeof(output), LogsDir(), (char*)PROJECT_SELECTOR_BUILD_OUTPUT))
	{
		return false;
	}
	text_format(command, sizeof(command), (char*)PLATFORM_BUILD_GAME_COMMAND(GAME_BUILD_MODE), folder);
	project_selector->build = PlatformProcessStart(command, EngineDir(), output);
	text_format(project_selector->build_folder, sizeof(project_selector->build_folder), "%s", folder);
	return project_selector->build != 0;
}

/** The editor again, with this project. False if it could not be started. */
internal_f b32
ProjectSelectorStartEditor(char *folder)
{
	char path[PLATFORM_MAX_PATH];
	char command[PLATFORM_MAX_PATH + PROJECT_FOLDER_MAX + 32];
	char output[PLATFORM_MAX_PATH];
	PlatformCreateDirectory(LogsDir());
	if(!PlatformExecutablePath(path, sizeof(path)) || !PathsJoin(output, sizeof(output), LogsDir(), (char*)"project_output.log"))
	{
		return false;
	}
	text_format(command, sizeof(command), "\"%s\" --project %s", path, folder);
	platform_process_t *process = PlatformProcessStart(command, BinDir(), output);
	PlatformProcessClose(process); // it goes on by itself
	return process != 0;
}

global_f void
ProjectSelectorToolUpdate(editor_tool_frame_t *frame)
{
	project_selector_t *project_selector = &g_project_selector;
	ProjectSelectorUpdate(project_selector, frame->ui, frame->input, frame->draw, frame->font, frame->dt);
	char *open_folder = project_selector->open_folder;
	if(open_folder[0])
	{
		// Its code first, if it is not there: its notice is the panel's own line.
		char library[PLATFORM_MAX_PATH];
		project_t *project = ProjectSelectorPicked(project_selector);
		if(ProjectLibraryPath(project, library, sizeof(library)) && !PlatformFileExists(library))
		{
			if(!ProjectSelectorStartBuild(project_selector, open_folder))
			{
				EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "Its code could not be built: the log says why");
			}
			return;
		}
	}
	else if(project_selector->build)
	{
		// Being built: it opens when it is.
		u32 exit_code = 0;
		if(!PlatformProcessPoll(project_selector->build, &exit_code))
		{
			return;
		}
		PlatformProcessClose(project_selector->build);
		project_selector->build = 0;
		if(exit_code != 0)
		{
			char output[PLATFORM_MAX_PATH];
			char whole[PLATFORM_MAX_PATH];
			PathsJoin(output, sizeof(output), LogsDir(), (char*)PROJECT_SELECTOR_BUILD_OUTPUT);
			EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "The code of projects/%s does not build: what is wrong is in %s",
			                project_selector->build_folder, PathsAbsolute(whole, sizeof(whole), output) ? whole : output);
			return;
		}
		open_folder = project_selector->build_folder;
	}
	if(!open_folder[0])
	{
		return;
	}
	if(ProjectSelectorStartEditor(open_folder))
	{
		project_selector->engine->is_running = false;
		return;
	}
	EditorNoticeSay(&project_selector->notice, LogVerbosity_Error, "The editor could not be started: the log says why");
}

#endif // WITH_EDITOR
