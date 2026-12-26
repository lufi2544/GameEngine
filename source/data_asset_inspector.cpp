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
//// What is wrong in it

/** Of a struct (the asset's own, or an element of one of its arrays): something Required that is zero, or a name that is not in its list.
 * who: how it is called in problem. */
internal_f b32
DataAssetStructProblem(u32 meta_type, u8 *data, char *who, editor_property_context_t *context, char *problem)
{
	type_definition *type = ReflectionFindType(meta_type);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *member_type = ReflectionFindType(member->meta_type);
		if((member->flags & (MemberFlag_IsArray | MemberFlag_IsPointer)) || !member_type)
		{
			continue;
		}

		// Nothing in it.
		if((member->flags & MemberFlag_IsRequired) && SerializerBytesAreZero(data + member->offset, member_type->size))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "%s needs its %s", who, member->name);
			return true;
		}

		// One of the names of a list: it has to be there.
		member_definition *names = (member->meta_type == MetaType_name_t) ? EditorFindNames(context, member->name) : 0;
		name_t name = names ? *(name_t*)(data + member->offset) : NAME_NONE;
		if(NameIsNone(name))
		{
			continue;
		}
		u32 element_size = ReflectionFindType(names->meta_type)->size;
		b32 b_found = false;
		for(u32 element = 0;
			!b_found && (element < names->array_count);
			++element)
		{
			// Its name is its first member (EditorFindNames).
			b_found = NameEquals(*(name_t*)((u8*)context->names_data + names->offset + (u64)element * element_size), name);
		}
		if(!b_found)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "%s: %s is not in %s", who, NameText(name), names->name);
			return true;
		}
	}
	return false;
}

global_f b32
DataAssetFindProblem(u32 meta_type, void *data, data_asset_problem_t *problem)
{
	*problem = {};
	editor_property_context_t context = {};
	context.names_type = meta_type;
	context.names_data = data;

	// Its own fields.
	if(DataAssetStructProblem(meta_type, (u8*)data, (char*)"It", &context, problem->text))
	{
		return true;
	}

	// Its lists, and what is in them.
	type_definition *type = ReflectionFindType(meta_type);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *element_type = (member->flags & MemberFlag_IsArray) ? ReflectionFindType(member->meta_type) : 0;
		if(!element_type)
		{
			continue;
		}
		u32 count = SerializerArrayUsed(member, data);
		if((count == 0) && (member->flags & MemberFlag_IsRequired))
		{
			text_format(problem->text, sizeof(problem->text), "Its list of %s is empty", member->name);
			return true;
		}
		for(u32 element = 0;
			(element < count) && (element_type->flags & TypeFlag_IsStruct);
			++element)
		{
			char who[DATA_ASSET_INSPECTOR_NAME_MAX + 16];
			text_format(who, sizeof(who), "%s %u", member->name, element + 1);
			if(DataAssetStructProblem(member->meta_type, (u8*)data + member->offset + (u64)element * element_type->size, who, &context, problem->text))
			{
				problem->list = member;
				problem->element = element;
				return true;
			}
		}
	}
	return false;
}

/** The element that is wrong, picked. */
internal_f void
DataAssetInspectorShowProblem(data_asset_inspector_t *tool)
{
	for(u32 list = 0;
		tool->problem.list && (list < tool->list_count);
		++list)
	{
		if(tool->lists[list].member == tool->problem.list)
		{
			tool->selected_list = list;
			tool->selected_element = tool->problem.element;
		}
	}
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
		if(!element_type || (member->meta_type == MetaType_object_input_t))
		{
			continue; // the second one is seen as fields (DataAssetInspectorBuildInputs)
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
DataAssetInspectorInit(data_asset_inspector_t *tool, arena_t *memory, engine_shared_data_t *shared_data, asset_type_desc_t *asset_type_desc)
{
	*tool = {};
	tool->asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	tool->shared_data = shared_data;
	tool->string_table = SUBSYSTEM(shared_data, StringTable);

	// A class of a reflected struct that fits, with no more arrays than the tool has room for.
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
	tool->b_unknown_keys = (warning_count > 0);
	tool->selected_list = tool->list_count;
	EditorCopiesStart(&tool->history, tool->working);

	// Made from a text that is there: it is changed in it.
	name_t *source = AssetFileTextSource(tool->asset_type_desc->asset_type, tool->working);
	tool->text_source = (source && !NameIsNone(*source) && PlatformFileExists(NameText(*source))) ? *source : NAME_NONE;
	tool->write_time = 0;
	PlatformFileWriteTime(NameText(file), &tool->write_time);
	if(tool->b_unknown_keys)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

global_f b32
DataAssetInspectorSave(data_asset_inspector_t *tool)
{
	if(NameIsNone(tool->file) || !NameIsNone(tool->text_source))
	{
		return false;
	}

	// Its text is gone and it is changed here: from now on it is made by hand, and no text writes over it.
	name_t *source = AssetFileTextSource(tool->asset_type_desc->asset_type, tool->working);
	if(source)
	{
		*source = NAME_NONE;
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
	if(DataAssetFindProblem(tool->asset_type_desc->meta_type, tool->working, &tool->problem))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "Saved %s, with something wrong. %s", name, tool->problem.text);
		return true;
	}
	EditorNoticeSay(&tool->notice, LogVerbosity_Log, "Saved %s", name);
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

/** What an element is called in its list: its texts ("Kira: Good to know."), or its first soft asset, or if it has none its enums ("Keyboard
 * Space"), or its number. */
internal_f void
DataAssetInspectorElementLabel(data_asset_inspector_t *tool, u32 list, u32 element, char *out, u32 capacity)
{
	u32 meta_type = tool->lists[list].member->meta_type;
	type_definition *type = ReflectionFindType(meta_type);
	u8 *data = (u8*)DataAssetInspectorElement(tool, list, element);

	// Its texts, one after the other; an asset, only if there is none before.
	u32 length = text_format(out, capacity, (char*)"%u.", element + 1);
	b32 b_named = false;
	for(u32 idx = 0;
		type && data && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		b32 b_text = (member->meta_type == MetaType_name_t);
		if((member->flags & (MemberFlag_IsArray | MemberFlag_IsPointer)) || (!b_text && (b_named || (member->meta_type != MetaType_soft_asset_t))))
		{
			continue;
		}
		name_t name = *(name_t*)(data + member->offset);
		if(!NameIsNone(name) && (length < capacity))
		{
			char asset_name[PLATFORM_MAX_PATH];
			EditorAssetShownName(NameText(name), asset_name, sizeof(asset_name));
			text_format(out + length, capacity - length, b_named ? (char*)": %s" : (char*)" %s", b_text ? NameText(name) : asset_name);
			length = cstr_size(out);
			b_named = true;
		}
	}
	if(b_named)
	{
		return;
	}

	// Its enums, the ones that are shown.
	if(type && data && (type->flags & TypeFlag_IsEnum))
	{
		text_format(out, capacity, (char*)"%u. %s", element + 1, EditorEnumValueName(type, data));
		return;
	}
	for(u32 idx = 0;
		type && data && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *member_type = (member->flags & (MemberFlag_IsArray | MemberFlag_IsPointer)) ? 0 : ReflectionFindType(member->meta_type);
		if(member_type && (member_type->flags & TypeFlag_IsEnum) && EditorMemberIsShown(type, meta_type, member, data))
		{
			u32 length = cstr_size(out);
			text_format(out + length, capacity - length, (char*)" %s", EditorEnumValueName(member_type, data + member->offset));
		}
	}
}

internal_f void
DataAssetInspectorBuildFilePanel(data_asset_inspector_t *tool, ui_state_t *ui, f32 width)
{
	editor_file_panel_t panel = {};
	panel.title = tool->asset_type_desc->name;
	panel.margin = DATA_ASSET_INSPECTOR_MARGIN;
	panel.width = width;
	panel.file = tool->file;
	panel.b_dirty = DataAssetInspectorIsDirty(tool);
	panel.history = &tool->history;
	panel.error = tool->problem.text;
	panel.error_color = EDITOR_TOOL_RED;
	panel.b_error_button = (tool->problem.list != 0); // to what is wrong
	panel.text_name = NameIsNone(tool->text_source) ? 0 : EditorFileName(NameText(tool->text_source));

	switch(EditorFilePanelBuild(ui, &panel))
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
		case EditorFileAction_Error:
		{
			DataAssetInspectorShowProblem(tool);
		} break;
		case EditorFileAction_OpenText:
		{
			if(!PlatformOpenFile(NameText(tool->text_source)))
			{
				EditorNoticeSay(&tool->notice, LogVerbosity_Error, "%s could not be opened", NameText(tool->text_source));
			}
		} break;
	}
}

/** Each list and its elements: a click picks one; Add, and Duplicate, Delete, Up, Down for the one picked. */
internal_f void
DataAssetInspectorBuildLists(data_asset_inspector_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Lists###lists", rect);
	b32 b_open = !NameIsNone(tool->file) && NameIsNone(tool->text_source); // what is from a text is only seen
	b32 b_picked = b_open && (tool->selected_list < tool->list_count);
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
			char label[DATA_ASSET_INSPECTOR_LABEL_MAX];
			DataAssetInspectorElementLabel(tool, list, element, label, sizeof(label));
			if(element == count)
			{
				text_format(label, sizeof(label), (char*)"%u. (new)", element + 1);
			}
			char key[DATA_ASSET_INSPECTOR_NAME_MAX];
			text_format(key, sizeof(key), (char*)"###element_%u_%u", list, element);
			ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects, key);
			char row[DATA_ASSET_INSPECTOR_LABEL_MAX + 3];
			text_format(row, sizeof(row), (char*)"   %s", label);
			EditorToolSetTextCut(ui, box, row, rect.x1 - rect.x0 - 24.0f);
			b32 b_selected = (list == tool->selected_list) && (element == tool->selected_element);
			b32 b_wrong = (member == tool->problem.list) && (element == tool->problem.element);
			box->text_color = b_wrong ? EDITOR_TOOL_RED : b_selected ? ui->theme.accent : ui->theme.text;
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

/** What the asset says of the Inputs of its blueprint (object_input_t), one field for each: the ones it does not say are as the blueprint does. What it
 * says of one that is not there any more is seen in red, to be taken off. */
internal_f void
DataAssetInspectorBuildInputs(data_asset_inspector_t *tool, ui_state_t *ui, editor_property_context_t *context)
{
	type_definition *struct_type = ReflectionFindType(tool->asset_type_desc->meta_type);
	member_definition *list = 0;
	for(u32 idx = 0;
		idx < struct_type->member_count;
		++idx)
	{
		member_definition *member = (member_definition*)&struct_type->members[idx];
		list = ((member->meta_type == MetaType_object_input_t) && (member->flags & MemberFlag_IsArray)) ? member : list;
	}
	blueprint_asset_t *blueprint = list ? BlueprintOfAssetData(SUBSYSTEM(tool->shared_data, AssetManager), tool->working, tool->asset_type_desc->asset_type) : 0;
	if(!blueprint)
	{
		return;
	}
	object_input_t *said = (object_input_t*)(tool->working + list->offset);
	char text[DATA_ASSET_INSPECTOR_LABEL_MAX];
	for(u32 idx = 0;
		(idx < ArrayCount(blueprint->properties)) && !NameIsNone(blueprint->properties[idx].name);
		++idx)
	{
		// An actor cannot be written: only a box gives it. One called as a field of the class is that field.
		blueprint_property_t *property = &blueprint->properties[idx];
		blueprint_property_type_desc_t *type = BlueprintPropertyType(property->type);
		char *name = NameText(property->name);
		if(!property->b_input || type->list || (type->type == BlueprintProperty_Actor) || (type->type == BlueprintProperty_Widget) || BlueprintFindMember(struct_type, name, cstr_size(name)))
		{
			continue;
		}
		u32 used = SerializerArrayUsed(list, tool->working);
		u32 at = 0;
		while((at < used) && (NameIsNone(said[at].name) || !BlueprintPropertyIsCalled(property, NameText(said[at].name))))
		{
			++at;
		}
		blueprint_property_t begins = *property;
		begins.text = (at < used) ? said[at].text : property->text;
		u64 value = 0;
		BlueprintPropertyReadStart(&begins, &value);
		char shown[DATA_ASSET_INSPECTOR_NAME_MAX];
		text_format(text, sizeof(text), "%s###asset_input_%s", EditorToolShownName(name, shown, sizeof(shown)), name);
		if(EditorDrawEditableValue(ui, text, name, type->meta_type, &value, context))
		{
			if(at == list->array_count)
			{
				EditorNoticeSay(&tool->notice, LogVerbosity_Error, "No room for more Inputs (%u)", list->array_count);
				continue;
			}
			char written[BLUEPRINT_VALUE_TEXT_MAX];
			member_definition member = { "text", type->meta_type, 0, 0, 0 };
			BlueprintWriteValueText(&member, &value, written, sizeof(written));
			said[at].name = property->name;
			said[at].text = NameFromText(tool->string_table, written);
		}
	}

	// The ones nobody hears.
	for(u32 at = 0;
		at < SerializerArrayUsed(list, tool->working);
		++at)
	{
		b32 b_heard = false;
		for(u32 idx = 0;
			!NameIsNone(said[at].name) && (idx < ArrayCount(blueprint->properties));
			++idx)
		{
			blueprint_property_t *property = &blueprint->properties[idx];
			b_heard = b_heard || (property->b_input && BlueprintPropertyIsCalled(property, NameText(said[at].name)));
		}
		if(b_heard)
		{
			continue;
		}
		text_format(text, sizeof(text), "%s = %s: its blueprint has no such Input", NameIsNone(said[at].name) ? (char*)"(nothing)" : NameText(said[at].name),
		            NameIsNone(said[at].text) ? (char*)"" : NameText(said[at].text));
		UILabel(ui, text).box->text_color = EDITOR_TOOL_RED;
		text_format(text, sizeof(text), "Take it off###asset_input_off_%u", at);
		if(UIButton(ui, text).b_clicked)
		{
			SerializerArrayRemove(list, tool->working, at);
			break;
		}
	}
}

/** The asset's own fields, and the picked element's: drawn with the reflection, as the inspector draws a component. */
internal_f void
DataAssetInspectorBuildFields(data_asset_inspector_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Fields###fields", rect);
	UIPushLabelWidth(ui, EDITOR_UI_LABEL_WIDTH);
	if(NameIsNone(tool->file))
	{
		UILabel(ui, "Pick one, or make a new one");
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	editor_property_context_t context = {};
	context.string_table = tool->string_table;
	context.asset_registry = tool->asset_registry;
	context.open_asset = &tool->open_asset;
	context.shared_data = tool->shared_data;
	context.names_type = tool->asset_type_desc->meta_type;
	context.names_data = tool->working;
	context.text_width = rect.x1 - rect.x0 - 24.0f;
	context.text_width = (context.text_width < DATA_ASSET_INSPECTOR_TEXT_WIDTH) ? context.text_width : DATA_ASSET_INSPECTOR_TEXT_WIDTH;

	// The asset's own fields: its arrays are the lists on the left.
	UIColumnBegin(ui, "###asset_fields");
	UILabel(ui, tool->asset_type_desc->name);
	editor_property_context_t asset_context = context;
	asset_context.b_skip_arrays = true;
	asset_context.b_skip_source = true;
	b32 b_from_text = !NameIsNone(tool->text_source);
	if(b_from_text)
	{
		UILabel(ui, "It is made from a text: pick a line on the left to read it whole");
	}
	else
	{
		EditorDrawEditableProperties(ui, tool->asset_type_desc->meta_type, tool->working, &asset_context);
		DataAssetInspectorBuildInputs(tool, ui, &context);
	}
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
		context.soft_asset_type = EditorSoftAssetClass(tool->asset_type_desc->meta_type, member->name);
		type_definition *element_type = ReflectionFindType(member->meta_type);
		if(b_from_text)
		{
			EditorDrawReadOnlyProperties(ui, member->meta_type, element);
		}
		else if((element_type->flags & TypeFlag_IsStruct) && (member->meta_type != MetaType_soft_asset_t) && (member->meta_type != MetaType_name_t))
		{
			EditorDrawEditableProperties(ui, member->meta_type, element, &context);
		}
		else
		{
			EditorDrawEditableValue(ui, member->name, member->name, member->meta_type, element, &context); // a value alone
		}
		UIColumnEnd(ui);
	}
	UIPopLabelWidth(ui);
	UIPanelEnd(ui);
}

internal_f void
DataAssetInspectorUpdateKeys(data_asset_inspector_t *tool, ui_state_t *ui)
{
	if(UIWantsKeyboard(ui) || (ui->active_key != 0) || !NameIsNone(tool->text_source))
	{
		return; // typing, or in the middle of a drag; or it is changed in its text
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

/** What is made from a text, read again when its file is another one: it was imported again. The line that was picked still is. */
internal_f void
DataAssetInspectorReadAgain(data_asset_inspector_t *tool, f32 dt)
{
	tool->write_time_wait -= dt;
	if(NameIsNone(tool->text_source) || (tool->write_time_wait > 0.0f))
	{
		return;
	}
	tool->write_time_wait = EDITOR_TEXT_IMPORT_SECONDS;
	u64 write_time = 0;
	b32 b_text = PlatformFileExists(NameText(tool->text_source)); // without it, it is changed here
	if(b_text && (!PlatformFileWriteTime(NameText(tool->file), &write_time) || (write_time == tool->write_time)))
	{
		return;
	}
	u32 list = tool->selected_list;
	u32 element = tool->selected_element;
	if(DataAssetInspectorOpen(tool, tool->file) && (list < tool->list_count) && (element < DataAssetInspectorCount(tool, list)))
	{
		tool->selected_list = list;
		tool->selected_element = element;
	}
}

global_f void
DataAssetInspectorUpdate(data_asset_inspector_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                    f32 dt)
{
	TRACE(DataAssetInspectorUpdate);
	tool->open_asset = {};
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f) || !tool->asset_type_desc)
	{
		return; // minimized, or a class it cannot edit
	}
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	EditorToolBackground(ui, input);

	f32 margin = DATA_ASSET_INSPECTOR_MARGIN;
	f32 bottom = input->window_height - margin;
	DataAssetInspectorReadAgain(tool, dt);
	DataAssetInspectorUpdateKeys(tool, ui);
	f32 left = margin + DATA_ASSET_INSPECTOR_LISTS_WIDTH;
	ui_rect_t lists = { margin, DATA_ASSET_INSPECTOR_TOP, left, bottom };
	ui_rect_t fields = { left + margin, DATA_ASSET_INSPECTOR_TOP, input->window_width - margin, bottom };
	tool->problem = {};
	if(!NameIsNone(tool->file))
	{
		DataAssetFindProblem(tool->asset_type_desc->meta_type, tool->working, &tool->problem);
	}
	DataAssetInspectorBuildFilePanel(tool, ui, input->window_width);
	DataAssetInspectorBuildLists(tool, ui, lists);
	DataAssetInspectorBuildFields(tool, ui, fields);

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, margin, input->window_width - margin, bottom - margin);

	if(ui->active_key == 0)
	{
		DataAssetInspectorRecord(tool); // a whole drag is a single change
	}
}

#endif // WITH_EDITOR
