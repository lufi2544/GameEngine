/* date = December 20th 2026 */

#if WITH_EDITOR

#define WIDGET_TOOL_RED       UI_COLOR(235, 80, 70, 255)
#define WIDGET_TOOL_PICKED    UI_COLOR(255, 140, 0, 255)  // the one picked: the colour of the editor's selection
#define WIDGET_TOOL_AREA      UI_COLOR(120, 120, 140, 255)
#define WIDGET_TOOL_AREA_BACK UI_COLOR(34, 34, 42, 255)

struct widget_tool_type_desc_t
{
	u32 type;                 // enum_widget_element_type
	char *name;
	widget_offsets_t offsets; // a new one's size
};

static const widget_tool_type_desc_t k_widget_tool_types[] =
{
	{ WidgetElement_Panel,       "panel",  { 0.0f, 0.0f, 120.0f, 60.0f } },
	{ WidgetElement_Image,       "image",  { 0.0f, 0.0f, 32.0f,  32.0f } },
	{ WidgetElement_Label,       "label",  { 0.0f, 0.0f, 100.0f, 16.0f } },
	{ WidgetElement_Button,      "button", { 0.0f, 0.0f, 100.0f, 24.0f } },
	{ WidgetElement_ProgressBar, "bar",    { 0.0f, 0.0f, 100.0f, 8.0f  } },
};
static_assert((ArrayCount(k_widget_tool_types)) == WidgetElement_Num, "A row per element type, in enum order");

struct widget_tool_anchor_preset_desc_t
{
	u32 preset; // enum_widget_tool_anchor_preset
	char *name;
	widget_anchors_t anchors;
};

static const widget_tool_anchor_preset_desc_t k_widget_tool_anchor_presets[] =
{
	{ WidgetToolAnchors_TopLeft,       "Top left",       { 0.0f, 0.0f, 0.0f, 0.0f } },
	{ WidgetToolAnchors_Top,           "Top",            { 0.5f, 0.0f, 0.5f, 0.0f } },
	{ WidgetToolAnchors_TopRight,      "Top right",      { 1.0f, 0.0f, 1.0f, 0.0f } },
	{ WidgetToolAnchors_Left,          "Left",           { 0.0f, 0.5f, 0.0f, 0.5f } },
	{ WidgetToolAnchors_Center,        "Center",         { 0.5f, 0.5f, 0.5f, 0.5f } },
	{ WidgetToolAnchors_Right,         "Right",          { 1.0f, 0.5f, 1.0f, 0.5f } },
	{ WidgetToolAnchors_BottomLeft,    "Bottom left",    { 0.0f, 1.0f, 0.0f, 1.0f } },
	{ WidgetToolAnchors_Bottom,        "Bottom",         { 0.5f, 1.0f, 0.5f, 1.0f } },
	{ WidgetToolAnchors_BottomRight,   "Bottom right",   { 1.0f, 1.0f, 1.0f, 1.0f } },
	{ WidgetToolAnchors_StretchTop,    "Stretch top",    { 0.0f, 0.0f, 1.0f, 0.0f } },
	{ WidgetToolAnchors_StretchBottom, "Stretch bottom", { 0.0f, 1.0f, 1.0f, 1.0f } },
	{ WidgetToolAnchors_Stretch,       "Stretch",        { 0.0f, 0.0f, 1.0f, 1.0f } },
};
static_assert((ArrayCount(k_widget_tool_anchor_presets)) == WidgetToolAnchors_Num, "A row per anchor preset, in enum order");

global widget_tool_t *g_widget_tool_drawn; // for the canvas' custom draw, set every frame

internal_f void
WidgetToolNotify(widget_tool_t *tool, u32 verbosity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	EditorNoticeSet(&tool->notice, verbosity, format, args);
	va_end(args);
}

internal_f widget_element_t*
WidgetToolSelected(widget_tool_t *tool)
{
	return (tool->selected < tool->widget.element_count) ? &tool->widget.elements[tool->selected] : 0;
}

/* After every change of the list: parents found again (WidgetAssetCheck), the error said. */
internal_f void
WidgetToolCheck(widget_tool_t *tool)
{
	u32 bad = 0;
	tool->error[0] = 0;
	if(!WidgetAssetCheck(&tool->widget, tool->error, &bad))
	{
		char reason[SERIALIZER_ERROR_MAX];
		bytes_copy(reason, tool->error, sizeof(reason));
		widget_element_t *element = &tool->widget.elements[bad];
		text_format(tool->error, sizeof(tool->error), (char*)"%s: %s", !NameIsNone(element->name) ? NameText(element->name) : (char*)"(no name)", reason);
	}
	if(tool->selected >= tool->widget.element_count)
	{
		tool->selected = WIDGET_ELEMENTS_MAX;
	}
}

/////////////////////
//// Undo

internal_f widget_asset_t*
WidgetToolHistoryEntry(widget_tool_t *tool, u32 position)
{
	return &tool->history[(tool->history_first + position) % WIDGET_TOOL_UNDO_MAX];
}

/** The widget as it is now, if it changed. */
internal_f void
WidgetToolRecord(widget_tool_t *tool)
{
	if(NameIsNone(tool->file) || WidgetAssetEqual(&tool->widget, WidgetToolHistoryEntry(tool, tool->history_position)))
	{
		return;
	}
	// What was undone cannot be done again after another change.
	tool->history_count = tool->history_position + 1;
	if(tool->history_saved > (s32)tool->history_position)
	{
		tool->history_saved = -1;
	}
	if(tool->history_count == WIDGET_TOOL_UNDO_MAX)
	{
		tool->history_first = (tool->history_first + 1) % WIDGET_TOOL_UNDO_MAX;
		--tool->history_count;
		tool->history_saved = (tool->history_saved > 0) ? (tool->history_saved - 1) : -1;
	}
	tool->history_position = tool->history_count++;
	*WidgetToolHistoryEntry(tool, tool->history_position) = tool->widget;
}

global_f b32
WidgetToolIsDirty(widget_tool_t *tool)
{
	return !NameIsNone(tool->file) && ((tool->history_saved != (s32)tool->history_position) ||
	                      !WidgetAssetEqual(&tool->widget, WidgetToolHistoryEntry(tool, tool->history_position)));
}

internal_f void
WidgetToolGoTo(widget_tool_t *tool, u32 position)
{
	tool->history_position = position;
	tool->widget = *WidgetToolHistoryEntry(tool, position);
	tool->drag = WidgetToolDrag_None;
	WidgetToolCheck(tool);
}

global_f void
WidgetToolUndo(widget_tool_t *tool)
{
	WidgetToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position == 0))
	{
		WidgetToolNotify(tool, LogVerbosity_Log, "Nothing to undo");
		return;
	}
	WidgetToolGoTo(tool, tool->history_position - 1);
}

global_f void
WidgetToolRedo(widget_tool_t *tool)
{
	WidgetToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position + 1 >= tool->history_count))
	{
		WidgetToolNotify(tool, LogVerbosity_Log, "Nothing to redo");
		return;
	}
	WidgetToolGoTo(tool, tool->history_position + 1);
}

/////////////////////
//// Files

global_f void
WidgetToolInit(widget_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, asset_manager_t *asset_manager,
               string_table_t *string_table, arena_t *scratch_arena)
{
	*tool = {};
	tool->history = push_array(memory, WIDGET_TOOL_UNDO_MAX, widget_asset_t);
	tool->asset_registry = asset_registry;
	tool->asset_manager = asset_manager;
	tool->string_table = string_table;
	tool->scratch = scratch_arena;
	tool->selected = WIDGET_ELEMENTS_MAX;
	tool->scale = 1.0f;
}

global_f b32
WidgetToolOpen(widget_tool_t *tool, name_t file)
{
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	SCRATCH_ARENA(tool->scratch);
	widget_asset_t *loaded = push_struct(temp_arena, widget_asset_t);
	char *name = EditorFileName(NameText(file));
	if(!WidgetAssetLoad(temp_arena, NameText(file), tool->string_table, loaded, error, &warning_count))
	{
		LOG(LogWidget, Error, "%s could not be opened: %s", NameText(file), error);
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	WidgetAssetSortTree(loaded);
	tool->widget = *loaded;
	tool->file = file;
	tool->b_unknown_keys = (warning_count > 0);
	tool->selected = (tool->widget.element_count > 0) ? 0 : WIDGET_ELEMENTS_MAX;
	tool->history_first = 0;
	tool->history_count = 1;
	tool->history_position = 0;
	tool->history_saved = 0;
	tool->history[0] = tool->widget;
	tool->drag = WidgetToolDrag_None;
	WidgetToolCheck(tool);
	if(tool->b_unknown_keys)
	{
		WidgetToolNotify(tool, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

global_f b32
WidgetToolSave(widget_tool_t *tool)
{
	if(NameIsNone(tool->file))
	{
		return false;
	}
	WidgetToolRecord(tool);
	WidgetToolCheck(tool);
	if(tool->b_unknown_keys)
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	if(tool->error[0])
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT saved: %s", tool->error);
		return false;
	}
	char *name = EditorFileName(NameText(tool->file));
	if(!WidgetAssetSave(tool->scratch, NameText(tool->file), &tool->widget))
	{
		LOG(LogWidget, Error, "Could NOT write %s", NameText(tool->file));
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	tool->history_saved = (s32)tool->history_position;
	LOG(LogWidget, Log, "Saved %s", NameText(tool->file));
	WidgetToolNotify(tool, LogVerbosity_Log, "Saved %s", name);
	return true;
}

/** True if what is open can go. False: there are changes, and it has just been said; asked again, they are lost. */
internal_f b32
WidgetToolMayDiscard(widget_tool_t *tool)
{
	if(!WidgetToolIsDirty(tool) || (tool->notice.b_discard_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	WidgetToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
	tool->notice.b_discard_warning = true;
	return false;
}

global_f b32
WidgetToolMayClose(widget_tool_t *tool)
{
	if(!WidgetToolIsDirty(tool) || (tool->notice.b_quit_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	WidgetToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again closes WITHOUT saving (Ctrl+S saves)");
	tool->notice.b_quit_warning = true;
	return false;
}

/** A new file, called new_name, with a panel to begin with; and opens it. Never over another. */
internal_f void
WidgetToolNew(widget_tool_t *tool)
{
	if(!WidgetToolMayDiscard(tool))
	{
		return;
	}
	char path[PLATFORM_MAX_PATH];
	char *reason = 0;
	if(!AssetFileNewPath(path, WidgetsDir(), tool->new_name, &reason))
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT made: %s", reason);
		return;
	}
	name_t file = NameFromText(tool->string_table, path);
	SCRATCH_ARENA(tool->scratch);
	widget_asset_t *widget = push_struct_zeroed(temp_arena, widget_asset_t);
	widget->width = 320.0f;
	widget->height = 180.0f;
	widget->elements[0] = WidgetElementDefault();
	widget->elements[0].name = NameFromText(tool->string_table, (char*)"panel");
	widget->elements[0].offsets = k_widget_tool_types[WidgetElement_Panel].offsets;
	widget->elements[0].color = { 0.1f, 0.12f, 0.2f, 0.9f };
	widget->element_count = 1;
	if(!WidgetAssetSave(temp_arena, path, widget))
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT made: %s could not be written", path);
		return;
	}
	AssetRegistryScan(tool->asset_registry, AssetsDir(), tool->string_table, temp_arena);
	if(WidgetToolOpen(tool, file))
	{
		tool->new_name[0] = 0;
		WidgetToolNotify(tool, LogVerbosity_Log, "New widget: %s", EditorFileName(path));
	}
}

/////////////////////
//// Its elements

/* A name no element has: base, base_2, base_3... */
internal_f name_t
WidgetToolFreeName(widget_tool_t *tool, char *base)
{
	char name[WIDGET_TOOL_NAME_MAX + 8];
	for(u32 number = 1;
		number < 1000;
		++number)
	{
		if(number == 1)
		{
			text_format(name, sizeof(name), (char*)"%s", base);
		}
		else
		{
			text_format(name, sizeof(name), (char*)"%s_%u", base, number);
		}
		if(WidgetAssetFindElement(&tool->widget, name, cstr_size(name)) == WIDGET_ELEMENTS_MAX)
		{
			return NameFromText(tool->string_table, name);
		}
	}
	return NAME_NONE;
}

/* The block from .. end (an element and what is in it) moved to start at `to` (an index outside it, of the list before the move). */
internal_f void
WidgetToolMoveBlock(widget_asset_t *widget, u32 from, u32 end, u32 to)
{
	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *moved = push_struct(temp_arena, widget_asset_t);
	*moved = *widget;
	u32 count = end - from;
	u32 out = 0;
	for(u32 idx = 0;
		idx <= widget->element_count;
		++idx)
	{
		if(idx == to)
		{
			for(u32 block = 0;
				block < count;
				++block)
			{
				widget->elements[out++] = moved->elements[from + block];
			}
		}
		if((idx < widget->element_count) && ((idx < from) || (idx >= end)))
		{
			widget->elements[out++] = moved->elements[idx];
		}
	}
}

/* Where every element is at scale 1 in the widget's own area (0, 0, width, height): to keep one where it is when its anchors or its
 * parent change. */
internal_f void
WidgetToolDesignRects(widget_tool_t *tool, ui_rect_t *out_rects)
{
	ui_rect_t area = { 0.0f, 0.0f, tool->widget.width, tool->widget.height };
	WidgetAssetLayout(&tool->widget, area, 1.0f, out_rects);
}

/* The offsets that put the element at rect (design pixels) with its anchors, in its parent as it is now. */
internal_f void
WidgetToolKeepRect(widget_tool_t *tool, u32 element, ui_rect_t rect)
{
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	WidgetToolDesignRects(tool, rects);
	u32 parent = tool->widget.parent_of[element];
	ui_rect_t parent_rect = (parent == WIDGET_NO_PARENT) ? ui_rect_t{ 0.0f, 0.0f, tool->widget.width, tool->widget.height } : rects[parent];
	widget_element_t *it = &tool->widget.elements[element];
	f32 width = parent_rect.x1 - parent_rect.x0;
	f32 height = parent_rect.y1 - parent_rect.y0;
	it->offsets.x0 = rect.x0 - (parent_rect.x0 + width * it->anchors.min_x);
	it->offsets.y0 = rect.y0 - (parent_rect.y0 + height * it->anchors.min_y);
	it->offsets.x1 = rect.x1 - (parent_rect.x0 + width * it->anchors.max_x);
	it->offsets.y1 = rect.y1 - (parent_rect.y0 + height * it->anchors.max_y);
}

global_f u32
WidgetToolAddElement(widget_tool_t *tool, u32 type)
{
	if(NameIsNone(tool->file) || (type >= WidgetElement_Num))
	{
		return WIDGET_ELEMENTS_MAX;
	}
	if(tool->widget.element_count >= WIDGET_ELEMENTS_MAX)
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT added: a widget has %u elements at most", WIDGET_ELEMENTS_MAX);
		return WIDGET_ELEMENTS_MAX;
	}
	widget_element_t element = WidgetElementDefault();
	element.type = (enum_widget_element_type)type;
	element.name = WidgetToolFreeName(tool, k_widget_tool_types[type].name);
	element.offsets = k_widget_tool_types[type].offsets;
	if(type == WidgetElement_Panel)
	{
		element.color = { 0.1f, 0.12f, 0.2f, 0.9f };
	}
	else if(type == WidgetElement_Button)
	{
		element.color = { 0.25f, 0.25f, 0.4f, 1.0f };
		element.text = NameFromText(tool->string_table, (char*)"Button");
	}
	else if(type == WidgetElement_Label)
	{
		element.text = NameFromText(tool->string_table, (char*)"Text");
	}
	else if(type == WidgetElement_ProgressBar)
	{
		element.color = { 0.2f, 0.9f, 0.3f, 1.0f };
		element.value = 0.5f;
	}

	// In the one picked, after all that is in it.
	u32 at = tool->widget.element_count;
	widget_element_t *parent = WidgetToolSelected(tool);
	if(parent)
	{
		element.parent = parent->name;
		at = WidgetAssetSubtreeEnd(&tool->widget, tool->selected);
	}
	for(u32 idx = tool->widget.element_count;
		idx > at;
		--idx)
	{
		tool->widget.elements[idx] = tool->widget.elements[idx - 1];
	}
	tool->widget.elements[at] = element;
	++tool->widget.element_count;
	tool->selected = at;
	WidgetToolCheck(tool);
	return at;
}

global_f u32
WidgetToolDuplicateElement(widget_tool_t *tool, u32 element)
{
	if(NameIsNone(tool->file) || (element >= tool->widget.element_count))
	{
		return WIDGET_ELEMENTS_MAX;
	}
	if(tool->widget.element_count >= WIDGET_ELEMENTS_MAX)
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "NOT duplicated: a widget has %u elements at most", WIDGET_ELEMENTS_MAX);
		return WIDGET_ELEMENTS_MAX;
	}
	widget_element_t copy = tool->widget.elements[element];
	char base[WIDGET_TOOL_NAME_MAX + 8];
	text_format(base, sizeof(base), (char*)"%s_copy", !NameIsNone(copy.name) ? NameText(copy.name) : (char*)"element");
	copy.name = WidgetToolFreeName(tool, base);
	u32 at = WidgetAssetSubtreeEnd(&tool->widget, element);
	for(u32 idx = tool->widget.element_count;
		idx > at;
		--idx)
	{
		tool->widget.elements[idx] = tool->widget.elements[idx - 1];
	}
	tool->widget.elements[at] = copy;
	++tool->widget.element_count;
	tool->selected = at;
	WidgetToolCheck(tool);
	return at;
}

global_f void
WidgetToolDeleteElement(widget_tool_t *tool, u32 element)
{
	if(element >= tool->widget.element_count)
	{
		return;
	}
	u32 end = WidgetAssetSubtreeEnd(&tool->widget, element);
	u32 count = end - element;
	for(u32 idx = end;
		idx < tool->widget.element_count;
		++idx)
	{
		tool->widget.elements[idx - count] = tool->widget.elements[idx];
	}
	tool->widget.element_count -= count;
	tool->selected = WIDGET_ELEMENTS_MAX;
	tool->drag = WidgetToolDrag_None;
	WidgetToolCheck(tool);
}

global_f b32
WidgetToolMoveElement(widget_tool_t *tool, u32 element, b32 b_up)
{
	if(element >= tool->widget.element_count)
	{
		return false;
	}
	widget_asset_t *widget = &tool->widget;
	u32 parent = widget->parent_of[element];
	u32 end = WidgetAssetSubtreeEnd(widget, element);
	if(b_up)
	{
		// Its brother above: the nearest one before it with the same parent, after the parent itself.
		u32 first = (parent == WIDGET_NO_PARENT) ? 0 : (parent + 1);
		for(u32 idx = element;
			idx > first;
			--idx)
		{
			if(widget->parent_of[idx - 1] == parent)
			{
				WidgetToolMoveBlock(widget, element, end, idx - 1);
				tool->selected = idx - 1;
				WidgetToolCheck(tool);
				return true;
			}
		}
		return false; // it is the first in its parent
	}
	if((end >= widget->element_count) || (widget->parent_of[end] != parent))
	{
		return false; // it is the last in its parent
	}
	u32 below_end = WidgetAssetSubtreeEnd(widget, end);
	WidgetToolMoveBlock(widget, end, below_end, element); // the one below, before it
	tool->selected = element + (below_end - end);
	WidgetToolCheck(tool);
	return true;
}

global_f b32
WidgetToolSetParent(widget_tool_t *tool, u32 element, u32 parent)
{
	widget_asset_t *widget = &tool->widget;
	if(element >= widget->element_count)
	{
		return false;
	}
	u32 end = WidgetAssetSubtreeEnd(widget, element);
	if((parent < widget->element_count) && (parent >= element) && (parent < end))
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "An element can not go into itself, nor into what is in it");
		return false;
	}
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	WidgetToolDesignRects(tool, rects);
	ui_rect_t rect = rects[element];

	// At the end of what is in the new parent (the end of the list for the widget's area).
	name_t parent_name = (parent < widget->element_count) ? widget->elements[parent].name : NAME_NONE;
	u32 to = (parent < widget->element_count) ? WidgetAssetSubtreeEnd(widget, parent) : widget->element_count;
	widget->elements[element].parent = parent_name;
	u32 count = end - element;
	WidgetToolMoveBlock(widget, element, end, to);
	u32 moved_to = (to > element) ? (to - count) : to;
	tool->selected = moved_to;
	WidgetToolCheck(tool);
	WidgetToolKeepRect(tool, moved_to, rect);
	return true;
}

global_f void
WidgetToolSetAnchors(widget_tool_t *tool, u32 element, widget_anchors_t anchors)
{
	if(element >= tool->widget.element_count)
	{
		return;
	}
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	WidgetToolDesignRects(tool, rects);
	tool->widget.elements[element].anchors = anchors;
	WidgetToolKeepRect(tool, element, rects[element]);
}

global_f b32
WidgetToolRename(widget_tool_t *tool, u32 element, char *name, u32 length)
{
	if(element >= tool->widget.element_count)
	{
		return false;
	}
	if(length == 0)
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "An element needs a name");
		return false;
	}
	u32 other = WidgetAssetFindElement(&tool->widget, name, length);
	if((other != WIDGET_ELEMENTS_MAX) && (other != element))
	{
		WidgetToolNotify(tool, LogVerbosity_Error, "Another element is called %.*s", (int)length, name);
		return false;
	}
	char copy[WIDGET_TOOL_NAME_MAX];
	text_format(copy, sizeof(copy), (char*)"%.*s", (int)length, name);
	name_t old_name = tool->widget.elements[element].name;
	name_t new_name = NameFromText(tool->string_table, copy);
	tool->widget.elements[element].name = new_name;
	for(u32 idx = 0;
		idx < tool->widget.element_count;
		++idx)
	{
		if(NameEquals(tool->widget.elements[idx].parent, old_name))
		{
			tool->widget.elements[idx].parent = new_name; // interned: the same string is the same pointer
		}
	}
	WidgetToolCheck(tool);
	return true;
}

/////////////////////
//// The canvas

/* The picture of a Texture asset, taken the first time it is asked for. 0 = none, or it can not be read. */
internal_f u32
WidgetToolTexture(widget_tool_t *tool, name_t texture)
{
	if(NameIsNone(texture))
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < tool->texture_count;
		++idx)
	{
		if(NameEquals(tool->textures[idx].texture, texture))
		{
			return tool->textures[idx].handle;
		}
	}
	if(tool->texture_count >= WIDGET_TOOL_TEXTURES_MAX)
	{
		return 0;
	}
	widget_tool_texture_t *entry = &tool->textures[tool->texture_count++];
	entry->texture = texture;
	name_t file = AssetRegistrySource(tool->asset_registry, texture, AssetType_Texture); // 0: it says why
	entry->handle = !NameIsNone(file) ? AssetManagerTexture(tool->asset_manager, file) : 0;
	return entry->handle;
}

/* Shown on the canvas: it and every parent it has. */
internal_f b32
WidgetToolIsShown(widget_tool_t *tool, u32 element)
{
	for(u32 at = element;
		at != WIDGET_NO_PARENT;
		at = tool->widget.parent_of[at])
	{
		if(!tool->widget.elements[at].b_visible)
		{
			return false;
		}
	}
	return true;
}

/* The element under the mouse: the last one drawn there (on top). WIDGET_ELEMENTS_MAX if none. */
internal_f u32
WidgetToolElementAt(widget_tool_t *tool, f32 x, f32 y)
{
	for(u32 idx = tool->widget.element_count;
		idx > 0;
		--idx)
	{
		ui_rect_t rect = tool->element_rects[idx - 1];
		if((x >= rect.x0) && (x < rect.x1) && (y >= rect.y0) && (y < rect.y1) && WidgetToolIsShown(tool, idx - 1))
		{
			return idx - 1;
		}
	}
	return WIDGET_ELEMENTS_MAX;
}

/* A corner square of the element picked under the mouse, WidgetToolDrag_None if none. */
internal_f u32
WidgetToolHandleAt(widget_tool_t *tool, f32 x, f32 y)
{
	if(tool->selected >= tool->widget.element_count)
	{
		return WidgetToolDrag_None;
	}
	ui_rect_t rect = tool->element_rects[tool->selected];
	f32 half = WIDGET_TOOL_HANDLE * 0.5f + 2.0f; // a little more than it shows: easier to grab
	f32 corners[4][2] = { { rect.x0, rect.y0 }, { rect.x1, rect.y0 }, { rect.x0, rect.y1 }, { rect.x1, rect.y1 } };
	u32 drags[4] = { WidgetToolDrag_TopLeft, WidgetToolDrag_TopRight, WidgetToolDrag_BottomLeft, WidgetToolDrag_BottomRight };
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		if((F32Abs(x - corners[idx][0]) <= half) && (F32Abs(y - corners[idx][1]) <= half))
		{
			return drags[idx];
		}
	}
	return WidgetToolDrag_None;
}

/* The outline of rect, thickness pixels wide, inside it. */
internal_f void
WidgetToolDrawFrame(ui_draw_list_t *draw, ui_rect_t rect, f32 thickness, ui_color_t color)
{
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y0, rect.x1, rect.y0 + thickness }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y1 - thickness, rect.x1, rect.y1 }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y0 + thickness, rect.x0 + thickness, rect.y1 - thickness }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x1 - thickness, rect.y0 + thickness, rect.x1, rect.y1 - thickness }, color);
}

/* Over the widget: its area, the element picked with its corners, and where it is pinned. */
internal_f void
WidgetToolDrawCanvas(ui_draw_list_t *draw, ui_box_t *box)
{
	widget_tool_t *tool = g_widget_tool_drawn;
	ui_rect_t area = tool->area_rect;
	WidgetToolDrawFrame(draw, area, 1.0f, WIDGET_TOOL_AREA);
	if(tool->selected >= tool->widget.element_count)
	{
		return;
	}
	ui_rect_t rect = tool->element_rects[tool->selected];
	WidgetToolDrawFrame(draw, ui_rect_t{ rect.x0 - 1.0f, rect.y0 - 1.0f, rect.x1 + 1.0f, rect.y1 + 1.0f }, 2.0f, WIDGET_TOOL_PICKED);
	f32 half = WIDGET_TOOL_HANDLE * 0.5f;
	f32 corners[4][2] = { { rect.x0, rect.y0 }, { rect.x1, rect.y0 }, { rect.x0, rect.y1 }, { rect.x1, rect.y1 } };
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		UIDrawRect(draw, ui_rect_t{ corners[idx][0] - half, corners[idx][1] - half, corners[idx][0] + half, corners[idx][1] + half },
		           WIDGET_TOOL_PICKED);
	}

	// Where it is pinned in its parent: a small cross at each anchor point.
	widget_element_t *element = &tool->widget.elements[tool->selected];
	u32 parent = tool->widget.parent_of[tool->selected];
	ui_rect_t parent_rect = (parent == WIDGET_NO_PARENT) ? area : tool->element_rects[parent];
	f32 points[2][2] =
	{
		{ parent_rect.x0 + (parent_rect.x1 - parent_rect.x0) * element->anchors.min_x, parent_rect.y0 + (parent_rect.y1 - parent_rect.y0) * element->anchors.min_y },
		{ parent_rect.x0 + (parent_rect.x1 - parent_rect.x0) * element->anchors.max_x, parent_rect.y0 + (parent_rect.y1 - parent_rect.y0) * element->anchors.max_y },
	};
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		f32 x = F32Floor(points[idx][0]);
		f32 y = F32Floor(points[idx][1]);
		UIDrawRect(draw, ui_rect_t{ x - 6.0f, y, x + 7.0f, y + 1.0f }, WIDGET_TOOL_AREA);
		UIDrawRect(draw, ui_rect_t{ x, y - 6.0f, x + 1.0f, y + 7.0f }, WIDGET_TOOL_AREA);
	}
}

/* Snapped design pixels: whole ones, or steps of WIDGET_TOOL_SNAP with Ctrl. */
internal_f f32
WidgetToolSnap(f32 value, b32 b_snap)
{
	f32 step = b_snap ? WIDGET_TOOL_SNAP : 1.0f;
	return F32Floor(value / step + 0.5f) * step;
}

internal_f void
WidgetToolBuildCanvas(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, font_t *mono_font)
{
	ui_rect_t canvas = tool->canvas_rect;
	f32 canvas_width = canvas.x1 - canvas.x0;
	f32 canvas_height = canvas.y1 - canvas.y0;
	f32 width = (tool->widget.width > 1.0f) ? tool->widget.width : 1.0f;
	f32 height = (tool->widget.height > 1.0f) ? tool->widget.height : 1.0f;
	// The biggest whole scale that fits (at least 1): what the game would show, pixel art as sharp.
	f32 fit = (canvas_width / width < canvas_height / height) ? (canvas_width / width) : (canvas_height / height);
	tool->scale = (fit >= 1.0f) ? F32Floor(fit) : 1.0f;
	f32 x0 = F32Floor(canvas.x0 + (canvas_width - width * tool->scale) * 0.5f);
	f32 y0 = F32Floor(canvas.y0 + (canvas_height - height * tool->scale) * 0.5f);
	tool->area_rect = { x0, y0, x0 + width * tool->scale, y0 + height * tool->scale };

	ui_box_t *back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_Clip, (char*)"###canvas_back", canvas);
	back->background_color = UI_COLOR(22, 22, 27, 255);
	UIPushParent(ui, back);
	ui_rect_t area = tool->area_rect;
	ui_box_t *area_back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, (char*)"",
	                                   ui_rect_t{ area.x0 - canvas.x0, area.y0 - canvas.y0, area.x1 - canvas.x0, area.y1 - canvas.y0 });
	area_back->background_color = WIDGET_TOOL_AREA_BACK;
	UIPopParent(ui);

	if(!NameIsNone(tool->file))
	{
		// The widget as the game draws it (its font: the engine's), without the mouse: the mouse is the tool's.
		u32 textures[WIDGET_ELEMENTS_MAX] = {};
		for(u32 idx = 0;
			idx < tool->widget.element_count;
			++idx)
		{
			textures[idx] = WidgetToolTexture(tool, tool->widget.elements[idx].texture);
		}
		UIPushFont(ui, mono_font);
		if(tool->error[0])
		{
			WidgetAssetLayout(&tool->widget, tool->area_rect, tool->scale, tool->element_rects); // not drawn: something is wrong
		}
		else
		{
			WidgetAssetBuild(ui, &tool->widget, textures, tool->area_rect, tool->scale, 0, UIBoxFlag_NoMouse, tool->element_rects);
		}
		UIPopFont(ui);
	}

	// On top of it: what takes the mouse, and draws the element picked.
	ui_box_t *over = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_Clip, (char*)"###canvas", canvas);
	over->custom_draw = WidgetToolDrawCanvas;
	ui_signal_t signal = UISignalFromBox(ui, over);
	f32 mouse_x = input->mouse_x;
	f32 mouse_y = input->mouse_y;
	if(signal.b_pressed && !NameIsNone(tool->file))
	{
		tool->drag = WidgetToolHandleAt(tool, mouse_x, mouse_y);
		if(tool->drag == WidgetToolDrag_None)
		{
			tool->selected = WidgetToolElementAt(tool, mouse_x, mouse_y);
			tool->drag = (tool->selected < tool->widget.element_count) ? WidgetToolDrag_Move : WidgetToolDrag_None;
		}
		if(tool->drag != WidgetToolDrag_None)
		{
			tool->drag_start = tool->widget.elements[tool->selected].offsets;
			tool->drag_mouse_x = mouse_x;
			tool->drag_mouse_y = mouse_y;
		}
	}
	widget_element_t *element = WidgetToolSelected(tool);
	if(element && (tool->drag != WidgetToolDrag_None) && signal.b_dragging)
	{
		b32 b_snap = input->b_ctrl;
		f32 dx = (mouse_x - tool->drag_mouse_x) / tool->scale;
		f32 dy = (mouse_y - tool->drag_mouse_y) / tool->scale;
		widget_offsets_t start = tool->drag_start;
		widget_offsets_t *offsets = &element->offsets;
		b32 b_left = (tool->drag == WidgetToolDrag_Move) || (tool->drag == WidgetToolDrag_TopLeft) || (tool->drag == WidgetToolDrag_BottomLeft);
		b32 b_right = (tool->drag == WidgetToolDrag_Move) || (tool->drag == WidgetToolDrag_TopRight) || (tool->drag == WidgetToolDrag_BottomRight);
		b32 b_top = (tool->drag == WidgetToolDrag_Move) || (tool->drag == WidgetToolDrag_TopLeft) || (tool->drag == WidgetToolDrag_TopRight);
		b32 b_bottom = (tool->drag == WidgetToolDrag_Move) || (tool->drag == WidgetToolDrag_BottomLeft) || (tool->drag == WidgetToolDrag_BottomRight);
		if(tool->drag == WidgetToolDrag_Move)
		{
			// The whole of it by the same: its size stays.
			f32 move_x = WidgetToolSnap(start.x0 + dx, b_snap) - start.x0;
			f32 move_y = WidgetToolSnap(start.y0 + dy, b_snap) - start.y0;
			offsets->x0 = start.x0 + move_x;
			offsets->x1 = start.x1 + move_x;
			offsets->y0 = start.y0 + move_y;
			offsets->y1 = start.y1 + move_y;
		}
		else
		{
			if(b_left)
			{
				offsets->x0 = WidgetToolSnap(start.x0 + dx, b_snap);
			}
			if(b_right)
			{
				offsets->x1 = WidgetToolSnap(start.x1 + dx, b_snap);
			}
			if(b_top)
			{
				offsets->y0 = WidgetToolSnap(start.y0 + dy, b_snap);
			}
			if(b_bottom)
			{
				offsets->y1 = WidgetToolSnap(start.y1 + dy, b_snap);
			}
		}
	}
	if(!signal.b_dragging)
	{
		tool->drag = WidgetToolDrag_None;
	}
}

/////////////////////
//// The panels

internal_f b32
WidgetToolButton(ui_state_t *ui, char *text, b32 b_enabled)
{
	ui_signal_t signal = UIButton(ui, text);
	if(!b_enabled)
	{
		signal.box->text_color = ui->theme.text_weak;
	}
	return signal.b_clicked && b_enabled;
}

internal_f void
WidgetToolBuildFilePanel(widget_tool_t *tool, ui_state_t *ui, f32 width)
{
	ui_rect_t rect = { WIDGET_TOOL_MARGIN, WIDGET_TOOL_MARGIN, width - WIDGET_TOOL_MARGIN, WIDGET_TOOL_MARGIN };
	UIPanelBegin(ui, "Widget", rect);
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
			if(asset->type != AssetType_Widget)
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
	if(WidgetToolButton(ui, "Save (Ctrl+S)", WidgetToolIsDirty(tool)))
	{
		WidgetToolSave(tool);
	}
	if(WidgetToolButton(ui, "Undo", tool->history_position > 0))
	{
		WidgetToolUndo(tool);
	}
	if(WidgetToolButton(ui, "Redo", tool->history_position + 1 < tool->history_count))
	{
		WidgetToolRedo(tool);
	}
	UISpacer(ui, 16.0f);
	if(UITextField(ui, "New one, called###new_name", tool->new_name, cstr_size(tool->new_name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(tool->new_name, sizeof(tool->new_name), "%.*s", (int)length, text);
	}
	UISpacer(ui, 4.0f);
	if(WidgetToolButton(ui, "Create", tool->new_name[0] != 0))
	{
		WidgetToolNew(tool);
	}
	UISpacer(ui, 12.0f);
	if(tool->error[0])
	{
		ui_box_t *error = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, error, tool->error, cstr_size(tool->error));
		error->text_color = WIDGET_TOOL_RED;
	}
	else if(WidgetToolIsDirty(tool))
	{
		UILabel(ui, "Not saved");
	}
	UIRowEnd(ui);
	UIPanelEnd(ui);

	if(!NameIsNone(open) && (!NameEquals(open, tool->file)) && WidgetToolMayDiscard(tool))
	{
		WidgetToolOpen(tool, open);
	}
}

/** Its elements as a tree, each one under its parent: a click picks one. */
internal_f void
WidgetToolBuildTree(widget_tool_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Elements", rect);
	UIRowBegin(ui, "");
	char *add_text = "Add...";
	u32 add_type = WidgetElement_Num;
	if(UIDropdownBegin(ui, "###add", add_text, cstr_size(add_text)))
	{
		for(u32 type = 0;
			type < WidgetElement_Num;
			++type)
		{
			if(UIDropdownItem(ui, k_widget_tool_types[type].name, false))
			{
				add_type = type;
			}
		}
		UIDropdownEnd(ui);
	}
	UIRowEnd(ui);
	UIRowBegin(ui, "");
	b32 b_picked = (tool->selected < tool->widget.element_count);
	b32 b_duplicate = WidgetToolButton(ui, "Duplicate", b_picked);
	b32 b_delete = WidgetToolButton(ui, "Delete", b_picked);
	b32 b_up = WidgetToolButton(ui, "Up", b_picked);
	b32 b_down = WidgetToolButton(ui, "Down", b_picked);
	UIRowEnd(ui);
	UISeparator(ui);

	for(u32 idx = 0;
		idx < tool->widget.element_count;
		++idx)
	{
		widget_element_t *element = &tool->widget.elements[idx];
		u32 depth = 0;
		for(u32 at = tool->widget.parent_of[idx];
			(at != WIDGET_NO_PARENT) && (depth < 16);
			at = tool->widget.parent_of[at])
		{
			++depth;
		}
		char indent[64] = {};
		for(u32 space = 0;
			space < depth * 3;
			++space)
		{
			indent[space] = ' ';
		}
		char row[WIDGET_TOOL_NAME_MAX + 128];
		text_format(row, sizeof(row), (char*)"%s%s  (%s)###element_%u", indent,
		            !NameIsNone(element->name) ? NameText(element->name) : (char*)"(no name)", k_widget_tool_types[element->type % WidgetElement_Num].name,
		            idx);
		ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects, row);
		box->text_color = (idx == tool->selected) ? ui->theme.accent : (element->b_visible ? ui->theme.text : ui->theme.text_weak);
		if(UISignalFromBox(ui, box).b_clicked)
		{
			tool->selected = idx;
		}
	}
	UIPanelEnd(ui);

	if(add_type != WidgetElement_Num)
	{
		WidgetToolAddElement(tool, add_type);
	}
	if(b_duplicate)
	{
		WidgetToolDuplicateElement(tool, tool->selected);
	}
	if(b_delete)
	{
		WidgetToolDeleteElement(tool, tool->selected);
	}
	if(b_up)
	{
		WidgetToolMoveElement(tool, tool->selected, true);
	}
	if(b_down)
	{
		WidgetToolMoveElement(tool, tool->selected, false);
	}
}

/* A colour: a swatch that opens the picker, and its opacity. True if it changed. */
internal_f b32
WidgetToolColor(ui_state_t *ui, char *name, char *key, color_t *color, font_t *mono_font)
{
	b32 b_changed = false;
	UIRowBegin(ui, "");
	EditorDrawText(ui, name, cstr_size(name));
	UISpacer(ui, 4.0f);
	if(UIColorButton(ui, key, &color->r)) // r, g, b in a row: what UIColorButton takes
	{
		b_changed = true;
	}
	UIRowEnd(ui);
	f32 alpha = color->a;
	UIPushFont(ui, mono_font);
	char alpha_key[48];
	text_format(alpha_key, sizeof(alpha_key), (char*)"opacity###%s_a", name);
	UIDragNumber(ui, alpha_key, &alpha, 0.005f, 0.1f);
	UIPopFont(ui);
	alpha = (alpha < 0.0f) ? 0.0f : ((alpha > 1.0f) ? 1.0f : alpha);
	if(alpha != color->a)
	{
		color->a = alpha;
		b_changed = true;
	}
	return b_changed;
}

/* A string typed into a field: interned on Enter, 0 if empty (when b_empty_is_none). */
internal_f void
WidgetToolTextField(widget_tool_t *tool, ui_state_t *ui, char *label, name_t *slot)
{
	char *text = NameText(*slot);
	if(UITextField(ui, label, text, cstr_size(text)).b_committed)
	{
		u32 length = 0;
		char *typed = UIEditText(ui, &length);
		char copy[WIDGET_TEXT_MAX];
		length = (length < WIDGET_TEXT_MAX) ? length : (WIDGET_TEXT_MAX - 1);
		text_format(copy, sizeof(copy), (char*)"%.*s", (int)length, typed);
		*slot = (length > 0) ? NameFromText(tool->string_table, copy) : NAME_NONE;
	}
}

/** The widget's size, and the values of the element picked. */
internal_f void
WidgetToolBuildProperties(widget_tool_t *tool, ui_state_t *ui, ui_rect_t rect, font_t *mono_font)
{
	UIPanelBegin(ui, "Properties", rect);
	if(NameIsNone(tool->file))
	{
		UILabel(ui, "No widget open");
		UIPanelEnd(ui);
		return;
	}
	UILabel(ui, "Widget, in design pixels (the tool's preview)");
	UIPushFont(ui, mono_font);
	UIDragNumber(ui, "width###widget_width", &tool->widget.width, 1.0f, 8.0f);
	UIDragNumber(ui, "height###widget_height", &tool->widget.height, 1.0f, 8.0f);
	UIPopFont(ui);
	tool->widget.width = (tool->widget.width > 16.0f) ? tool->widget.width : 16.0f;
	tool->widget.height = (tool->widget.height > 16.0f) ? tool->widget.height : 16.0f;
	UISeparator(ui);

	u32 picked = tool->selected;
	widget_element_t *element = WidgetToolSelected(tool);
	if(!element)
	{
		UILabel(ui, "Pick an element (canvas or list)");
		UIPanelEnd(ui);
		return;
	}
	// Keyed by the element: another one picked starts every field again.
	char column_key[32];
	text_format(column_key, sizeof(column_key), (char*)"###element_values_%u", picked);
	UIColumnBegin(ui, column_key);

	char *name = NameText(element->name);
	if(UITextField(ui, "name###name", name, cstr_size(name)).b_committed)
	{
		u32 length = 0;
		char *typed = UIEditText(ui, &length);
		WidgetToolRename(tool, picked, typed, length);
	}
	EditorDrawEnumDropdown(ui, (char*)"type", SerializerFindType(MetaType_enum_widget_element_type), (u32*)&element->type);

	// In which one: the widget's area or an element that is not this one nor in it.
	u32 end = WidgetAssetSubtreeEnd(&tool->widget, picked);
	u32 parent = tool->widget.parent_of[picked];
	char *parent_text = (parent == WIDGET_NO_PARENT) ? (char*)"(the widget)" : NameText(tool->widget.elements[parent].name);
	u32 new_parent = WIDGET_ELEMENTS_MAX + 1;
	if(UIDropdownBegin(ui, "parent###parent", parent_text, cstr_size(parent_text)))
	{
		if(UIDropdownItem(ui, "(the widget)###parent_none", parent == WIDGET_NO_PARENT))
		{
			new_parent = WIDGET_ELEMENTS_MAX;
		}
		for(u32 idx = 0;
			idx < tool->widget.element_count;
			++idx)
		{
			if((idx >= picked) && (idx < end))
			{
				continue;
			}
			char item[WIDGET_TOOL_NAME_MAX + 24];
			text_format(item, sizeof(item), (char*)"%s###parent_%u", NameText(tool->widget.elements[idx].name), idx);
			if(UIDropdownItem(ui, item, idx == parent))
			{
				new_parent = idx;
			}
		}
		UIDropdownEnd(ui);
	}

	// Pinned: a preset (it stays where it is), or the numbers.
	char *preset_text = "Custom";
	for(u32 idx = 0;
		idx < ArrayCount(k_widget_tool_anchor_presets);
		++idx)
	{
		if(bytes_compare((void*)&k_widget_tool_anchor_presets[idx].anchors, &element->anchors, sizeof(widget_anchors_t)))
		{
			preset_text = k_widget_tool_anchor_presets[idx].name;
		}
	}
	u32 preset = WidgetToolAnchors_Num;
	if(UIDropdownBegin(ui, "anchors###anchor_preset", preset_text, cstr_size(preset_text)))
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_widget_tool_anchor_presets);
			++idx)
		{
			if(UIDropdownItem(ui, k_widget_tool_anchor_presets[idx].name, false))
			{
				preset = idx;
			}
		}
		UIDropdownEnd(ui);
	}
	UIPushFont(ui, mono_font);
	UIDragNumber(ui, "min x###min_x", &element->anchors.min_x, 0.005f, 0.25f);
	UIDragNumber(ui, "min y###min_y", &element->anchors.min_y, 0.005f, 0.25f);
	UIDragNumber(ui, "max x###max_x", &element->anchors.max_x, 0.005f, 0.25f);
	UIDragNumber(ui, "max y###max_y", &element->anchors.max_y, 0.005f, 0.25f);
	UIDragNumber(ui, "left###x0", &element->offsets.x0, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "top###y0", &element->offsets.y0, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "right###x1", &element->offsets.x1, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "bottom###y1", &element->offsets.y1, 0.5f, WIDGET_TOOL_SNAP);
	UIPopFont(ui);

	WidgetToolColor(ui, (char*)"color", (char*)"###color", &element->color, mono_font);
	if(element->type == WidgetElement_ProgressBar)
	{
		WidgetToolColor(ui, (char*)"back", (char*)"###back_color", &element->back_color, mono_font);
		UIPushFont(ui, mono_font);
		UIDragNumber(ui, "value###value", &element->value, 0.005f, 0.1f);
		UIPopFont(ui);
		element->value = (element->value < 0.0f) ? 0.0f : ((element->value > 1.0f) ? 1.0f : element->value);
	}
	if((element->type == WidgetElement_Image) || (element->type == WidgetElement_Button))
	{
		editor_property_context_t context = {};
		context.string_table = tool->string_table;
		context.asset_registry = tool->asset_registry;
		EditorDrawAssetDropdown(ui, (char*)"texture", AssetType_Texture, &context, &element->texture);
	}
	if((element->type == WidgetElement_Label) || (element->type == WidgetElement_Button))
	{
		WidgetToolTextField(tool, ui, (char*)"text###text", &element->text);
		UIPushFont(ui, mono_font);
		EditorDragInteger(ui, (char*)"text scale###text_scale", EditorFindIntegerType(MetaType_u32), &element->text_scale);
		UIPopFont(ui);
		element->text_scale = (element->text_scale > 0) ? element->text_scale : 1;
	}
	if(element->type == WidgetElement_Label)
	{
		b32 b_center = element->b_center_text;
		if(UICheckbox(ui, "centred", &b_center).b_clicked)
		{
			element->b_center_text = (b_center != 0);
		}
	}
	b32 b_visible = element->b_visible;
	if(UICheckbox(ui, "visible", &b_visible).b_clicked)
	{
		element->b_visible = (b_visible != 0);
	}
	UIColumnEnd(ui);
	UIPanelEnd(ui);

	if(new_parent <= WIDGET_ELEMENTS_MAX)
	{
		WidgetToolSetParent(tool, picked, new_parent);
	}
	if(preset < WidgetToolAnchors_Num)
	{
		WidgetToolSetAnchors(tool, picked, k_widget_tool_anchor_presets[preset].anchors);
	}
}

internal_f void
WidgetToolUpdateKeys(widget_tool_t *tool, ui_state_t *ui)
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
			WidgetToolSave(tool);
		}
		if(IsKeyJustPressed(InputKey_Z) && !b_shift)
		{
			WidgetToolUndo(tool);
		}
		if(IsKeyJustPressed(InputKey_Y) || (IsKeyJustPressed(InputKey_Z) && b_shift))
		{
			WidgetToolRedo(tool);
		}
		if(IsKeyJustPressed(InputKey_D))
		{
			WidgetToolDuplicateElement(tool, tool->selected);
		}
		return;
	}
	if(IsKeyJustPressed(InputKey_Backspace))
	{
		WidgetToolDeleteElement(tool, tool->selected);
	}
	widget_element_t *element = WidgetToolSelected(tool);
	if(!element)
	{
		return;
	}
	// The arrows move it a design pixel (Shift: a step).
	f32 step = IsKeyPressed(InputKey_Shift) ? WIDGET_TOOL_SNAP : 1.0f;
	f32 move_x = (IsKeyJustPressed(InputKey_Right) ? step : 0.0f) - (IsKeyJustPressed(InputKey_Left) ? step : 0.0f);
	f32 move_y = (IsKeyJustPressed(InputKey_Down) ? step : 0.0f) - (IsKeyJustPressed(InputKey_Up) ? step : 0.0f);
	element->offsets.x0 += move_x;
	element->offsets.x1 += move_x;
	element->offsets.y0 += move_y;
	element->offsets.y1 += move_y;
}

global_f void
WidgetToolUpdate(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font, f32 dt)
{
	TRACE(WidgetToolUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_widget_tool_drawn = tool;
	tool->font = font;

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	f32 margin = WIDGET_TOOL_MARGIN;
	f32 bottom = input->window_height - margin;
	f32 left = margin + WIDGET_TOOL_TREE_WIDTH;
	f32 right = input->window_width - margin - WIDGET_TOOL_PROPERTIES_WIDTH;
	tool->canvas_rect = { left + margin, WIDGET_TOOL_TOP, right - margin, bottom };
	ui_rect_t tree = { margin, WIDGET_TOOL_TOP, left, bottom };
	ui_rect_t properties = { right, WIDGET_TOOL_TOP, right + WIDGET_TOOL_PROPERTIES_WIDTH, bottom };

	WidgetToolUpdateKeys(tool, ui);

	// Nothing of the (empty) level behind.
	ui_box_t *background = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	background->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	background->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	background->background_color = UI_COLOR(17, 17, 21, 255);

	WidgetToolBuildCanvas(tool, ui, input, mono_font);
	WidgetToolBuildFilePanel(tool, ui, input->window_width);
	WidgetToolBuildTree(tool, ui, tree);
	WidgetToolBuildProperties(tool, ui, properties, mono_font);
	WidgetToolCheck(tool); // after everything that changes it

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, tool->canvas_rect.x0, tool->canvas_rect.x1, bottom - margin);

	if(ui->active_key == 0)
	{
		WidgetToolRecord(tool); // a whole drag is a single change
	}
}

/////////////////////
//// As a tool

global widget_tool_t g_widget_tool;

global_f void
WidgetToolStart(engine_t *engine, memory_manager_t *memory)
{
	// The assets' subsystems a tool also has (b_tools): empty until scanned.
	EngineScanAssets(engine);

	widget_tool_t *tool = &g_widget_tool;
	WidgetToolInit(tool, MemoryManagerRequest(memory, WidgetToolSandbox_History), SUBSYSTEM(&engine->shared_data, AssetRegistry),
	               SUBSYSTEM(&engine->shared_data, AssetManager), SUBSYSTEM(&engine->shared_data, StringTable), &g_memory.transient);
	if(CommandLineHas("asset"))
	{
		WidgetToolOpen(tool, NameFromText(tool->string_table, CommandLineGet("asset")));
		return;
	}
	asset_registry_t *asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		if(asset_registry->assets[idx].type == AssetType_Widget)
		{
			WidgetToolOpen(tool, asset_registry->assets[idx].path);
			return;
		}
	}
}

global_f void
WidgetToolRun(editor_tool_frame_t *frame)
{
	WidgetToolUpdate(&g_widget_tool, frame->ui, frame->input, frame->draw, frame->font, frame->mono_font, frame->dt);
}

global_f b32
WidgetToolCanClose()
{
	return WidgetToolMayClose(&g_widget_tool);
}

#endif // WITH_EDITOR
