/* date = December 21st 2026 */

#if WITH_EDITOR

#define GAME_ASSET_TOOL_RED UI_COLOR(235, 80, 70, 255)

internal_f void
GameAssetToolNotify(game_asset_tool_t *tool, u32 verbosity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	EditorNoticeSet(&tool->notice, verbosity, format, args);
	va_end(args);
}

/////////////////////
//// What is edited: the struct, then each list's room

internal_f u32
GameAssetToolStructSize(game_asset_type_t *type)
{
	type_definition *struct_type = type ? SerializerFindType(type->desc.meta_type) : 0;
	return struct_type ? struct_type->size : 0;
}

internal_f buffer_t*
GameAssetToolBuffer(game_asset_tool_t *tool, u32 list)
{
	return (buffer_t*)(tool->working + tool->type->lists[list].offset);
}

internal_f u8*
GameAssetToolRoom(game_asset_tool_t *tool, u32 list)
{
	return tool->working + GAME_ASSET_TOOL_STRUCT_MAX + (u64)list * GAME_ASSET_TOOL_LIST_SIZE;
}

internal_f u32
GameAssetToolCapacity(game_asset_tool_t *tool, u32 list)
{
	return GAME_ASSET_TOOL_LIST_SIZE / tool->type->lists[list].element_size;
}

global_f u32
GameAssetToolCount(game_asset_tool_t *tool, u32 list)
{
	if(!tool->type || (list >= tool->type->list_count))
	{
		return 0;
	}
	return (u32)(GameAssetToolBuffer(tool, list)->size / tool->type->lists[list].element_size);
}

global_f void*
GameAssetToolElement(game_asset_tool_t *tool, u32 list, u32 element)
{
	if(element >= GameAssetToolCount(tool, list))
	{
		return 0;
	}
	return GameAssetToolRoom(tool, list) + (u64)element * tool->type->lists[list].element_size;
}

/** The block empty: the struct zeroed, every list empty in its room. */
internal_f void
GameAssetToolClear(game_asset_tool_t *tool)
{
	bytes_set(tool->working, 0, tool->block_size);
	for(u32 list = 0;
		list < tool->type->list_count;
		++list)
	{
		buffer_t *buffer = GameAssetToolBuffer(tool, list);
		buffer->data = GameAssetToolRoom(tool, list);
		buffer->size = 0;
	}
}

/** A list's count changed to count: its size said, and what is past it zeroed (so two equal assets are equal bytes). */
internal_f void
GameAssetToolSetCount(game_asset_tool_t *tool, u32 list, u32 count)
{
	u32 element_size = tool->type->lists[list].element_size;
	buffer_t *buffer = GameAssetToolBuffer(tool, list);
	buffer->size = (u64)count * element_size;
	bytes_set(GameAssetToolRoom(tool, list) + buffer->size, 0, (u32)(GAME_ASSET_TOOL_LIST_SIZE - buffer->size));
}

/////////////////////
//// Undo

internal_f u8*
GameAssetToolHistoryEntry(game_asset_tool_t *tool, u32 position)
{
	return tool->history + (u64)tool->block_size * ((tool->history_first + position) % GAME_ASSET_TOOL_UNDO_MAX);
}

/** The asset as it is now, if it changed. */
internal_f void
GameAssetToolRecord(game_asset_tool_t *tool)
{
	if(NameIsNone(tool->file) || bytes_compare(tool->working, GameAssetToolHistoryEntry(tool, tool->history_position), tool->block_size))
	{
		return;
	}
	// What was undone cannot be done again after another change.
	tool->history_count = tool->history_position + 1;
	if(tool->history_saved > (s32)tool->history_position)
	{
		tool->history_saved = -1;
	}
	if(tool->history_count == GAME_ASSET_TOOL_UNDO_MAX)
	{
		tool->history_first = (tool->history_first + 1) % GAME_ASSET_TOOL_UNDO_MAX;
		--tool->history_count;
		tool->history_saved = (tool->history_saved > 0) ? (tool->history_saved - 1) : -1;
	}
	tool->history_position = tool->history_count++;
	bytes_copy(GameAssetToolHistoryEntry(tool, tool->history_position), tool->working, tool->block_size);
}

global_f b32
GameAssetToolIsDirty(game_asset_tool_t *tool)
{
	return !NameIsNone(tool->file) &&
	       ((tool->history_saved != (s32)tool->history_position) ||
	        !bytes_compare(tool->working, GameAssetToolHistoryEntry(tool, tool->history_position), tool->block_size));
}

/** A copy of the history back: its lists' pointers point into the working block, as when it was taken. */
internal_f void
GameAssetToolGoTo(game_asset_tool_t *tool, u32 position)
{
	tool->history_position = position;
	bytes_copy(tool->working, GameAssetToolHistoryEntry(tool, position), tool->block_size);
	if((tool->selected_list < tool->type->list_count) && (tool->selected_element >= GameAssetToolCount(tool, tool->selected_list)))
	{
		tool->selected_list = tool->type->list_count;
	}
}

global_f void
GameAssetToolUndo(game_asset_tool_t *tool)
{
	GameAssetToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position == 0))
	{
		GameAssetToolNotify(tool, LogVerbosity_Log, "Nothing to undo");
		return;
	}
	GameAssetToolGoTo(tool, tool->history_position - 1);
}

global_f void
GameAssetToolRedo(game_asset_tool_t *tool)
{
	GameAssetToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position + 1 >= tool->history_count))
	{
		GameAssetToolNotify(tool, LogVerbosity_Log, "Nothing to redo");
		return;
	}
	GameAssetToolGoTo(tool, tool->history_position + 1);
}

/////////////////////
//// Files

global_f void
GameAssetToolInit(game_asset_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, string_table_t *string_table,
                  arena_t *scratch_arena, game_asset_type_t *type, char *type_name)
{
	*tool = {};
	tool->asset_registry = asset_registry;
	tool->string_table = string_table;
	tool->scratch = scratch_arena;
	text_format(tool->type_name, sizeof(tool->type_name), (char*)"%s", type_name ? type_name : (char*)"");
	u32 struct_size = GameAssetToolStructSize(type);
	if(!type || (struct_size == 0) || (struct_size > GAME_ASSET_TOOL_STRUCT_MAX))
	{
		if(type)
		{
			LOG(LogEditor, Error, "The struct of %s is %u bytes: more than the tool has (GAME_ASSET_TOOL_STRUCT_MAX)", type->desc.name,
			    struct_size);
		}
		return; // tool->type 0: said on screen
	}
	tool->type = type;
	tool->block_size = GAME_ASSET_TOOL_STRUCT_MAX + type->list_count * GAME_ASSET_TOOL_LIST_SIZE;
	tool->working = (u8*)push_size(memory, tool->block_size);
	tool->loading = (u8*)push_size(memory, tool->block_size);
	tool->history = (u8*)push_size(memory, (u64)tool->block_size * GAME_ASSET_TOOL_UNDO_MAX);
	tool->selected_list = type->list_count;
	GameAssetToolClear(tool);
}

/** The history starts again with what is open now (as it is in its file). */
internal_f void
GameAssetToolHistoryStart(game_asset_tool_t *tool)
{
	tool->history_first = 0;
	tool->history_count = 1;
	tool->history_position = 0;
	tool->history_saved = 0;
	bytes_copy(tool->history, tool->working, tool->block_size);
}

global_f b32
GameAssetToolOpen(game_asset_tool_t *tool, name_t file)
{
	if(!tool->type)
	{
		return false;
	}
	char *name = EditorFileName(NameText(file));
	// Read aside, its lists one after another; copied into the rooms only if all of it is good.
	arena_t lists = {};
	lists.data = tool->loading + GAME_ASSET_TOOL_STRUCT_MAX;
	lists.size = tool->block_size - GAME_ASSET_TOOL_STRUCT_MAX;
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	if(!GameAssetLoad(tool->scratch, NameText(file), tool->string_table, tool->type->desc.type, tool->loading, &lists, error,
	                  &warning_count))
	{
		LOG(LogEditor, Error, "%s could not be opened: %s", NameText(file), error);
		GameAssetToolNotify(tool, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	for(u32 list = 0;
		list < tool->type->list_count;
		++list)
	{
		buffer_t *buffer = (buffer_t*)(tool->loading + tool->type->lists[list].offset);
		if(buffer->size > GAME_ASSET_TOOL_LIST_SIZE)
		{
			GameAssetToolNotify(tool, LogVerbosity_Error, "NOT opened, %s: its %s do not fit in the tool (GAME_ASSET_TOOL_LIST_SIZE)", name,
			                    tool->type->lists[list].member);
			return false;
		}
	}

	bytes_set(tool->working, 0, tool->block_size);
	bytes_copy(tool->working, tool->loading, GameAssetToolStructSize(tool->type));
	for(u32 list = 0;
		list < tool->type->list_count;
		++list)
	{
		buffer_t *loaded = (buffer_t*)(tool->loading + tool->type->lists[list].offset);
		buffer_t *buffer = GameAssetToolBuffer(tool, list);
		buffer->data = GameAssetToolRoom(tool, list);
		buffer->size = loaded->size;
		if(loaded->size > 0)
		{
			bytes_copy(buffer->data, loaded->data, (u32)loaded->size);
		}
	}
	tool->file = file;
	tool->b_unknown_keys = (warning_count > 0);
	tool->selected_list = tool->type->list_count;
	GameAssetToolHistoryStart(tool);
	if(tool->b_unknown_keys)
	{
		GameAssetToolNotify(tool, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

global_f b32
GameAssetToolSave(game_asset_tool_t *tool)
{
	if(NameIsNone(tool->file))
	{
		return false;
	}
	GameAssetToolRecord(tool);
	if(tool->b_unknown_keys)
	{
		GameAssetToolNotify(tool, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	char *name = EditorFileName(NameText(tool->file));
	if(!GameAssetSave(tool->scratch, NameText(tool->file), tool->type->desc.type, tool->working))
	{
		LOG(LogEditor, Error, "Could NOT write %s", NameText(tool->file));
		GameAssetToolNotify(tool, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	tool->history_saved = (s32)tool->history_position;
	LOG(LogEditor, Log, "Saved %s", NameText(tool->file));
	GameAssetToolNotify(tool, LogVerbosity_Log, "Saved %s", name);
	return true;
}

/** True if what is open can go. False: there are changes, and it has just been said; asked again, they are lost. */
internal_f b32
GameAssetToolMayDiscard(game_asset_tool_t *tool)
{
	if(!GameAssetToolIsDirty(tool) || (tool->notice.b_discard_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	GameAssetToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
	tool->notice.b_discard_warning = true;
	return false;
}

global_f b32
GameAssetToolMayClose(game_asset_tool_t *tool)
{
	if(!GameAssetToolIsDirty(tool) || (tool->notice.b_quit_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	GameAssetToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again closes WITHOUT saving (Ctrl+S saves)");
	tool->notice.b_quit_warning = true;
	return false;
}

global_f b32
GameAssetToolNew(game_asset_tool_t *tool, char *name)
{
	if(!tool->type || !GameAssetToolMayDiscard(tool))
	{
		return false;
	}
	char folder[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];
	char *reason = 0;
	if(!PathsJoin(folder, sizeof(folder), AssetsDir(), tool->type->folder) || !AssetFileNewPath(path, folder, name, &reason))
	{
		GameAssetToolNotify(tool, LogVerbosity_Error, "NOT made: %s", reason ? reason : (char*)"its folder's path is too long");
		return false;
	}
	// An empty one, written as the class says.
	GameAssetToolClear(tool);
	if(!GameAssetSave(tool->scratch, path, tool->type->desc.type, tool->working))
	{
		GameAssetToolNotify(tool, LogVerbosity_Error, "NOT made: %s could not be written", path);
		return false;
	}
	SCRATCH_ARENA(tool->scratch);
	AssetRegistryScan(tool->asset_registry, AssetsDir(), tool->string_table, temp_arena);
	if(!GameAssetToolOpen(tool, NameFromText(tool->string_table, path)))
	{
		return false;
	}
	GameAssetToolNotify(tool, LogVerbosity_Log, "New %s: %s", tool->type->desc.name, EditorFileName(path));
	return true;
}

/////////////////////
//// The elements of its lists

global_f b32
GameAssetToolAdd(game_asset_tool_t *tool, u32 list)
{
	if(NameIsNone(tool->file) || !tool->type || (list >= tool->type->list_count))
	{
		return false;
	}
	u32 count = GameAssetToolCount(tool, list);
	if(count >= GameAssetToolCapacity(tool, list))
	{
		GameAssetToolNotify(tool, LogVerbosity_Error, "No room for more %s (GAME_ASSET_TOOL_LIST_SIZE)", tool->type->lists[list].member);
		return false;
	}
	GameAssetToolSetCount(tool, list, count + 1); // the new one is zeroed already
	tool->selected_list = list;
	tool->selected_element = count;
	return true;
}

global_f b32
GameAssetToolDuplicate(game_asset_tool_t *tool, u32 list, u32 element)
{
	u8 *source = (u8*)GameAssetToolElement(tool, list, element);
	if(!source || !GameAssetToolAdd(tool, list))
	{
		return false;
	}
	// The ones after it move down one, and the copy goes right after it.
	u32 element_size = tool->type->lists[list].element_size;
	u32 count = GameAssetToolCount(tool, list);
	for(u32 idx = count - 1;
		idx > element + 1;
		--idx)
	{
		bytes_copy(GameAssetToolElement(tool, list, idx), GameAssetToolElement(tool, list, idx - 1), element_size);
	}
	bytes_copy(GameAssetToolElement(tool, list, element + 1), source, element_size);
	tool->selected_element = element + 1;
	return true;
}

global_f void
GameAssetToolDelete(game_asset_tool_t *tool, u32 list, u32 element)
{
	u32 count = GameAssetToolCount(tool, list);
	if(element >= count)
	{
		return;
	}
	u32 element_size = tool->type->lists[list].element_size;
	for(u32 idx = element;
		idx + 1 < count;
		++idx)
	{
		bytes_copy(GameAssetToolElement(tool, list, idx), GameAssetToolElement(tool, list, idx + 1), element_size);
	}
	GameAssetToolSetCount(tool, list, count - 1);
	if(count - 1 == 0)
	{
		tool->selected_list = tool->type->list_count;
	}
	else
	{
		tool->selected_list = list;
		tool->selected_element = (element < count - 1) ? element : (count - 2);
	}
}

global_f b32
GameAssetToolMove(game_asset_tool_t *tool, u32 list, u32 element, b32 b_up)
{
	u32 count = GameAssetToolCount(tool, list);
	if((element >= count) || (b_up && (element == 0)) || (!b_up && (element + 1 >= count)))
	{
		return false;
	}
	u32 other = b_up ? (element - 1) : (element + 1);
	u32 element_size = tool->type->lists[list].element_size;
	SCRATCH_ARENA(tool->scratch);
	u8 *held = (u8*)push_size(temp_arena, element_size);
	bytes_copy(held, GameAssetToolElement(tool, list, element), element_size);
	bytes_copy(GameAssetToolElement(tool, list, element), GameAssetToolElement(tool, list, other), element_size);
	bytes_copy(GameAssetToolElement(tool, list, other), held, element_size);
	tool->selected_list = list;
	tool->selected_element = other;
	return true;
}

/////////////////////
//// The UI

internal_f b32
GameAssetToolButton(ui_state_t *ui, char *text, b32 b_enabled)
{
	ui_signal_t signal = UIButton(ui, text);
	if(!b_enabled)
	{
		signal.box->text_color = ui->theme.text_weak;
	}
	return signal.b_clicked && b_enabled;
}

/** What an element is called in its list: the text of its first name or soft asset, or its number. */
internal_f void
GameAssetToolElementLabel(game_asset_tool_t *tool, u32 list, u32 element, char *out, u32 capacity)
{
	type_definition *type = SerializerFindType(tool->type->lists[list].element_meta_type);
	u8 *data = (u8*)GameAssetToolElement(tool, list, element);
	for(u32 idx = 0;
		type && data && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		if((member->meta_type == MetaType_name_t) || (member->meta_type == MetaType_soft_asset_t))
		{
			name_t name = *(name_t*)(data + member->offset);
			if(!NameIsNone(name))
			{
				text_format(out, capacity, (char*)"%u. %s", element + 1, NameText(name));
				return;
			}
		}
	}
	text_format(out, capacity, (char*)"%u.", element + 1);
}

internal_f void
GameAssetToolBuildFilePanel(game_asset_tool_t *tool, ui_state_t *ui, f32 width)
{
	ui_rect_t rect = { GAME_ASSET_TOOL_MARGIN, GAME_ASSET_TOOL_MARGIN, width - GAME_ASSET_TOOL_MARGIN, GAME_ASSET_TOOL_MARGIN };
	UIPanelBegin(ui, tool->type->desc.name, rect);
	UIRowBegin(ui, "");
	char *current = !NameIsNone(tool->file) ? EditorFileName(NameText(tool->file)) : (char*)"(none)";
	name_t open = NAME_NONE;
	if(UIDropdownBegin(ui, "File###file", current, cstr_size(current)))
	{
		for(u32 idx = 0;
			tool->asset_registry && (idx < tool->asset_registry->count);
			++idx)
		{
			asset_t *asset = &tool->asset_registry->assets[idx];
			if(asset->type != tool->type->desc.type)
			{
				continue;
			}
			char key[PLATFORM_MAX_PATH + 8];
			text_format(key, sizeof(key), (char*)"%s###%s", asset->name, NameText(asset->path));
			if(UIDropdownItem(ui, key, NameEquals(asset->path, tool->file)))
			{
				open = asset->path;
			}
		}
		UIDropdownEnd(ui);
	}
	UISpacer(ui, 8.0f);
	if(GameAssetToolButton(ui, "Save (Ctrl+S)", GameAssetToolIsDirty(tool)))
	{
		GameAssetToolSave(tool);
	}
	if(GameAssetToolButton(ui, "Undo", tool->history_position > 0))
	{
		GameAssetToolUndo(tool);
	}
	if(GameAssetToolButton(ui, "Redo", tool->history_position + 1 < tool->history_count))
	{
		GameAssetToolRedo(tool);
	}
	UISpacer(ui, 16.0f);
	if(UITextField(ui, "New one, called###new_name", tool->new_name, cstr_size(tool->new_name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(tool->new_name, sizeof(tool->new_name), "%.*s", (int)length, text);
	}
	UISpacer(ui, 4.0f);
	if(GameAssetToolButton(ui, "Create", tool->new_name[0] != 0) && GameAssetToolNew(tool, tool->new_name))
	{
		tool->new_name[0] = 0;
	}
	UISpacer(ui, 12.0f);
	if(GameAssetToolIsDirty(tool))
	{
		UILabel(ui, "Not saved");
	}
	UIRowEnd(ui);
	UIPanelEnd(ui);

	if(!NameIsNone(open) && !NameEquals(open, tool->file) && GameAssetToolMayDiscard(tool))
	{
		GameAssetToolOpen(tool, open);
	}
}

/** Each list and its elements: a click picks one; Add, and Duplicate, Delete, Up, Down for the one picked. */
internal_f void
GameAssetToolBuildLists(game_asset_tool_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Lists###lists", rect);
	b32 b_open = !NameIsNone(tool->file);
	b32 b_picked = (tool->selected_list < tool->type->list_count);
	UIRowBegin(ui, "");
	b32 b_duplicate = GameAssetToolButton(ui, "Duplicate", b_picked);
	b32 b_delete = GameAssetToolButton(ui, "Delete", b_picked);
	b32 b_up = GameAssetToolButton(ui, "Up", b_picked);
	b32 b_down = GameAssetToolButton(ui, "Down", b_picked);
	UIRowEnd(ui);
	UISeparator(ui);

	u32 add_list = tool->type->list_count;
	for(u32 list = 0;
		list < tool->type->list_count;
		++list)
	{
		game_asset_list_t *desc = &tool->type->lists[list];
		u32 count = GameAssetToolCount(tool, list);
		UIRowBegin(ui, "");
		char title[GAME_ASSET_TOOL_NAME_MAX + 32];
		text_format(title, sizeof(title), (char*)"%s (%u)", desc->member, count);
		UILabel(ui, title);
		char add[GAME_ASSET_TOOL_NAME_MAX + 32];
		text_format(add, sizeof(add), (char*)"Add %s###add_%u", desc->element_name, list);
		if(GameAssetToolButton(ui, add, b_open))
		{
			add_list = list;
		}
		UIRowEnd(ui);
		for(u32 element = 0;
			element < count;
			++element)
		{
			char label[GAME_ASSET_TOOL_NAME_MAX * 2];
			GameAssetToolElementLabel(tool, list, element, label, sizeof(label));
			char row[GAME_ASSET_TOOL_NAME_MAX * 3];
			text_format(row, sizeof(row), (char*)"   %s###element_%u_%u", label, list, element);
			ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects, row);
			b32 b_selected = (list == tool->selected_list) && (element == tool->selected_element);
			box->text_color = b_selected ? ui->theme.accent : ui->theme.text;
			if(UISignalFromBox(ui, box).b_clicked)
			{
				tool->selected_list = list;
				tool->selected_element = element;
			}
		}
		UISpacer(ui, 6.0f);
	}
	UIPanelEnd(ui);

	if(add_list < tool->type->list_count)
	{
		GameAssetToolAdd(tool, add_list);
	}
	if(b_duplicate)
	{
		GameAssetToolDuplicate(tool, tool->selected_list, tool->selected_element);
	}
	if(b_delete)
	{
		GameAssetToolDelete(tool, tool->selected_list, tool->selected_element);
	}
	if(b_up)
	{
		GameAssetToolMove(tool, tool->selected_list, tool->selected_element, true);
	}
	if(b_down)
	{
		GameAssetToolMove(tool, tool->selected_list, tool->selected_element, false);
	}
}

/** The asset's own fields, and the picked element's: drawn with the reflection, as the inspector draws a component. */
internal_f void
GameAssetToolBuildFields(game_asset_tool_t *tool, ui_state_t *ui, ui_rect_t rect, font_t *mono_font)
{
	UIPanelBegin(ui, "Fields###fields", rect);
	if(NameIsNone(tool->file))
	{
		UILabel(ui, "Pick one, or make a new one");
		UIPanelEnd(ui);
		return;
	}
	editor_property_context_t context = {};
	context.string_table = tool->string_table;
	context.asset_registry = tool->asset_registry;

	UIColumnBegin(ui, "###asset_fields");
	UILabel(ui, tool->type->desc.name);
	EditorDrawEditableProperties(ui, tool->type->desc.meta_type, tool->working, mono_font, &context);
	UIColumnEnd(ui);

	void *element = (tool->selected_list < tool->type->list_count) ?
	                GameAssetToolElement(tool, tool->selected_list, tool->selected_element) : 0;
	if(element)
	{
		UISeparator(ui);
		game_asset_list_t *list = &tool->type->lists[tool->selected_list];
		char key[GAME_ASSET_TOOL_NAME_MAX + 32];
		text_format(key, sizeof(key), (char*)"###element_fields_%u_%u", tool->selected_list, tool->selected_element);
		UIColumnBegin(ui, key);
		char title[GAME_ASSET_TOOL_NAME_MAX + 16];
		text_format(title, sizeof(title), (char*)"%s %u", list->element_name, tool->selected_element + 1);
		UILabel(ui, title);
		EditorDrawEditableProperties(ui, list->element_meta_type, element, mono_font, &context);
		UIColumnEnd(ui);
	}
	UIPanelEnd(ui);
}

internal_f void
GameAssetToolUpdateKeys(game_asset_tool_t *tool, ui_state_t *ui)
{
	if(UIWantsKeyboard(ui) || (ui->active_key != 0))
	{
		return; // typing, or in the middle of a drag
	}
	if(IsKeyPressed(InputKey_Ctrl))
	{
		b32 b_shift = IsKeyPressed(InputKey_Shift);
		if(IsKeyJustPressed(InputKey_S))
		{
			GameAssetToolSave(tool);
		}
		if(IsKeyJustPressed(InputKey_Z) && !b_shift)
		{
			GameAssetToolUndo(tool);
		}
		if(IsKeyJustPressed(InputKey_Y) || (IsKeyJustPressed(InputKey_Z) && b_shift))
		{
			GameAssetToolRedo(tool);
		}
		if(IsKeyJustPressed(InputKey_D))
		{
			GameAssetToolDuplicate(tool, tool->selected_list, tool->selected_element);
		}
		return;
	}
	if(IsKeyJustPressed(InputKey_Backspace))
	{
		GameAssetToolDelete(tool, tool->selected_list, tool->selected_element);
	}
}

global_f void
GameAssetToolUpdate(game_asset_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font,
                    f32 dt)
{
	TRACE(GameAssetToolUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	// Nothing of the (empty) level behind.
	ui_box_t *background = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	background->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	background->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	background->background_color = UI_COLOR(17, 17, 21, 255);

	f32 margin = GAME_ASSET_TOOL_MARGIN;
	f32 bottom = input->window_height - margin;
	if(!tool->type)
	{
		ui_rect_t rect = { margin, margin, input->window_width - margin, margin };
		UIPanelBegin(ui, "Game asset", rect);
		char text[GAME_ASSET_TOOL_NAME_MAX + 96];
		text_format(text, sizeof(text), (char*)"The game has no class of asset called '%s' (or it does not fit): see the log", tool->type_name);
		ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, box, text, cstr_size(text));
		box->text_color = GAME_ASSET_TOOL_RED;
		UIPanelEnd(ui);
	}
	else
	{
		GameAssetToolUpdateKeys(tool, ui);
		f32 left = margin + GAME_ASSET_TOOL_LISTS_WIDTH;
		ui_rect_t lists = { margin, GAME_ASSET_TOOL_TOP, left, bottom };
		ui_rect_t fields = { left + margin, GAME_ASSET_TOOL_TOP, input->window_width - margin, bottom };
		GameAssetToolBuildFilePanel(tool, ui, input->window_width);
		GameAssetToolBuildLists(tool, ui, lists);
		GameAssetToolBuildFields(tool, ui, fields, mono_font);
	}

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, margin, input->window_width - margin, bottom - margin);

	if(tool->type && (ui->active_key == 0))
	{
		GameAssetToolRecord(tool); // a whole drag is a single change
	}
}

/////////////////////
//// As a tool

global game_asset_tool_t g_game_asset_tool;

global_f void
GameAssetToolStart(engine_t *engine, memory_manager_t *memory)
{
	// Its classes are the game's: only its types, no code of it runs. Then the assets, which know those classes.
	GameModuleReadTypes(CommandLineGet("game"));
	EngineScanAssets(engine);

	char *type_name = CommandLineGet("type");
	game_asset_type_t *type = 0;
	for(u32 idx = 0;
		type_name && (idx < GameTypesAssetTypeCount());
		++idx)
	{
		if(cstr_compare(GameTypesAssetTypeAt(idx)->desc.file_name, type_name))
		{
			type = GameTypesAssetTypeAt(idx);
		}
	}
	if(!type)
	{
		LOG(LogEditor, Error, "--type %s: the game has no such class of asset", type_name ? type_name : "(none)");
	}
	else
	{
		WindowSetTitle(&engine->main_window, type->desc.name);
	}

	game_asset_tool_t *tool = &g_game_asset_tool;
	asset_registry_t *asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	GameAssetToolInit(tool, MemoryManagerRequest(memory, GameAssetToolSandbox_Blocks), asset_registry,
	                  SUBSYSTEM(&engine->shared_data, StringTable), &g_memory.transient, type, type_name);
	if(!tool->type)
	{
		return;
	}
	if(CommandLineHas("asset"))
	{
		GameAssetToolOpen(tool, NameFromText(tool->string_table, CommandLineGet("asset")));
		return;
	}
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(asset_registry->assets[idx].type == type->desc.type)
		{
			GameAssetToolOpen(tool, asset_registry->assets[idx].path);
			return;
		}
	}
}

global_f void
GameAssetToolRun(editor_tool_frame_t *frame)
{
	GameAssetToolUpdate(&g_game_asset_tool, frame->ui, frame->input, frame->draw, frame->font, frame->mono_font, frame->dt);
}

global_f b32
GameAssetToolCanClose()
{
	return GameAssetToolMayClose(&g_game_asset_tool);
}

#endif // WITH_EDITOR
