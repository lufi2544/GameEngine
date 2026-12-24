/* date = December 21st 2026 */

#if WITH_EDITOR


/////////////////////
//// What is edited: the struct, its arrays inside it

internal_f u32
DataAssetInspectorStructSize(asset_type_desc_t *asset_type_desc)
{
	type_definition *struct_type = asset_type_desc ? ReflectionFindType(asset_type_desc->meta_type) : 0;
	return struct_type ? struct_type->size : 0;
}

/** How many elements an array has room for. */
internal_f u32
DataAssetInspectorCapacity(data_asset_inspector_t *tool, u32 list)
{
	return tool->lists[list].member->array_count;
}

global_f u32
DataAssetInspectorCount(data_asset_inspector_t *tool, u32 list)
{
	if(!tool->asset_type_desc || (list >= tool->list_count))
	{
		return 0;
	}
	return SerializerArrayUsed(tool->lists[list].member, tool->working);
}

global_f void*
DataAssetInspectorElement(data_asset_inspector_t *tool, u32 list, u32 element)
{
	if(!tool->asset_type_desc || (list >= tool->list_count) || (element >= DataAssetInspectorCapacity(tool, list)))
	{
		return 0;
	}
	return tool->working + tool->lists[list].member->offset + (u64)element * tool->lists[list].element_size;
}

/** The struct empty: all zero (no default values: what it needs is set in the tool), every array empty. */
internal_f void
DataAssetInspectorClear(data_asset_inspector_t *tool)
{
	bytes_set(tool->working, 0, tool->block_size);
}

/////////////////////
//// Undo

/** The asset as it is now, if it changed. */
internal_f void
DataAssetInspectorRecord(data_asset_inspector_t *tool)
{
	if(!NameIsNone(tool->file) && !bytes_compare(tool->working, EditorCopiesCurrent(&tool->history), tool->block_size))
	{
		EditorCopiesPush(&tool->history, tool->working);
	}
}

global_f b32
DataAssetInspectorIsDirty(data_asset_inspector_t *tool)
{
	return !NameIsNone(tool->file) && ((tool->history.saved != (s32)tool->history.position) || !bytes_compare(tool->working, EditorCopiesCurrent(&tool->history), tool->block_size));
}

/** The change before (step -1) or after (1) is back, if there is one. */
internal_f void
DataAssetInspectorStep(data_asset_inspector_t *tool, s32 step)
{
	DataAssetInspectorRecord(tool);
	if(NameIsNone(tool->file) || !EditorCopiesCanStep(&tool->history, step))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Log, (step < 0) ? (char*)"Nothing to undo" : (char*)"Nothing to redo");
		return;
	}
	tool->history.position += step;
	bytes_copy(tool->working, EditorCopiesCurrent(&tool->history), tool->block_size);
	if((tool->selected_list < tool->list_count) && (tool->selected_element > DataAssetInspectorCount(tool, tool->selected_list)))
	{
		tool->selected_list = tool->list_count;
	}
}

global_f void
DataAssetInspectorUndo(data_asset_inspector_t *tool)
{
	DataAssetInspectorStep(tool, -1);
}

global_f void
DataAssetInspectorRedo(data_asset_inspector_t *tool)
{
	DataAssetInspectorStep(tool, 1);
}

/////////////////////
//// Files

/** The lists of the class: its struct's arrays (MemberFlag_IsArray), from its reflection. False, logged, if it has more than the tool has
 * room for. */
internal_f b32
DataAssetInspectorFindLists(data_asset_inspector_t *tool, type_definition *struct_type)
{
	tool->list_count = 0;
	for(u32 idx = 0;
		idx < struct_type->member_count;
		++idx)
	{
		member_definition *member = (member_definition*)&struct_type->members[idx];
		type_definition *element_type = (member->flags & MemberFlag_IsArray) ? ReflectionFindType(member->meta_type) : 0;
		if(!element_type)
		{
			continue;
		}
		if(tool->list_count == DATA_ASSET_INSPECTOR_LISTS_MAX)
		{
			LOG(LogEditor, Error, "%s has more arrays than the tool has (DATA_ASSET_INSPECTOR_LISTS_MAX)", struct_type->name);
			return false;
		}
		data_asset_inspector_list_t *list = &tool->lists[tool->list_count++];
		list->member = member;
		list->element_size = element_type->size;
	}
	return true;
}

global_f void
DataAssetInspectorInit(data_asset_inspector_t *tool, arena_t *memory, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc,
                       char *type_name)
{
	*tool = {};
	tool->asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	tool->shared_data = shared_data;
	tool->string_table = SUBSYSTEM(shared_data, StringTable);
	text_format(tool->type_name, sizeof(tool->type_name), (char*)"%s", type_name ? type_name : (char*)"");

	// A class of a reflected struct that fits, with no more arrays than the tool has room for; if not, said on screen.
	u32 struct_size = DataAssetInspectorStructSize(asset_type_desc);
	if(!asset_type_desc || (struct_size == 0) || (struct_size > DATA_ASSET_INSPECTOR_STRUCT_MAX))
	{
		if(asset_type_desc)
		{
			LOG(LogEditor, Error, "The struct of %s is %u bytes: more than the tool has (DATA_ASSET_INSPECTOR_STRUCT_MAX)", asset_type_desc->name,
			    struct_size);
		}
		return;
	}
	if(!DataAssetInspectorFindLists(tool, ReflectionFindType(asset_type_desc->meta_type)))
	{
		tool->list_count = 0;
		return;
	}

	// Its struct, the one read aside and the history.
	tool->asset_type_desc = asset_type_desc;
	tool->block_size = struct_size;
	tool->working = (u8*)push_size(memory, tool->block_size);
	tool->loading = (u8*)push_size(memory, tool->block_size);
	EditorCopiesInit(&tool->history, memory, tool->block_size, DATA_ASSET_INSPECTOR_UNDO_MAX);
	tool->selected_list = tool->list_count;
	DataAssetInspectorClear(tool);
}

/** The field of a new one starts with the folder of the one open, under GameAssetDir() ("dialogs/"): usually only its name is typed. */
internal_f void
DataAssetInspectorSuggestFolder(data_asset_inspector_t *tool, name_t file)
{
	char *path = NameText(file);
	char *root = GameAssetDir();
	u32 root_length = cstr_size(root);
	if((cstr_size(path) < root_length) || !bytes_compare(path, root, root_length))
	{
		return;
	}
	char *folder = path + root_length;
	char *folder_end = folder;
	for(char *at = folder;
		*at;
		++at)
	{
		if(*at == '/')
		{
			folder_end = at + 1;
		}
	}
	u32 length = (u32)(folder_end - folder);
	length = (length < sizeof(tool->new_name) - 1) ? length : (u32)(sizeof(tool->new_name) - 1);
	bytes_copy(tool->new_name, folder, length);
	tool->new_name[length] = 0;
}

global_f b32
DataAssetInspectorOpen(data_asset_inspector_t *tool, name_t file)
{
	if(!tool->asset_type_desc)
	{
		return false;
	}
	char *name = EditorFileName(NameText(file));

	// Read aside; copied in only if all of it is good.
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	if(!AssetFileLoadReflected(tool->shared_data, NameText(file), tool->asset_type_desc->asset_type, tool->loading, error, &warning_count))
	{
		LOG(LogEditor, Error, "%s could not be opened: %s", NameText(file), error);
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	bytes_copy(tool->working, tool->loading, tool->block_size);

	tool->file = file;
	DataAssetInspectorSuggestFolder(tool, file);
	tool->b_unknown_keys = (warning_count > 0);
	tool->selected_list = tool->list_count;
	EditorCopiesStart(&tool->history, tool->working);
	if(tool->b_unknown_keys)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

global_f b32
DataAssetInspectorSave(data_asset_inspector_t *tool)
{
	if(NameIsNone(tool->file))
	{
		return false;
	}
	DataAssetInspectorRecord(tool);
	if(tool->b_unknown_keys)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	char *name = EditorFileName(NameText(tool->file));
	if(!AssetFileSaveReflected(NameText(tool->file), tool->asset_type_desc->asset_type, tool->working))
	{
		LOG(LogEditor, Error, "Could NOT write %s", NameText(tool->file));
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	tool->history.saved = (s32)tool->history.position;
	LOG(LogEditor, Log, "Saved %s", NameText(tool->file));
	EditorNoticeSay(&tool->notice, LogVerbosity_Log, "Saved %s", name);
	return true;
}

global_f b32
DataAssetInspectorMayClose(data_asset_inspector_t *tool)
{
	return EditorNoticeMayClose(&tool->notice, DataAssetInspectorIsDirty(tool));
}

global_f b32
DataAssetInspectorNew(data_asset_inspector_t *tool, char *relative_path)
{
	if(!tool->asset_type_desc || !EditorNoticeMayDiscard(&tool->notice, DataAssetInspectorIsDirty(tool)))
	{
		return false;
	}

	// "dialogs/bar_fight": its folder under GameAssetDir() and its name; a new file there, never over another. A '\\' typed is a '/': the
	// path is the same name on every platform.
	char folder[PLATFORM_MAX_PATH];
	char relative_folder[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];
	char *reason = 0;
	char *name = relative_path;
	for(char *at = relative_path;
		*at;
		++at)
	{
		if((*at == '/') || (*at == '\\'))
		{
			name = at + 1;
		}
	}
	u32 folder_length = (u32)(name - relative_path);
	if(folder_length >= sizeof(relative_folder))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT made: its folder's path is too long");
		return false;
	}
	for(u32 idx = 0;
		idx < folder_length;
		++idx)
	{
		relative_folder[idx] = (relative_path[idx] == '\\') ? '/' : relative_path[idx];
	}
	relative_folder[folder_length] = 0;
	if(!name[0] || !PathsJoin(folder, sizeof(folder), GameAssetDir(), relative_folder) || !AssetFileNewPath(path, folder, name, &reason))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT made: %s", reason ? reason : (char*)"it needs a name, and a path that is not too long");
		return false;
	}

	// One empty (all zero), written as the class says.
	DataAssetInspectorClear(tool);
	if(!AssetFileSaveReflected(path, tool->asset_type_desc->asset_type, tool->working))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT made: %s could not be written", path);
		return false;
	}

	// In the registry, and open.
	AssetRegistryScan(tool->asset_registry, AssetsDir(), tool->shared_data);
	if(!DataAssetInspectorOpen(tool, NameFromText(tool->string_table, path)))
	{
		return false;
	}
	EditorNoticeSay(&tool->notice, LogVerbosity_Log, "New %s: %s", tool->asset_type_desc->name, EditorFileName(path));
	return true;
}

/////////////////////
//// The elements of its arrays (the used ones: up to the last one that is not zero)

global_f b32
DataAssetInspectorAdd(data_asset_inspector_t *tool, u32 list)
{
	if(NameIsNone(tool->file) || !tool->asset_type_desc || (list >= tool->list_count))
	{
		return false;
	}
	u32 count = DataAssetInspectorCount(tool, list);
	if(count >= DataAssetInspectorCapacity(tool, list))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "No room for more %s (%u: its size in the file of sizes)",
		                         tool->lists[list].member->name, DataAssetInspectorCapacity(tool, list));
		return false;
	}

	// The first empty one, picked: it is zero already, and it is counted once something is set in it.
	tool->selected_list = list;
	tool->selected_element = count;
	return true;
}

global_f b32
DataAssetInspectorDuplicate(data_asset_inspector_t *tool, u32 list, u32 element)
{
	u32 count = DataAssetInspectorCount(tool, list);
	if(NameIsNone(tool->file) || (element >= count))
	{
		return false;
	}
	if(count >= DataAssetInspectorCapacity(tool, list))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "No room for more %s (%u: its size in the file of sizes)",
		                         tool->lists[list].member->name, DataAssetInspectorCapacity(tool, list));
		return false;
	}

	// The ones after it move down one, and the copy goes right after it.
	u32 element_size = tool->lists[list].element_size;
	for(u32 idx = count;
		idx > element + 1;
		--idx)
	{
		bytes_copy(DataAssetInspectorElement(tool, list, idx), DataAssetInspectorElement(tool, list, idx - 1), element_size);
	}
	bytes_copy(DataAssetInspectorElement(tool, list, element + 1), DataAssetInspectorElement(tool, list, element), element_size);
	tool->selected_list = list;
	tool->selected_element = element + 1;
	return true;
}

global_f void
DataAssetInspectorDelete(data_asset_inspector_t *tool, u32 list, u32 element)
{
	u32 count = DataAssetInspectorCount(tool, list);
	if(element >= count)
	{
		return;
	}

	SerializerArrayRemove(tool->lists[list].member, tool->working, element);

	// The one after it picked (or the one before, if it was the last).
	u32 left = DataAssetInspectorCount(tool, list);
	if(left == 0)
	{
		tool->selected_list = tool->list_count;
	}
	else
	{
		tool->selected_list = list;
		tool->selected_element = (element < left) ? element : (left - 1);
	}
}

global_f b32
DataAssetInspectorMove(data_asset_inspector_t *tool, u32 list, u32 element, b32 b_up)
{
	u32 count = DataAssetInspectorCount(tool, list);
	if((element >= count) || (b_up && (element == 0)) || (!b_up && (element + 1 >= count)))
	{
		return false;
	}
	u32 other = b_up ? (element - 1) : (element + 1);
	SerializerArraySwap(tool->lists[list].member, tool->working, element, other);
	tool->selected_list = list;
	tool->selected_element = other;
	return true;
}

/////////////////////
//// The UI

/** What an element is called in its list: the text of its first name or soft asset, or its number. */
internal_f void
DataAssetInspectorElementLabel(data_asset_inspector_t *tool, u32 list, u32 element, char *out, u32 capacity)
{
	type_definition *type = ReflectionFindType(tool->lists[list].member->meta_type);
	u8 *data = (u8*)DataAssetInspectorElement(tool, list, element);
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
DataAssetInspectorBuildFilePanel(data_asset_inspector_t *tool, ui_state_t *ui, f32 width)
{
	editor_file_panel_t panel = {};
	panel.title = tool->asset_type_desc->name;
	panel.margin = DATA_ASSET_INSPECTOR_MARGIN;
	panel.width = width;
	panel.button_spacing = 0.0f;
	panel.asset_registry = tool->asset_registry;
	panel.asset_type = tool->asset_type_desc->asset_type;
	panel.file = tool->file;
	panel.b_dirty = DataAssetInspectorIsDirty(tool);
	panel.history = &tool->history;
	panel.new_label = "New one, at###new_name";
	panel.new_name = tool->new_name;
	panel.new_name_capacity = sizeof(tool->new_name);
	panel.error = "";

	name_t open = NAME_NONE;
	switch(EditorFilePanelBuild(ui, &panel, &open))
	{
		case EditorFileAction_Save:
		{
			DataAssetInspectorSave(tool);
		} break;
		case EditorFileAction_Undo:
		{
			DataAssetInspectorUndo(tool);
		} break;
		case EditorFileAction_Redo:
		{
			DataAssetInspectorRedo(tool);
		} break;
		case EditorFileAction_New:
		{
			DataAssetInspectorNew(tool, tool->new_name);
		} break;
		case EditorFileAction_Open:
		{
			if(EditorNoticeMayDiscard(&tool->notice, DataAssetInspectorIsDirty(tool)))
			{
				DataAssetInspectorOpen(tool, open);
			}
		} break;
	}
}

/** Each list and its elements: a click picks one; Add, and Duplicate, Delete, Up, Down for the one picked. */
internal_f void
DataAssetInspectorBuildLists(data_asset_inspector_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Lists###lists", rect);
	b32 b_open = !NameIsNone(tool->file);
	b32 b_picked = (tool->selected_list < tool->list_count);
	UIRowBegin(ui, "");
	b32 b_duplicate = EditorToolButton(ui, "Duplicate", b_picked);
	b32 b_delete = EditorToolButton(ui, "Delete", b_picked);
	b32 b_up = EditorToolButton(ui, "Up", b_picked);
	b32 b_down = EditorToolButton(ui, "Down", b_picked);
	UIRowEnd(ui);
	UISeparator(ui);

	u32 add_list = tool->list_count;
	for(u32 list = 0;
		list < tool->list_count;
		++list)
	{
		member_definition *member = tool->lists[list].member;
		u32 count = DataAssetInspectorCount(tool, list);
		UIRowBegin(ui, "");
		char title[DATA_ASSET_INSPECTOR_NAME_MAX + 32];
		text_format(title, sizeof(title), (char*)"%s (%u/%u)", member->name, count, DataAssetInspectorCapacity(tool, list));
		UILabel(ui, title);
		char add[DATA_ASSET_INSPECTOR_NAME_MAX + 32];
		text_format(add, sizeof(add), (char*)"Add to %s###add_%u", member->name, list);
		if(EditorToolButton(ui, add, b_open))
		{
			add_list = list;
		}
		UIRowEnd(ui);
		// The used ones, and the empty one after them while it is the one picked (Add): it counts once something is set in it.
		b32 b_new_picked = (list == tool->selected_list) && (tool->selected_element == count);
		for(u32 element = 0;
			element < count + (b_new_picked ? 1 : 0);
			++element)
		{
			char label[DATA_ASSET_INSPECTOR_NAME_MAX * 2];
			DataAssetInspectorElementLabel(tool, list, element, label, sizeof(label));
			if(element == count)
			{
				text_format(label, sizeof(label), (char*)"%u. (new)", element + 1);
			}
			char row[DATA_ASSET_INSPECTOR_NAME_MAX * 3];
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

	if(add_list < tool->list_count)
	{
		DataAssetInspectorAdd(tool, add_list);
	}
	if(b_duplicate)
	{
		DataAssetInspectorDuplicate(tool, tool->selected_list, tool->selected_element);
	}
	if(b_delete)
	{
		DataAssetInspectorDelete(tool, tool->selected_list, tool->selected_element);
	}
	if(b_up)
	{
		DataAssetInspectorMove(tool, tool->selected_list, tool->selected_element, true);
	}
	if(b_down)
	{
		DataAssetInspectorMove(tool, tool->selected_list, tool->selected_element, false);
	}
}

/** The asset's own fields, and the picked element's: drawn with the reflection, as the inspector draws a component. */
internal_f void
DataAssetInspectorBuildFields(data_asset_inspector_t *tool, ui_state_t *ui, ui_rect_t rect, font_t *mono_font)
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

	// The asset's own fields: its arrays are the lists on the left.
	UIColumnBegin(ui, "###asset_fields");
	UILabel(ui, tool->asset_type_desc->name);
	editor_property_context_t asset_context = context;
	asset_context.b_skip_arrays = true;
	EditorDrawEditableProperties(ui, tool->asset_type_desc->meta_type, tool->working, mono_font, &asset_context);
	UIColumnEnd(ui);

	void *element = (tool->selected_list < tool->list_count) ?
	                DataAssetInspectorElement(tool, tool->selected_list, tool->selected_element) : 0;
	if(element)
	{
		UISeparator(ui);
		member_definition *member = tool->lists[tool->selected_list].member;
		char key[DATA_ASSET_INSPECTOR_NAME_MAX + 32];
		text_format(key, sizeof(key), (char*)"###element_fields_%u_%u", tool->selected_list, tool->selected_element);
		UIColumnBegin(ui, key);
		char title[DATA_ASSET_INSPECTOR_NAME_MAX + 16];
		text_format(title, sizeof(title), (char*)"%s %u", member->name, tool->selected_element + 1);
		UILabel(ui, title);
		EditorDrawEditableProperties(ui, member->meta_type, element, mono_font, &context);
		UIColumnEnd(ui);
	}
	UIPanelEnd(ui);
}

internal_f void
DataAssetInspectorUpdateKeys(data_asset_inspector_t *tool, ui_state_t *ui)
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
			DataAssetInspectorSave(tool);
		}
		if(IsKeyJustPressed(InputKey_Z) && !b_shift)
		{
			DataAssetInspectorUndo(tool);
		}
		if(IsKeyJustPressed(InputKey_Y) || (IsKeyJustPressed(InputKey_Z) && b_shift))
		{
			DataAssetInspectorRedo(tool);
		}
		if(IsKeyJustPressed(InputKey_D))
		{
			DataAssetInspectorDuplicate(tool, tool->selected_list, tool->selected_element);
		}
		return;
	}
	if(IsKeyJustPressed(InputKey_Backspace))
	{
		DataAssetInspectorDelete(tool, tool->selected_list, tool->selected_element);
	}
}

global_f void
DataAssetInspectorUpdate(data_asset_inspector_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font,
                    f32 dt)
{
	TRACE(DataAssetInspectorUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	EditorToolBackground(ui, input);

	f32 margin = DATA_ASSET_INSPECTOR_MARGIN;
	f32 bottom = input->window_height - margin;
	if(!tool->asset_type_desc)
	{
		ui_rect_t rect = { margin, margin, input->window_width - margin, margin };
		UIPanelBegin(ui, "Data asset", rect);
		char text[DATA_ASSET_INSPECTOR_NAME_MAX + 96];
		text_format(text, sizeof(text), (char*)"There is no class of Data Asset called '%s' (or the tool cannot edit it): see the log",
		            tool->type_name);
		ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, box, text, cstr_size(text));
		box->text_color = EDITOR_TOOL_RED;
		UIPanelEnd(ui);
	}
	else
	{
		DataAssetInspectorUpdateKeys(tool, ui);
		f32 left = margin + DATA_ASSET_INSPECTOR_LISTS_WIDTH;
		ui_rect_t lists = { margin, DATA_ASSET_INSPECTOR_TOP, left, bottom };
		ui_rect_t fields = { left + margin, DATA_ASSET_INSPECTOR_TOP, input->window_width - margin, bottom };
		DataAssetInspectorBuildFilePanel(tool, ui, input->window_width);
		DataAssetInspectorBuildLists(tool, ui, lists);
		DataAssetInspectorBuildFields(tool, ui, fields, mono_font);
	}

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, margin, input->window_width - margin, bottom - margin);

	if(tool->asset_type_desc && (ui->active_key == 0))
	{
		DataAssetInspectorRecord(tool); // a whole drag is a single change
	}
}

/////////////////////
//// As a tool

global data_asset_inspector_t g_data_asset_inspector;

global_f void
DataAssetInspectorStart(engine_t *engine, memory_manager_t *memory)
{
	// Its classes are declared by the game: only what it declares, no code of it runs. Then the assets, which know those classes.
	GameModuleReadTypes(SUBSYSTEM(&engine->shared_data, GameModule), CommandLineGet("game"));
	EngineScanAssets(engine);

	// The class by its word: a class of Data Asset.
	char *type_name = CommandLineGet("type");
	asset_type_desc_t *asset_type_desc = 0;
	for(u32 idx = 0;
		type_name && !asset_type_desc && (idx < AssetTypeCount());
		++idx)
	{
		asset_type_desc_t *candidate = AssetTypeAt(idx);
		if(AssetTypeIsDataAsset(candidate->asset_type) && candidate->file_name && cstr_compare(candidate->file_name, type_name))
		{
			asset_type_desc = candidate;
		}
	}
	if(!asset_type_desc)
	{
		LOG(LogEditor, Error, "--type %s: there is no such class of Data Asset", type_name ? type_name : "(none)");
	}
	else
	{
		WindowSetTitle(&engine->main_window, asset_type_desc->name);
	}

	data_asset_inspector_t *tool = &g_data_asset_inspector;
	DataAssetInspectorInit(tool, MemoryManagerRequest(memory, DataAssetInspectorSandbox_Blocks), &engine->shared_data, asset_type_desc,
	                       type_name);
	if(!tool->asset_type_desc)
	{
		return;
	}
	name_t file = EditorToolStartAsset(&engine->shared_data, asset_type_desc->asset_type);
	if(!NameIsNone(file))
	{
		DataAssetInspectorOpen(tool, file);
	}
}

global_f void
DataAssetInspectorRun(editor_tool_frame_t *frame)
{
	DataAssetInspectorUpdate(&g_data_asset_inspector, frame->ui, frame->input, frame->draw, frame->font, frame->mono_font, frame->dt);
}

global_f b32
DataAssetInspectorCanClose()
{
	return DataAssetInspectorMayClose(&g_data_asset_inspector);
}

#endif // WITH_EDITOR
