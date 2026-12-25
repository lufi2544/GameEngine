/* date = December 23rd 2026 */

/* Settings > Cook and Play cooked (cook_settings.h). Included by editor.cpp. */

#define EDITOR_COOK_ROWS_MAX    150 // of a list: a box or more each, and the UI has UI_MAX_BOXES
#define EDITOR_COOK_FOLDERS_MAX 64

/** What is marked, read from its file the first time. */
internal_f void
EditorCookLoad(editor_t *editor, engine_shared_data_t *shared_data)
{
	if(editor->cook.b_loaded)
	{
		return;
	}
	editor->cook.b_loaded = true;
	char path[PLATFORM_MAX_PATH];
	char error[SERIALIZER_ERROR_MAX];
	if(PathsJoin(path, sizeof(path), AssetsDir(), (char*)COOK_SETTINGS_FILE) &&
	   !CookSettingsLoad(&editor->cook.settings, shared_data, path, error))
	{
		EditorNotify(editor, LogVerbosity_Error, "%s is wrong, nothing is marked: %s", COOK_SETTINGS_FILE, error);
	}
}

/** Play cooked starts or ends (the engine makes the level again right after): from here on only what is marked exists, or everything. */
internal_f void
EditorApplyPlayCooked(editor_t *editor, engine_t *engine)
{
	if(!editor->b_playing_cooked)
	{
		return; // Stop of a normal Play
	}
	if(editor->b_playing)
	{
		EditorCookLoad(editor, &engine->shared_data);
		ContentSetFilter(CookContentFilter, &editor->cook.settings);
		char *level = editor->play_level.path;
		if(level && !CookIsMarked(&editor->cook.settings, level))
		{
			EditorNotify(editor, LogVerbosity_Warning, "%s is not marked: in the cooked game it is not there", EditorFileName(level));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Log, "Play cooked: only what is marked in Settings > Cook");
		}
	}
	else
	{
		ContentSetFilter(0, 0);
		editor->b_playing_cooked = false;
	}
	EngineScanAssets(engine);
	SUBSYSTEM(&engine->shared_data, Level)->change.b_unload_before = true;
}

/** The bytes of each asset and of what it comes from. */
internal_f void
EditorCookMeasure(editor_cook_t *cook, asset_registry_t *asset_registry)
{
	if(cook->sizes_count == asset_registry->count)
	{
		return;
	}
	cook->sizes_count = asset_registry->count;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		u64 own = 0;
		u64 source = 0;
		name_t source_path = AssetFileSource(&asset->desc);
		PlatformFileSize(NameText(asset->path), &own);
		if(!NameIsNone(source_path))
		{
			PlatformFileSize(NameText(source_path), &source);
		}
		cook->sizes[idx] = own + source;
	}
}

/** "12 KB", "3.4 MB". */
internal_f void
EditorCookFormatSize(char *out, u32 capacity, u64 size)
{
	if(size >= (Megabyte(1)))
	{
		text_format(out, capacity, "%.1f MB", (f32)size / (1024.0f * 1024.0f));
	}
	else
	{
		text_format(out, capacity, "%u KB", (u32)((size + 1023) / 1024));
	}
}

/** An asset with its box. */
internal_f void
EditorCookAssetRow(editor_t *editor, ui_state_t *ui, asset_t *asset, u64 size)
{
	char *path = NameText(asset->path);
	b32 b_first = NameEquals(asset->path, editor->cook.settings.start_level);
	b32 b_marked = CookIsMarked(&editor->cook.settings, path);
	char size_text[32];
	char key[PLATFORM_MAX_PATH + 96];
	EditorCookFormatSize(size_text, sizeof(size_text), size);
	text_format(key, sizeof(key), "%s  %s%s###cook_%s", asset->name, size_text, b_first ? " (the first: always)" : "", path);
	if(UICheckbox(ui, key, &b_marked).b_clicked && !b_first && CookMark(&editor->cook.settings, asset->path, b_marked))
	{
		editor->b_settings_dirty[EDITOR_SETTINGS_COOK] = true;
	}
}

/** A folder with its box: all it has, its folders too. Returns whether its name was clicked (open or close it). */
internal_f b32
EditorCookFolderRow(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, char *folder, b32 b_open)
{
	asset_registry_t *asset_registry = frame->asset_registry;
	u32 folder_length = cstr_size(folder);
	u32 total = 0;
	u32 marked = 0;
	u64 size = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		char *path = NameText(asset_registry->assets[idx].path);
		if(ContentPathStarts(path, folder, folder_length))
		{
			++total;
			if(CookIsMarked(&editor->cook.settings, path))
			{
				++marked;
				size += editor->cook.sizes[idx];
			}
		}
	}

	UIRowBegin(ui, "");
	char key[PLATFORM_MAX_PATH + 96];
	b32 b_all = (marked == total);
	text_format(key, sizeof(key), "###cook_all_%s", folder);
	if(UICheckbox(ui, key, &b_all).b_clicked &&
	   CookMark(&editor->cook.settings, NameFromText(frame->string_table, folder), b_all))
	{
		editor->b_settings_dirty[EDITOR_SETTINGS_COOK] = true;
	}
	char size_text[32];
	EditorCookFormatSize(size_text, sizeof(size_text), size);
	text_format(key, sizeof(key), "%s %s  %u/%u  %s###cook_open_%s", b_open ? "v" : ">", folder + cstr_size(AssetsDir()), marked, total, size_text, folder);
	b32 b_clicked = UIButton(ui, key).b_clicked;
	UIRowEnd(ui);
	return b_clicked;
}

/** The folder of an asset, with its '/'. */
internal_f void
EditorCookFolderOf(asset_t *asset, char *out)
{
	char *path = NameText(asset->path);
	u32 length = (u32)(asset->name - path);
	bytes_copy(out, path, length);
	out[length] = 0;
}

/** The assets right in this folder. */
internal_f void
EditorCookFolderAssets(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, char *folder)
{
	UIColumnBegin(ui, "");
	u32 rows = 0;
	for(u32 idx = 0;
		(idx < frame->asset_registry->count) && (rows < EDITOR_COOK_ROWS_MAX);
		++idx)
	{
		char its_folder[PLATFORM_MAX_PATH];
		EditorCookFolderOf(&frame->asset_registry->assets[idx], its_folder);
		if(cstr_compare(its_folder, folder))
		{
			EditorCookAssetRow(editor, ui, &frame->asset_registry->assets[idx], editor->cook.sizes[idx]);
			++rows;
		}
	}
	UIColumnEnd(ui);
}

/** What the program is called and its icon. */
internal_f void
EditorCookBuildExecutable(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	cook_executable_t *executable = &editor->cook.settings.executable;
	UILabel(ui, "The program");
	editor_property_context_t context = {};
	context.string_table = frame->string_table;
	context.selected_asset = editor->selected_asset;
	context.asset_registry = frame->asset_registry;
	if(EditorDrawEditableProperties(ui, MetaType_cook_executable_t, executable, &context))
	{
		editor->b_settings_dirty[EDITOR_SETTINGS_COOK] = true;
	}
	if(!NameIsNone(executable->name) && UIButton(ui, "Use the project's name###cook_project_name").b_clicked)
	{
		executable->name = NAME_NONE;
		editor->b_settings_dirty[EDITOR_SETTINGS_COOK] = true;
	}
	char *error = NameIsNone(executable->name) ? 0 : CookExecutableNameError(NameText(executable->name));
	if(error)
	{
		UILabel(ui, "It cannot be called that:").box->text_color = EDITOR_TOOL_RED;
		UILabel(ui, error).box->text_color = EDITOR_TOOL_RED;
	}
	else
	{
		UILabel(ui, "Without a name, the project's").box->text_color = ui->theme.text_weak;
		UILabel(ui, "Without an icon, the engine's").box->text_color = ui->theme.text_weak;
	}
}

internal_f void
EditorBuildCook(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	asset_registry_t *asset_registry = frame->asset_registry;
	if(!asset_registry || editor->b_playing)
	{
		UILabel(ui, "Not while playing");
		return;
	}
	EditorCookLoad(editor, frame->shared_data);
	editor_cook_t *cook = &editor->cook;
	EditorCookMeasure(cook, asset_registry);

	// Save, and how much goes.
	b32 b_dirty = editor->b_settings_dirty[EDITOR_SETTINGS_COOK];
	UIRowBegin(ui, "");
	if(EditorToolButton(ui, (char*)"Save###cook_save", b_dirty))
	{
		char path[PLATFORM_MAX_PATH];
		if(PathsJoin(path, sizeof(path), AssetsDir(), (char*)COOK_SETTINGS_FILE) && CookSettingsSave(&cook->settings, path))
		{
			editor->b_settings_dirty[EDITOR_SETTINGS_COOK] = false;
			EditorNotify(editor, LogVerbosity_Log, "Saved %s", COOK_SETTINGS_FILE);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s could not be written", COOK_SETTINGS_FILE);
		}
	}
	UISpacer(ui, 4.0f);
	// With what is in the files: first Save.
	if(EditorToolButton(ui, frame->b_game_building ? (char*)"Busy...###cook_now" : (char*)"Cook the game###cook_now", !b_dirty && !frame->b_game_building))
	{
		frame->b_cook_clicked = true;
	}
	UISpacer(ui, 8.0f);
	u32 marked = 0;
	u64 size = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(CookIsMarked(&cook->settings, NameText(asset_registry->assets[idx].path)))
		{
			++marked;
			size += cook->sizes[idx];
		}
	}
	char size_text[32];
	char text[128];
	EditorCookFormatSize(size_text, sizeof(size_text), size);
	text_format(text, sizeof(text), "%u of %u assets, %s%s", marked, asset_registry->count, size_text, b_dirty ? ". Not saved" : "");
	EditorDrawText(ui, text, cstr_size(text));
	UIRowEnd(ui);
	EditorCookBuildExecutable(editor, frame, ui);
	UISeparator(ui);
	UISearchField(ui, (char*)"Search###cook_search", cook->search, sizeof(cook->search), 200.0f);
	UISeparator(ui);

	// Looking for something: every asset with that in its name, wherever it is.
	if(cook->search[0])
	{
		u32 rows = 0;
		for(u32 idx = 0;
			(idx < asset_registry->count) && (rows < EDITOR_COOK_ROWS_MAX);
			++idx)
		{
			if(EditorBrowserMatches(asset_registry->assets[idx].name, cook->search))
			{
				EditorCookAssetRow(editor, ui, &asset_registry->assets[idx], cook->sizes[idx]);
				++rows;
			}
		}
		if(rows == 0)
		{
			UILabel(ui, "Nothing is called like that");
		}
		return;
	}

	// The maps, always open; then the other folders, one open at a time.
	UILabel(ui, "Maps");
	EditorCookFolderRow(editor, frame, ui, LevelsDir(), true);
	EditorCookFolderAssets(editor, frame, ui, LevelsDir());
	UISeparator(ui);
	UILabel(ui, "Assets");
	SCRATCH_ARENA(&g_memory.transient);
	name_t *folders = push_array(temp_arena, EDITOR_COOK_FOLDERS_MAX, name_t);
	u32 folder_count = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		char folder[PLATFORM_MAX_PATH];
		EditorCookFolderOf(&asset_registry->assets[idx], folder);
		name_t name = NameFromText(frame->string_table, folder);
		b32 b_seen = cstr_compare(folder, LevelsDir());
		for(u32 seen = 0;
			!b_seen && (seen < folder_count);
			++seen)
		{
			b_seen = NameEquals(folders[seen], name);
		}
		if(b_seen || (folder_count == EDITOR_COOK_FOLDERS_MAX))
		{
			continue;
		}
		folders[folder_count++] = name;
		b32 b_open = NameEquals(cook->open_folder, name);
		if(EditorCookFolderRow(editor, frame, ui, folder, b_open))
		{
			cook->open_folder = b_open ? NAME_NONE : name;
		}
		if(b_open)
		{
			EditorCookFolderAssets(editor, frame, ui, folder);
		}
	}
}
