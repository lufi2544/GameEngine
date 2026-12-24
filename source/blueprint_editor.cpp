/* date = December 24th 2026 */

/* blueprint_editor.h. */

#if WITH_EDITOR

/** The one whose UI is being drawn: the custom_draw of a box only gets the box. */
global blueprint_editor_t *g_blueprint_editor_drawn;

struct blueprint_editor_kind_desc_t
{
	u32 kind;         // enum_blueprint_function_kind
	char *name;       // what the panel calls it
	ui_color_t color; // of the title of its boxes
	u32 output_count; // the wires that come out of it
};

static const blueprint_editor_kind_desc_t k_blueprint_editor_kinds[] =
{
	{ BlueprintFunction_None,     "There is no such function",         UI_COLOR(110, 40, 40, 255),  1 },
	{ BlueprintFunction_Event,    "Event: the blueprint begins here",  UI_COLOR(132, 40, 48, 255),  1 },
	{ BlueprintFunction_Action,   "Action",                            UI_COLOR(38, 74, 128, 255),  1 },
	{ BlueprintFunction_Question, "Question: yes or no",               UI_COLOR(34, 104, 72, 255),  2 },
	{ BlueprintFunction_Wait,     "Wait: goes on when it is over",     UI_COLOR(122, 82, 26, 255),  1 },
	{ BlueprintFunction_Value,    "Value: for a parameter of another box", UI_COLOR(84, 60, 116, 255), 0 },
};
static_assert((ArrayCount(k_blueprint_editor_kinds)) == BlueprintFunction_Num, "One row per kind of function, in enum order");

#define BLUEPRINT_EDITOR_WIRE  UI_COLOR(170, 170, 185, 255)
#define BLUEPRINT_EDITOR_LIGHT UI_COLOR(90, 230, 130, 255) // being done

/* The colour of a value, in its squares and its wire: only the same type can be wired. */
struct blueprint_editor_type_color_t
{
	u32 meta_type;
	ui_color_t color;
};

static const blueprint_editor_type_color_t k_blueprint_editor_type_colors[] =
{
	{ MetaType_s32,          UI_COLOR(70, 200, 190, 255)  },
	{ MetaType_f32,          UI_COLOR(150, 215, 80, 255)  },
	{ MetaType_bool,         UI_COLOR(215, 70, 70, 255)   },
	{ MetaType_name_t,       UI_COLOR(225, 110, 205, 255) },
	{ MetaType_soft_asset_t, UI_COLOR(90, 150, 240, 255)  },
};
#define BLUEPRINT_EDITOR_ENUM_COLOR  UI_COLOR(200, 160, 90, 255)
#define BLUEPRINT_EDITOR_OTHER_COLOR UI_COLOR(150, 150, 150, 255)

internal_f ui_color_t
BlueprintEditorTypeColor(u32 meta_type)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_blueprint_editor_type_colors);
		++idx)
	{
		if(k_blueprint_editor_type_colors[idx].meta_type == meta_type)
		{
			return k_blueprint_editor_type_colors[idx].color;
		}
	}
	type_definition *type = ReflectionFindType(meta_type);
	return (type && (type->flags & TypeFlag_IsEnum)) ? BLUEPRINT_EDITOR_ENUM_COLOR : BLUEPRINT_EDITOR_OTHER_COLOR;
}

/** The function of a box, 0 if there is none like that (any more). */
internal_f blueprint_function_desc_t*
BlueprintEditorFunction(blueprint_node_t *node)
{
	return NameIsNone(node->function) ? 0 : BlueprintFunctionFind(NameText(node->function));
}

internal_f blueprint_editor_kind_desc_t*
BlueprintEditorKind(blueprint_node_t *node)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	return (blueprint_editor_kind_desc_t*)&k_blueprint_editor_kinds[function ? function->kind : (u32)BlueprintFunction_None];
}

/** The struct of its parameters, 0 if it has none. */
internal_f type_definition*
BlueprintEditorParameters(blueprint_node_t *node)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	return function ? ReflectionFindType(function->parameters) : 0;
}

/** How many boxes it has: they are one after the other. */
internal_f u32
BlueprintEditorNodeCount(blueprint_editor_t *blueprint_editor)
{
	u32 count = 0;
	while((count < ArrayCount(blueprint_editor->working->nodes)) && (blueprint_editor->working->nodes[count].id != 0))
	{
		++count;
	}
	return count;
}

/** The boxes one after the other, in the order they were: the holes a file may have go to the end. */
internal_f void
BlueprintEditorPackNodes(blueprint_editor_t *blueprint_editor)
{
	blueprint_node_t *nodes = blueprint_editor->working->nodes;
	u32 used = 0;
	for(u32 idx = 0;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		if(nodes[idx].id == 0)
		{
			continue;
		}
		if(used != idx)
		{
			nodes[used] = nodes[idx];
		}
		++used;
	}
	bytes_set(nodes + used, 0, sizeof(blueprint_node_t) * (BLUEPRINT_NODES_MAX - used));
}

/////////////////////
//// Undo

/** The blueprint as it is now, if it changed. */
internal_f void
BlueprintEditorRecord(blueprint_editor_t *blueprint_editor)
{
	if(!NameIsNone(blueprint_editor->file) &&
	   !bytes_compare(blueprint_editor->working, EditorCopiesCurrent(&blueprint_editor->history), sizeof(blueprint_asset_t)))
	{
		EditorCopiesPush(&blueprint_editor->history, blueprint_editor->working);
	}
}

global_f b32
BlueprintEditorIsDirty(blueprint_editor_t *blueprint_editor)
{
	editor_copies_t *history = &blueprint_editor->history;
	return !NameIsNone(blueprint_editor->file) && ((history->saved != (s32)history->position) ||
	       !bytes_compare(blueprint_editor->working, EditorCopiesCurrent(history), sizeof(blueprint_asset_t)));
}

/** The change before (step -1) or after (1) is back, if there is one. */
internal_f void
BlueprintEditorStep(blueprint_editor_t *blueprint_editor, s32 step)
{
	BlueprintEditorRecord(blueprint_editor);
	if(NameIsNone(blueprint_editor->file) || !EditorCopiesCanStep(&blueprint_editor->history, step))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Log, (step < 0) ? (char*)"Nothing to undo" : (char*)"Nothing to redo");
		return;
	}
	blueprint_editor->history.position += step;
	bytes_copy(blueprint_editor->working, EditorCopiesCurrent(&blueprint_editor->history), sizeof(blueprint_asset_t));
	if(!BlueprintFindNode(blueprint_editor->working, blueprint_editor->selected))
	{
		blueprint_editor->selected = 0;
	}
}

global_f void
BlueprintEditorUndo(blueprint_editor_t *blueprint_editor)
{
	BlueprintEditorStep(blueprint_editor, -1);
}

global_f void
BlueprintEditorRedo(blueprint_editor_t *blueprint_editor)
{
	BlueprintEditorStep(blueprint_editor, 1);
}

/////////////////////
//// Files

global_f void
BlueprintEditorInit(blueprint_editor_t *blueprint_editor, arena_t *memory, engine_shared_data_t *shared_data)
{
	*blueprint_editor = {};
	blueprint_editor->shared_data = shared_data;
	blueprint_editor->asset_registry = SUBSYSTEM(shared_data, AssetRegistry);
	blueprint_editor->string_table = SUBSYSTEM(shared_data, StringTable);
	blueprint_editor->working = push_struct_zeroed(memory, blueprint_asset_t);
	blueprint_editor->loading = push_struct_zeroed(memory, blueprint_asset_t);
	EditorCopiesInit(&blueprint_editor->history, memory, sizeof(blueprint_asset_t), BLUEPRINT_EDITOR_UNDO_MAX);
}

/** The boxes back in sight, from the top left one. */
internal_f void
BlueprintEditorFit(blueprint_editor_t *blueprint_editor)
{
	f32 left = 0.0f;
	f32 top = 0.0f;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		left = ((idx == 0) || (node->x < left)) ? node->x : left;
		top = ((idx == 0) || (node->y < top)) ? node->y : top;
	}
	blueprint_editor->graph_x = 24.0f - left;
	blueprint_editor->graph_y = 48.0f - top; // under the buttons
}

global_f b32
BlueprintEditorOpen(blueprint_editor_t *blueprint_editor, name_t file)
{
	char *name = EditorFileName(NameText(file));

	// Read aside; copied in only if all of it is good.
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	if(!AssetFileLoadReflected(blueprint_editor->shared_data, NameText(file), AssetType_Blueprint, blueprint_editor->loading, error, &warning_count))
	{
		LOG(LogEditor, Error, "%s could not be opened: %s", NameText(file), error);
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	*blueprint_editor->working = *blueprint_editor->loading;
	BlueprintEditorPackNodes(blueprint_editor);

	blueprint_editor->file = file;
	blueprint_editor->b_unknown_keys = (warning_count > 0);
	blueprint_editor->selected = 0;
	blueprint_editor->wire_from = 0;
	EditorCopiesStart(&blueprint_editor->history, blueprint_editor->working);
	BlueprintEditorFit(blueprint_editor);
	if(blueprint_editor->b_unknown_keys)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

/** The first thing that is wrong, with its box: "3 DialogSay: ...". */
internal_f void
BlueprintEditorCheck(blueprint_editor_t *blueprint_editor)
{
	blueprint_editor->problem[0] = 0;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		(idx < count) && !blueprint_editor->problem[0];
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		char problem[SERIALIZER_ERROR_MAX];
		if(BlueprintNodeProblem(blueprint_editor->working, node, blueprint_editor->string_table, problem))
		{
			text_format(blueprint_editor->problem, sizeof(blueprint_editor->problem), "Box %u: %s", node->id, problem);
		}
	}
}

global_f b32
BlueprintEditorSave(blueprint_editor_t *blueprint_editor)
{
	if(NameIsNone(blueprint_editor->file))
	{
		return false;
	}
	BlueprintEditorRecord(blueprint_editor);
	if(blueprint_editor->b_unknown_keys)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	char *name = EditorFileName(NameText(blueprint_editor->file));
	if(!AssetFileSaveReflected(NameText(blueprint_editor->file), AssetType_Blueprint, blueprint_editor->working))
	{
		LOG(LogEditor, Error, "Could NOT write %s", NameText(blueprint_editor->file));
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	blueprint_editor->history.saved = (s32)blueprint_editor->history.position;
	LOG(LogEditor, Log, "Saved %s", NameText(blueprint_editor->file));
	BlueprintEditorCheck(blueprint_editor);
	if(blueprint_editor->problem[0])
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "Saved %s, with something wrong. %s", name, blueprint_editor->problem);
		return true;
	}
	EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Log, "Saved %s", name);
	return true;
}

/////////////////////
//// The boxes and their wires

global_f blueprint_node_t*
BlueprintEditorAddNode(blueprint_editor_t *blueprint_editor, char *function, f32 x, f32 y)
{
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	if(NameIsNone(blueprint_editor->file) || (count == BLUEPRINT_NODES_MAX))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for more boxes (BLUEPRINT_NODES_MAX is %u)", BLUEPRINT_NODES_MAX);
		return 0;
	}

	// An id nobody has.
	u32 id = 1;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u32 other = blueprint_editor->working->nodes[idx].id;
		id = (other >= id) ? (other + 1) : id;
	}

	blueprint_node_t *node = &blueprint_editor->working->nodes[count];
	*node = {};
	node->id = id;
	node->function = NameFromText(blueprint_editor->string_table, function);
	node->x = F32Round(x);
	node->y = F32Round(y);
	blueprint_editor->selected = id;
	return node;
}

global_f void
BlueprintEditorDuplicateNode(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, id);
	if(!node)
	{
		return;
	}
	blueprint_node_t *copy = BlueprintEditorAddNode(blueprint_editor, NameText(node->function), node->x + 24.0f, node->y + 24.0f);
	if(copy)
	{
		copy->target = node->target;
		bytes_copy(copy->values, node->values, sizeof(copy->values));
	}
}

/** No parameter takes its value from this box any more. */
internal_f void
BlueprintEditorCutValuesFrom(blueprint_editor_t *blueprint_editor, u32 id)
{
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		// From the last one: one that goes moves the ones after it.
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		for(u32 left = ArrayCount(node->values);
			left > 0;
			--left)
		{
			blueprint_value_t *value = &node->values[left - 1];
			if((value->from == id) && !NameIsNone(value->name))
			{
				BlueprintNodeWireValue(node, value->name, 0, NAME_NONE);
			}
		}
	}
}

/** Every wire of a box: the ways out it has, what its parameters take, and what the others take from it. */
internal_f void
BlueprintEditorCutWires(blueprint_editor_t *blueprint_editor, blueprint_node_t *node)
{
	bytes_set(node->next, 0, sizeof(node->next));
	for(u32 left = ArrayCount(node->values);
		left > 0;
		--left)
	{
		blueprint_value_t *value = &node->values[left - 1];
		if((value->from != 0) && !NameIsNone(value->name))
		{
			BlueprintNodeWireValue(node, value->name, 0, NAME_NONE);
		}
	}
	BlueprintEditorCutValuesFrom(blueprint_editor, node->id);
}

global_f void
BlueprintEditorDeleteNode(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, id);
	if(!node)
	{
		return;
	}
	node->id = 0;
	BlueprintEditorPackNodes(blueprint_editor);

	// The wires that came to it, and the values that came from it.
	BlueprintEditorCutValuesFrom(blueprint_editor, id);
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *other = &blueprint_editor->working->nodes[idx];
		for(u32 output = 0;
			output < ArrayCount(other->next);
			++output)
		{
			if(other->next[output] == id)
			{
				other->next[output] = 0;
			}
		}
	}
	if(blueprint_editor->selected == id)
	{
		blueprint_editor->selected = 0;
	}
}

global_f b32
BlueprintEditorConnect(blueprint_editor_t *blueprint_editor, u32 from, u32 output, u32 to)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, from);
	if(!node || (output >= BlueprintEditorKind(node)->output_count))
	{
		return false;
	}
	if(to != 0)
	{
		blueprint_node_t *next = BlueprintFindNode(blueprint_editor->working, to);
		if(!next || (next == node))
		{
			return false;
		}
		if(BlueprintEditorKind(next)->kind == BlueprintFunction_Event)
		{
			EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "An event is where a blueprint begins: no wire can go to it");
			return false;
		}
		if(BlueprintEditorKind(next)->kind == BlueprintFunction_Value)
		{
			EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "It gives a value: its wire goes to a parameter, nothing goes on to it");
			return false;
		}
	}
	node->next[output] = to;
	return true;
}

global_f b32
BlueprintEditorConnectValue(blueprint_editor_t *blueprint_editor, u32 from, name_t output, u32 to, name_t parameter)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, to);
	blueprint_function_desc_t *function = node ? BlueprintEditorFunction(node) : 0;
	member_definition *member = (function && !NameIsNone(parameter)) ? BlueprintFindParameter(function, NameText(parameter)) : 0;
	if(!member)
	{
		return false;
	}
	if(from == 0)
	{
		return BlueprintNodeWireValue(node, parameter, 0, NAME_NONE);
	}

	// What it gives, and whether it fits there.
	blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, from);
	u32 type = source ? BlueprintNodeOutputType(source, output) : (u32)MetaType_none;
	if(type == MetaType_none)
	{
		return false;
	}
	if(function->kind == BlueprintFunction_Event)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "What an event has is a filter: it is written, not wired");
		return false;
	}
	if(type != member->meta_type)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "%s is %s, and that is %s: only the same type can be wired", member->name,
		                ReflectionFindType(member->meta_type)->name, ReflectionFindType(type)->name);
		return false;
	}
	if((source == node) || BlueprintNodeNeeds(blueprint_editor->working, source, to))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "They would go round: that box needs this one already");
		return false;
	}
	return BlueprintNodeWireValue(node, parameter, from, output);
}

/////////////////////
//// What a box shows

/** The line of its first parameter: under its title, its ways out if they have a name, and whom it is about if it is somebody else. */
internal_f u32
BlueprintEditorFirstValueRow(blueprint_node_t *node)
{
	u32 outputs = BlueprintEditorKind(node)->output_count;
	return 1 + ((outputs > 1) ? outputs : 0) + (NameIsNone(node->target) ? 0 : 1);
}

/** The lines under its title: those, and what it is given. */
internal_f u32
BlueprintEditorNodeRows(blueprint_node_t *node)
{
	type_definition *type = BlueprintEditorParameters(node);
	return BlueprintEditorFirstValueRow(node) - 1 + (type ? type->member_count : 0);
}

global_f ui_rect_t
BlueprintEditorNodeRect(blueprint_editor_t *blueprint_editor, blueprint_node_t *node)
{
	u32 rows = BlueprintEditorNodeRows(node);
	ui_rect_t rect;
	rect.x0 = F32Round(blueprint_editor->graph_rect.x0 + blueprint_editor->graph_x + node->x);
	rect.y0 = F32Round(blueprint_editor->graph_rect.y0 + blueprint_editor->graph_y + node->y);
	rect.x1 = rect.x0 + BLUEPRINT_EDITOR_NODE_WIDTH;
	rect.y1 = rect.y0 + BLUEPRINT_EDITOR_NODE_ROW * (f32)(1 + rows) + ((rows > 0) ? 6.0f : 0.0f);
	return rect;
}

global_f void
BlueprintEditorOutputPoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, u32 output, f32 *x, f32 *y)
{
	// Of a question, each one in its line, "Yes" and "No"; the only one of the rest, by the title.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	u32 row = (BlueprintEditorKind(node)->output_count > 1) ? (output + 1) : 0;
	*x = rect.x1;
	*y = rect.y0 + BLUEPRINT_EDITOR_NODE_ROW * ((f32)row + 0.5f);
}

global_f void
BlueprintEditorValuePoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, name_t parameter, f32 *x, f32 *y)
{
	// Its result, by the title; a parameter, in its line.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	u32 row = 0;
	type_definition *type = BlueprintEditorParameters(node);
	for(u32 idx = 0;
		type && !NameIsNone(parameter) && (idx < type->member_count);
		++idx)
	{
		if(cstr_compare(type->members[idx].name, NameText(parameter)))
		{
			row = BlueprintEditorFirstValueRow(node) + idx;
		}
	}
	b32 b_right = NameIsNone(parameter) || (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	*x = b_right ? rect.x1 : rect.x0;
	*y = rect.y0 + BLUEPRINT_EDITOR_NODE_ROW * ((f32)row + 0.5f);
}

/** The last time this box was done, 0 if it was not, or too long ago. */
internal_f blueprint_visit_t*
BlueprintEditorLastVisit(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager);
	u32 count = blueprint_manager ? blueprint_manager->visit_count : 0;
	for(u32 back = 1;
		(back <= count) && (back <= BLUEPRINT_VISITS_MAX);
		++back)
	{
		blueprint_visit_t *visit = &blueprint_manager->visits[(count - back) % BLUEPRINT_VISITS_MAX];
		if((visit->node == id) && NameEquals(visit->blueprint, blueprint_editor->file))
		{
			return visit;
		}
	}
	return 0;
}

global_f f32
BlueprintEditorNodeLight(blueprint_editor_t *blueprint_editor, u32 id, u32 output)
{
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager);
	if(!blueprint_manager)
	{
		return 0.0f;
	}

	// Somebody is waiting in it.
	for(u32 idx = 0;
		(output == 0) && (idx < blueprint_manager->run_count);
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if((run->node == id) && NameEquals(run->blueprint, blueprint_editor->file))
		{
			return 1.0f;
		}
	}

	// The last time it was done.
	f32 light = 0.0f;
	u32 visit_count = (blueprint_manager->visit_count < BLUEPRINT_VISITS_MAX) ? blueprint_manager->visit_count : BLUEPRINT_VISITS_MAX;
	for(u32 idx = 0;
		idx < visit_count;
		++idx)
	{
		blueprint_visit_t *visit = &blueprint_manager->visits[idx];
		if((visit->node != id) || !NameEquals(visit->blueprint, blueprint_editor->file) || ((output > 0) && (visit->output != output - 1)))
		{
			continue;
		}
		f32 left = 1.0f - (blueprint_manager->seconds - visit->seconds) / BLUEPRINT_EDITOR_LIGHT_SECONDS;
		light = (left > light) ? left : light;
	}
	return light;
}

/** From one colour to the other, amount 0..1. */
internal_f ui_color_t
BlueprintEditorMixColors(ui_color_t from, ui_color_t to, f32 amount)
{
	ui_color_t mixed = 0;
	for(u32 shift = 0;
		shift < 32;
		shift += 8)
	{
		f32 a = (f32)((from >> shift) & 0xFF);
		f32 b = (f32)((to >> shift) & 0xFF);
		mixed |= (u32)(a + (b - a) * amount + 0.5f) << shift;
	}
	return mixed;
}

/** Where a wire that goes back goes by: between the two boxes, or under both. */
internal_f f32
BlueprintEditorWireLane(ui_rect_t from, ui_rect_t to, f32 apart)
{
	if(from.y0 > to.y1)
	{
		return F32Round((from.y0 + to.y1) * 0.5f);
	}
	if(to.y0 > from.y1)
	{
		return F32Round((to.y0 + from.y1) * 0.5f);
	}
	return ((from.y1 > to.y1) ? from.y1 : to.y1) + 10.0f + apart;
}

/** The wires that bring the values of a box, in the colour of what they bring. */
internal_f void
BlueprintEditorDrawValueWires(blueprint_editor_t *blueprint_editor, ui_draw_list_t *draw, blueprint_node_t *node)
{
	ui_rect_t to = BlueprintEditorNodeRect(blueprint_editor, node);
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		blueprint_value_t *value = &node->values[idx];
		blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, value->from);
		if(!source || NameIsNone(value->name))
		{
			continue;
		}
		f32 x0 = 0.0f;
		f32 y0 = 0.0f;
		f32 x1 = 0.0f;
		f32 y1 = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, source, value->output, &x0, &y0);
		BlueprintEditorValuePoint(blueprint_editor, node, value->name, &x1, &y1);
		ui_color_t color = BlueprintEditorTypeColor(BlueprintNodeOutputType(source, value->output));
		color = BlueprintEditorMixColors(color, BLUEPRINT_EDITOR_LIGHT, BlueprintEditorNodeLight(blueprint_editor, node->id, 0));
		EditorToolDrawArrow(draw, x0, y0, x1, y1, BlueprintEditorWireLane(BlueprintEditorNodeRect(blueprint_editor, source), to, (f32)idx * 6.0f), color);
	}
}

/** The wires, under the boxes. */
internal_f void
BlueprintEditorDrawWires(ui_draw_list_t *draw, ui_box_t *box)
{
	blueprint_editor_t *blueprint_editor = g_blueprint_editor_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	f32 half_row = BLUEPRINT_EDITOR_NODE_ROW * 0.5f;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		ui_rect_t from = BlueprintEditorNodeRect(blueprint_editor, node);
		BlueprintEditorDrawValueWires(blueprint_editor, draw, node);

		// The value being pulled, to the mouse.
		if((blueprint_editor->wire_from == node->id) && blueprint_editor->b_wire_value)
		{
			f32 x = 0.0f;
			f32 y = 0.0f;
			BlueprintEditorValuePoint(blueprint_editor, node, blueprint_editor->wire_value, &x, &y);
			EditorToolDrawArrow(draw, x, y, blueprint_editor->mouse_x, blueprint_editor->mouse_y, from.y1 + 10.0f,
			                    BlueprintEditorTypeColor(BlueprintNodeOutputType(node, blueprint_editor->wire_value)));
		}
		for(u32 output = 0;
			output < ArrayCount(node->next);
			++output)
		{
			f32 x = 0.0f;
			f32 y = 0.0f;
			BlueprintEditorOutputPoint(blueprint_editor, node, output, &x, &y);

			// The one being pulled, to the mouse.
			ui_color_t orange = UI_COLOR(255, 140, 0, 255);
			if((blueprint_editor->wire_from == node->id) && !blueprint_editor->b_wire_value && (blueprint_editor->wire_output == output))
			{
				EditorToolDrawArrow(draw, x, y, blueprint_editor->mouse_x, blueprint_editor->mouse_y, from.y1 + 10.0f, orange);
				continue;
			}
			blueprint_node_t *next = BlueprintFindNode(blueprint_editor->working, node->next[output]);
			if(!next)
			{
				continue;
			}

			// To the title of the other. One that goes back goes round: between them, or under both.
			ui_rect_t to = BlueprintEditorNodeRect(blueprint_editor, next);
			f32 lane = BlueprintEditorWireLane(from, to, (f32)output * 6.0f);
			ui_color_t color = (node->id == blueprint_editor->selected) ? orange : BLUEPRINT_EDITOR_WIRE;
			color = BlueprintEditorMixColors(color, BLUEPRINT_EDITOR_LIGHT, BlueprintEditorNodeLight(blueprint_editor, node->id, output + 1));
			EditorToolDrawArrow(draw, x, y, to.x0, to.y0 + half_row, lane, color);
		}
	}
}

/////////////////////
//// Its UI

/** The box under the mouse, 0 if there is none. */
internal_f blueprint_node_t*
BlueprintEditorNodeUnderMouse(blueprint_editor_t *blueprint_editor)
{
	blueprint_node_t *under = 0;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
		if((blueprint_editor->mouse_x >= rect.x0) && (blueprint_editor->mouse_x < rect.x1) &&
		   (blueprint_editor->mouse_y >= rect.y0) && (blueprint_editor->mouse_y < rect.y1))
		{
			under = node; // the last one is on top
		}
	}
	return under;
}

/** The wire was let go of: on another box, it goes there; on nothing, it is cut. One that brings a value goes to the parameter in whose line
 * it is left, and otherwise nowhere. */
internal_f void
BlueprintEditorDropWire(blueprint_editor_t *blueprint_editor)
{
	blueprint_node_t *under = BlueprintEditorNodeUnderMouse(blueprint_editor);
	if(!blueprint_editor->b_wire_value)
	{
		BlueprintEditorConnect(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_output, under ? under->id : 0);
	}
	else if(under)
	{
		s32 row = (s32)((blueprint_editor->mouse_y - BlueprintEditorNodeRect(blueprint_editor, under).y0) / BLUEPRINT_EDITOR_NODE_ROW);
		s32 idx = row - (s32)BlueprintEditorFirstValueRow(under);
		type_definition *type = BlueprintEditorParameters(under);
		if(type && (idx >= 0) && (idx < (s32)type->member_count))
		{
			BlueprintEditorConnectValue(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_value, under->id,
			                            NameFromText(blueprint_editor->string_table, (char*)type->members[idx].name));
		}
	}
	blueprint_editor->wire_from = 0;
	blueprint_editor->b_wire_value = false;
}

/** The square of a value: of a parameter, or the result of the box (parameter = NAME_NONE). A wire is pulled from the ones that give it; from
 * one that has a wire, that wire is taken off. While one is pulled, only the ones where it fits have their colour. */
internal_f void
BlueprintEditorBuildValueSquare(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, name_t parameter, u32 meta_type)
{
	b32 b_gives = NameIsNone(parameter) || (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	blueprint_value_t *value = b_gives ? 0 : BlueprintFindValue(node, NameText(parameter));
	b32 b_wired = value && (value->from != 0);

	// On the edge of the box, inside.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, node, parameter, &x, &y);
	x += (b_gives ? (-BLUEPRINT_EDITOR_VALUE_HANDLE - 2.0f) : 2.0f) - rect.x0;
	y -= rect.y0 + BLUEPRINT_EDITOR_VALUE_HANDLE * 0.5f;
	char key[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(key, sizeof(key), "###value_%s", NameIsNone(parameter) ? (char*)"" : NameText(parameter));
	ui_box_t *square = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key,
	                                { x, y, x + BLUEPRINT_EDITOR_VALUE_HANDLE, y + BLUEPRINT_EDITOR_VALUE_HANDLE });

	// Full: it gives a value, has one by a wire, or the one being pulled fits. Its border says its type, but where that one does not fit.
	ui_color_t color = BlueprintEditorTypeColor(meta_type);
	b32 b_pulling = (blueprint_editor->wire_from != 0) && blueprint_editor->b_wire_value;
	blueprint_node_t *source = b_pulling ? BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_from) : 0;
	b32 b_fits = !b_gives && source && (source != node) && (BlueprintNodeOutputType(source, blueprint_editor->wire_value) == meta_type);
	square->background_color = (b_gives || b_wired || b_fits) ? color : ui->theme.field_background;
	square->border_color = (b_pulling && !b_fits) ? ui->theme.border : color;

	ui_signal_t pull = UISignalFromBox(ui, square);
	if(pull.b_pressed)
	{
		blueprint_editor->selected = node->id;
	}
	if(pull.b_dragging && pull.b_drag_started && b_gives)
	{
		blueprint_editor->wire_from = node->id;
		blueprint_editor->b_wire_value = true;
		blueprint_editor->wire_value = parameter;
	}
	else if(pull.b_dragging && pull.b_drag_started && b_wired)
	{
		blueprint_editor->wire_from = value->from;
		blueprint_editor->b_wire_value = true;
		blueprint_editor->wire_value = value->output;
		BlueprintNodeWireValue(node, parameter, 0, NAME_NONE);
	}
	if(pull.b_released && b_pulling)
	{
		BlueprintEditorDropWire(blueprint_editor);
	}
}

/** The square of a way out, on the right edge of its box: a wire is pulled from it. */
internal_f void
BlueprintEditorBuildOutput(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, u32 output)
{
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorOutputPoint(blueprint_editor, node, output, &x, &y);
	x -= rect.x0;
	y -= rect.y0;
	char key[32];
	text_format(key, sizeof(key), "###output_%u", output);
	ui_box_t *handle = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key,
	                                { x - BLUEPRINT_EDITOR_HANDLE - 2.0f, y - BLUEPRINT_EDITOR_HANDLE * 0.5f, x - 2.0f, y + BLUEPRINT_EDITOR_HANDLE * 0.5f });
	handle->background_color = node->next[output] ? ui->theme.accent : ui->theme.button_background;
	handle->border_color = ui->theme.border;

	ui_signal_t pull = UISignalFromBox(ui, handle);
	if(pull.b_pressed)
	{
		blueprint_editor->selected = node->id;
	}
	if(pull.b_dragging && pull.b_drag_started)
	{
		blueprint_editor->wire_from = node->id;
		blueprint_editor->wire_output = output;
		blueprint_editor->b_wire_value = false;
	}
	if(pull.b_released && (blueprint_editor->wire_from == node->id))
	{
		BlueprintEditorDropWire(blueprint_editor);
	}
}

/** A line of a box. Cut by the box, not by itself: every clip is a draw call, and there may be hundreds of lines. */
internal_f void
BlueprintEditorBuildRow(ui_state_t *ui, u32 row, char *text, ui_color_t color, b32 b_right, f32 indent = 0.0f)
{
	f32 top = BLUEPRINT_EDITOR_NODE_ROW * (f32)row;
	f32 right = BLUEPRINT_EDITOR_NODE_WIDTH - 4.0f - (b_right ? BLUEPRINT_EDITOR_HANDLE : 0.0f);
	f32 left = b_right ? (right - 40.0f) : (4.0f + indent);
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText, "", { left, top, right, top + BLUEPRINT_EDITOR_NODE_ROW });
	UIBoxSetText(ui, line, text, cstr_size(text));
	line->text_color = color;
}

/** What it shows under its title. */
internal_f void
BlueprintEditorBuildRows(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node)
{
	u32 row = 1;
	if(BlueprintEditorKind(node)->output_count > 1)
	{
		BlueprintEditorBuildRow(ui, row++, (char*)"Yes", ui->theme.text, true);
		BlueprintEditorBuildRow(ui, row++, (char*)"No", ui->theme.text, true);
	}
	char text[BLUEPRINT_EDITOR_TEXT_MAX];
	if(!NameIsNone(node->target))
	{
		text_format(text, sizeof(text), "of %s", NameText(node->target));
		BlueprintEditorBuildRow(ui, row++, text, ui->theme.accent, false);
	}
	type_definition *type = BlueprintEditorParameters(node);
	b32 b_event = (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		blueprint_value_t *value = BlueprintFindValue(node, (char*)member->name);
		blueprint_node_t *source = value ? BlueprintFindNode(blueprint_editor->working, value->from) : 0;
		if(source)
		{
			// By a wire: from whom and, a moment after it is done, what it was.
			char *given = !NameIsNone(value->output) ? NameText(value->output) : NameIsNone(source->function) ? (char*)"" : NameText(source->function);
			blueprint_visit_t *visit = BlueprintEditorLastVisit(blueprint_editor, node->id);
			char calculated[BLUEPRINT_VALUE_TEXT_MAX] = {};
			if(visit && (ReflectionFindType(visit->parameters_type) == type) && (BlueprintEditorNodeLight(blueprint_editor, node->id, 0) > 0.0f))
			{
				BlueprintWriteValueText(member, visit->parameters, calculated, sizeof(calculated));
			}
			text_format(text, sizeof(text), "%s: %s%s%s", member->name, given, (char*)(calculated[0] ? " = " : ""), calculated);
			BlueprintEditorBuildRow(ui, row++, text, ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		else
		{
			// An asset by its file's name: the path does not fit.
			name_t written = value ? value->text : NAME_NONE;
			char *shown = NameIsNone(written) ? (char*)"-" : EditorFileName(NameText(written));
			text_format(text, sizeof(text), "%s: %s", member->name, shown);
			BlueprintEditorBuildRow(ui, row++, text, NameIsNone(written) ? ui->theme.text_weak : ui->theme.text, false,
			                        b_event ? 0.0f : BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, NameFromText(blueprint_editor->string_table, (char*)member->name), member->meta_type);
	}
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	if(function && (function->kind == BlueprintFunction_Value))
	{
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, NAME_NONE, function->result);
	}
}

internal_f void
BlueprintEditorBuildNode(blueprint_editor_t *blueprint_editor, ui_state_t *ui, u32 idx)
{
	// Moved with the mouse.
	blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
	char key[32];
	text_format(key, sizeof(key), "###node_%u", node->id);
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip |
	                           UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, key);
	ui_signal_t signal = UISignalFromBox(ui, box);
	if(signal.b_pressed)
	{
		blueprint_editor->selected = node->id;
		blueprint_editor->drag_x = node->x;
		blueprint_editor->drag_y = node->y;
	}
	if((signal.b_dragging || signal.b_released) && signal.b_drag_started)
	{
		node->x = F32Round(blueprint_editor->drag_x + signal.drag_delta_x);
		node->y = F32Round(blueprint_editor->drag_y + signal.drag_delta_y);
	}
	if(signal.b_right_clicked)
	{
		blueprint_editor->selected = node->id;
		blueprint_editor->menu_node = node->id;
		UIPopupOpen(ui, UIKeyFromString(0, "###blueprint_menu"));
	}

	// Its place and its frame: red if something is wrong with it, lit while it is done.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	box->fixed_position[UIAxis_X] = rect.x0 - blueprint_editor->graph_rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0 - blueprint_editor->graph_rect.y0;
	box->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0, 1.0f);
	box->background_color = ui->theme.panel_background | 0xFF000000;
	box->border_color = (node->id == blueprint_editor->selected) ? ui->theme.accent : ui->theme.border;
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintNodeProblem(blueprint_editor->working, node, blueprint_editor->string_table, problem))
	{
		box->border_color = EDITOR_TOOL_RED;
	}
	f32 light = BlueprintEditorNodeLight(blueprint_editor, node->id, 0);
	box->border_color = BlueprintEditorMixColors(box->border_color, BLUEPRINT_EDITOR_LIGHT, light);

	// Its title, in the colour of its kind, and what is under it.
	UIPushParent(ui, box);
	char title[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(title, sizeof(title), "%u  %s", node->id, NameIsNone(node->function) ? (char*)"(nothing)" : NameText(node->function));
	ui_box_t *bar = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, "",
	                             { 1.0f, 1.0f, BLUEPRINT_EDITOR_NODE_WIDTH - 1.0f, BLUEPRINT_EDITOR_NODE_ROW });
	UIBoxSetText(ui, bar, title, cstr_size(title));
	bar->background_color = BlueprintEditorMixColors(BlueprintEditorKind(node)->color, BLUEPRINT_EDITOR_LIGHT, light * 0.5f);
	BlueprintEditorBuildRows(blueprint_editor, ui, node);
	u32 output_count = BlueprintEditorKind(node)->output_count;
	for(u32 output = 0;
		output < output_count;
		++output)
	{
		BlueprintEditorBuildOutput(blueprint_editor, ui, node, output);
	}
	UIPopParent(ui);
}

internal_f void
BlueprintEditorBuildGraph(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	// Dragging where there is nothing moves the whole of it; so does the middle button, wherever it is.
	ui_box_t *graph = EditorToolCanvas(ui, "###graph", blueprint_editor->graph_rect, BlueprintEditorDrawWires);
	ui_signal_t signal = UISignalFromBox(ui, graph);
	if(signal.b_pressed)
	{
		blueprint_editor->selected = 0;
		blueprint_editor->drag_x = blueprint_editor->graph_x;
		blueprint_editor->drag_y = blueprint_editor->graph_y;
	}
	if(signal.b_dragging && signal.b_drag_started)
	{
		blueprint_editor->graph_x = blueprint_editor->drag_x + signal.drag_delta_x;
		blueprint_editor->graph_y = blueprint_editor->drag_y + signal.drag_delta_y;
	}
	if(signal.b_right_clicked && !NameIsNone(blueprint_editor->file))
	{
		blueprint_editor->menu_node = 0;
		blueprint_editor->menu_x = blueprint_editor->mouse_x - blueprint_editor->graph_rect.x0 - blueprint_editor->graph_x;
		blueprint_editor->menu_y = blueprint_editor->mouse_y - blueprint_editor->graph_rect.y0 - blueprint_editor->graph_y;
		blueprint_editor->b_menu_opened = true;
		blueprint_editor->search[0] = 0;
		UIPopupOpen(ui, UIKeyFromString(0, "###blueprint_menu"));
	}

	UIPushParent(ui, graph);
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		BlueprintEditorBuildNode(blueprint_editor, ui, idx);
	}

	// Last: over the boxes.
	char *help = (count == 0) ? (char*)"Right click: add the first box, an event" : (char*)"Right click: add a box   F: back to the first one";
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText | UIBoxFlag_NoMouse, "", { 8.0f, 8.0f, 500.0f, 30.0f });
	UIBoxSetText(ui, line, help, cstr_size(help));
	line->text_color = ui->theme.text_weak;
	UIPopParent(ui);
}

/** The functions of the menu that go under one title: the ones of this component (0 = of none), of one kind only (enum_blueprint_function_kind)
 * or, with BlueprintFunction_None, of the ones that have no title of their own. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuFunctions(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *title, u32 component, u32 kind)
{
	b32 b_picked = false;
	b32 b_title = false;
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		b32 b_apart = (function->kind == BlueprintFunction_Event) || ((function->kind == BlueprintFunction_Value) && (function->component == 0));
		if(((b_apart ? function->kind : (u32)BlueprintFunction_None) != kind) || (function->component != component))
		{
			continue;
		}

		// Searched by its name, its help and its component's.
		char text[SERIALIZER_ERROR_MAX * 2];
		text_format(text, sizeof(text), "%s %s %s", function->name, title, function->help);
		if(!EditorBrowserMatches(text, blueprint_editor->search))
		{
			continue;
		}
		if(!b_title)
		{
			b_title = true;
			UILabel(ui, title).box->text_color = ui->theme.text_weak;
		}
		char item[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(item, sizeof(item), "  %s###add_%s", function->name, function->name);
		if(UIDropdownItem(ui, item, false))
		{
			BlueprintEditorAddNode(blueprint_editor, function->name, blueprint_editor->menu_x, blueprint_editor->menu_y);
			b_picked = true;
		}
		if(ui->popup_box->last->key == ui->hot_key)
		{
			blueprint_editor->menu_function = function;
		}
	}
	return b_picked;
}

/** The menu of the right button: what can be done with a box, or every function there is. */
internal_f void
BlueprintEditorBuildMenu(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_editor->menu_function = 0;
	b32 b_opened = blueprint_editor->b_menu_opened;
	blueprint_editor->b_menu_opened = false;
	if(!UIPopupBeginAtMouse(ui, UIKeyFromString(0, "###blueprint_menu"), BLUEPRINT_EDITOR_MENU_WIDTH))
	{
		return;
	}

	if(blueprint_editor->menu_node != 0)
	{
		if(UIDropdownItem(ui, "Duplicate (Ctrl+D)###menu_duplicate", false))
		{
			BlueprintEditorDuplicateNode(blueprint_editor, blueprint_editor->menu_node);
		}
		if(UIDropdownItem(ui, "Cut its wires###menu_cut", false))
		{
			blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, blueprint_editor->menu_node);
			if(node)
			{
				BlueprintEditorCutWires(blueprint_editor, node);
			}
		}
		if(UIDropdownItem(ui, "Delete (Backspace)###menu_delete", false))
		{
			BlueprintEditorDeleteNode(blueprint_editor, blueprint_editor->menu_node);
		}
		UIPopupEnd(ui);
		return;
	}

	// The search has the keyboard from the start.
	UISearchField(ui, "Search###blueprint_search", blueprint_editor->search, sizeof(blueprint_editor->search), BLUEPRINT_EDITOR_MENU_WIDTH - 40.0f);
	ui_box_t *field = ui->popup_box->first ? ui->popup_box->first->first : 0;
	if(b_opened && field)
	{
		UISetFocus(ui, field, (char*)"", 0);
	}

	// The events, the ones of nobody, the values, and the ones of each component.
	b32 b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"Events", 0, BlueprintFunction_Event);
	b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"General", 0, BlueprintFunction_None) || b_picked;
	b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"Values", 0, BlueprintFunction_Value) || b_picked;
	for(u32 idx = 0;
		idx < ComponentTypeCount();
		++idx)
	{
		component_type_desc_t *component = ComponentTypeAt(idx);
		if(component)
		{
			b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, component->name, component->type, BlueprintFunction_None) || b_picked;
		}
	}
	UIPopupEnd(ui);
	if(b_picked)
	{
		UIClearFocus(ui);
	}
}

/** A text in as many lines as it needs, cut between words. */
internal_f void
BlueprintEditorBuildText(ui_state_t *ui, font_t *font, char *text, f32 width, ui_color_t color)
{
	u32 from = 0;
	while(text[from])
	{
		// Up to the last word that fits; one that does not fit by itself is cut by the panel.
		u32 length = 0;
		u32 at = 0;
		while(text[from + at])
		{
			u32 word_end = at;
			while((text[from + word_end] == ' ') || (text[from + word_end] == '\n'))
			{
				++word_end;
			}
			while(text[from + word_end] && (text[from + word_end] != ' ') && (text[from + word_end] != '\n'))
			{
				++word_end;
			}
			if((length > 0) && (FontTextWidth(font, text + from, word_end) > width))
			{
				break;
			}
			length = word_end;
			at = word_end;
		}
		ui_box_t *line = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, line, text + from, length);
		line->text_color = color;
		from += length;
		while((text[from] == ' ') || (text[from] == '\n'))
		{
			++from;
		}
	}
}

/** What a function is: its name, its kind, whose it is and its help. */
internal_f void
BlueprintEditorBuildFunction(ui_state_t *ui, font_t *font, blueprint_function_desc_t *function, f32 width)
{
	UILabel(ui, function->name);
	component_type_desc_t *component = function->component ? ComponentFindType(function->component) : 0;
	char kind[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(kind, sizeof(kind), "%s%s%s", k_blueprint_editor_kinds[function->kind].name, component ? ". Of " : "", component ? component->name : "");
	UILabel(ui, kind).box->text_color = ui->theme.text_weak;
	if(function->kind == BlueprintFunction_Value)
	{
		text_format(kind, sizeof(kind), "Gives: %s", ReflectionFindType(function->result)->name);
		UILabel(ui, kind).box->text_color = BlueprintEditorTypeColor(function->result);
	}
	BlueprintEditorBuildText(ui, font, function->help ? function->help : (char*)"", width, ui->theme.text);
}

/** The box picked: what it does and what it is given. With the menu open, the function under the mouse. */
internal_f void
BlueprintEditorBuildPicked(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, font_t *mono_font, ui_rect_t rect)
{
	UIPanelBegin(ui, "Box###box", rect);
	f32 text_width = rect.x1 - rect.x0 - 24.0f;
	if(blueprint_editor->menu_function)
	{
		BlueprintEditorBuildFunction(ui, font, blueprint_editor->menu_function, text_width);
		UIPanelEnd(ui);
		return;
	}
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, blueprint_editor->selected);
	if(!node)
	{
		UILabel(ui, "Nothing picked");
		UIPanelEnd(ui);
		return;
	}

	// The keys hang from this box: picking another one while a value is typed or dragged lets go of it.
	char key[32];
	text_format(key, sizeof(key), "###picked_%u", node->id);
	UIColumnBegin(ui, key);
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	if(function)
	{
		BlueprintEditorBuildFunction(ui, font, function, text_width);
	}
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintNodeProblem(blueprint_editor->working, node, blueprint_editor->string_table, problem))
	{
		BlueprintEditorBuildText(ui, font, problem, text_width, EDITOR_TOOL_RED);
	}
	UISeparator(ui);

	// Whom it is about.
	if(function && (function->kind != BlueprintFunction_Event))
	{
		char *target = NameIsNone(node->target) ? (char*)"(itself)" : NameText(node->target);
		if(UITextField(ui, "Actor###target", target, cstr_size(target)).b_committed)
		{
			u32 length = 0;
			char *text = UIEditText(ui, &length);
			char typed[BLUEPRINT_EDITOR_TEXT_MAX];
			text_format(typed, sizeof(typed), "%.*s", (s32)length, text);
			b32 b_itself = !typed[0] || cstr_compare(typed, "(itself)");
			node->target = b_itself ? NAME_NONE : NameFromText(blueprint_editor->string_table, typed);
		}
	}

	// What it is given: a struct like any other, read from its texts and written back when it changes.
	type_definition *type = function ? ReflectionFindType(function->parameters) : 0;
	if(type)
	{
		SCRATCH_ARENA(&g_memory.transient);
		void *parameters = push_size_zeroed(temp_arena, type->size);
		BlueprintNodeReadValues(blueprint_editor->string_table, node, function, parameters, problem);
		editor_property_context_t context = {};
		context.string_table = blueprint_editor->string_table;
		context.asset_registry = blueprint_editor->asset_registry;
		b32 b_changed = false;
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			// One that comes by a wire is not written here: from whom, and a button to let go of it.
			member_definition *member = (member_definition*)&type->members[idx];
			blueprint_value_t *value = BlueprintFindValue(node, member->name);
			if(value && (value->from != 0))
			{
				blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, value->from);
				char text[BLUEPRINT_EDITOR_TEXT_MAX];
				text_format(text, sizeof(text), "%s: from %u %s%s%s", member->name, value->from,
				            (source && !NameIsNone(source->function)) ? NameText(source->function) : (char*)"(not there)",
				            (char*)(NameIsNone(value->output) ? "" : ", "), NameIsNone(value->output) ? (char*)"" : NameText(value->output));
				UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member->meta_type);
				text_format(text, sizeof(text), "Take its wire off###unwire_%s", member->name);
				if(UIButton(ui, text).b_clicked)
				{
					BlueprintNodeWireValue(node, value->name, 0, NAME_NONE);
				}
				continue;
			}
			if(EditorDrawEditableValue(ui, member->name, member->name, member->meta_type, (u8*)parameters + member->offset, mono_font, &context))
			{
				b_changed = true;
			}
		}
		if(b_changed)
		{
			BlueprintNodeWriteValues(blueprint_editor->string_table, node, function, parameters);
		}
	}
	UIColumnEnd(ui);
	UIPanelEnd(ui);
}

internal_f void
BlueprintEditorBuildFilePanel(blueprint_editor_t *blueprint_editor, ui_state_t *ui, f32 width)
{
	editor_file_panel_t panel = {};
	panel.title = (char*)"Blueprint";
	panel.margin = BLUEPRINT_EDITOR_MARGIN;
	panel.width = width;
	panel.file = blueprint_editor->file;
	panel.b_dirty = BlueprintEditorIsDirty(blueprint_editor);
	panel.history = &blueprint_editor->history;
	panel.error = blueprint_editor->problem;
	panel.error_color = EDITOR_TOOL_RED;
	switch(EditorFilePanelBuild(ui, &panel))
	{
		case EditorFileAction_Save:
		{
			BlueprintEditorSave(blueprint_editor);
		} break;
		case EditorFileAction_Undo:
		{
			BlueprintEditorUndo(blueprint_editor);
		} break;
		case EditorFileAction_Redo:
		{
			BlueprintEditorRedo(blueprint_editor);
		} break;
	}
}

internal_f void
BlueprintEditorUpdateKeys(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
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
			BlueprintEditorSave(blueprint_editor);
		}
		if(IsKeyJustPressed(InputKey_Z) && !b_shift)
		{
			BlueprintEditorUndo(blueprint_editor);
		}
		if(IsKeyJustPressed(InputKey_Y) || (IsKeyJustPressed(InputKey_Z) && b_shift))
		{
			BlueprintEditorRedo(blueprint_editor);
		}
		if(IsKeyJustPressed(InputKey_D))
		{
			BlueprintEditorDuplicateNode(blueprint_editor, blueprint_editor->selected);
		}
		return;
	}
	if(IsKeyJustPressed(InputKey_Backspace))
	{
		BlueprintEditorDeleteNode(blueprint_editor, blueprint_editor->selected);
	}
	if(IsKeyJustPressed(InputKey_F))
	{
		BlueprintEditorFit(blueprint_editor);
	}
}

global_f void
BlueprintEditorUpdate(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                      font_t *mono_font, f32 dt)
{
	TRACE(BlueprintEditorUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_blueprint_editor_drawn = blueprint_editor;

	// The middle button moves the boxes, whatever is under it.
	if(IsMouseButtonPressed(MouseButton_Middle) && !IsMouseButtonJustPressed(MouseButton_Middle))
	{
		blueprint_editor->graph_x += input->mouse_x - blueprint_editor->mouse_x;
		blueprint_editor->graph_y += input->mouse_y - blueprint_editor->mouse_y;
	}
	blueprint_editor->mouse_x = input->mouse_x;
	blueprint_editor->mouse_y = input->mouse_y;

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	// The boxes on the left, the one picked on the right.
	f32 margin = BLUEPRINT_EDITOR_MARGIN;
	f32 bottom = input->window_height - margin;
	f32 right = input->window_width - margin - BLUEPRINT_EDITOR_RIGHT_WIDTH;
	blueprint_editor->graph_rect = { margin, BLUEPRINT_EDITOR_TOP, right - margin, bottom };
	ui_rect_t picked = { right, BLUEPRINT_EDITOR_TOP, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, bottom };

	BlueprintEditorUpdateKeys(blueprint_editor, ui);
	EditorToolBackground(ui, input);
	BlueprintEditorCheck(blueprint_editor);
	BlueprintEditorBuildFilePanel(blueprint_editor, ui, input->window_width);
	BlueprintEditorBuildGraph(blueprint_editor, ui);
	BlueprintEditorBuildMenu(blueprint_editor, ui);
	BlueprintEditorBuildPicked(blueprint_editor, ui, font, mono_font, picked);

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&blueprint_editor->notice, ui, dt, draw, font, margin, right - margin, bottom - margin);

	if(ui->active_key == 0)
	{
		BlueprintEditorRecord(blueprint_editor); // a whole drag is a single change
	}
}

#endif // WITH_EDITOR
