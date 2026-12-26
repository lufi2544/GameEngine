/* date = December 20th 2026 */

#if WITH_EDITOR

#define WIDGET_TOOL_PICKED    UI_COLOR_ACCENT  // the one picked: the colour of the editor's selection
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
	{ WidgetElement_Widget,      "widget", { 0.0f, 0.0f, 160.0f, 90.0f } },
};
static_assert((ArrayCount(k_widget_tool_types)) == WidgetElement_Num, "A row per element type, in enum order");

// How a new button is, until it has a picture (WidgetToolSetTexture).
static const color_t k_widget_tool_button_color = { 0.25f, 0.25f, 0.4f, 1.0f };
#define WIDGET_TOOL_BUTTON_TEXT ((char*)"Button")
#define WIDGET_TOOL_NEW_STEP    8.0f // design pixels a new element is moved, to not be exactly over another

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
	else if(!WidgetAssetCheckTimelines(&tool->widget, tool->error, &bad))
	{
		char reason[SERIALIZER_ERROR_MAX];
		bytes_copy(reason, tool->error, sizeof(reason));
		name_t name = (bad < WIDGET_TIMELINES_MAX) ? tool->widget.timelines[bad].name : tool->widget.tracks[bad - WIDGET_TIMELINES_MAX].timeline;
		text_format(tool->error, sizeof(tool->error), "%s: %s", !NameIsNone(name) ? NameText(name) : (char*)"(no name)", reason);
	}
	if(tool->selected >= tool->widget.element_count)
	{
		tool->selected = WIDGET_ELEMENTS_MAX;
	}
	WidgetTimelinePanelCheck(tool);
}

/////////////////////
//// Undo

/** The widget as it is now, if it changed. */
internal_f void
WidgetToolRecord(widget_tool_t *tool)
{
	if(!NameIsNone(tool->file) && !WidgetAssetEqual(&tool->widget, (widget_asset_t*)EditorCopiesCurrent(&tool->history)))
	{
		EditorCopiesPush(&tool->history, &tool->widget);
	}
}

global_f b32
WidgetToolIsDirty(widget_tool_t *tool)
{
	return !NameIsNone(tool->file) && ((tool->history.saved != (s32)tool->history.position) || !WidgetAssetEqual(&tool->widget, (widget_asset_t*)EditorCopiesCurrent(&tool->history)));
}

/** The change before (step -1) or after (1) is back, if there is one. */
internal_f void
WidgetToolStep(widget_tool_t *tool, s32 step)
{
	WidgetToolRecord(tool);
	if(NameIsNone(tool->file) || !EditorCopiesCanStep(&tool->history, step))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Log, (step < 0) ? (char*)"Nothing to undo" : (char*)"Nothing to redo");
		return;
	}
	tool->history.position += step;
	tool->widget = *(widget_asset_t*)EditorCopiesCurrent(&tool->history);
	tool->drag = WidgetToolDrag_None;
	WidgetToolCheck(tool);
}

global_f void
WidgetToolUndo(widget_tool_t *tool)
{
	WidgetToolStep(tool, -1);
}

global_f void
WidgetToolRedo(widget_tool_t *tool)
{
	WidgetToolStep(tool, 1);
}

/////////////////////
//// Files

global_f void
WidgetToolInit(widget_tool_t *tool, arena_t *memory, engine_shared_data_t *shared_data)
{
	*tool = {};
	EditorCopiesInit(&tool->history, memory, sizeof(widget_asset_t), WIDGET_TOOL_UNDO_MAX);
	tool->asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	tool->asset_manager = SUBSYSTEM(shared_data, AssetManager);
	tool->shared_data = shared_data;
	tool->string_table = SUBSYSTEM(shared_data, StringTable);
	tool->selected = WIDGET_ELEMENTS_MAX;
	tool->scale = 1.0f;
	WidgetTimelinePanelReset(tool);
}

global_f b32
WidgetToolOpen(widget_tool_t *tool, name_t file)
{
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *loaded = push_struct(temp_arena, widget_asset_t);
	char *name = EditorFileName(NameText(file));
	if(!WidgetAssetLoad(tool->shared_data, NameText(file), loaded, error, &warning_count))
	{
		LOG(LogWidget, Error, "%s could not be opened: %s", NameText(file), error);
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	WidgetAssetSortTree(loaded);
	tool->widget = *loaded;
	tool->file = file;
	tool->b_unknown_keys = (warning_count > 0);
	tool->rename_count = 0;
	tool->selected = (tool->widget.element_count > 0) ? 0 : WIDGET_ELEMENTS_MAX;
	EditorCopiesStart(&tool->history, &tool->widget);
	tool->drag = WidgetToolDrag_None;
	WidgetTimelinePanelReset(tool);
	WidgetToolCheck(tool);
	if(tool->b_unknown_keys)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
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
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	if(tool->error[0])
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT saved: %s", tool->error);
		return false;
	}
	char *name = EditorFileName(NameText(tool->file));
	if(!WidgetAssetSave(NameText(tool->file), &tool->widget))
	{
		LOG(LogWidget, Error, "Could NOT write %s", NameText(tool->file));
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	tool->history.saved = (s32)tool->history.position;
	LOG(LogWidget, Log, "Saved %s", NameText(tool->file));
	u32 told = BlueprintEditorRenameElements(tool->shared_data, tool->asset_registry, tool->file, &tool->widget, tool->renames, tool->rename_count);
	tool->rename_count = 0;
	EditorNoticeSay(&tool->notice, LogVerbosity_Log, "Saved %s%s", name, (char*)(told ? ", and the new names in its blueprint" : ""));
	return true;
}

global_f b32
WidgetToolAddBlueprint(widget_tool_t *tool)
{
	if(NameIsNone(tool->file))
	{
		return false;
	}
	// By its side, called like it.
	char *file = NameText(tool->file);
	char *file_name = EditorFileName(file);
	char folder[PLATFORM_MAX_PATH];
	char shown[PLATFORM_MAX_PATH];
	char name[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];
	text_format(folder, sizeof(folder), "%.*s", (s32)(file_name - file), file);
	if(folder[0] == 0)
	{
		text_format(folder, sizeof(folder), "./"); // a file without a folder is in the working one
	}
	EditorAssetShownName(file_name, shown, sizeof(shown));
	text_format(name, sizeof(name), "%s_blueprint", shown);
	char *reason = (char*)"it could not be written";
	if(!AssetFileNewPath(path, folder, name, &reason) || !BlueprintEditorWriteNew(tool->string_table, path, (char*)"OnWidgetAppear"))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "Blueprint NOT made: %s", reason);
		return false;
	}
	tool->widget.blueprint.path = NameFromText(tool->string_table, path);
	if(tool->asset_registry)
	{
		AssetRegistryScan(tool->asset_registry, AssetsDir(), tool->shared_data);
	}
	tool->open_asset.path = tool->widget.blueprint.path;
	WidgetToolSave(tool); // its blueprint reads the widget's file: its buttons, elements and timelines. If it can not be, it says why
	return true;
}

global_f b32
WidgetToolOpenButtonEvent(widget_tool_t *tool, u32 element)
{
	if((element >= tool->widget.element_count) || (tool->widget.elements[element].type != WidgetElement_Button))
	{
		return false;
	}
	if(NameIsNone(tool->widget.blueprint.path))
	{
		if(!WidgetToolAddBlueprint(tool))
		{
			return false;
		}
	}
	else if(WidgetToolIsDirty(tool))
	{
		WidgetToolSave(tool); // the blueprint finds the button in the file
	}
	tool->open_asset.path = tool->widget.blueprint.path;
	tool->open_asset.button = tool->widget.elements[element].name;
	return true;
}

global_f b32
WidgetToolWriteNew(string_table_t *string_table, char *path)
{
	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *widget = push_struct_zeroed(temp_arena, widget_asset_t);
	widget->width = WIDGET_UI_DESIGN_WIDTH; // the screen: it is seen in the tool where it will be in the game
	widget->height = WIDGET_UI_DESIGN_HEIGHT;
	widget->elements[0] = WidgetElementDefault();
	widget->elements[0].name = NameFromText(string_table, (char*)"panel");
	widget->elements[0].offsets = k_widget_tool_types[WidgetElement_Panel].offsets;
	widget->elements[0].color = { 0.1f, 0.12f, 0.2f, 0.9f };
	widget->element_count = 1;
	return WidgetAssetSave(path, widget);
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

/* Moved in steps until it is not exactly over a brother: all of them are seen. */
internal_f void
WidgetToolFindFreePlace(widget_tool_t *tool, widget_element_t *element)
{
	b32 b_free = false;
	while(!b_free)
	{
		b_free = true;
		for(u32 idx = 0;
			idx < tool->widget.element_count;
			++idx)
		{
			widget_element_t *it = &tool->widget.elements[idx];
			if(NameEquals(it->parent, element->parent) && (it->anchors.min_x == element->anchors.min_x) && (it->anchors.min_y == element->anchors.min_y) &&
			   (it->offsets.x0 == element->offsets.x0) && (it->offsets.y0 == element->offsets.y0))
			{
				element->offsets.x0 += WIDGET_TOOL_NEW_STEP;
				element->offsets.x1 += WIDGET_TOOL_NEW_STEP;
				element->offsets.y0 += WIDGET_TOOL_NEW_STEP;
				element->offsets.y1 += WIDGET_TOOL_NEW_STEP;
				b_free = false;
			}
		}
	}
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
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT added: a widget has %u elements at most", WIDGET_ELEMENTS_MAX);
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
		element.color = k_widget_tool_button_color;
		element.text = NameFromText(tool->string_table, WIDGET_TOOL_BUTTON_TEXT);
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

	// In the panel picked, or by the side of any other thing: after it and all that is in it.
	u32 at = tool->widget.element_count;
	widget_element_t *picked = WidgetToolSelected(tool);
	if(picked)
	{
		element.parent = (picked->type == WidgetElement_Panel) ? picked->name : picked->parent;
		at = WidgetAssetSubtreeEnd(&tool->widget, tool->selected);
	}
	WidgetToolFindFreePlace(tool, &element);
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
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT duplicated: a widget has %u elements at most", WIDGET_ELEMENTS_MAX);
		return WIDGET_ELEMENTS_MAX;
	}
	widget_element_t copy = tool->widget.elements[element];
	char base[WIDGET_TOOL_NAME_MAX + 8];
	text_format(base, sizeof(base), (char*)"%s_copy", !NameIsNone(copy.name) ? NameText(copy.name) : (char*)"element");
	copy.name = WidgetToolFreeName(tool, base);
	WidgetToolFindFreePlace(tool, &copy);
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
	for(u32 idx = element;
		idx < end;
		++idx)
	{
		WidgetTimelineFollowElement(tool, tool->widget.elements[idx].name, NAME_NONE); // what moved them goes too
	}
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
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "An element can not go into itself, nor into what is in it");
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
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "An element needs a name");
		return false;
	}
	u32 other = WidgetAssetFindElement(&tool->widget, name, length);
	if((other != WIDGET_ELEMENTS_MAX) && (other != element))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "Another element is called %.*s", (int)length, name);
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
	WidgetTimelineFollowElement(tool, old_name, new_name);
	WidgetToolCheck(tool);

	// For its blueprint, when it is saved. With no room, that box is said in red there.
	if((tool->rename_count < ArrayCount(tool->renames)) && !NameEquals(old_name, new_name))
	{
		tool->renames[tool->rename_count++] = { old_name, new_name };
	}
	return true;
}

/////////////////////
//// The canvas

global_f void
WidgetToolClose(widget_tool_t *tool)
{
	for(u32 idx = 0;
		idx < tool->texture_count;
		++idx)
	{
		AssetManagerRelease(tool->shared_data, AssetType_Texture, tool->textures[idx].handle);
	}
	tool->texture_count = 0;
}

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

global_f void
WidgetToolSetTexture(widget_tool_t *tool, u32 element, name_t texture)
{
	widget_element_t *it = &tool->widget.elements[element];
	b32 b_first = NameIsNone(it->texture) && !NameIsNone(texture);
	it->texture = texture;
	if(!b_first)
	{
		return;
	}

	// The first one: as the picture is. Only what is still as it was made; what somebody chose stays.
	widget_offsets_t made = k_widget_tool_types[it->type].offsets;
	name_t source = AssetRegistrySource(tool->asset_registry, texture, AssetType_Texture);
	u32 width = 0;
	u32 height = 0;
	b32 b_size_as_made = (it->offsets.x1 - it->offsets.x0 == made.x1 - made.x0) && (it->offsets.y1 - it->offsets.y0 == made.y1 - made.y0);
	b32 b_fits = !NameIsNone(source) && !ImagePNGSize(&g_memory.transient, NameText(source), &width, &height) && (width > 0) && (height > 0) &&
	             ((f32)width <= WIDGET_UI_DESIGN_WIDTH) && ((f32)height <= WIDGET_UI_DESIGN_HEIGHT);
	if(b_size_as_made && b_fits)
	{
		it->offsets.x1 = it->offsets.x0 + (f32)width;
		it->offsets.y1 = it->offsets.y0 + (f32)height;
	}
	if(it->type == WidgetElement_Button)
	{
		color_t color = k_widget_tool_button_color;
		if((it->color.r == color.r) && (it->color.g == color.g) && (it->color.b == color.b))
		{
			it->color = { 1.0f, 1.0f, 1.0f, it->color.a };
		}
		if(!NameIsNone(it->text) && cstr_compare(NameText(it->text), WIDGET_TOOL_BUTTON_TEXT))
		{
			it->text = NAME_NONE;
		}
	}
}

/* The files of the widgets inside (and of the ones inside them) are read: the ones that were not, or were saved again since. False if one of them is the one
 * being edited: it would be inside itself. */
internal_f b32
WidgetToolReadInsides(widget_tool_t *tool)
{
	widget_insides_t *insides = &tool->insides;
	u32 count = 0; // of the ones it still has: they are found in order, and the rest go
	b32 b_in_itself = false;
	for(u32 from = 0;
		from <= count;
		++from)
	{
		// From itself first, and then from each one found.
		widget_asset_t *asset = (from == 0) ? &tool->widget : &insides->items[from - 1].asset;
		for(u32 idx = 0;
			idx < asset->element_count;
			++idx)
		{
			name_t file = asset->elements[idx].widget.path;
			if((asset->elements[idx].type != WidgetElement_Widget) || NameIsNone(file))
			{
				continue;
			}
			b_in_itself = b_in_itself || NameEquals(file, tool->file);
			widget_inside_t *inside = WidgetInsidesFind(insides, file);
			u32 place = inside ? (u32)(inside - insides->items) : WIDGET_INSIDES_MAX;
			if((place < count) || (count == WIDGET_INSIDES_MAX))
			{
				continue; // found already; or no room: that one is not drawn
			}
			if(place != count)
			{
				insides->items[count] = {};
				insides->items[count].file = file;
			}
			inside = &insides->items[count++];
			insides->count = (insides->count > count) ? insides->count : count;

			// Its file, if it is another since it was read.
			u64 write_time = 0;
			PlatformFileWriteTime(NameText(file), &write_time);
			if(write_time == inside->write_time)
			{
				continue;
			}
			inside->write_time = write_time;
			char error[SERIALIZER_ERROR_MAX];
			SCRATCH_ARENA(&g_memory.transient);
			widget_asset_t *read = push_struct(temp_arena, widget_asset_t);
			if(!WidgetAssetLoad(tool->shared_data, NameText(file), read, error))
			{
				LOG(LogWidget, Warning, "%s, inside this widget, could not be read: %s", NameText(file), error);
				*read = {};
			}
			inside->asset = *read;
			for(u32 element = 0;
				element < WIDGET_ELEMENTS_MAX;
				++element)
			{
				inside->textures[element] = (element < read->element_count) ? WidgetToolTexture(tool, read->elements[element].texture) : 0;
			}
		}
	}
	insides->count = count;
	return !b_in_itself;
}

global_f b32
WidgetToolSetInside(widget_tool_t *tool, u32 element, name_t widget)
{
	widget_element_t *it = &tool->widget.elements[element];
	name_t before = it->widget.path;
	it->widget.path = widget;
	if(!WidgetToolReadInsides(tool))
	{
		it->widget.path = before;
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT put inside: %s would be inside itself", EditorFileName(NameText(tool->file)));
		return false;
	}

	// The first one: as big as it is. One for the whole screen goes with the sides of the widget. Only if the size is still as it was made.
	widget_offsets_t made = k_widget_tool_types[WidgetElement_Widget].offsets;
	widget_inside_t *inside = WidgetInsidesFind(&tool->insides, widget);
	b32 b_size_as_made = (it->offsets.x1 - it->offsets.x0 == made.x1 - made.x0) && (it->offsets.y1 - it->offsets.y0 == made.y1 - made.y0);
	if(NameIsNone(before) && inside && b_size_as_made && (inside->asset.element_count > 0))
	{
		if((inside->asset.width >= WIDGET_UI_DESIGN_WIDTH) && (inside->asset.height >= WIDGET_UI_DESIGN_HEIGHT))
		{
			it->anchors = k_widget_tool_anchor_presets[WidgetToolAnchors_Stretch].anchors;
			it->offsets = {};
		}
		else
		{
			it->offsets.x1 = it->offsets.x0 + inside->asset.width;
			it->offsets.y1 = it->offsets.y0 + inside->asset.height;
		}
	}
	return true;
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

/* Over the widget: its area, the element picked with its corners, and where it is pinned. */
internal_f void
WidgetToolDrawCanvas(ui_draw_list_t *draw, ui_box_t *box)
{
	widget_tool_t *tool = g_widget_tool_drawn;
	ui_rect_t area = tool->area_rect;
	UIDrawSetClip(draw, box->visible_rect); // the frame of one that is out of the canvas is cut too
	UIDrawFrame(draw, area, 1.0f, tool->timelines.b_seen ? WIDGET_TOOL_PICKED : WIDGET_TOOL_AREA); // it is not the widget as it is
	if(tool->selected >= tool->widget.element_count)
	{
		return;
	}
	ui_rect_t rect = tool->element_rects[tool->selected];
	UIDrawFrame(draw, ui_rect_t{ rect.x0 - 1.0f, rect.y0 - 1.0f, rect.x1 + 1.0f, rect.y1 + 1.0f }, 2.0f, WIDGET_TOOL_PICKED);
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

/* The one inside, in its own tab (a double click). */
internal_f void
WidgetToolOpenInside(widget_tool_t *tool, u32 element, b32 b_window)
{
	if((element < tool->widget.element_count) && (tool->widget.elements[element].type == WidgetElement_Widget))
	{
		tool->open_asset.path = tool->widget.elements[element].widget.path;
		tool->open_asset.b_window = b_window;
	}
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
	back->background_color = ui->theme.field_background;
	UIPushParent(ui, back);
	ui_rect_t area = tool->area_rect;
	ui_box_t *area_back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, (char*)"",
	                                   ui_rect_t{ area.x0 - canvas.x0, area.y0 - canvas.y0, area.x1 - canvas.x0, area.y1 - canvas.y0 });
	area_back->background_color = WIDGET_TOOL_AREA_BACK;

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
		// In the canvas, which cuts what is out of it: from its corner. Where they are in the window is for the mouse and the frame.
		WidgetAssetLayout(&tool->widget, area, tool->scale, tool->element_rects);
		if(!tool->error[0]) // with something wrong it is not drawn
		{
			ui_rect_t in_canvas = { area.x0 - canvas.x0, area.y0 - canvas.y0, area.x1 - canvas.x0, area.y1 - canvas.y0 };
			UIPushFont(ui, mono_font);
			widget_moment_t moment;
			WidgetAssetMomentAt(&tool->widget, tool->timelines.timeline, tool->timelines.second, &moment);
			WidgetToolReadInsides(tool);
			WidgetAssetBuild(ui, &tool->widget, textures, in_canvas, tool->scale, 0, UIBoxFlag_NoMouse, tool->timelines.b_seen ? &moment : 0, &tool->insides);
			UIPopFont(ui);
		}
	}
	UIPopParent(ui);

	// On top of it: what takes the mouse, and draws the element picked.
	ui_box_t *over = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_Clip, (char*)"###canvas", canvas);
	over->custom_draw = WidgetToolDrawCanvas;
	ui_signal_t signal = UISignalFromBox(ui, over);
	f32 mouse_x = input->mouse_x;
	f32 mouse_y = input->mouse_y;
	if(signal.b_double_clicked)
	{
		WidgetToolOpenInside(tool, tool->selected, input->b_ctrl);
	}
	if(signal.b_pressed && tool->timelines.b_seen)
	{
		// It is seen as it is at a second: back to the widget as it is, with what was pressed picked, and nothing is moved.
		WidgetTimelinePanelLetGo(tool);
		tool->selected = WidgetToolElementAt(tool, mouse_x, mouse_y);
	}
	else if(signal.b_pressed && !NameIsNone(tool->file))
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

internal_f void
WidgetToolBuildFilePanel(widget_tool_t *tool, ui_state_t *ui, f32 width)
{
	editor_file_panel_t panel = {};
	panel.title = "Widget";
	panel.margin = WIDGET_TOOL_MARGIN;
	panel.width = width;
	panel.file = tool->file;
	panel.b_dirty = WidgetToolIsDirty(tool);
	panel.history = &tool->history;
	panel.error = tool->error;
	panel.error_color = EDITOR_TOOL_RED;

	switch(EditorFilePanelBuild(ui, &panel))
	{
		case EditorFileAction_Save:
		{
			WidgetToolSave(tool);
		} break;
		case EditorFileAction_Undo:
		{
			WidgetToolUndo(tool);
		} break;
		case EditorFileAction_Redo:
		{
			WidgetToolRedo(tool);
		} break;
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
	b32 b_duplicate = EditorToolButton(ui, "Duplicate", b_picked);
	b32 b_delete = EditorToolButton(ui, "Delete", b_picked);
	b32 b_up = EditorToolButton(ui, "Up", b_picked);
	b32 b_down = EditorToolButton(ui, "Down", b_picked);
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
		ui_signal_t signal = UISignalFromBox(ui, box);
		if(signal.b_clicked)
		{
			tool->selected = idx;
		}
		if(signal.b_double_clicked)
		{
			WidgetToolOpenInside(tool, idx, ui->input.b_ctrl);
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
WidgetToolColor(ui_state_t *ui, char *name, char *key, color_t *color)
{
	b32 b_changed = false;
	UIRowBegin(ui, "");
	UIFieldLabel(ui, name);
	if(UIColorButton(ui, key, &color->r)) // r, g, b in a row: what UIColorButton takes
	{
		b_changed = true;
	}
	UIRowEnd(ui);
	f32 alpha = color->a;
	char alpha_key[48];
	text_format(alpha_key, sizeof(alpha_key), (char*)"opacity###%s_a", name);
	UIDragNumber(ui, alpha_key, &alpha, 0.005f, 0.1f);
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
WidgetToolBuildProperties(widget_tool_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Properties", rect);
	UIPushLabelWidth(ui, EDITOR_UI_LABEL_WIDTH);
	if(NameIsNone(tool->file))
	{
		UILabel(ui, "No widget open");
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	UILabel(ui, "Widget, in design pixels (the tool's preview)");
	f32 width = tool->widget.width;
	f32 height = tool->widget.height;
	UIDragNumber(ui, "width###widget_width", &width, 1.0f, 8.0f);
	UIDragNumber(ui, "height###widget_height", &height, 1.0f, 8.0f);
	// The limit is for what is typed or dragged: a widget just opened stays as its file says.
	if(width != tool->widget.width)
	{
		tool->widget.width = (width > 1.0f) ? width : 1.0f;
	}
	if(height != tool->widget.height)
	{
		tool->widget.height = (height > 1.0f) ? height : 1.0f;
	}
	// Its logic.
	editor_property_context_t context = {};
	context.string_table = tool->string_table;
	context.asset_registry = tool->asset_registry;
	context.open_asset = &tool->open_asset;
	context.shared_data = tool->shared_data;
	context.soft_asset_type = AssetType_Blueprint;
	EditorDrawEditableValue(ui, (char*)"blueprint###widget_blueprint", (char*)"blueprint", MetaType_soft_asset_t, &tool->widget.blueprint, &context);
	if(NameIsNone(tool->widget.blueprint.path) && UIButton(ui, "Add blueprint###widget_add_blueprint").b_clicked)
	{
		WidgetToolAddBlueprint(tool);
	}
	UISeparator(ui);

	u32 picked = tool->selected;
	widget_element_t *element = WidgetToolSelected(tool);
	if(!element && tool->timelines.b_picked)
	{
		WidgetTimelinePanelBuildProperties(tool, ui);
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	if(!element)
	{
		UILabel(ui, "Pick an element (canvas or list)");
		UIPopLabelWidth(ui);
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
	EditorDrawEnumDropdown(ui, (char*)"type", ReflectionFindType(MetaType_enum_widget_element_type), (u32*)&element->type);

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
	UIDragNumber(ui, "min x###min_x", &element->anchors.min_x, 0.005f, 0.25f);
	UIDragNumber(ui, "min y###min_y", &element->anchors.min_y, 0.005f, 0.25f);
	UIDragNumber(ui, "max x###max_x", &element->anchors.max_x, 0.005f, 0.25f);
	UIDragNumber(ui, "max y###max_y", &element->anchors.max_y, 0.005f, 0.25f);
	UIDragNumber(ui, "left###x0", &element->offsets.x0, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "top###y0", &element->offsets.y0, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "right###x1", &element->offsets.x1, 0.5f, WIDGET_TOOL_SNAP);
	UIDragNumber(ui, "bottom###y1", &element->offsets.y1, 0.5f, WIDGET_TOOL_SNAP);

	if(element->type == WidgetElement_Widget)
	{
		context.soft_asset_type = AssetType_Widget;
		soft_asset_t inside = element->widget;
		EditorDrawEditableValue(ui, (char*)"widget###widget_inside", (char*)"widget", MetaType_soft_asset_t, &inside, &context);
		if(!NameEquals(inside.path, element->widget.path))
		{
			WidgetToolSetInside(tool, picked, inside.path);
		}
	}
	else
	{
		element->widget = {}; // it was one: its file does not say one that nobody makes
		WidgetToolColor(ui, (char*)"color", (char*)"###color", &element->color);
	}
	if(element->type == WidgetElement_ProgressBar)
	{
		WidgetToolColor(ui, (char*)"back", (char*)"###back_color", &element->back_color);
		UIDragNumber(ui, "value###value", &element->value, 0.005f, 0.1f);
		element->value = (element->value < 0.0f) ? 0.0f : ((element->value > 1.0f) ? 1.0f : element->value);
	}
	if((element->type == WidgetElement_Image) || (element->type == WidgetElement_Button))
	{
		editor_property_context_t context = {};
		context.string_table = tool->string_table;
		context.asset_registry = tool->asset_registry;
		context.open_asset = &tool->open_asset;
		context.shared_data = tool->shared_data;
		UIRowBegin(ui, "");
		name_t texture = element->texture;
		EditorDrawAssetDropdown(ui, (char*)"texture", AssetType_Texture, &context, &texture);
		if(!NameEquals(texture, element->texture))
		{
			WidgetToolSetTexture(tool, picked, texture);
		}
		EditorDrawOpenAssetButton(ui, (char*)"texture", &context, element->texture);
		UIRowEnd(ui);
	}
	if((element->type == WidgetElement_Label) || (element->type == WidgetElement_Button))
	{
		WidgetToolTextField(tool, ui, (char*)"text###text", &element->text);
		EditorDragInteger(ui, (char*)"text scale###text_scale", EditorFindIntegerType(MetaType_u32), &element->text_scale);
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
	if((element->type == WidgetElement_Button) && UIButton(ui, "+ When it is pressed###button_event").b_clicked)
	{
		WidgetToolOpenButtonEvent(tool, picked);
	}
	b32 b_visible = element->b_visible;
	if(UICheckbox(ui, "visible", &b_visible).b_clicked)
	{
		element->b_visible = (b_visible != 0);
	}
	UIColumnEnd(ui);
	UIPopLabelWidth(ui);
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
	if(IsKeyJustPressed(InputKey_Backspace) && tool->timelines.b_picked)
	{
		WidgetTimelinePanelDeletePicked(tool);
	}
	else if(IsKeyJustPressed(InputKey_Backspace))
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
	tool->open_asset = {};
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_widget_tool_drawn = tool;

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	f32 margin = WIDGET_TOOL_MARGIN;
	f32 bottom = input->window_height - margin;
	f32 left = margin + WIDGET_TOOL_TREE_WIDTH;
	f32 right = input->window_width - margin - WIDGET_TOOL_PROPERTIES_WIDTH;
	f32 timelines_top = NameIsNone(tool->file) ? bottom : (bottom - WidgetTimelinePanelHeight(tool, input->window_height));
	ui_rect_t timelines = { left + margin, timelines_top, right - margin, bottom };
	tool->canvas_rect = { left + margin, WIDGET_TOOL_TOP, right - margin, NameIsNone(tool->file) ? bottom : (timelines_top - margin) };
	ui_rect_t tree = { margin, WIDGET_TOOL_TOP, left, bottom };
	ui_rect_t properties = { right, WIDGET_TOOL_TOP, right + WIDGET_TOOL_PROPERTIES_WIDTH, bottom };

	WidgetToolUpdateKeys(tool, ui);

	EditorToolBackground(ui, input);

	WidgetToolBuildCanvas(tool, ui, input, mono_font);
	if(!NameIsNone(tool->file))
	{
		WidgetTimelinePanelBuild(tool, ui, input, timelines, dt);
	}
	WidgetToolBuildFilePanel(tool, ui, input->window_width);
	WidgetToolBuildTree(tool, ui, tree);
	WidgetToolBuildProperties(tool, ui, properties);
	WidgetToolCheck(tool); // after everything that changes it

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, tool->canvas_rect.x0, tool->canvas_rect.x1, tool->canvas_rect.y1 - margin);

	if(ui->active_key == 0)
	{
		WidgetToolRecord(tool); // a whole drag is a single change
	}
}

#endif // WITH_EDITOR
