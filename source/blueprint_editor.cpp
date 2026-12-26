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
	char *outputs[2]; // how they are called, if there are two
};

static const blueprint_editor_kind_desc_t k_blueprint_editor_kinds[] =
{
	{ BlueprintFunction_None,     "There is no such function",         UI_COLOR(130, 36, 36, 255),  1 },
	{ BlueprintFunction_Event,    "Event: the blueprint begins here",  UI_COLOR(24, 104, 116, 255), 1 },
	{ BlueprintFunction_Action,   "Action",                            UI_COLOR(38, 74, 128, 255),  1 },
	{ BlueprintFunction_Question, "Question: yes or no",               UI_COLOR(34, 104, 72, 255),  2, { "Yes", "No" } },
	{ BlueprintFunction_Latent,   "Wait: goes on when it is over",     UI_COLOR(122, 82, 26, 255),  1 },
	{ BlueprintFunction_Value,    "Value: for a parameter of another box", UI_COLOR(84, 60, 116, 255), 0 },
	{ BlueprintFunction_Loop,     "Loop: the same, several times",     UI_COLOR(128, 52, 92, 255),  2, { "Each one", "When it is done" } },
};
static_assert((ArrayCount(k_blueprint_editor_kinds)) == BlueprintFunction_Num, "One row per kind of function, in enum order");

#define BLUEPRINT_EDITOR_WIRE  UI_COLOR(170, 170, 185, 255)
#define BLUEPRINT_EDITOR_STOP_ROW 1.0f // the line of a loop where the wires that stop it go: the one of "Each one", on the other side
#define BLUEPRINT_EDITOR_LIGHT UI_COLOR(90, 230, 130, 255) // being done
#define BLUEPRINT_EDITOR_ERROR UI_COLOR(130, 36, 36, 255) // it went wrong while it played
#define BLUEPRINT_EDITOR_YES   UI_COLOR(125, 185, 245, 255) // the two ways of a question: their words, their squares and their wires
#define BLUEPRINT_EDITOR_NO    UI_COLOR(190, 150, 230, 255)

/* The functions whose ways out are not called as the ones of their kind. */
struct blueprint_editor_outputs_desc_t
{
	char *function;
	char *outputs[2];
};

static const blueprint_editor_outputs_desc_t k_blueprint_editor_outputs[] =
{
	{ BLUEPRINT_ONLY_ONCE, { "The first time", "After that" } },
};

/** The colour of a way out: the one of a question says which it is. */
internal_f ui_color_t
BlueprintEditorOutputColor(blueprint_editor_kind_desc_t *kind, u32 output)
{
	if(kind->output_count < 2)
	{
		return BLUEPRINT_EDITOR_WIRE;
	}
	return (output == 0) ? BLUEPRINT_EDITOR_YES : BLUEPRINT_EDITOR_NO;
}

/* From how far the boxes are seen. */
struct blueprint_editor_zoom_desc_t
{
	u32 zoom; // enum_blueprint_editor_zoom
	f32 scale;
	b32 b_text;
	char *name;
};

static const blueprint_editor_zoom_desc_t k_blueprint_editor_zooms[] =
{
	{ BlueprintEditorZoom_100, 1.0f,  true,  "100%" },
	{ BlueprintEditorZoom_75,  0.75f, true,  "75%"  },
	{ BlueprintEditorZoom_50,  0.5f,  true,  "50%"  },
	{ BlueprintEditorZoom_25,  0.25f, false, "25%"  },
};
static_assert((ArrayCount(k_blueprint_editor_zooms)) == BlueprintEditorZoom_Num, "One row per zoom, in enum order");

/** Pixels of the window for each one of the graph. */
internal_f f32
BlueprintEditorScale(blueprint_editor_t *blueprint_editor)
{
	return k_blueprint_editor_zooms[blueprint_editor->zoom].scale;
}

/** A place of the window, in the graph. */
internal_f void
BlueprintEditorToGraph(blueprint_editor_t *blueprint_editor, f32 *x, f32 *y)
{
	f32 scale = BlueprintEditorScale(blueprint_editor);
	*x = (*x - blueprint_editor->graph_rect.x0 - blueprint_editor->graph_x) / scale;
	*y = (*y - blueprint_editor->graph_rect.y0 - blueprint_editor->graph_y) / scale;
}

/* The boxes that were copied: of every blueprint, to paste in any of them. Their names are of the string table, that is only one. */
struct blueprint_clipboard_t
{
	blueprint_node_t nodes[BLUEPRINT_NODES_MAX];
	u32 node_count;
	blueprint_property_t properties[BLUEPRINT_PROPERTIES_MAX]; // the ones those boxes use
	u32 property_count;
	blueprint_reroute_t reroutes[BLUEPRINT_REROUTES_MAX]; // the bridges of the wires between them
	u32 reroute_count;
};

global blueprint_clipboard_t g_blueprint_clipboard;

/* The colour of a value, in its squares and its wire: only the same type can be wired. */
struct blueprint_editor_type_color_t
{
	u32 meta_type;
	char *name; // for people
	ui_color_t color;
};

static const blueprint_editor_type_color_t k_blueprint_editor_type_colors[] =
{
	{ MetaType_s32,          "a whole number", UI_COLOR(70, 200, 190, 255)  },
	{ MetaType_f32,          "a number",       UI_COLOR(150, 215, 80, 255)  },
	{ MetaType_bool,         "yes or no",      UI_COLOR(240, 135, 170, 255) },
	{ MetaType_name_t,       "a text",         UI_COLOR(225, 110, 205, 255) },
	{ MetaType_soft_asset_t, "an asset",       UI_COLOR(90, 150, 240, 255)  },
	{ MetaType_actor_handle_t, "an actor",     UI_COLOR(245, 205, 80, 255)  },
	{ MetaType_widget_handle_t, "a widget",    UI_COLOR(224, 128, 188, 255) },
	{ MetaType_object_handle_t, "an object",   UI_COLOR(120, 200, 224, 255) }, // made of an asset
	{ MetaType_blueprint_list_t, "a list",     UI_COLOR(205, 205, 215, 255) }, // of anything; one that is given has the colour of its elements
};
#define BLUEPRINT_EDITOR_WHOLE_WIDGET "(the whole widget)"
#define BLUEPRINT_EDITOR_WAIT        "wait until it is over" // BLUEPRINT_WAIT, for people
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


/** What a type is called, into text if it has to be made: "a number"; an enum, by its name without its prefix; a struct, "unit info". */
internal_f char*
BlueprintEditorTypeName(u32 meta_type, char *text, u32 text_size)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_blueprint_editor_type_colors);
		++idx)
	{
		if(k_blueprint_editor_type_colors[idx].meta_type == meta_type)
		{
			return k_blueprint_editor_type_colors[idx].name;
		}
	}
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || (type->flags & TypeFlag_IsEnum))
	{
		return type ? EditorEnumShownName((char*)type->name) : (char*)"";
	}
	EditorToolShownName((char*)type->name, text, text_size);
	u32 length = cstr_size(text);
	if((length > 2) && (text[length - 2] == ' ') && (text[length - 1] == 't'))
	{
		text[length - 2] = 0; // unit_info_t
	}
	return text;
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
//// The bridges of the wires

global_f b32
BlueprintEditorFindWire(blueprint_asset_t *blueprint, blueprint_node_t *node, u32 slot, blueprint_editor_wire_t *wire)
{
	*wire = {};
	if(slot < ArrayCount(node->values))
	{
		blueprint_value_t *value = &node->values[slot];
		if(NameIsNone(value->name) || (value->from == 0))
		{
			return false;
		}
		wire->from = BlueprintFindNode(blueprint, value->from);
		wire->to = node;
		wire->value = value;
		wire->through = &value->through;
	}
	else
	{
		wire->output = slot - ArrayCount(node->values);
		if(node->next[wire->output] == 0)
		{
			return false;
		}
		wire->from = node;
		wire->to = BlueprintFindNode(blueprint, node->next[wire->output]);
		wire->through = &node->next_through[wire->output];
	}
	return wire->from && wire->to;
}

/** The bridge with this id, 0 if there is none. */
internal_f blueprint_reroute_t*
BlueprintEditorFindReroute(blueprint_asset_t *blueprint, u32 id)
{
	for(u32 idx = 0;
		(id != 0) && (idx < ArrayCount(blueprint->reroutes));
		++idx)
	{
		if(blueprint->reroutes[idx].id == id)
		{
			return &blueprint->reroutes[idx];
		}
	}
	return 0;
}

global_f u32
BlueprintEditorWireReroutes(blueprint_asset_t *blueprint, u32 through, blueprint_reroute_t **reroutes)
{
	// From the last one back to the box. More than there can be: they go round.
	u32 count = 0;
	while(through != 0)
	{
		blueprint_reroute_t *reroute = BlueprintEditorFindReroute(blueprint, through);
		if(!reroute || (count == BLUEPRINT_REROUTES_MAX))
		{
			return 0;
		}
		reroutes[count++] = reroute;
		through = reroute->through;
	}

	// And in the order the wire goes.
	for(u32 idx = 0;
		idx < count / 2;
		++idx)
	{
		blueprint_reroute_t *first = reroutes[idx];
		reroutes[idx] = reroutes[count - 1 - idx];
		reroutes[count - 1 - idx] = first;
	}
	return count;
}

/** A way out without a wire does not stop a loop: cut, or its box gone, it is as if it never had. */
internal_f void
BlueprintEditorDropStops(blueprint_editor_t *blueprint_editor)
{
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		for(u32 output = 0;
			output < ArrayCount(node->next);
			++output)
		{
			node->b_next_stops[output] = (node->next[output] != 0) && node->b_next_stops[output];
		}
	}
}

/** The bridges that no wire goes through are gone, and the wires that are not there go through none. */
internal_f void
BlueprintEditorDropReroutes(blueprint_editor_t *blueprint_editor)
{
	blueprint_asset_t *working = blueprint_editor->working;
	if(working->reroutes[0].id == 0)
	{
		return; // it has none, as most
	}

	// The ones in use.
	b32 b_used[BLUEPRINT_REROUTES_MAX] = {};
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	u32 node_count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < node_count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_node_t *node = &working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS];
		blueprint_editor_wire_t wire;
		if(!BlueprintEditorFindWire(working, node, idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire))
		{
			if(wire.through)
			{
				*wire.through = 0;
			}
			continue;
		}
		u32 count = BlueprintEditorWireReroutes(working, *wire.through, reroutes);
		*wire.through = (count > 0) ? *wire.through : 0;
		for(u32 at = 0;
			at < count;
			++at)
		{
			b_used[reroutes[at] - working->reroutes] = true;
		}
	}
	for(u32 idx = 0;
		idx < node_count;
		++idx)
	{
		blueprint_node_t *node = &working->nodes[idx];
		for(u32 output = 0;
			output < ArrayCount(node->next);
			++output)
		{
			node->next_through[output] = (node->next[output] != 0) ? node->next_through[output] : 0;
		}
	}

	// One after the other, without the rest.
	u32 left = 0;
	for(u32 idx = 0;
		idx < BLUEPRINT_REROUTES_MAX;
		++idx)
	{
		if(b_used[idx])
		{
			working->reroutes[left++] = working->reroutes[idx];
		}
	}
	bytes_set(working->reroutes + left, 0, sizeof(blueprint_reroute_t) * (BLUEPRINT_REROUTES_MAX - left));
}

global_f void
BlueprintEditorDeleteReroute(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_asset_t *working = blueprint_editor->working;
	blueprint_reroute_t *reroute = BlueprintEditorFindReroute(working, id);
	if(!reroute)
	{
		return;
	}

	// Whatever came after it, comes after the one before it.
	u32 before = reroute->through;
	u32 node_count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < node_count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_editor_wire_t wire;
		if(BlueprintEditorFindWire(working, &working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire) && (*wire.through == id))
		{
			*wire.through = before;
		}
	}
	for(u32 idx = 0;
		idx < BLUEPRINT_REROUTES_MAX;
		++idx)
	{
		if(working->reroutes[idx].through == id)
		{
			working->reroutes[idx].through = before;
		}
	}
	blueprint_editor->reroute_selected = 0;
	BlueprintEditorDropReroutes(blueprint_editor); // nobody goes through it now
}

/////////////////////
//// Undo

/** The blueprint as it is now, if it changed. */
internal_f void
BlueprintEditorRecord(blueprint_editor_t *blueprint_editor)
{
	if(NameIsNone(blueprint_editor->file) ||
	   bytes_compare(blueprint_editor->working, EditorCopiesCurrent(&blueprint_editor->history), sizeof(blueprint_asset_t)))
	{
		return;
	}

	// The bridges of the wires that went, whatever took them, go in the same change.
	BlueprintEditorDropStops(blueprint_editor);
	BlueprintEditorDropReroutes(blueprint_editor);
	if(!bytes_compare(blueprint_editor->working, EditorCopiesCurrent(&blueprint_editor->history), sizeof(blueprint_asset_t)))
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

/** The corners of the graph where everything it has fits, comments and bridges too. False if it has nothing. */
internal_f b32
BlueprintEditorBounds(blueprint_editor_t *blueprint_editor, ui_rect_t *bounds)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &count);
	b32 b_any = false;
	for(u32 idx = 0;
		idx < count + BLUEPRINT_COMMENTS_MAX + BLUEPRINT_REROUTES_MAX;
		++idx)
	{
		ui_rect_t rect = {};
		if(idx < count)
		{
			rect = rects[idx];
		}
		else if(idx >= count + BLUEPRINT_COMMENTS_MAX)
		{
			blueprint_reroute_t *reroute = &blueprint_editor->working->reroutes[idx - count - BLUEPRINT_COMMENTS_MAX];
			f32 half = BLUEPRINT_EDITOR_REROUTE * 0.5f;
			rect = { reroute->x - half, reroute->y - half, reroute->x + half, reroute->y + half };
			if(reroute->id == 0)
			{
				continue;
			}
		}
		else
		{
			blueprint_comment_t *comment = &blueprint_editor->working->comments[idx - count];
			rect = { comment->x, comment->y, comment->x + comment->width, comment->y + comment->height };
			if(comment->width <= 0.0f)
			{
				continue;
			}
		}
		if(!b_any)
		{
			*bounds = rect;
			b_any = true;
		}
		bounds->x0 = (rect.x0 < bounds->x0) ? rect.x0 : bounds->x0;
		bounds->y0 = (rect.y0 < bounds->y0) ? rect.y0 : bounds->y0;
		bounds->x1 = (rect.x1 > bounds->x1) ? rect.x1 : bounds->x1;
		bounds->y1 = (rect.y1 > bounds->y1) ? rect.y1 : bounds->y1;
	}
	return b_any;
}

/** The top left corner of what it has, in the one of the window (under the help). */
internal_f void
BlueprintEditorSeeCorner(blueprint_editor_t *blueprint_editor)
{
	ui_rect_t bounds = {};
	BlueprintEditorBounds(blueprint_editor, &bounds);
	f32 scale = BlueprintEditorScale(blueprint_editor);
	blueprint_editor->graph_x = F32Round(BLUEPRINT_EDITOR_SEE_LEFT - bounds.x0 * scale);
	blueprint_editor->graph_y = F32Round(BLUEPRINT_EDITOR_SEE_TOP - bounds.y0 * scale);
}

global_f b32
BlueprintEditorSeeAll(blueprint_editor_t *blueprint_editor)
{
	ui_rect_t bounds = {};
	BlueprintEditorBounds(blueprint_editor, &bounds);
	f32 width = blueprint_editor->graph_rect.x1 - blueprint_editor->graph_rect.x0 - BLUEPRINT_EDITOR_SEE_LEFT * 2.0f;
	f32 height = blueprint_editor->graph_rect.y1 - blueprint_editor->graph_rect.y0 - BLUEPRINT_EDITOR_SEE_TOP - BLUEPRINT_EDITOR_SEE_LEFT;

	// The first one in which it fits, of the ones with words. If it fits in none, the last of them, from where it begins.
	b32 b_fits = false;
	for(u32 zoom = 0;
		(zoom < BlueprintEditorZoom_Num) && k_blueprint_editor_zooms[zoom].b_text && !b_fits;
		++zoom)
	{
		blueprint_editor->zoom = zoom;
		f32 scale = BlueprintEditorScale(blueprint_editor);
		b_fits = ((bounds.x1 - bounds.x0) * scale <= width) && ((bounds.y1 - bounds.y0) * scale <= height);
	}
	BlueprintEditorSeeCorner(blueprint_editor);
	return b_fits;
}

/** What is out of sight on this side (the order of BlueprintEditorBuildOutside): all of it if it can be read, or most of a window that way. */
internal_f void
BlueprintEditorSeeSide(blueprint_editor_t *blueprint_editor, u32 side)
{
	u32 zoom = blueprint_editor->zoom;
	f32 graph_x = blueprint_editor->graph_x;
	f32 graph_y = blueprint_editor->graph_y;
	if(BlueprintEditorSeeAll(blueprint_editor))
	{
		return;
	}
	blueprint_editor->zoom = zoom;
	f32 step_x = F32Round((blueprint_editor->graph_rect.x1 - blueprint_editor->graph_rect.x0) * BLUEPRINT_EDITOR_SEE_STEP);
	f32 step_y = F32Round((blueprint_editor->graph_rect.y1 - blueprint_editor->graph_rect.y0) * BLUEPRINT_EDITOR_SEE_STEP);
	blueprint_editor->graph_x = graph_x + ((side == 0) ? step_x : (side == 1) ? -step_x : 0.0f);
	blueprint_editor->graph_y = graph_y + ((side == 2) ? step_y : (side == 3) ? -step_y : 0.0f);
}

/** One zoom nearer or further, for each whole notch of the wheel: what is under the mouse stays there. */
internal_f void
BlueprintEditorZoomWheel(blueprint_editor_t *blueprint_editor, f32 wheel)
{
	blueprint_editor->zoom_wheel += wheel;
	while(F32Abs(blueprint_editor->zoom_wheel) >= 1.0f)
	{
		b32 b_nearer = (blueprint_editor->zoom_wheel > 0.0f);
		blueprint_editor->zoom_wheel += b_nearer ? -1.0f : 1.0f;
		if(b_nearer ? (blueprint_editor->zoom == 0) : (blueprint_editor->zoom + 1 == BlueprintEditorZoom_Num))
		{
			continue;
		}
		f32 x = blueprint_editor->mouse_x;
		f32 y = blueprint_editor->mouse_y;
		BlueprintEditorToGraph(blueprint_editor, &x, &y);
		blueprint_editor->zoom += b_nearer ? (u32)-1 : 1;
		f32 scale = BlueprintEditorScale(blueprint_editor);
		blueprint_editor->graph_x = F32Round(blueprint_editor->mouse_x - blueprint_editor->graph_rect.x0 - x * scale);
		blueprint_editor->graph_y = F32Round(blueprint_editor->mouse_y - blueprint_editor->graph_rect.y0 - y * scale);
	}
}

/** Nothing picked: no box, comment, bridge or property. */
internal_f void
BlueprintEditorPickNothing(blueprint_editor_t *blueprint_editor)
{
	blueprint_editor->selected = 0;
	blueprint_editor->picked_count = 0;
	blueprint_editor->comment_selected = 0;
	blueprint_editor->reroute_selected = 0;
	blueprint_editor->property_selected = 0;
}

global_f void
BlueprintEditorShowNode(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, id);
	if(!node)
	{
		return;
	}
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_editor->selected = id;
	ui_rect_t graph = blueprint_editor->graph_rect;
	f32 scale = BlueprintEditorScale(blueprint_editor);
	blueprint_editor->graph_x = F32Round((graph.x1 - graph.x0) * 0.5f - (node->x + BLUEPRINT_EDITOR_NODE_WIDTH * 0.5f) * scale);
	blueprint_editor->graph_y = F32Round((graph.y1 - graph.y0) * 0.5f - (node->y + BLUEPRINT_EDITOR_NODE_ROW * 0.5f) * scale);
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
	blueprint_editor->widgets_seen = 0;
	blueprint_editor->widgets_seconds = 0.0f;
	blueprint_editor->file_write_time = 0;
	PlatformFileWriteTime(NameText(file), &blueprint_editor->file_write_time);
	blueprint_editor->file_seconds = BLUEPRINT_EDITOR_WIDGETS_SECONDS;
	blueprint_editor->b_unknown_keys = (warning_count > 0);
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_editor->wire_from = 0;
	blueprint_editor->wire_to = 0;
	blueprint_editor->b_wire_menu = false;
	blueprint_editor->zoom = 0;
	EditorCopiesStart(&blueprint_editor->history, blueprint_editor->working);
	BlueprintEditorSeeCorner(blueprint_editor);
	if(blueprint_editor->b_unknown_keys)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

/** Who reads the assets that the boxes say, 0 without the engine's subsystems. */
internal_f asset_manager_t*
BlueprintEditorAssets(blueprint_editor_t *blueprint_editor)
{
	return blueprint_editor->shared_data ? SUBSYSTEM(blueprint_editor->shared_data, AssetManager) : 0;
}

/** If what is a `part` can be picked where a `wanted` one is: a button is an element. */
internal_f b32
BlueprintEditorPartFits(u32 part, u32 wanted)
{
	return (part == wanted) || ((wanted == BlueprintEditorPart_Element) && (part == BlueprintEditorPart_Button));
}

/** What a parameter with this name picks (BLUEPRINT_BUTTON, BLUEPRINT_TIMELINE; the rest, an element). */
internal_f u32
BlueprintEditorPartOfParameter(char *name)
{
	return cstr_compare(name, (char*)BLUEPRINT_BUTTON) ? BlueprintEditorPart_Button : cstr_compare(name, (char*)BLUEPRINT_TIMELINE) ? BlueprintEditorPart_Timeline : BlueprintEditorPart_Element;
}

/** The part with this name of the widgets that have the blueprint, 0 if none has it. */
internal_f blueprint_editor_element_t*
BlueprintEditorFindPart(blueprint_editor_t *blueprint_editor, name_t name, u32 wanted)
{
	for(u32 idx = 0;
		idx < blueprint_editor->element_count;
		++idx)
	{
		if(NameEquals(blueprint_editor->elements[idx].name, name) && BlueprintEditorPartFits(blueprint_editor->elements[idx].part, wanted))
		{
			return &blueprint_editor->elements[idx];
		}
	}
	return 0;
}

/** Which elements there are to pick: the ones of every widget that has this blueprint. Their files are read only when one of them, or another widget,
 * was written since. */
internal_f void
BlueprintEditorReadWidgets(blueprint_editor_t *blueprint_editor, f32 dt)
{
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	blueprint_editor->b_of_widget = (needs.asset_type == AssetType_Widget);
	blueprint_editor->widgets_seconds -= dt;
	asset_registry_t *asset_registry = blueprint_editor->asset_registry;
	if(!blueprint_editor->b_of_widget || !asset_registry || (blueprint_editor->widgets_seconds > 0.0f))
	{
		return;
	}
	blueprint_editor->widgets_seconds = BLUEPRINT_EDITOR_WIDGETS_SECONDS;

	// What the widgets' files are like: the same as the last time, nothing to do.
	u64 seen = 1;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		u64 write_time = 0;
		if((asset->type == AssetType_Widget) && PlatformFileWriteTime(NameText(asset->path), &write_time))
		{
			seen = seen * 1099511628211ull + write_time;
		}
	}
	if(seen == blueprint_editor->widgets_seen)
	{
		return;
	}
	blueprint_editor->widgets_seen = seen;
	blueprint_editor->element_count = 0;
	blueprint_editor->widget_count = 0;

	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *widget = push_struct(temp_arena, widget_asset_t);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		char error[SERIALIZER_ERROR_MAX];
		if((asset->type != AssetType_Widget) || !WidgetAssetLoad(blueprint_editor->shared_data, NameText(asset->path), widget, error) ||
		   !NameEquals(widget->blueprint.path, blueprint_editor->file))
		{
			continue;
		}
		++blueprint_editor->widget_count;
		for(u32 element = 0;
			element < widget->element_count;
			++element)
		{
			name_t name = widget->elements[element].name;
			if((blueprint_editor->element_count < ArrayCount(blueprint_editor->elements)) && !BlueprintEditorFindPart(blueprint_editor, name, BlueprintEditorPart_Element))
			{
				b32 b_button = (widget->elements[element].type == WidgetElement_Button);
				blueprint_editor->elements[blueprint_editor->element_count++] = { name, (u32)(b_button ? BlueprintEditorPart_Button : BlueprintEditorPart_Element) };
			}
		}
		for(u32 timeline = 0;
			timeline < widget->timeline_count;
			++timeline)
		{
			name_t name = widget->timelines[timeline].name;
			if((blueprint_editor->element_count < ArrayCount(blueprint_editor->elements)) && !BlueprintEditorFindPart(blueprint_editor, name, BlueprintEditorPart_Timeline))
			{
				blueprint_editor->elements[blueprint_editor->element_count++] = { name, BlueprintEditorPart_Timeline };
			}
		}
	}
}

/** Its file, if somebody else wrote it (the widget tool, with an element that has another name): as it is now, seen from the same place. Not over what is
 * not saved here. */
internal_f void
BlueprintEditorReadAgain(blueprint_editor_t *blueprint_editor, f32 dt)
{
	blueprint_editor->file_seconds -= dt;
	if(NameIsNone(blueprint_editor->file) || (blueprint_editor->file_seconds > 0.0f))
	{
		return;
	}
	blueprint_editor->file_seconds = BLUEPRINT_EDITOR_WIDGETS_SECONDS;
	u64 write_time = 0;
	if(!PlatformFileWriteTime(NameText(blueprint_editor->file), &write_time) || (write_time == blueprint_editor->file_write_time) ||
	   BlueprintEditorIsDirty(blueprint_editor))
	{
		return;
	}
	blueprint_editor->file_write_time = write_time;
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	if(!AssetFileLoadReflected(blueprint_editor->shared_data, NameText(blueprint_editor->file), AssetType_Blueprint, blueprint_editor->loading, error, &warning_count))
	{
		LOG(LogEditor, Warning, "%s changed and cannot be read, what is open stays: %s", NameText(blueprint_editor->file), error);
		return;
	}
	*blueprint_editor->working = *blueprint_editor->loading;
	BlueprintEditorPackNodes(blueprint_editor);
	blueprint_editor->b_unknown_keys = (warning_count > 0);
	EditorCopiesStart(&blueprint_editor->history, blueprint_editor->working);
}

/** If this parameter of a function is an element of the widget it is about, or one of its timelines. */
internal_f b32
BlueprintEditorIsElement(blueprint_function_desc_t *function, member_definition *member)
{
	return BlueprintFunctionIsAboutWidget(function) && (member->meta_type == MetaType_name_t) &&
	       (cstr_compare(member->name, (char*)BLUEPRINT_ELEMENT) || cstr_compare(member->name, (char*)BLUEPRINT_BUTTON) ||
	        cstr_compare(member->name, (char*)BLUEPRINT_TIMELINE));
}

/** If this value of a box says an element of the widget: a parameter, or the Input of an animation that is played on it, not on another one. */
internal_f b32
BlueprintEditorValueIsElement(blueprint_node_t *node, blueprint_function_desc_t *function, blueprint_value_t *value)
{
	if(NameIsNone(value->name) || (value->from != 0) || NameIsNone(value->text))
	{
		return false;
	}
	member_definition *member = BlueprintFindParameter(function, NameText(value->name));
	blueprint_value_t *widget = BlueprintFindValue(node, (char*)"widget");
	return (member && BlueprintEditorIsElement(function, member) && !BlueprintNodeWidgetIsWired(node)) ||
	       (cstr_compare(NameText(value->name), (char*)BLUEPRINT_ANIMATION_ELEMENT) && (!widget || (widget->from == 0)));
}

/** An element that the widgets with this blueprint do not have (any more): which one, in problem. */
internal_f b32
BlueprintEditorElementProblem(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, char *problem)
{
	blueprint_function_desc_t *function = NameIsNone(node->function) ? 0 : BlueprintFunctionFind(NameText(node->function));
	for(u32 idx = 0;
		function && (blueprint_editor->widget_count > 0) && (idx < ArrayCount(node->values));
		++idx)
	{
		blueprint_value_t *value = &node->values[idx];
		if(!BlueprintEditorValueIsElement(node, function, value))
		{
			continue;
		}
		u32 wanted = BlueprintEditorPartOfParameter(NameText(value->name));
		if(!BlueprintEditorFindPart(blueprint_editor, value->text, wanted))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "the widget has no %s \"%s\": pick another one, or save the widget if it is new", (char*)((wanted == BlueprintEditorPart_Button) ? "button" : (wanted == BlueprintEditorPart_Timeline) ? "timeline" : "element"), NameText(value->text));
			return true;
		}
	}
	return false;
}

/** If the widget has an element called so, or a timeline. */
internal_f b32
BlueprintEditorWidgetHas(widget_asset_t *widget, name_t name, b32 b_timeline)
{
	return b_timeline ? (WidgetAssetFindTimeline(widget, name) != WIDGET_TIMELINES_MAX) :
	                    (WidgetAssetFindElement(widget, NameText(name), cstr_size(NameText(name))) != WIDGET_ELEMENTS_MAX);
}

/** How the widget calls now what was called so: itself if it is still there, none if nobody knows. */
internal_f name_t
BlueprintEditorFollowRenames(widget_asset_t *widget, editor_rename_t *renames, u32 rename_count, name_t name, b32 b_timeline)
{
	for(u32 idx = 0;
		(idx < rename_count) && !BlueprintEditorWidgetHas(widget, name, b_timeline);
		++idx)
	{
		if(NameEquals(renames[idx].from, name) && ((renames[idx].b_timeline != 0) == (b_timeline != 0)))
		{
			name = renames[idx].to;
		}
	}
	return BlueprintEditorWidgetHas(widget, name, b_timeline) ? name : NAME_NONE;
}

/** If another widget with this blueprint has an element called so, or a timeline. */
internal_f b32
BlueprintEditorOtherWidgetHas(engine_shared_data_t *shared_data, asset_registry_t *asset_registry, name_t blueprint, name_t widget_file, name_t element, b32 b_timeline)
{
	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *other = push_struct(temp_arena, widget_asset_t);
	for(u32 idx = 0;
		asset_registry && (idx < asset_registry->count);
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		char error[SERIALIZER_ERROR_MAX];
		if((asset->type == AssetType_Widget) && !NameEquals(asset->path, widget_file) && WidgetAssetLoad(shared_data, NameText(asset->path), other, error) &&
		   NameEquals(other->blueprint.path, blueprint) && BlueprintEditorWidgetHas(other, element, b_timeline))
		{
			return true;
		}
	}
	return false;
}

global_f u32
BlueprintEditorRenameElements(engine_shared_data_t *shared_data, asset_registry_t *asset_registry, name_t widget_file, widget_asset_t *widget,
                              editor_rename_t *renames, u32 rename_count)
{
	name_t file = widget->blueprint.path;
	if(NameIsNone(file) || (rename_count == 0))
	{
		return 0;
	}
	SCRATCH_ARENA(&g_memory.transient);
	blueprint_asset_t *blueprint = push_struct_zeroed(temp_arena, blueprint_asset_t);
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	if(!AssetFileLoadReflected(shared_data, NameText(file), AssetType_Blueprint, blueprint, error, &warning_count) || (warning_count > 0))
	{
		LOG(LogEditor, Warning, "%s keeps the old names of the widget: it cannot be read, or has unknown keys", NameText(file));
		return 0;
	}

	// Every element or button that a box says and the widget has not any more.
	u32 changed = 0;
	for(u32 idx = 0;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		blueprint_function_desc_t *function = ((node->id == 0) || NameIsNone(node->function)) ? 0 : BlueprintFunctionFind(NameText(node->function));
		for(u32 idx_value = 0;
			function && (idx_value < ArrayCount(node->values));
			++idx_value)
		{
			blueprint_value_t *value = &node->values[idx_value];
			if(!BlueprintEditorValueIsElement(node, function, value))
			{
				continue;
			}
			b32 b_timeline = (BlueprintEditorPartOfParameter(NameText(value->name)) == BlueprintEditorPart_Timeline);
			name_t now = BlueprintEditorFollowRenames(widget, renames, rename_count, value->text, b_timeline);
			if(!NameIsNone(now) && !NameEquals(now, value->text) && !BlueprintEditorOtherWidgetHas(shared_data, asset_registry, file, widget_file, value->text, b_timeline))
			{
				value->text = now;
				++changed;
			}
		}
	}
	if((changed > 0) && !AssetFileSaveReflected(NameText(file), AssetType_Blueprint, blueprint))
	{
		LOG(LogEditor, Error, "Could NOT write %s", NameText(file));
		return 0;
	}
	return changed;
}

/** What is wrong with a box; also what only the editor knows: a tag that is not one of the project's (gameplay_tags.h), an element that the widget has not. */
internal_f b32
BlueprintEditorNodeProblem(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, char *problem)
{
	if(BlueprintNodeProblem(blueprint_editor->working, node, blueprint_editor->string_table, problem, BlueprintEditorAssets(blueprint_editor)))
	{
		return true;
	}
	blueprint_value_t *value = BlueprintFindValue(node, (char*)BLUEPRINT_TAG);
	gameplay_tags_t *gameplay_tags = blueprint_editor->shared_data ? SUBSYSTEM(blueprint_editor->shared_data, GameplayTags) : 0;
	if(gameplay_tags && value && (value->from == 0) && !NameIsNone(value->text) && !GameplayTagsFind(gameplay_tags, value->text))
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "there is no tag %s: pick one, or make it in Tools > Tags", NameText(value->text));
		return true;
	}
	return BlueprintEditorElementProblem(blueprint_editor, node, problem);
}

/** The first thing that is wrong, with its box: "3 DialogSay: ...". */
internal_f void
BlueprintEditorCheck(blueprint_editor_t *blueprint_editor)
{
	if(BlueprintFindProblem(blueprint_editor->working, blueprint_editor->string_table, &blueprint_editor->problem_node, blueprint_editor->problem,
	                        BlueprintEditorAssets(blueprint_editor)))
	{
		return;
	}
	for(u32 idx = 0;
		idx < ArrayCount(blueprint_editor->working->nodes);
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		char problem[SERIALIZER_ERROR_MAX];
		if((node->id != 0) && BlueprintEditorNodeProblem(blueprint_editor, node, problem))
		{
			blueprint_editor->problem_node = node->id;
			text_format(blueprint_editor->problem, sizeof(blueprint_editor->problem), "Box %u: %s", node->id, problem);
			return;
		}
	}
}

global_f b32
BlueprintEditorWriteNew(string_table_t *string_table, char *path, char *event)
{
	SCRATCH_ARENA(&g_memory.transient);
	blueprint_asset_t *blueprint = push_struct_zeroed(temp_arena, blueprint_asset_t);
	blueprint->nodes[0].id = 1;
	blueprint->nodes[0].function = NameFromText(string_table, event ? event : (char*)"OnBegin");
	blueprint->nodes[0].x = 40.0f;
	blueprint->nodes[0].y = 60.0f;
	return AssetFileSaveReflected(path, AssetType_Blueprint, blueprint);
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
	PlatformFileWriteTime(NameText(blueprint_editor->file), &blueprint_editor->file_write_time);
	LOG(LogEditor, Log, "Saved %s", NameText(blueprint_editor->file));
	BlueprintManagerForgetErrors(SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager), blueprint_editor->file); // it is another one: if it goes wrong again, it is said again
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

/** No parameter takes its value from this box any more; with output, only from that one of the ones it gives (NAME_NONE = its result). */
internal_f void
BlueprintEditorCutValuesFrom(blueprint_editor_t *blueprint_editor, u32 id, name_t *output = 0)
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
			if((value->from == id) && !NameIsNone(value->name) && (!output || NameEquals(value->output, *output)))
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
BlueprintEditorConnect(blueprint_editor_t *blueprint_editor, u32 from, u32 output, u32 to, b32 b_stops)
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
	b32 b_same = (node->next[output] == to) && ((node->b_next_stops[output] != 0) == (b_stops != 0));
	node->b_next_stops[output] = (to != 0) && b_stops;
	node->next_through[output] = b_same ? node->next_through[output] : 0; // another wire: straight
	node->next[output] = to;
	return true;
}

global_f b32
BlueprintEditorConnectValue(blueprint_editor_t *blueprint_editor, u32 from, name_t output, u32 to, name_t parameter)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, to);
	blueprint_function_desc_t *function = node ? BlueprintEditorFunction(node) : 0;
	member_definition *member = (function && !NameIsNone(parameter)) ? BlueprintFindParameter(function, NameText(parameter)) : 0;
	blueprint_inputs_t inputs;
	if(function && !member && !NameIsNone(parameter))
	{
		// Or an Input of what it makes.
		BlueprintNodeInputs(blueprint_editor->working, BlueprintEditorAssets(blueprint_editor), node, function, &inputs);
		blueprint_input_t *input = BlueprintFindInput(&inputs, NameText(parameter));
		member = input ? &input->member : 0;
		blueprint_value_t *said = input ? BlueprintFindInputValue(node, input) : 0;
		parameter = said ? said->name : parameter; // it may say it by a name it had
	}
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
	u32 type = source ? BlueprintNodeOutputType(blueprint_editor->working, source, output) : (u32)MetaType_none;
	if(type == MetaType_none)
	{
		return false;
	}
	if(function->kind == BlueprintFunction_Event)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "What an event has is a filter: it is written, not wired");
		return false;
	}
	if(!BlueprintWireFits(blueprint_editor->working, source, output, function, member))
	{
		char shown[BLUEPRINT_EDITOR_TEXT_MAX];
		char takes[BLUEPRINT_EDITOR_TEXT_MAX];
		char gives[BLUEPRINT_EDITOR_TEXT_MAX];
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "%s is %s, and that is %s: only the same type can be wired",
		                EditorToolShownName((char*)member->name, shown, sizeof(shown)), BlueprintEditorTypeName(member->meta_type, takes, sizeof(takes)),
		                BlueprintEditorTypeName(type, gives, sizeof(gives)));
		return false;
	}
	if((source == node) || BlueprintNodeNeeds(blueprint_editor->working, source, to))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "They would go round: that box needs this one already");
		return false;
	}
	if(!BlueprintNodeWireValue(node, parameter, from, output))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "That box says %u values already, no more fit", BLUEPRINT_NODE_VALUES_MAX);
		return false;
	}
	BlueprintNodeDropInputs(blueprint_editor->working, BlueprintEditorAssets(blueprint_editor), blueprint_editor->string_table, node, function);
	return true;
}

/////////////////////
//// The properties

/** The property that a box uses: its value BLUEPRINT_PROPERTY; none if it is not one of those boxes. */
internal_f name_t
BlueprintEditorNodeProperty(blueprint_node_t *node)
{
	blueprint_value_t *value = BlueprintPropertyTypeOfFunction(BlueprintEditorFunction(node)) ? BlueprintFindValue(node, (char*)BLUEPRINT_PROPERTY) : 0;
	return value ? value->text : NAME_NONE;
}

/** How many there are: one after the other, the empty ones at the end. */
internal_f u32
BlueprintEditorPropertyCount(blueprint_editor_t *blueprint_editor)
{
	u32 count = 0;
	while((count < BLUEPRINT_PROPERTIES_MAX) && !NameIsNone(blueprint_editor->working->properties[count].name))
	{
		++count;
	}
	return count;
}

global_f blueprint_property_t*
BlueprintEditorAddProperty(blueprint_editor_t *blueprint_editor, char *called)
{
	u32 count = BlueprintEditorPropertyCount(blueprint_editor);
	if(NameIsNone(blueprint_editor->file) || (count == BLUEPRINT_PROPERTIES_MAX))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for more properties (BLUEPRINT_PROPERTIES_MAX is %u)", BLUEPRINT_PROPERTIES_MAX);
		return 0;
	}

	// A name nobody has.
	name_t name = NameFromText(blueprint_editor->string_table, called);
	for(u32 number = 2;
		BlueprintFindProperty(blueprint_editor->working, name);
		++number)
	{
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "%s_%u", called, number);
		name = NameFromText(blueprint_editor->string_table, text);
	}
	blueprint_property_t *property = &blueprint_editor->working->properties[count];
	*property = {};
	BlueprintPropertyRename(blueprint_editor->working, property, name);
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_editor->property_selected = count + 1;
	return property;
}

global_f b32
BlueprintEditorRenameProperty(blueprint_editor_t *blueprint_editor, u32 idx, char *name)
{
	blueprint_property_t *property = &blueprint_editor->working->properties[idx];
	name_t renamed = name[0] ? NameFromText(blueprint_editor->string_table, name) : NAME_NONE;
	if(NameEquals(renamed, property->name))
	{
		return true;
	}
	if(NameIsNone(renamed))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "A property needs a name");
		return false;
	}
	if(BlueprintFindProperty(blueprint_editor->working, renamed))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "There is a property called %s already", name);
		return false;
	}

	// Its boxes say it by its name.
	for(u32 node = 0;
		node < BLUEPRINT_NODES_MAX;
		++node)
	{
		blueprint_node_t *user = &blueprint_editor->working->nodes[node];
		if((user->id != 0) && NameEquals(BlueprintEditorNodeProperty(user), property->name))
		{
			BlueprintFindValue(user, (char*)BLUEPRINT_PROPERTY)->text = renamed;
		}
	}
	BlueprintPropertyRename(blueprint_editor->working, property, renamed);
	return true;
}

global_f void
BlueprintEditorSetPropertyType(blueprint_editor_t *blueprint_editor, u32 idx, u32 type)
{
	blueprint_property_t *property = &blueprint_editor->working->properties[idx];
	blueprint_property_type_desc_t *before = BlueprintPropertyType(property->type);
	blueprint_property_type_desc_t *after = BlueprintPropertyType(type);
	property->type = (enum_blueprint_property_type)type;
	property->text = NAME_NONE;
	for(u32 node = 0;
		node < BLUEPRINT_NODES_MAX;
		++node)
	{
		blueprint_node_t *user = &blueprint_editor->working->nodes[node];
		if((user->id == 0) || !NameEquals(BlueprintEditorNodeProperty(user), property->name))
		{
			continue;
		}

		// The one of the new type that does the same. One that it has not ("Add to" of a yes or no) stays as it is: it says what is wrong.
		u32 which = BlueprintPropertyWhichFunction(before, NameText(user->function));
		if((which != BlueprintPropertyFunction_Num) && after->functions[which])
		{
			user->function = NameFromText(blueprint_editor->string_table, after->functions[which]);

			// Only which property, and a value by a wire (into the parameter of the new one): what was written is of the old type.
			blueprint_value_t old[BLUEPRINT_NODE_VALUES_MAX];
			bytes_copy(old, user->values, sizeof(old));
			bytes_set(user->values, 0, sizeof(user->values));
			type_definition *parameters = BlueprintEditorParameters(user);
			u32 used = 0;
			for(u32 value = 0;
				value < ArrayCount(old);
				++value)
			{
				b32 b_property = !NameIsNone(old[value].name) && cstr_compare(NameText(old[value].name), (char*)BLUEPRINT_PROPERTY);
				if(!b_property && ((old[value].from == 0) || !parameters))
				{
					continue;
				}
				user->values[used] = old[value];
				if(!b_property)
				{
					user->values[used].text = NAME_NONE;
					user->values[used].name = NameFromText(blueprint_editor->string_table, (char*)parameters->members[parameters->member_count - 1].name);
				}
				++used;
			}
		}
	}
}

global_f void
BlueprintEditorDeleteProperty(blueprint_editor_t *blueprint_editor, u32 idx)
{
	u32 count = BlueprintEditorPropertyCount(blueprint_editor);
	for(u32 at = idx;
		at + 1 < count;
		++at)
	{
		blueprint_editor->working->properties[at] = blueprint_editor->working->properties[at + 1];
	}
	blueprint_editor->working->properties[count - 1] = {};
	blueprint_editor->property_selected = 0;
}

/////////////////////
//// What a box shows

/** The name of a function as it is shown: its title, "Mirror the sprite", or its name in words; of a property, "Get times", "Set times", "Add to times". Into text. */
internal_f char*
BlueprintEditorFunctionName(blueprint_function_desc_t *function, name_t property, char *text, u32 text_size)
{
	if(!function->title && !BlueprintPropertyTypeOfFunction(function))
	{
		return EditorToolShownName(function->name, text, text_size);
	}
	return BlueprintFunctionWriteName(function, property, text, text_size);
}

/** The title of a box. Into text. */
internal_f char*
BlueprintEditorNodeName(blueprint_node_t *node, char *text, u32 text_size)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	if(function && !NameIsNone(BlueprintNodeButton(node)))
	{
		return BlueprintNodeWriteName(node, function, text, text_size);
	}
	if(function)
	{
		return BlueprintEditorFunctionName(function, BlueprintEditorNodeProperty(node), text, text_size);
	}
	return EditorToolShownName(NameIsNone(node->function) ? (char*)"(nothing)" : NameText(node->function), text, text_size);
}

/** If it has a line for whom it is about: its function is about an actor, or somebody wrote one. */
internal_f b32
BlueprintEditorHasTarget(blueprint_node_t *node)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	b32 b_widget = function && BlueprintFunctionIsAboutWidget(function) && (function->kind != BlueprintFunction_Event);
	return b_widget || (function && BlueprintFunctionIsAboutActor(function)) || !NameIsNone(node->target);
}

/** The value of a box that says whom it is about, one of those: an actor or a widget. */
internal_f char*
BlueprintEditorTargetName(blueprint_node_t *node)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	return (function && BlueprintFunctionIsAboutWidget(function)) ? (char*)BLUEPRINT_TARGET_WIDGET : (char*)BLUEPRINT_TARGET;
}

/** The line of its first parameter: under its title, its ways out if they have a name, and whom it is about. */
internal_f u32
BlueprintEditorFirstValueRow(blueprint_node_t *node)
{
	u32 outputs = BlueprintEditorKind(node)->output_count;
	return 1 + ((outputs > 1) ? outputs : 0) + (BlueprintEditorHasTarget(node) ? 1 : 0);
}

/* A line of a box after those: a parameter, or something it gives. */
struct blueprint_editor_line_t
{
	member_definition *member;
	member_definition *of; // the parameter of an event (or the element of a loop) it is a part of, 0 = of none
	b32 b_gives;           // a wire starts in it, not ends
	member_definition of_loop; // what a loop gives has no struct with its members: this one, and member or of point to it
	blueprint_input_t input;   // an Input of what it makes: member points to it
	b32 b_input;
};

/** If a wire comes from this value of a box. */
internal_f b32
BlueprintEditorIsOutputUsed(blueprint_asset_t *blueprint, u32 node, char *output)
{
	for(u32 idx = 0;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		blueprint_node_t *other = &blueprint->nodes[idx];
		for(u32 at = 0;
			(other->id != 0) && (at < ArrayCount(other->values));
			++at)
		{
			if((other->values[at].from == node) && !NameIsNone(other->values[at].output) && cstr_compare(NameText(other->values[at].output), output))
			{
				return true;
			}
		}
	}
	return false;
}

/** The idx-th line: its parameters (of an event, each one with its parts after it) and then the parts of its result, if they are structs.
 * After the parameters, the Inputs of what it makes and whether it waits. False after the last one. */
internal_f b32
BlueprintEditorLine(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, u32 idx, blueprint_editor_line_t *line)
{
	blueprint_asset_t *blueprint = blueprint_editor->working;
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	type_definition *type = BlueprintEditorParameters(node);
	b32 b_event = function && (function->kind == BlueprintFunction_Event);
	u32 at = 0;
	for(u32 parameter = 0;
		type && (parameter < type->member_count);
		++parameter)
	{
		member_definition *member = (member_definition*)&type->members[parameter];
		if(cstr_compare(member->name, (char*)BLUEPRINT_PROPERTY) && BlueprintPropertyTypeOfFunction(function))
		{
			continue; // it is in its title
		}
		if(cstr_compare(member->name, (char*)BLUEPRINT_BUTTON) && !NameIsNone(BlueprintNodeButton(node)) && !BlueprintEditorIsOutputUsed(blueprint, node->id, member->name))
		{
			continue; // so is the button, and it is always the same one
		}
		*line = { member, 0, b_event };
		if(at++ == idx)
		{
			return true;
		}
		type_definition *broken = (b_event && !(member->flags & MemberFlag_IsArray)) ? BlueprintBrokenType(member->meta_type) : 0;
		if(b_event && (member->meta_type == MetaType_object_handle_t))
		{
			// Of an object, its Inputs: the rest is not for the boxes.
			asset_type_desc_t *asset_type = AssetTypeDesc(function->asset_types[parameter]);
			type_definition *object = asset_type ? ReflectionFindType(asset_type->meta_type) : 0;
			for(u32 part = 0;
				object && (part < object->member_count);
				++part)
			{
				*line = { (member_definition*)&object->members[part], member, true };
				if((object->members[part].flags & MemberFlag_IsInput) && (at++ == idx))
				{
					return true;
				}
			}
		}
		for(u32 part = 0;
			broken && (part < broken->member_count);
			++part)
		{
			*line = { (member_definition*)&broken->members[part], member, true };
			if(at++ == idx)
			{
				return true;
			}
		}
	}
	if(function && BlueprintFunctionMayWait(function))
	{
		blueprint_inputs_t inputs;
		BlueprintNodeInputs(blueprint, BlueprintEditorAssets(blueprint_editor), node, function, &inputs);
		*line = {};
		if(idx - at < inputs.count)
		{
			line->input = inputs.inputs[idx - at];
			line->b_input = true;
			line->member = &line->input.member;
			return true;
		}
		at += inputs.count;
		line->member = BlueprintFindParameter(function, (char*)BLUEPRINT_WAIT);
		return at == idx;
	}
	if(function && (function->kind == BlueprintFunction_Loop))
	{
		// The element, if it goes through a list, with its parts, and which one it is.
		blueprint_value_t *list = BlueprintFindValue(node, (char*)"list");
		blueprint_node_t *source = (list && (list->from != 0)) ? BlueprintFindNode(blueprint, list->from) : 0;
		if(source && (BlueprintNodeOutputType(blueprint, source, list->output) == MetaType_blueprint_list_t))
		{
			u32 element_type = BlueprintNodeOutputElementType(blueprint, source, list->output);
			*line = { &line->of_loop, 0, true, { (char*)BLUEPRINT_LOOP_ELEMENT, element_type, 0, 0, 0 } };
			if(at++ == idx)
			{
				return true;
			}
			type_definition *broken = BlueprintBrokenType(element_type);
			for(u32 part = 0;
				broken && (part < broken->member_count);
				++part)
			{
				line->member = (member_definition*)&broken->members[part];
				line->of = &line->of_loop;
				if(at++ == idx)
				{
					return true;
				}
			}
		}
		*line = { &line->of_loop, 0, true, { (char*)BLUEPRINT_LOOP_INDEX, MetaType_s32, 0, 0, 0 } };
		return at == idx;
	}
	if(function && BlueprintFunctionMakes(function))
	{
		// What an action gives, in a line of its own: by the title there is its way out.
		*line = { &line->of_loop, 0, true, { (char*)BLUEPRINT_RESULT, function->result, 0, 0, 0 } };
		return at == idx;
	}
	type_definition *result = (function && (function->kind == BlueprintFunction_Value)) ? BlueprintBrokenType(function->result) : 0;
	for(u32 part = 0;
		result && (part < result->member_count);
		++part)
	{
		*line = { (member_definition*)&result->members[part], 0, true };
		if(at++ == idx)
		{
			return true;
		}
	}
	return false;
}

/** What the wires call it: "health", or "hit.damage". Into text. */
internal_f char*
BlueprintEditorLineName(blueprint_editor_line_t *line, char *text, u32 text_size)
{
	if(line->b_input)
	{
		text_format(text, text_size, "%s", line->input.name);
		return text;
	}
	text_format(text, text_size, "%s%s%s", line->of ? (char*)line->of->name : (char*)"", (char*)(line->of ? "." : ""), line->member->name);
	return text;
}

/** The lines under its title: those, what it is given and the parts of what it gives. */
internal_f u32
BlueprintEditorNodeRows(blueprint_editor_t *blueprint_editor, blueprint_node_t *node)
{
	blueprint_editor_line_t line;
	u32 count = 0;
	while(BlueprintEditorLine(blueprint_editor, node, count, &line))
	{
		++count;
	}
	return BlueprintEditorFirstValueRow(node) - 1 + count;
}

/** The size of a box at zoom 100: as many lines as it has. */
internal_f f32
BlueprintEditorNodeHeight(blueprint_editor_t *blueprint_editor, blueprint_node_t *node)
{
	u32 rows = BlueprintEditorNodeRows(blueprint_editor, node);
	return BLUEPRINT_EDITOR_NODE_ROW * (f32)(1 + rows) + ((rows > 0) ? 6.0f : 0.0f);
}

/** A rectangle of the graph, in the window. */
internal_f ui_rect_t
BlueprintEditorToWindow(blueprint_editor_t *blueprint_editor, f32 x, f32 y, f32 width, f32 height)
{
	f32 scale = BlueprintEditorScale(blueprint_editor);
	ui_rect_t rect;
	rect.x0 = F32Round(blueprint_editor->graph_rect.x0 + blueprint_editor->graph_x + x * scale);
	rect.y0 = F32Round(blueprint_editor->graph_rect.y0 + blueprint_editor->graph_y + y * scale);
	rect.x1 = rect.x0 + F32Round(width * scale);
	rect.y1 = rect.y0 + F32Round(height * scale);
	return rect;
}

global_f ui_rect_t
BlueprintEditorNodeRect(blueprint_editor_t *blueprint_editor, blueprint_node_t *node)
{
	return BlueprintEditorToWindow(blueprint_editor, node->x, node->y, BLUEPRINT_EDITOR_NODE_WIDTH, BlueprintEditorNodeHeight(blueprint_editor, node));
}

global_f void
BlueprintEditorOutputPoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, u32 output, f32 *x, f32 *y)
{
	// Of a question, each one in its line, "Yes" and "No"; the only one of the rest, by the title.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	u32 row = (BlueprintEditorKind(node)->output_count > 1) ? (output + 1) : 0;
	*x = rect.x1;
	*y = rect.y0 + BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor) * ((f32)row + 0.5f);
}

global_f void
BlueprintEditorValuePoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, name_t parameter, f32 *x, f32 *y, b32 b_gives)
{
	// Its result, by the title; the rest, each one in its line.
	b32 b_right = b_gives || NameIsNone(parameter) || (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	u32 row = 0;
	if(!NameIsNone(parameter) && !b_gives && cstr_compare(NameText(parameter), BlueprintEditorTargetName(node)))
	{
		row = BlueprintEditorFirstValueRow(node) - 1;
	}
	blueprint_editor_line_t line;
	for(u32 idx = 0;
		!NameIsNone(parameter) && (row == 0) && BlueprintEditorLine(blueprint_editor, node, idx, &line);
		++idx)
	{
		char name[BLUEPRINT_EDITOR_TEXT_MAX];
		if(((line.b_gives != 0) == (b_right != 0)) && cstr_compare(BlueprintEditorLineName(&line, name, sizeof(name)), NameText(parameter)))
		{
			row = BlueprintEditorFirstValueRow(node) + idx;
		}
	}
	*x = b_right ? rect.x1 : rect.x0;
	*y = rect.y0 + BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor) * ((f32)row + 0.5f);
}

/** The last thing that went wrong in this box while it played, 0 if nothing did. id = 0: in any of this blueprint. */
internal_f blueprint_error_t*
BlueprintEditorLastError(blueprint_editor_t *blueprint_editor, u32 id)
{
	return NameIsNone(blueprint_editor->file) ? 0 : BlueprintManagerLastError(SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager), blueprint_editor->file, id);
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

#define BLUEPRINT_EDITOR_ROUTE_GAP 10.0f // between a wire and the box it goes round
#define BLUEPRINT_EDITOR_ROUTE_NEAR 6.0f // closer to a box than this, it goes over it

#define BLUEPRINT_EDITOR_ROUND 10.0f     // how round the corners of a wire are
#define BLUEPRINT_EDITOR_ROUND_POINTS 4  // of a corner, after the first one
#define BLUEPRINT_EDITOR_BEND 32.0f      // with bridges: how far from its box a wire gets to the height of the bridge

/** How many boxes these stretches go over. The first one touches the box it comes out of, and the last one the box it goes into; b_between: neither counts,
 * whatever the stretch. */
internal_f u32
BlueprintEditorCountCrossed(ui_rect_t *rects, u32 rect_count, u32 from, u32 to, editor_tool_point_t *points, u32 point_count, b32 b_between = false)
{
	// All of them together: nearly every box is far from there.
	ui_rect_t all = { points[0].x, points[0].y, points[0].x, points[0].y };
	for(u32 at = 1;
		at < point_count;
		++at)
	{
		all.x0 = (points[at].x < all.x0) ? points[at].x : all.x0;
		all.y0 = (points[at].y < all.y0) ? points[at].y : all.y0;
		all.x1 = (points[at].x > all.x1) ? points[at].x : all.x1;
		all.y1 = (points[at].y > all.y1) ? points[at].y : all.y1;
	}
	u32 crossed = 0;
	for(u32 idx = 0;
		idx < rect_count;
		++idx)
	{
		ui_rect_t rect = { rects[idx].x0 - BLUEPRINT_EDITOR_ROUTE_NEAR, rects[idx].y0 - BLUEPRINT_EDITOR_ROUTE_NEAR,
		                   rects[idx].x1 + BLUEPRINT_EDITOR_ROUTE_NEAR, rects[idx].y1 + BLUEPRINT_EDITOR_ROUTE_NEAR };
		if((all.x0 >= rect.x1) || (all.x1 <= rect.x0) || (all.y0 >= rect.y1) || (all.y1 <= rect.y0))
		{
			continue;
		}
		b32 b_over = false;
		for(u32 at = 0;
			!b_over && (at + 1 < point_count);
			++at)
		{
			f32 left = (points[at].x < points[at + 1].x) ? points[at].x : points[at + 1].x;
			f32 right = (points[at].x > points[at + 1].x) ? points[at].x : points[at + 1].x;
			f32 top = (points[at].y < points[at + 1].y) ? points[at].y : points[at + 1].y;
			f32 bottom = (points[at].y > points[at + 1].y) ? points[at].y : points[at + 1].y;
			b32 b_touches = ((b_between || (at == 0)) && (idx == from)) || ((b_between || (at + 2 == point_count)) && (idx == to));
			b_over = !b_touches && (left < rect.x1) && (right > rect.x0) && (top < rect.y1) && (bottom > rect.y0);
		}
		crossed += b_over ? 1 : 0;
	}
	return crossed;
}

global_f ui_rect_t*
BlueprintEditorNodeRects(arena_t *arena, blueprint_editor_t *blueprint_editor, u32 *count)
{
	*count = BlueprintEditorNodeCount(blueprint_editor);
	ui_rect_t *rects = push_array(arena, *count + 1, ui_rect_t);
	for(u32 idx = 0;
		idx < *count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		rects[idx] = { node->x, node->y, node->x + BLUEPRINT_EDITOR_NODE_WIDTH, node->y + BlueprintEditorNodeHeight(blueprint_editor, node) };
	}
	return rects;
}

global_f u32
BlueprintEditorRouteWire(ui_rect_t *rects, u32 rect_count, u32 from, u32 to, f32 x0, f32 y0, f32 x1, f32 y1, f32 apart, editor_tool_point_t *points)
{
	// Straight: down (or up) half way or, if a box is there, next to one of the two.
	f32 end = x1 - 8.0f;
	f32 out = x0 + 12.0f;
	f32 in = end - 8.0f;
	if(end - x0 >= 16.0f)
	{
		f32 turns[] = { F32Round((x0 + end) * 0.5f), out, in };
		for(u32 idx = 0;
			idx < ArrayCount(turns);
			++idx)
		{
			points[0] = { x0, y0 };
			points[1] = { turns[idx], y0 };
			points[2] = { turns[idx], y1 };
			points[3] = { end, y1 };
			if(BlueprintEditorCountCrossed(rects, rect_count, from, to, points, 4) == 0)
			{
				return 4;
			}
		}
	}

	// Round: out of the box, along a line over or under one of the boxes, and in. The line that goes over the fewest and, of those, the shortest.
	u32 best_crossed = rect_count + 1;
	f32 best_length = 0.0f;
	for(u32 idx = 0;
		idx < rect_count * 2;
		++idx)
	{
		ui_rect_t rect = rects[idx / 2];
		f32 lane = (idx % 2) ? (rect.y1 + BLUEPRINT_EDITOR_ROUTE_GAP + apart) : (rect.y0 - BLUEPRINT_EDITOR_ROUTE_GAP - apart);
		f32 length = F32Abs(y0 - lane) + F32Abs(y1 - lane);
		if((best_crossed == 0) && (length >= best_length))
		{
			continue;
		}
		editor_tool_point_t round[BLUEPRINT_EDITOR_ROUTE_MAX] = { { x0, y0 }, { out, y0 }, { out, lane }, { in, lane }, { in, y1 }, { end, y1 } };
		u32 crossed = BlueprintEditorCountCrossed(rects, rect_count, from, to, round, ArrayCount(round));
		if((crossed < best_crossed) || ((crossed == best_crossed) && (length < best_length)))
		{
			best_crossed = crossed;
			best_length = length;
			bytes_copy(points, round, sizeof(round));
		}
	}
	return BLUEPRINT_EDITOR_ROUTE_MAX;
}

/** Where a wire starts and ends, in the graph. */
internal_f void
BlueprintEditorWireEnds(blueprint_editor_t *blueprint_editor, blueprint_editor_wire_t *wire, editor_tool_point_t *start, editor_tool_point_t *end)
{
	if(wire->value)
	{
		BlueprintEditorValuePoint(blueprint_editor, wire->from, wire->value->output, &start->x, &start->y, true);
		BlueprintEditorValuePoint(blueprint_editor, wire->to, wire->value->name, &end->x, &end->y);
	}
	else
	{
		// To the title of the other or, of a loop that it stops, to its "Stop".
		ui_rect_t to = BlueprintEditorNodeRect(blueprint_editor, wire->to);
		BlueprintEditorOutputPoint(blueprint_editor, wire->from, wire->output, &start->x, &start->y);
		f32 row = (wire->from->b_next_stops[wire->output] && BlueprintNodeIsLoop(wire->to)) ? BLUEPRINT_EDITOR_STOP_ROW : 0.0f;
		*end = { to.x0, to.y0 + BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor) * (row + 0.5f) };
	}
	BlueprintEditorToGraph(blueprint_editor, &start->x, &start->y);
	BlueprintEditorToGraph(blueprint_editor, &end->x, &end->y);
}

/** A curve (Bezier) from one place to another, that leaves towards out and comes from in: its points after the first one. */
internal_f void
BlueprintEditorCurve(editor_tool_point_t from, editor_tool_point_t out, editor_tool_point_t in, editor_tool_point_t to, u32 count, editor_tool_point_t *points)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		f32 t = (f32)(idx + 1) / (f32)count;
		f32 left = 1.0f - t;
		f32 a = left * left * left;
		f32 b = 3.0f * left * left * t;
		f32 c = 3.0f * left * t * t;
		f32 d = t * t * t;
		points[idx] = { a * from.x + b * out.x + c * in.x + d * to.x, a * from.y + b * out.y + c * in.y + d * to.y };
	}
	points[count - 1] = to;
}

/** The same, level where it leaves and where it arrives. */
internal_f void
BlueprintEditorLevelCurve(editor_tool_point_t from, editor_tool_point_t to, u32 count, editor_tool_point_t *points)
{
	f32 middle = (from.x + to.x) * 0.5f;
	BlueprintEditorCurve(from, { middle, from.y }, { middle, to.y }, to, count, points);
}

/** The corners of a way made round: the points of the way, how many. */
internal_f u32
BlueprintEditorRoundCorners(editor_tool_point_t *corners, u32 corner_count, editor_tool_point_t *points)
{
	u32 count = 0;
	points[count++] = corners[0];
	for(u32 idx = 1;
		idx + 1 < corner_count;
		++idx)
	{
		// From before the corner to after it: no more than half of each side, that the next one needs the rest. A side is across or down.
		editor_tool_point_t corner = corners[idx];
		editor_tool_point_t sides[] = { corners[idx - 1], corners[idx + 1] };
		f32 lengths[2];
		f32 radius = BLUEPRINT_EDITOR_ROUND;
		for(u32 side = 0;
			side < ArrayCount(sides);
			++side)
		{
			lengths[side] = F32Abs(sides[side].x - corner.x) + F32Abs(sides[side].y - corner.y);
			radius = (lengths[side] * 0.5f < radius) ? (lengths[side] * 0.5f) : radius;
		}
		if(radius < 0.5f)
		{
			points[count++] = corner;
			continue;
		}
		editor_tool_point_t ends[2];
		for(u32 side = 0;
			side < ArrayCount(sides);
			++side)
		{
			f32 part = radius / lengths[side];
			ends[side] = { corner.x + (sides[side].x - corner.x) * part, corner.y + (sides[side].y - corner.y) * part };
		}
		points[count++] = ends[0];
		BlueprintEditorCurve(ends[0], { (ends[0].x + corner.x * 2.0f) / 3.0f, (ends[0].y + corner.y * 2.0f) / 3.0f },
		                     { (ends[1].x + corner.x * 2.0f) / 3.0f, (ends[1].y + corner.y * 2.0f) / 3.0f }, ends[1], BLUEPRINT_EDITOR_ROUND_POINTS, points + count);
		count += BLUEPRINT_EDITOR_ROUND_POINTS;
	}
	points[count++] = corners[corner_count - 1];
	return count;
}

/** A wire without bridges: a curve or, if it goes over a box or has to go back, round them. Its points, how many. */
internal_f u32
BlueprintEditorWireAlone(ui_rect_t *rects, u32 rect_count, u32 from, u32 to, editor_tool_point_t start, editor_tool_point_t end, f32 apart, editor_tool_point_t *points)
{
	// Its head goes after the last point. It is always between its two boxes: they are not in its way.
	editor_tool_point_t last = { end.x - 8.0f, end.y };
	if(last.x - start.x >= 16.0f)
	{
		points[0] = start;
		BlueprintEditorLevelCurve(start, last, BLUEPRINT_EDITOR_CURVE_POINTS, points + 1);
		if(BlueprintEditorCountCrossed(rects, rect_count, from, to, points, BLUEPRINT_EDITOR_CURVE_POINTS + 1, true) == 0)
		{
			return BLUEPRINT_EDITOR_CURVE_POINTS + 1;
		}
	}
	editor_tool_point_t corners[BLUEPRINT_EDITOR_ROUTE_MAX];
	u32 corner_count = BlueprintEditorRouteWire(rects, rect_count, from, to, start.x, start.y, end.x, end.y, apart, corners);
	return BlueprintEditorRoundCorners(corners, corner_count, points);
}

global_f u32
BlueprintEditorWirePoints(blueprint_editor_t *blueprint_editor, ui_rect_t *rects, u32 rect_count, blueprint_editor_wire_t *wire, editor_tool_point_t *points)
{
	// The ones that go the same way are seen apart: the ones of a box, and the ones of a box and of the next.
	blueprint_asset_t *working = blueprint_editor->working;
	f32 apart = (f32)(wire->value ? (u32)(wire->value - wire->to->values) : wire->output) * 6.0f + (f32)((wire->from - working->nodes) % 3) * 5.0f;
	editor_tool_point_t start;
	editor_tool_point_t end;
	BlueprintEditorWireEnds(blueprint_editor, wire, &start, &end);
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	u32 reroute_count = BlueprintEditorWireReroutes(working, *wire->through, reroutes);
	if(reroute_count == 0)
	{
		return BlueprintEditorWireAlone(rects, rect_count, (u32)(wire->from - working->nodes), (u32)(wire->to - working->nodes), start, end, apart, points);
	}

	// From one to the next, always as many points. It gets to the height of the first one next to the box it comes out of, and leaves the one of the
	// last next to the one it goes into, so that the height of a bridge is the one of most of the wire: put on one that goes round a box, it still
	// does. If it has to go back, there it turns round. Between two bridges, all the way.
	end.x -= 8.0f; // its head
	u32 count = 0;
	points[count++] = start;
	for(u32 idx = 0;
		idx <= reroute_count;
		++idx)
	{
		editor_tool_point_t from = points[count - 1];
		editor_tool_point_t to = end;
		if(idx < reroute_count)
		{
			to = { reroutes[idx]->x, reroutes[idx]->y };
		}
		editor_tool_point_t *stretch = points + count;
		u32 bend = BLUEPRINT_EDITOR_CURVE_POINTS - 1; // and one more for what is level
		f32 across = to.x - from.x;
		f32 wide = (across < BLUEPRINT_EDITOR_BEND) ? across : BLUEPRINT_EDITOR_BEND;
		if(idx == 0)
		{
			editor_tool_point_t bent = { from.x + ((across >= 0.0f) ? wide : 0.0f), to.y };
			if(across >= 0.0f)
			{
				BlueprintEditorLevelCurve(from, bent, bend, stretch);
			}
			else
			{
				BlueprintEditorCurve(from, { from.x + BLUEPRINT_EDITOR_BEND, from.y }, { from.x + BLUEPRINT_EDITOR_BEND, to.y }, bent, bend, stretch);
			}
			stretch[bend] = to;
		}
		else if(idx == reroute_count)
		{
			editor_tool_point_t bent = { to.x - ((across >= 0.0f) ? wide : 0.0f), from.y };
			stretch[0] = bent;
			if(across >= 0.0f)
			{
				BlueprintEditorLevelCurve(bent, to, bend, stretch + 1);
			}
			else
			{
				BlueprintEditorCurve(bent, { to.x - BLUEPRINT_EDITOR_BEND, from.y }, { to.x - BLUEPRINT_EDITOR_BEND, to.y }, to, bend, stretch + 1);
			}
		}
		else
		{
			BlueprintEditorLevelCurve(from, to, BLUEPRINT_EDITOR_CURVE_POINTS, stretch);
		}
		count += BLUEPRINT_EDITOR_CURVE_POINTS;
	}
	return count;
}

internal_f b32
BlueprintEditorIsPlacePicked(blueprint_editor_t *blueprint_editor, u32 id, b32 b_reroute);

/** If something is picked: then its wires are seen, and the others less. */
internal_f b32
BlueprintEditorHasPicked(blueprint_editor_t *blueprint_editor)
{
	return (blueprint_editor->selected != 0) || (blueprint_editor->picked_count > 0) || (blueprint_editor->reroute_selected != 0);
}

/** If a wire comes out of, or goes into, a box that is picked, or goes through a bridge that is. */
internal_f b32
BlueprintEditorWireIsPicked(blueprint_editor_t *blueprint_editor, blueprint_editor_wire_t *wire)
{
	b32 b_picked = BlueprintEditorIsPicked(blueprint_editor, wire->from->id) || BlueprintEditorIsPicked(blueprint_editor, wire->to->id);
	if(b_picked || !BlueprintEditorHasPicked(blueprint_editor))
	{
		return b_picked;
	}
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	u32 count = BlueprintEditorWireReroutes(blueprint_editor->working, *wire->through, reroutes);
	for(u32 idx = 0;
		!b_picked && (idx < count);
		++idx)
	{
		b_picked = BlueprintEditorIsPlacePicked(blueprint_editor, reroutes[idx]->id, true);
	}
	return b_picked;
}

/** If it is one of the wires of what the mouse is on: that wire, or the ones of that square or bridge. */
internal_f b32
BlueprintEditorWireIsHovered(blueprint_editor_t *blueprint_editor, blueprint_editor_wire_t *wire)
{
	blueprint_editor_hover_t *hover = &blueprint_editor->hover;
	b32 b_hovered = false;
	switch(hover->kind)
	{
		case BlueprintEditorHover_Wire:
		{
			b_hovered = wire->value ? ((wire->to->id == hover->node) && ((u32)(wire->value - wire->to->values) == hover->slot)) :
			                          ((wire->from->id == hover->node) && (BLUEPRINT_NODE_VALUES_MAX + wire->output == hover->slot));
		} break;
		case BlueprintEditorHover_Output:
		{
			b_hovered = !wire->value && (wire->from->id == hover->node) && (wire->output == hover->slot);
		} break;
		case BlueprintEditorHover_Stop:
		{
			b_hovered = !wire->value && (wire->to->id == hover->node) && wire->from->b_next_stops[wire->output];
		} break;
		case BlueprintEditorHover_Value:
		{
			b_hovered = wire->value && (wire->to->id == hover->node) && NameEquals(wire->value->name, hover->value);
		} break;
		case BlueprintEditorHover_Gives:
		{
			b_hovered = wire->value && (wire->from->id == hover->node) && NameEquals(wire->value->output, hover->value);
		} break;
		case BlueprintEditorHover_Reroute:
		{
			blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
			u32 count = BlueprintEditorWireReroutes(blueprint_editor->working, *wire->through, reroutes);
			for(u32 idx = 0;
				!b_hovered && (idx < count);
				++idx)
			{
				b_hovered = (reroutes[idx]->id == hover->node);
			}
		} break;
	}
	return b_hovered;
}

/** If a wire is seen less: there is something picked, or under the mouse, and it is not one of its own. */
internal_f b32
BlueprintEditorWireIsDim(blueprint_editor_t *blueprint_editor, blueprint_editor_wire_t *wire)
{
	b32 b_any = BlueprintEditorHasPicked(blueprint_editor) || (blueprint_editor->hover.kind != BlueprintEditorHover_None);
	return b_any && !BlueprintEditorWireIsPicked(blueprint_editor, wire) && !BlueprintEditorWireIsHovered(blueprint_editor, wire);
}

/** The colour of a wire: what it brings or, of a turn, which way out it is; less of it with something else picked, and lit when it was gone through. */
internal_f ui_color_t
BlueprintEditorWireColor(blueprint_editor_t *blueprint_editor, blueprint_editor_wire_t *wire, b32 b_dim, ui_color_t background)
{
	ui_color_t color = 0;
	f32 light = 0.0f;
	if(wire->value)
	{
		color = BlueprintEditorTypeColor(BlueprintNodeOutputElementType(blueprint_editor->working, wire->from, wire->value->output));
		light = BlueprintEditorNodeLight(blueprint_editor, wire->to->id, 0);
	}
	else
	{
		color = BlueprintEditorIsPicked(blueprint_editor, wire->from->id) ? UI_COLOR_ACCENT : BlueprintEditorOutputColor(BlueprintEditorKind(wire->from), wire->output);
		light = BlueprintEditorNodeLight(blueprint_editor, wire->from->id, wire->output + 1);
	}
	color = b_dim ? BlueprintEditorMixColors(color, background, BLUEPRINT_EDITOR_WIRE_DIM) : color;
	return BlueprintEditorMixColors(color, BLUEPRINT_EDITOR_LIGHT, light);
}

/** How wide a wire is, in the window: what comes after is seen before what it brings. */
internal_f f32
BlueprintEditorWireThickness(blueprint_editor_t *blueprint_editor, b32 b_value, b32 b_hovered = false)
{
	f32 thickness = ((b_value ? BLUEPRINT_EDITOR_WIRE_VALUE : BLUEPRINT_EDITOR_WIRE_TURN) + (b_hovered ? BLUEPRINT_EDITOR_WIRE_WIDER : 0.0f)) * BlueprintEditorScale(blueprint_editor);
	return (thickness > 1.0f) ? thickness : 1.0f;
}

/** The way it goes is looked for in the graph: it is the same from any zoom. */
internal_f void
BlueprintEditorDrawWire(blueprint_editor_t *blueprint_editor, ui_draw_list_t *draw, ui_rect_t *rects, u32 rect_count, blueprint_editor_wire_t *wire, ui_color_t color)
{
	editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
	u32 count = BlueprintEditorWirePoints(blueprint_editor, rects, rect_count, wire, points);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		// The ends where the squares are, in whole pixels; between them, not: a curve would be seen broken.
		ui_rect_t at = BlueprintEditorToWindow(blueprint_editor, points[idx].x, points[idx].y, 0.0f, 0.0f);
		if((idx == 0) || (idx + 1 == count))
		{
			points[idx] = { at.x0, at.y0 };
			continue;
		}
		f32 scale = BlueprintEditorScale(blueprint_editor);
		points[idx] = { blueprint_editor->graph_rect.x0 + blueprint_editor->graph_x + points[idx].x * scale,
		                blueprint_editor->graph_rect.y0 + blueprint_editor->graph_y + points[idx].y * scale };
	}
	u32 head = (u32)(8.0f * BlueprintEditorScale(blueprint_editor));
	EditorToolDrawCurve(draw, points, count, BlueprintEditorWireThickness(blueprint_editor, wire->value != 0, BlueprintEditorWireIsHovered(blueprint_editor, wire)), color, (head > 4) ? head : 4, 0.2f / BlueprintEditorScale(blueprint_editor)); // from far, with less
}

/** The wire at a place of the window, the nearest one, and which of its stretches: how many bridges are before that place. False if there is none. */
internal_f b32
BlueprintEditorWireAt(blueprint_editor_t *blueprint_editor, f32 x, f32 y, blueprint_editor_wire_t *found, u32 *stretch, editor_tool_point_t *place)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 rect_count = 0;
	ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &rect_count);
	BlueprintEditorToGraph(blueprint_editor, &x, &y);
	f32 nearest = BLUEPRINT_EDITOR_WIRE_NEAR / BlueprintEditorScale(blueprint_editor);
	b32 b_found = false;
	for(u32 idx = 0;
		idx < rect_count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_editor_wire_t wire;
		if(!BlueprintEditorFindWire(blueprint_editor->working, &blueprint_editor->working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire))
		{
			continue;
		}
		editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
		u32 count = BlueprintEditorWirePoints(blueprint_editor, rects, rect_count, &wire, points);
		blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
		b32 b_reroutes = BlueprintEditorWireReroutes(blueprint_editor->working, *wire.through, reroutes) > 0;
		for(u32 at = 0;
			at + 1 < count;
			++at)
		{
			// The place of this line that is nearest.
			f32 along_x = points[at + 1].x - points[at].x;
			f32 along_y = points[at + 1].y - points[at].y;
			f32 length = along_x * along_x + along_y * along_y;
			f32 part = (length > 0.0f) ? F32Clamp(((x - points[at].x) * along_x + (y - points[at].y) * along_y) / length, 0.0f, 1.0f) : 0.0f;
			editor_tool_point_t on = { points[at].x + along_x * part, points[at].y + along_y * part };
			f32 distance = F32Sqrt((on.x - x) * (on.x - x) + (on.y - y) * (on.y - y));
			if(distance <= nearest)
			{
				nearest = distance;
				b_found = true;
				*found = wire;
				*stretch = b_reroutes ? (at / BLUEPRINT_EDITOR_CURVE_POINTS) : 0;
				*place = on;
			}
		}
	}
	return b_found;
}

global_f blueprint_reroute_t*
BlueprintEditorAddReroute(blueprint_editor_t *blueprint_editor, f32 x, f32 y)
{
	blueprint_editor_wire_t wire;
	u32 stretch = 0;
	editor_tool_point_t place = {};
	if(!BlueprintEditorWireAt(blueprint_editor, x, y, &wire, &stretch, &place))
	{
		return 0;
	}

	// An id nobody has, in the first place that is empty.
	blueprint_asset_t *working = blueprint_editor->working;
	u32 count = 0;
	u32 id = 1;
	while((count < BLUEPRINT_REROUTES_MAX) && (working->reroutes[count].id != 0))
	{
		id = (working->reroutes[count].id >= id) ? (working->reroutes[count].id + 1) : id;
		++count;
	}
	if(count == BLUEPRINT_REROUTES_MAX)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for more bridges (BLUEPRINT_REROUTES_MAX is %u)", BLUEPRINT_REROUTES_MAX);
		return 0;
	}

	// Between the one before it and what comes after it: another bridge, or the end of the wire.
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	u32 reroute_count = BlueprintEditorWireReroutes(working, *wire.through, reroutes);
	blueprint_reroute_t *reroute = &working->reroutes[count];
	*reroute = { id, F32Round(place.x), F32Round(place.y), (stretch > 0) ? reroutes[stretch - 1]->id : 0 };
	if(stretch < reroute_count)
	{
		reroutes[stretch]->through = id;
	}
	else
	{
		*wire.through = id;
	}
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_editor->reroute_selected = id;
	return reroute;
}

/** The parameter that a wire is being pulled from, or the Input: its member. 0 if there is none. */
internal_f member_definition*
BlueprintEditorPulledParameter(blueprint_editor_t *blueprint_editor, blueprint_inputs_t *inputs, blueprint_function_desc_t **function)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_to);
	*function = node ? BlueprintEditorFunction(node) : 0;
	if(!*function || NameIsNone(blueprint_editor->wire_parameter))
	{
		return 0;
	}
	member_definition *member = BlueprintFindParameter(*function, NameText(blueprint_editor->wire_parameter));
	if(!member)
	{
		BlueprintNodeInputs(blueprint_editor->working, BlueprintEditorAssets(blueprint_editor), node, *function, inputs);
		blueprint_input_t *input = BlueprintFindInput(inputs, NameText(blueprint_editor->wire_parameter));
		member = input ? &input->member : 0;
	}
	return member;
}

/** Where the wire that is being pulled ends: the mouse or, while the menu is open, where it was let go of. */
internal_f void
BlueprintEditorWireEnd(blueprint_editor_t *blueprint_editor, f32 *x, f32 *y)
{
	*x = blueprint_editor->mouse_x;
	*y = blueprint_editor->mouse_y;
	if(blueprint_editor->b_wire_menu)
	{
		ui_rect_t menu = BlueprintEditorToWindow(blueprint_editor, blueprint_editor->menu_x, blueprint_editor->menu_y, 0.0f, 0.0f);
		*x = menu.x0;
		*y = menu.y0;
	}
}

/** The wires, under the boxes. */
internal_f void
BlueprintEditorDrawWires(ui_draw_list_t *draw, ui_box_t *box)
{
	blueprint_editor_t *blueprint_editor = g_blueprint_editor_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &count);

	// First the ones that are seen less, over them the others, and the ones of what the mouse is on over all.
	for(u32 pass = 0;
		pass < 3;
		++pass)
	{
		for(u32 idx = 0;
			idx < count * BLUEPRINT_EDITOR_WIRE_SLOTS;
			++idx)
		{
			blueprint_editor_wire_t wire;
			if(!BlueprintEditorFindWire(blueprint_editor->working, &blueprint_editor->working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire))
			{
				continue;
			}

			// The one of a way out that another one is being pulled from is about to go. From a bridge, it says how it gets there.
			b32 b_pulled = !wire.value && (blueprint_editor->wire_through == 0) && (blueprint_editor->wire_from == wire.from->id) && !blueprint_editor->b_wire_value && (blueprint_editor->wire_output == wire.output);
			b32 b_dim = BlueprintEditorWireIsDim(blueprint_editor, &wire);
			u32 wire_pass = b_dim ? 0 : (BlueprintEditorWireIsHovered(blueprint_editor, &wire) ? 2 : 1);
			if(!b_pulled && (wire_pass == pass))
			{
				BlueprintEditorDrawWire(blueprint_editor, draw, rects, count, &wire, BlueprintEditorWireColor(blueprint_editor, &wire, b_dim, box->background_color));
			}
		}
	}

	// The one being pulled from a parameter, from the mouse to it.
	blueprint_node_t *needs = BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_to);
	blueprint_inputs_t inputs;
	blueprint_function_desc_t *function = 0;
	member_definition *member = needs ? BlueprintEditorPulledParameter(blueprint_editor, &inputs, &function) : 0;
	if(member)
	{
		editor_tool_point_t start = {};
		editor_tool_point_t end = {};
		BlueprintEditorWireEnd(blueprint_editor, &start.x, &start.y);
		BlueprintEditorValuePoint(blueprint_editor, needs, blueprint_editor->wire_parameter, &end.x, &end.y);
		f32 open = F32Abs(end.x - start.x) * 0.5f;
		open = ((open > BLUEPRINT_EDITOR_BEND) || (end.x > start.x)) ? open : BLUEPRINT_EDITOR_BEND;
		editor_tool_point_t points[BLUEPRINT_EDITOR_CURVE_POINTS + 1] = { start };
		BlueprintEditorCurve(start, { start.x + open, start.y }, { end.x - open, end.y }, end, BLUEPRINT_EDITOR_CURVE_POINTS, points + 1);
		EditorToolDrawCurve(draw, points, ArrayCount(points), BlueprintEditorWireThickness(blueprint_editor, true), BlueprintEditorTypeColor(member->meta_type));
	}

	// The one being pulled, to the mouse.
	blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_from);
	if(source)
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		f32 end_x = 0.0f;
		f32 end_y = 0.0f;
		ui_color_t color = UI_COLOR_ACCENT;
		BlueprintEditorWireEnd(blueprint_editor, &end_x, &end_y);
		if(blueprint_editor->b_wire_value)
		{
			BlueprintEditorValuePoint(blueprint_editor, source, blueprint_editor->wire_value, &x, &y, true);
			color = BlueprintEditorTypeColor(BlueprintNodeOutputElementType(blueprint_editor->working, source, blueprint_editor->wire_value));
		}
		else
		{
			BlueprintEditorOutputPoint(blueprint_editor, source, blueprint_editor->wire_output, &x, &y);
		}

		// From a bridge, the first part is the one of the wire that is there.
		blueprint_reroute_t *reroute = blueprint_editor->b_wire_taken ? 0 : BlueprintEditorFindReroute(blueprint_editor->working, blueprint_editor->wire_through);
		if(reroute)
		{
			ui_rect_t at = BlueprintEditorToWindow(blueprint_editor, reroute->x, reroute->y, 0.0f, 0.0f);
			x = at.x0;
			y = at.y0;
		}

		// A curve too; back, it opens to both sides.
		editor_tool_point_t start = { x, y };
		editor_tool_point_t end = { end_x - 8.0f, end_y };
		f32 open = F32Abs(end.x - start.x) * 0.5f;
		open = ((open > BLUEPRINT_EDITOR_BEND) || (end.x > start.x)) ? open : BLUEPRINT_EDITOR_BEND;
		editor_tool_point_t points[BLUEPRINT_EDITOR_CURVE_POINTS + 1] = { start };
		BlueprintEditorCurve(start, { start.x + open, start.y }, { end.x - open, end.y }, end, BLUEPRINT_EDITOR_CURVE_POINTS, points + 1);
		EditorToolDrawCurve(draw, points, ArrayCount(points), BlueprintEditorWireThickness(blueprint_editor, blueprint_editor->b_wire_value), color);
	}
}

/////////////////////
//// Several boxes at once

global_f b32
BlueprintEditorIsPicked(blueprint_editor_t *blueprint_editor, u32 id)
{
	return BlueprintEditorIsPlacePicked(blueprint_editor, id, false);
}

/** If this box, or this bridge, is picked, by itself or with others. */
internal_f b32
BlueprintEditorIsPlacePicked(blueprint_editor_t *blueprint_editor, u32 id, b32 b_reroute)
{
	b32 b_picked = (id != 0) && ((b_reroute ? blueprint_editor->reroute_selected : blueprint_editor->selected) == id);
	for(u32 idx = 0;
		!b_picked && (idx < blueprint_editor->picked_count);
		++idx)
	{
		b_picked = (blueprint_editor->picked[idx].id == id) && ((blueprint_editor->picked[idx].b_reroute != 0) == (b_reroute != 0));
	}
	return b_picked;
}

/** Where a box or a bridge is, to read it and to move it. False if it is not there any more. */
internal_f b32
BlueprintEditorFindPlace(blueprint_editor_t *blueprint_editor, blueprint_editor_picked_t *picked, f32 **x, f32 **y)
{
	blueprint_node_t *node = picked->b_reroute ? 0 : BlueprintFindNode(blueprint_editor->working, picked->id);
	blueprint_reroute_t *reroute = picked->b_reroute ? BlueprintEditorFindReroute(blueprint_editor->working, picked->id) : 0;
	*x = node ? &node->x : (reroute ? &reroute->x : 0);
	*y = node ? &node->y : (reroute ? &reroute->y : 0);
	return *x != 0;
}

/** What is picked makes sense: what went (undone) is not, one alone is `selected` (or `reroute_selected`), and one picked by itself leaves the others. */
internal_f void
BlueprintEditorCheckPicked(blueprint_editor_t *blueprint_editor)
{
	u32 count = 0;
	for(u32 idx = 0;
		(blueprint_editor->selected == 0) && (blueprint_editor->reroute_selected == 0) && (idx < blueprint_editor->picked_count);
		++idx)
	{
		f32 *x = 0;
		f32 *y = 0;
		if(BlueprintEditorFindPlace(blueprint_editor, &blueprint_editor->picked[idx], &x, &y))
		{
			blueprint_editor->picked[count++] = blueprint_editor->picked[idx];
		}
	}
	blueprint_editor->picked_count = count;
	if(count == 1)
	{
		u32 *alone = blueprint_editor->picked[0].b_reroute ? &blueprint_editor->reroute_selected : &blueprint_editor->selected;
		*alone = blueprint_editor->picked[0].id;
		blueprint_editor->picked_count = 0;
	}
	if((blueprint_editor->comment_selected != 0) &&
	   (blueprint_editor->working->comments[blueprint_editor->comment_selected - 1].width <= 0.0f))
	{
		blueprint_editor->comment_selected = 0;
	}

	// The bridge: undone, or a box was picked after it.
	if((blueprint_editor->selected != 0) || !BlueprintEditorFindReroute(blueprint_editor->working, blueprint_editor->reroute_selected))
	{
		blueprint_editor->reroute_selected = 0;
	}
}

/** With Ctrl: this box too, or not any more. */
internal_f void
BlueprintEditorPickOther(blueprint_editor_t *blueprint_editor, u32 id, b32 b_reroute)
{
	// The one that was picked by itself is the first of them.
	blueprint_editor_picked_t alone = { blueprint_editor->selected };
	if(blueprint_editor->reroute_selected != 0)
	{
		alone = { blueprint_editor->reroute_selected, true };
	}
	u32 count = blueprint_editor->picked_count;
	BlueprintEditorPickNothing(blueprint_editor);
	if(alone.id != 0)
	{
		blueprint_editor->picked[0] = alone;
		count = 1;
	}
	u32 left = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if((blueprint_editor->picked[idx].id != id) || ((blueprint_editor->picked[idx].b_reroute != 0) != (b_reroute != 0)))
		{
			blueprint_editor->picked[left++] = blueprint_editor->picked[idx];
		}
	}
	if(left == count)
	{
		blueprint_editor->picked[left++] = { id, b_reroute };
	}
	blueprint_editor->picked_count = left;
	BlueprintEditorCheckPicked(blueprint_editor);
}

global_f void
BlueprintEditorPickRect(blueprint_editor_t *blueprint_editor, ui_rect_t rect)
{
	BlueprintEditorPickNothing(blueprint_editor);
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		ui_rect_t box = BlueprintEditorNodeRect(blueprint_editor, node);
		if((box.x0 < rect.x1) && (box.x1 > rect.x0) && (box.y0 < rect.y1) && (box.y1 > rect.y0))
		{
			blueprint_editor->picked[blueprint_editor->picked_count++] = { node->id };
		}
	}

	// And the bridges.
	for(u32 idx = 0;
		(idx < BLUEPRINT_REROUTES_MAX) && (blueprint_editor->working->reroutes[idx].id != 0);
		++idx)
	{
		blueprint_reroute_t *reroute = &blueprint_editor->working->reroutes[idx];
		ui_rect_t at = BlueprintEditorToWindow(blueprint_editor, reroute->x, reroute->y, 0.0f, 0.0f);
		if((at.x0 >= rect.x0) && (at.x0 <= rect.x1) && (at.y0 >= rect.y0) && (at.y0 <= rect.y1))
		{
			blueprint_editor->picked[blueprint_editor->picked_count++] = { reroute->id, true };
		}
	}
	BlueprintEditorCheckPicked(blueprint_editor);
}

/** Where these boxes are now, to move them from there. */
internal_f void
BlueprintEditorKeepPlaces(blueprint_editor_t *blueprint_editor, blueprint_editor_picked_t *boxes, u32 count)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		f32 *x = 0;
		f32 *y = 0;
		if(BlueprintEditorFindPlace(blueprint_editor, &boxes[idx], &x, &y))
		{
			boxes[idx].x = *x;
			boxes[idx].y = *y;
		}
	}
}

/** The boxes, this far from where they were. */
internal_f void
BlueprintEditorMovePlaces(blueprint_editor_t *blueprint_editor, blueprint_editor_picked_t *boxes, u32 count, f32 x, f32 y)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		f32 *place_x = 0;
		f32 *place_y = 0;
		if(BlueprintEditorFindPlace(blueprint_editor, &boxes[idx], &place_x, &place_y))
		{
			*place_x = F32Round(boxes[idx].x + x);
			*place_y = F32Round(boxes[idx].y + y);
		}
	}
}

/** The ids of the boxes picked, one or several, in arena; not the bridges. */
internal_f u32*
BlueprintEditorPickedIds(arena_t *arena, blueprint_editor_t *blueprint_editor, u32 *count)
{
	u32 *ids = push_array(arena, BLUEPRINT_NODES_MAX, u32);
	*count = 0;
	for(u32 idx = 0;
		idx < blueprint_editor->picked_count;
		++idx)
	{
		if(!blueprint_editor->picked[idx].b_reroute)
		{
			ids[(*count)++] = blueprint_editor->picked[idx].id;
		}
	}
	if((*count == 0) && BlueprintFindNode(blueprint_editor->working, blueprint_editor->selected))
	{
		ids[(*count)++] = blueprint_editor->selected;
	}
	return ids;
}

/** The id that a box of the clipboard has when its first one is first_id, 0 if it was not copied. */
internal_f u32
BlueprintEditorPastedId(blueprint_clipboard_t *clipboard, u32 id, u32 first_id)
{
	for(u32 idx = 0;
		idx < clipboard->node_count;
		++idx)
	{
		if(clipboard->nodes[idx].id == id)
		{
			return first_id + idx;
		}
	}
	return 0;
}

/** The same of a bridge. */
internal_f u32
BlueprintEditorPastedReroute(blueprint_clipboard_t *clipboard, u32 id, u32 first_id)
{
	for(u32 idx = 0;
		(id != 0) && (idx < clipboard->reroute_count);
		++idx)
	{
		if(clipboard->reroutes[idx].id == id)
		{
			return first_id + idx;
		}
	}
	return 0;
}

/** The boxes picked, the bridges between them and the properties they use, into a clipboard. */
internal_f void
BlueprintEditorCopyTo(blueprint_editor_t *blueprint_editor, blueprint_clipboard_t *clipboard)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 *ids = BlueprintEditorPickedIds(temp_arena, blueprint_editor, &count);
	*clipboard = {};
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, ids[idx]);
		if(!node)
		{
			continue;
		}
		clipboard->nodes[clipboard->node_count++] = *node;

		// Its property, if it is not there yet.
		blueprint_property_t *property = BlueprintFindProperty(blueprint_editor->working, BlueprintEditorNodeProperty(node));
		b32 b_there = !property;
		for(u32 other = 0;
			!b_there && (other < clipboard->property_count);
			++other)
		{
			b_there = NameEquals(clipboard->properties[other].name, property->name);
		}
		if(!b_there)
		{
			clipboard->properties[clipboard->property_count++] = *property;
		}
	}

	// The bridges of the wires that come whole: with their two boxes. Several share some.
	blueprint_asset_t *working = blueprint_editor->working;
	for(u32 idx = 0;
		idx < clipboard->node_count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_node_t *node = BlueprintFindNode(working, clipboard->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS].id);
		blueprint_editor_wire_t wire;
		if(!BlueprintEditorFindWire(working, node, idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire) ||
		   (BlueprintEditorPastedId(clipboard, wire.from->id, 1) == 0) || (BlueprintEditorPastedId(clipboard, wire.to->id, 1) == 0))
		{
			continue;
		}
		blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
		u32 reroute_count = BlueprintEditorWireReroutes(working, *wire.through, reroutes);
		for(u32 at = 0;
			at < reroute_count;
			++at)
		{
			if(BlueprintEditorPastedReroute(clipboard, reroutes[at]->id, 1) == 0)
			{
				clipboard->reroutes[clipboard->reroute_count++] = *reroutes[at];
			}
		}
	}
}

/** What a clipboard has, with its top left box at (x, y) of the graph. */
internal_f b32
BlueprintEditorPasteFrom(blueprint_editor_t *blueprint_editor, blueprint_clipboard_t *clipboard, f32 x, f32 y)
{
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	if(NameIsNone(blueprint_editor->file) || (clipboard->node_count == 0))
	{
		return false;
	}
	if(count + clipboard->node_count > BLUEPRINT_NODES_MAX)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for %u more boxes (BLUEPRINT_NODES_MAX is %u)", clipboard->node_count, BLUEPRINT_NODES_MAX);
		return false;
	}

	// The properties they use, if there is none with that name.
	for(u32 idx = 0;
		idx < clipboard->property_count;
		++idx)
	{
		u32 property_count = BlueprintEditorPropertyCount(blueprint_editor);
		if(BlueprintFindProperty(blueprint_editor->working, clipboard->properties[idx].name))
		{
			continue;
		}
		if(property_count == BLUEPRINT_PROPERTIES_MAX)
		{
			EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "No room for the property %s", NameText(clipboard->properties[idx].name));
			break;
		}
		blueprint_editor->working->properties[property_count] = clipboard->properties[idx];
	}

	// Ids that nobody has, and the corner of what comes.
	u32 first_id = 1;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u32 other = blueprint_editor->working->nodes[idx].id;
		first_id = (other >= first_id) ? (other + 1) : first_id;
	}
	f32 left = clipboard->nodes[0].x;
	f32 top = clipboard->nodes[0].y;
	for(u32 idx = 0;
		idx < clipboard->node_count;
		++idx)
	{
		left = (clipboard->nodes[idx].x < left) ? clipboard->nodes[idx].x : left;
		top = (clipboard->nodes[idx].y < top) ? clipboard->nodes[idx].y : top;
	}

	// The bridges, with ids that nobody has either. If there is no room for all, none: the wires go straight.
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_reroute_t *reroutes = blueprint_editor->working->reroutes;
	u32 reroute_count = 0;
	u32 first_reroute = 1;
	while((reroute_count < BLUEPRINT_REROUTES_MAX) && (reroutes[reroute_count].id != 0))
	{
		first_reroute = (reroutes[reroute_count].id >= first_reroute) ? (reroutes[reroute_count].id + 1) : first_reroute;
		++reroute_count;
	}
	b32 b_reroutes = (reroute_count + clipboard->reroute_count <= BLUEPRINT_REROUTES_MAX);
	if(!b_reroutes)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "No room for %u more bridges (BLUEPRINT_REROUTES_MAX is %u): the wires came without them",
		                clipboard->reroute_count, BLUEPRINT_REROUTES_MAX);
	}
	for(u32 idx = 0;
		b_reroutes && (idx < clipboard->reroute_count);
		++idx)
	{
		blueprint_reroute_t *reroute = &clipboard->reroutes[idx];
		reroutes[reroute_count + idx] = { first_reroute + idx, F32Round(x + reroute->x - left), F32Round(y + reroute->y - top),
		                                  BlueprintEditorPastedReroute(clipboard, reroute->through, first_reroute) };
		blueprint_editor->picked[blueprint_editor->picked_count++] = { first_reroute + idx, true };
	}

	// The boxes: a wire to one that did not come is cut.
	for(u32 idx = 0;
		idx < clipboard->node_count;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[count + idx];
		*node = clipboard->nodes[idx];
		node->id = first_id + idx;
		node->x = F32Round(x + node->x - left);
		node->y = F32Round(y + node->y - top);
		for(u32 output = 0;
			output < ArrayCount(node->next);
			++output)
		{
			node->next[output] = BlueprintEditorPastedId(clipboard, node->next[output], first_id);
			b32 b_through = b_reroutes && (node->next[output] != 0);
			node->next_through[output] = b_through ? BlueprintEditorPastedReroute(clipboard, node->next_through[output], first_reroute) : 0;
		}
		for(u32 at = ArrayCount(node->values);
			at > 0;
			--at)
		{
			// From the last one: one that goes moves the ones after it.
			blueprint_value_t *value = &node->values[at - 1];
			if(NameIsNone(value->name) || (value->from == 0))
			{
				continue;
			}
			u32 from = BlueprintEditorPastedId(clipboard, value->from, first_id);
			if(from != 0)
			{
				value->from = from;
				value->through = b_reroutes ? BlueprintEditorPastedReroute(clipboard, value->through, first_reroute) : 0;
			}
			else
			{
				BlueprintNodeWireValue(node, value->name, 0, NAME_NONE);
			}
		}
		blueprint_editor->picked[blueprint_editor->picked_count++] = { node->id };
	}
	BlueprintEditorCheckPicked(blueprint_editor);
	return true;
}

global_f void
BlueprintEditorCopy(blueprint_editor_t *blueprint_editor)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	BlueprintEditorPickedIds(temp_arena, blueprint_editor, &count);
	if(count == 0)
	{
		return; // what was copied before stays
	}
	BlueprintEditorCopyTo(blueprint_editor, &g_blueprint_clipboard);
	EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Log, "Copied: %u box%s", g_blueprint_clipboard.node_count,
	                (char*)((g_blueprint_clipboard.node_count == 1) ? "" : "es"));
}

global_f b32
BlueprintEditorPaste(blueprint_editor_t *blueprint_editor, f32 x, f32 y)
{
	return BlueprintEditorPasteFrom(blueprint_editor, &g_blueprint_clipboard, x, y);
}

/** Another one of each box picked, a bit further: several, with the wires between them; one alone, with the values it takes. */
internal_f void
BlueprintEditorDuplicatePicked(blueprint_editor_t *blueprint_editor)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 *ids = BlueprintEditorPickedIds(temp_arena, blueprint_editor, &count);
	if(count < 2)
	{
		BlueprintEditorDuplicateNode(blueprint_editor, (count == 1) ? ids[0] : 0);
		return;
	}
	blueprint_clipboard_t *clipboard = push_struct(temp_arena, blueprint_clipboard_t);
	BlueprintEditorCopyTo(blueprint_editor, clipboard);
	f32 left = clipboard->nodes[0].x;
	f32 top = clipboard->nodes[0].y;
	for(u32 idx = 0;
		idx < clipboard->node_count;
		++idx)
	{
		left = (clipboard->nodes[idx].x < left) ? clipboard->nodes[idx].x : left;
		top = (clipboard->nodes[idx].y < top) ? clipboard->nodes[idx].y : top;
	}
	BlueprintEditorPasteFrom(blueprint_editor, clipboard, left + 24.0f, top + 24.0f);
}

/** What is picked goes: boxes, bridges (their wires stay) or a comment. */
internal_f void
BlueprintEditorDeletePicked(blueprint_editor_t *blueprint_editor)
{
	if(blueprint_editor->comment_selected != 0)
	{
		BlueprintEditorDeleteComment(blueprint_editor, blueprint_editor->comment_selected - 1);
		return;
	}
	if(blueprint_editor->reroute_selected != 0)
	{
		BlueprintEditorDeleteReroute(blueprint_editor, blueprint_editor->reroute_selected);
		return;
	}
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 *ids = BlueprintEditorPickedIds(temp_arena, blueprint_editor, &count);

	// The bridges first: they are put straight while their wires are there.
	u32 picked_count = blueprint_editor->picked_count;
	for(u32 idx = 0;
		idx < picked_count;
		++idx)
	{
		if(blueprint_editor->picked[idx].b_reroute)
		{
			BlueprintEditorDeleteReroute(blueprint_editor, blueprint_editor->picked[idx].id);
		}
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		BlueprintEditorDeleteNode(blueprint_editor, ids[idx]);
	}
	blueprint_editor->picked_count = 0;
}

/** Every wire of the boxes picked. */
internal_f void
BlueprintEditorCutPicked(blueprint_editor_t *blueprint_editor)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 *ids = BlueprintEditorPickedIds(temp_arena, blueprint_editor, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, ids[idx]);
		if(node)
		{
			BlueprintEditorCutWires(blueprint_editor, node);
		}
	}
}

global_f blueprint_comment_t*
BlueprintEditorAddComment(blueprint_editor_t *blueprint_editor, f32 x, f32 y)
{
	blueprint_comment_t *comments = blueprint_editor->working->comments;
	u32 count = 0;
	while((count < BLUEPRINT_COMMENTS_MAX) && (comments[count].width > 0.0f))
	{
		++count;
	}
	if(NameIsNone(blueprint_editor->file) || (count == BLUEPRINT_COMMENTS_MAX))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for more comments (BLUEPRINT_COMMENTS_MAX is %u)", BLUEPRINT_COMMENTS_MAX);
		return 0;
	}

	// Round the boxes picked, its title over them.
	SCRATCH_ARENA(&g_memory.transient);
	u32 picked_count = 0;
	u32 *ids = BlueprintEditorPickedIds(temp_arena, blueprint_editor, &picked_count);
	ui_rect_t round = { x, y, x + 320.0f, y + 180.0f };
	b32 b_first = true;
	for(u32 idx = 0;
		idx < picked_count + blueprint_editor->picked_count;
		++idx)
	{
		// The boxes, and after them the bridges that are picked with them.
		blueprint_editor_picked_t *picked = (idx >= picked_count) ? &blueprint_editor->picked[idx - picked_count] : 0;
		blueprint_reroute_t *reroute = (picked && picked->b_reroute) ? BlueprintEditorFindReroute(blueprint_editor->working, picked->id) : 0;
		if(picked && !reroute)
		{
			continue;
		}
		blueprint_node_t *node = picked ? 0 : BlueprintFindNode(blueprint_editor->working, ids[idx]);
		ui_rect_t box = reroute ? ui_rect_t{ reroute->x - BLUEPRINT_EDITOR_COMMENT_AROUND, reroute->y - BLUEPRINT_EDITOR_COMMENT_AROUND - BLUEPRINT_EDITOR_NODE_ROW,
		                                     reroute->x + BLUEPRINT_EDITOR_COMMENT_AROUND, reroute->y + BLUEPRINT_EDITOR_COMMENT_AROUND } : ui_rect_t{ node->x - BLUEPRINT_EDITOR_COMMENT_AROUND, node->y - BLUEPRINT_EDITOR_COMMENT_AROUND - BLUEPRINT_EDITOR_NODE_ROW,
		                  node->x + BLUEPRINT_EDITOR_NODE_WIDTH + BLUEPRINT_EDITOR_COMMENT_AROUND,
		                  node->y + BlueprintEditorNodeHeight(blueprint_editor, node) + BLUEPRINT_EDITOR_COMMENT_AROUND };
		if(b_first)
		{
			round = box;
			b_first = false;
		}
		round.x0 = (box.x0 < round.x0) ? box.x0 : round.x0;
		round.y0 = (box.y0 < round.y0) ? box.y0 : round.y0;
		round.x1 = (box.x1 > round.x1) ? box.x1 : round.x1;
		round.y1 = (box.y1 > round.y1) ? box.y1 : round.y1;
	}
	comments[count] = { NAME_NONE, F32Round(round.x0), F32Round(round.y0), F32Round(round.x1 - round.x0), F32Round(round.y1 - round.y0) };
	BlueprintEditorPickNothing(blueprint_editor);
	blueprint_editor->comment_selected = count + 1;
	blueprint_editor->b_comment_new = true;
	return &comments[count];
}

global_f void
BlueprintEditorDeleteComment(blueprint_editor_t *blueprint_editor, u32 idx)
{
	blueprint_comment_t *comments = blueprint_editor->working->comments;
	for(u32 at = idx;
		at + 1 < BLUEPRINT_COMMENTS_MAX;
		++at)
	{
		comments[at] = comments[at + 1];
	}
	comments[BLUEPRINT_COMMENTS_MAX - 1] = {};
	blueprint_editor->comment_selected = 0;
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

/** No wire is being pulled. */
internal_f void
BlueprintEditorReleaseWire(blueprint_editor_t *blueprint_editor)
{
	blueprint_editor->wire_from = 0;
	blueprint_editor->b_wire_value = false;
	blueprint_editor->b_wire_taken = false;
	blueprint_editor->wire_through = 0;
	blueprint_editor->b_wire_menu = false;
	blueprint_editor->wire_to = 0;
	blueprint_editor->wire_parameter = NAME_NONE;
}

/** The menu of the functions there are, at the mouse: the one picked is a box there. */
internal_f void
BlueprintEditorOpenMenu(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_editor->menu_node = 0;
	blueprint_editor->menu_x = blueprint_editor->mouse_x;
	blueprint_editor->menu_y = blueprint_editor->mouse_y;
	BlueprintEditorToGraph(blueprint_editor, &blueprint_editor->menu_x, &blueprint_editor->menu_y);
	blueprint_editor->b_menu_opened = true;
	blueprint_editor->b_menu_others = false;
	blueprint_editor->menu_category = NAME_NONE;
	blueprint_editor->search[0] = 0;
	UIPopupOpen(ui, UIKeyFromString(0, "###blueprint_menu"));
}

/** The wire being pulled goes to this box: a value to this parameter, or what comes after (b_stops: to stop that loop). With the bridges it has: the
 * ones of where it was taken off, or up to the one it is pulled from. */
internal_f void
BlueprintEditorConnectPulled(blueprint_editor_t *blueprint_editor, u32 to, name_t parameter, b32 b_stops)
{
	blueprint_node_t *from = BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_from);
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, to);
	if(blueprint_editor->b_wire_value)
	{
		if(BlueprintEditorConnectValue(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_value, to, parameter))
		{
			BlueprintFindValue(node, NameText(parameter))->through = blueprint_editor->wire_through;
		}
	}
	else if(BlueprintEditorConnect(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_output, to, b_stops) &&
	        (blueprint_editor->wire_through != 0))
	{
		from->next_through[blueprint_editor->wire_output] = blueprint_editor->wire_through;
	}
}

/** What this box gives that fits in the parameter that a wire is being pulled from: its result, or the first of its lines that does; the one of the line
 * `row` before the others (-1 = none). False if nothing does. */
internal_f b32
BlueprintEditorFindGiven(blueprint_editor_t *blueprint_editor, blueprint_node_t *source, s32 row, name_t *given)
{
	blueprint_inputs_t inputs;
	blueprint_function_desc_t *function = 0;
	member_definition *member = BlueprintEditorPulledParameter(blueprint_editor, &inputs, &function);
	if(!member || (source->id == blueprint_editor->wire_to))
	{
		return false;
	}
	b32 b_found = (BlueprintEditorKind(source)->kind == BlueprintFunction_Value) && BlueprintWireFits(blueprint_editor->working, source, NAME_NONE, function, member);
	*given = NAME_NONE;
	blueprint_editor_line_t line;
	for(u32 idx = 0;
		BlueprintEditorLine(blueprint_editor, source, idx, &line);
		++idx)
	{
		b32 b_gives = line.b_gives || (BlueprintEditorKind(source)->kind == BlueprintFunction_Event);
		if(!b_gives || (b_found && ((s32)idx != row)))
		{
			continue;
		}
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		name_t name = NameFromText(blueprint_editor->string_table, BlueprintEditorLineName(&line, text, sizeof(text)));
		if(BlueprintWireFits(blueprint_editor->working, source, name, function, member))
		{
			*given = name;
			b_found = true;
		}
	}
	return b_found;
}

/** A box of this function could give what the parameter that a wire is being pulled from needs: the ones that give a value. */
internal_f b32
BlueprintEditorFunctionGives(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function)
{
	if((function->kind != BlueprintFunction_Value) && !BlueprintFunctionMakes(function))
	{
		return false; // an event would begin another blueprint, and a loop gives its element only in its turns
	}
	blueprint_node_t node = {};
	node.function = NameFromText(blueprint_editor->string_table, function->name);
	name_t given;
	return BlueprintEditorFindGiven(blueprint_editor, &node, -1, &given);
}

/** The one pulled from a parameter is let go of: on a box that gives what it needs, it is joined; on nothing, the menu has who could. */
internal_f void
BlueprintEditorDropWireTo(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_node_t *under = BlueprintEditorNodeUnderMouse(blueprint_editor);
	ui_rect_t graph = blueprint_editor->graph_rect;
	b32 b_in_graph = (blueprint_editor->mouse_x >= graph.x0) && (blueprint_editor->mouse_x < graph.x1) &&
	                 (blueprint_editor->mouse_y >= graph.y0) && (blueprint_editor->mouse_y < graph.y1);
	if(!under && b_in_graph)
	{
		BlueprintEditorOpenMenu(blueprint_editor, ui);
		blueprint_editor->b_wire_menu = true;
		return;
	}
	if(under && (under->id != blueprint_editor->wire_to))
	{
		s32 row = (s32)((blueprint_editor->mouse_y - BlueprintEditorNodeRect(blueprint_editor, under).y0) / (BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor)));
		name_t given;
		if(BlueprintEditorFindGiven(blueprint_editor, under, row - (s32)BlueprintEditorFirstValueRow(under), &given))
		{
			BlueprintEditorConnectValue(blueprint_editor, under->id, given, blueprint_editor->wire_to, blueprint_editor->wire_parameter);
		}
		else
		{
			char shown[BLUEPRINT_EDITOR_TEXT_MAX];
			EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "\"%s\" gives nothing that fits there", BlueprintEditorNodeName(under, shown, sizeof(shown)));
		}
	}
	BlueprintEditorReleaseWire(blueprint_editor);
}

/** The wire was let go of: on another box, it goes there; on nothing, the menu opens with what it fits in, and until one is picked nothing
 * changes. One that brings a value goes to the parameter in whose line it is left, and otherwise nowhere. */
internal_f void
BlueprintEditorDropWire(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_node_t *under = BlueprintEditorNodeUnderMouse(blueprint_editor);
	ui_rect_t graph = blueprint_editor->graph_rect;
	b32 b_in_graph = (blueprint_editor->mouse_x >= graph.x0) && (blueprint_editor->mouse_x < graph.x1) &&
	                 (blueprint_editor->mouse_y >= graph.y0) && (blueprint_editor->mouse_y < graph.y1);
	if(!under && b_in_graph && !blueprint_editor->b_wire_taken)
	{
		BlueprintEditorOpenMenu(blueprint_editor, ui);
		blueprint_editor->b_wire_menu = true;
		return;
	}
	if(under && !blueprint_editor->b_wire_value)
	{
		// The left half of the line of "Stop" of a loop stops it; the rest of any box, what goes on to it.
		ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, under);
		f32 row = (blueprint_editor->mouse_y - rect.y0) / (BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor));
		b32 b_stops = BlueprintNodeIsLoop(under) && (row >= BLUEPRINT_EDITOR_STOP_ROW) && (row < BLUEPRINT_EDITOR_STOP_ROW + 1.0f) &&
		              (blueprint_editor->mouse_x < (rect.x0 + rect.x1) * 0.5f);
		BlueprintEditorConnectPulled(blueprint_editor, under->id, NAME_NONE, b_stops);
	}
	else if(under)
	{
		s32 row = (s32)((blueprint_editor->mouse_y - BlueprintEditorNodeRect(blueprint_editor, under).y0) /
		                (BLUEPRINT_EDITOR_NODE_ROW * BlueprintEditorScale(blueprint_editor)));
		s32 idx = row - (s32)BlueprintEditorFirstValueRow(under);
		blueprint_editor_line_t line;
		name_t parameter = NAME_NONE;
		if((idx == -1) && BlueprintEditorHasTarget(under))
		{
			parameter = NameFromText(blueprint_editor->string_table, BlueprintEditorTargetName(under));
		}
		else if((idx >= 0) && BlueprintEditorLine(blueprint_editor, under, (u32)idx, &line) && !line.of && (!line.b_gives || (BlueprintEditorKind(under)->kind == BlueprintFunction_Event)))
		{
			char name[BLUEPRINT_EDITOR_TEXT_MAX];
			parameter = NameFromText(blueprint_editor->string_table, BlueprintEditorLineName(&line, name, sizeof(name)));
		}

		if(!NameIsNone(parameter))
		{
			BlueprintEditorConnectPulled(blueprint_editor, under->id, parameter, false);
		}
	}
	BlueprintEditorReleaseWire(blueprint_editor);
}

/** The square of a list: cut in three, one over the other, whether it is full or not. */
internal_f void
BlueprintEditorDrawListSquare(ui_draw_list_t *draw, ui_box_t *box)
{
	// Two lines across it: dark ones if it is full, of its border if it is empty.
	ui_color_t color = (box->background_color == box->border_color) ? UI_COLOR(20, 20, 26, 255) : box->border_color;
	f32 third = (box->rect.y1 - box->rect.y0) / 3.0f;
	for(u32 idx = 1;
		idx <= 2;
		++idx)
	{
		f32 y = F32Round(box->rect.y0 + third * (f32)idx);
		UIDrawRect(draw, { box->rect.x0 + 1.0f, y, box->rect.x1 - 1.0f, y + 1.0f }, color);
	}
}

/** The square of a value: of a parameter or, with b_gives, of something the box gives (its result, parameter = NAME_NONE). A wire is pulled from the ones that give it; from
 * one that has a wire, that wire is taken off; the right button cuts it. While one is pulled, only the ones where it fits have their colour. */
internal_f void
BlueprintEditorBuildValueSquare(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, name_t parameter, u32 meta_type, b32 b_gives, b32 b_list = false,
                                member_definition *member = 0)
{
	b_list = b_list || (meta_type == MetaType_blueprint_list_t);
	blueprint_value_t *value = b_gives ? 0 : BlueprintFindValue(node, NameText(parameter));
	b32 b_wired = value && (value->from != 0);

	// On the edge of the box, inside.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, node, parameter, &x, &y, b_gives);
	f32 side = BLUEPRINT_EDITOR_VALUE_HANDLE * BlueprintEditorScale(blueprint_editor);
	x += (b_gives ? (-side - 2.0f) : 2.0f) - rect.x0;
	y -= rect.y0 + side * 0.5f;
	char key[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(key, sizeof(key), (char*)(b_gives ? "###gives_%s" : "###value_%s"), NameIsNone(parameter) ? (char*)"" : NameText(parameter));
	ui_box_t *square = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key,
	                                { x, y, x + side, y + side });

	// Full: it gives a value, has one by a wire, or the one being pulled fits. Its border says its type, but where that one does not fit.
	ui_color_t color = BlueprintEditorTypeColor(meta_type);
	b32 b_pulling = (blueprint_editor->wire_from != 0) && blueprint_editor->b_wire_value;
	blueprint_node_t *source = b_pulling ? BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_from) : 0;
	b32 b_fits = !b_gives && source && (source != node) && (BlueprintNodeOutputType(blueprint_editor->working, source, blueprint_editor->wire_value) == meta_type);
	if(!b_gives && source && (source != node) && member)
	{
		b_fits = BlueprintWireFits(blueprint_editor->working, source, blueprint_editor->wire_value, BlueprintEditorFunction(node), member); // an object, to who makes one
	}
	b32 b_looked_for = (blueprint_editor->wire_to != 0) && !blueprint_editor->b_wire_menu;
	if(b_looked_for)
	{
		// From a parameter: the ones that give what it needs, and itself.
		blueprint_inputs_t inputs;
		blueprint_function_desc_t *function = 0;
		member_definition *needed = BlueprintEditorPulledParameter(blueprint_editor, &inputs, &function);
		b32 b_itself = !b_gives && (blueprint_editor->wire_to == node->id) && NameEquals(blueprint_editor->wire_parameter, parameter);
		b_fits = b_itself || (b_gives && needed && (blueprint_editor->wire_to != node->id) && BlueprintWireFits(blueprint_editor->working, node, parameter, function, needed));
	}
	square->background_color = ((b_gives && !b_looked_for) || b_wired || b_fits) ? color : ui->theme.field_background;
	square->border_color = ((b_pulling || b_looked_for) && !b_fits) ? ui->theme.border : color;
	square->custom_draw = b_list ? BlueprintEditorDrawListSquare : 0;

	ui_signal_t pull = UISignalFromBox(ui, square);
	if(pull.b_hovering)
	{
		blueprint_editor->hover_square = { (u32)(b_gives ? BlueprintEditorHover_Gives : BlueprintEditorHover_Value), node->id, 0, parameter };
	}
	if(pull.b_pressed)
	{
		blueprint_editor->selected = node->id;
	}
	if(pull.b_dragging && pull.b_drag_started && b_gives)
	{
		blueprint_editor->wire_from = node->id;
		blueprint_editor->b_wire_value = true;
		blueprint_editor->wire_value = parameter;
		blueprint_editor->b_wire_taken = false;
		blueprint_editor->wire_through = 0;
		blueprint_editor->b_wire_menu = false;
	}
	else if(pull.b_dragging && pull.b_drag_started && b_wired)
	{
		blueprint_editor->wire_from = value->from;
		blueprint_editor->b_wire_value = true;
		blueprint_editor->wire_value = value->output;
		blueprint_editor->b_wire_taken = true;
		blueprint_editor->wire_through = value->through;
		blueprint_editor->b_wire_menu = false;
		BlueprintNodeWireValue(node, parameter, 0, NAME_NONE);
	}
	else if(pull.b_dragging && pull.b_drag_started && (blueprint_editor->wire_from == 0) && (blueprint_editor->wire_to == 0))
	{
		// Nobody gives it: who does is looked for.
		blueprint_editor->wire_to = node->id;
		blueprint_editor->wire_parameter = parameter;
	}
	if(pull.b_released && b_pulling)
	{
		BlueprintEditorDropWire(blueprint_editor, ui);
	}
	else if(pull.b_released && (blueprint_editor->wire_to != 0))
	{
		BlueprintEditorDropWireTo(blueprint_editor, ui);
	}
	if(pull.b_right_clicked && b_gives)
	{
		BlueprintEditorCutValuesFrom(blueprint_editor, node->id, &parameter);
	}
	else if(pull.b_right_clicked && b_wired)
	{
		BlueprintNodeWireValue(node, parameter, 0, NAME_NONE);
	}
}

/** The square of a way out, on the right edge of its box: a wire is pulled from it, and the right button cuts it. */
internal_f void
BlueprintEditorBuildOutput(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, u32 output)
{
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorOutputPoint(blueprint_editor, node, output, &x, &y);
	x -= rect.x0;
	y -= rect.y0;
	f32 side = BLUEPRINT_EDITOR_HANDLE * BlueprintEditorScale(blueprint_editor);
	char key[32];
	text_format(key, sizeof(key), "###output_%u", output);
	ui_box_t *handle = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key,
	                                { x - side - 2.0f, y - side * 0.5f, x - 2.0f, y + side * 0.5f });
	ui_color_t color = BlueprintEditorOutputColor(BlueprintEditorKind(node), output);
	handle->background_color = node->next[output] ? color : ui->theme.button_background;
	handle->border_color = color;

	ui_signal_t pull = UISignalFromBox(ui, handle);
	if(pull.b_hovering)
	{
		blueprint_editor->hover_square = { BlueprintEditorHover_Output, node->id, output, NAME_NONE };
	}
	if(pull.b_pressed)
	{
		blueprint_editor->selected = node->id;
	}
	if(pull.b_dragging && pull.b_drag_started)
	{
		blueprint_editor->wire_from = node->id;
		blueprint_editor->wire_output = output;
		blueprint_editor->b_wire_value = false;
		blueprint_editor->b_wire_taken = false;
		blueprint_editor->b_wire_menu = false;
	}
	if(pull.b_released && (blueprint_editor->wire_from == node->id))
	{
		BlueprintEditorDropWire(blueprint_editor, ui);
	}
	if(pull.b_right_clicked)
	{
		node->next[output] = 0;
	}
}

/** A line of a box. Cut by the box, not by itself: every clip is a draw call, and there may be hundreds of lines. */
internal_f void
BlueprintEditorBuildRow(blueprint_editor_t *blueprint_editor, ui_state_t *ui, u32 row, char *text, ui_color_t color, b32 b_right, f32 indent = 0.0f)
{
	if(!k_blueprint_editor_zooms[blueprint_editor->zoom].b_text)
	{
		return;
	}
	f32 scale = BlueprintEditorScale(blueprint_editor);
	f32 top = F32Round(BLUEPRINT_EDITOR_NODE_ROW * scale * (f32)row);
	f32 right = (BLUEPRINT_EDITOR_NODE_WIDTH - 4.0f - (b_right ? BLUEPRINT_EDITOR_HANDLE : 0.0f)) * scale;
	f32 left = b_right ? (right - 40.0f * scale) : ((4.0f + indent) * scale);
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText, "", { left, top, right, top + F32Round(BLUEPRINT_EDITOR_NODE_ROW * scale) });
	if(b_right)
	{
		// A long one ("When it is done") begins before.
		f32 width = FontTextWidth(line->font, text, cstr_size(text)) + 2.0f * line->text_padding + 1.0f;
		if(width > (right - left))
		{
			left = (right - width > 4.0f * scale) ? (right - width) : (4.0f * scale);
			line->fixed_position[UIAxis_X] = left;
			line->pref_size[UIAxis_X] = UIPixels(right - left, 1.0f);
		}
	}
	EditorToolSetTextCut(ui, line, text, right - left - 2.0f * line->text_padding);
	line->text_color = color;
}

/** What gives the value of a wire, for people: "damage", or the name of the function. Into text. */
internal_f char*
BlueprintEditorGivenName(blueprint_node_t *source, blueprint_value_t *value, char *text, u32 text_size)
{
	name_t property = BlueprintEditorNodeProperty(source);
	if(!NameIsNone(property))
	{
		text_format(text, text_size, "%s", NameText(property));
		return text;
	}
	if(!NameIsNone(value->output) && !cstr_compare(NameText(value->output), (char*)BLUEPRINT_RESULT))
	{
		return EditorToolShownName(NameText(value->output), text, text_size);
	}
	return BlueprintEditorNodeName(source, text, text_size);
}

/** The loop of this box, if some actor is in it now (the first one that is); 0 if none. */
internal_f blueprint_loop_t*
BlueprintEditorLoopGoingOn(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager);
	for(u32 idx = 0;
		blueprint_manager && (idx < blueprint_manager->run_count);
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		blueprint_loop_t *loop = NameEquals(run->blueprint, blueprint_editor->file) ? BlueprintRunFindLoop(run, id) : 0;
		if(loop)
		{
			return loop;
		}
	}
	return 0;
}

/** The "Stop" of a loop: where a wire from one of its turns ends it. Right click: takes off the ones that come. */
internal_f void
BlueprintEditorBuildStop(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node)
{
	f32 scale = BlueprintEditorScale(blueprint_editor);
	f32 side = BLUEPRINT_EDITOR_VALUE_HANDLE * scale;
	f32 middle = BLUEPRINT_EDITOR_NODE_ROW * scale * (BLUEPRINT_EDITOR_STOP_ROW + 0.5f);
	ui_box_t *square = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, "###stop",
	                                { 2.0f, middle - side * 0.5f, 2.0f + side, middle + side * 0.5f });
	ui_signal_t signal = UISignalFromBox(ui, square);
	b32 b_cut = signal.b_right_clicked;
	if(signal.b_hovering)
	{
		blueprint_editor->hover_square = { BlueprintEditorHover_Stop, node->id, 0, NAME_NONE };
	}

	// If one comes: full.
	b32 b_wired = false;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_node_t *from = &blueprint_editor->working->nodes[idx];
		for(u32 output = 0;
			output < ArrayCount(from->next);
			++output)
		{
			if((from->next[output] == node->id) && from->b_next_stops[output])
			{
				from->next[output] = b_cut ? 0 : from->next[output];
				b_wired = b_wired || !b_cut;
			}
		}
	}
	square->background_color = b_wired ? BLUEPRINT_EDITOR_WIRE : ui->theme.button_background;
	square->border_color = BLUEPRINT_EDITOR_WIRE;
	BlueprintEditorBuildRow(blueprint_editor, ui, (u32)BLUEPRINT_EDITOR_STOP_ROW, (char*)"Stop", ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
}

/** What the mouse does to a box or a bridge: a press picks it (with Ctrl, with the others), and dragging moves everything that is picked. */
internal_f void
BlueprintEditorPickAndMove(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_signal_t *signal, u32 id, b32 b_reroute)
{
	// A click on one of several, not a drag: only this one.
	b32 b_drag = (signal->b_dragging || signal->b_released) && signal->b_drag_started;
	b32 b_only = signal->b_released && !b_drag && !ui->input.b_ctrl && (blueprint_editor->picked_count > 0);
	if(signal->b_pressed && ui->input.b_ctrl)
	{
		BlueprintEditorPickOther(blueprint_editor, id, b_reroute);
	}
	else if(b_only || (signal->b_pressed && !BlueprintEditorIsPlacePicked(blueprint_editor, id, b_reroute)))
	{
		BlueprintEditorPickNothing(blueprint_editor);
		u32 *alone = b_reroute ? &blueprint_editor->reroute_selected : &blueprint_editor->selected;
		*alone = id;
	}

	// Where it was, and where it is now.
	blueprint_editor_picked_t one = { id, b_reroute };
	f32 *x = 0;
	f32 *y = 0;
	if(!BlueprintEditorFindPlace(blueprint_editor, &one, &x, &y))
	{
		return;
	}
	if(signal->b_pressed)
	{
		blueprint_editor->drag_x = *x;
		blueprint_editor->drag_y = *y;
		BlueprintEditorKeepPlaces(blueprint_editor, blueprint_editor->picked, blueprint_editor->picked_count);
	}
	if(b_drag && BlueprintEditorIsPlacePicked(blueprint_editor, id, b_reroute))
	{
		f32 scale = BlueprintEditorScale(blueprint_editor);
		*x = F32Round(blueprint_editor->drag_x + signal->drag_delta_x / scale);
		*y = F32Round(blueprint_editor->drag_y + signal->drag_delta_y / scale);
		BlueprintEditorMovePlaces(blueprint_editor, blueprint_editor->picked, blueprint_editor->picked_count, signal->drag_delta_x / scale, signal->drag_delta_y / scale);
	}
}

/** How a way out of this box is called, of the ones that have two. */
internal_f char*
BlueprintEditorOutputName(blueprint_node_t *node, u32 output)
{
	for(u32 idx = 0;
		!NameIsNone(node->function) && (idx < (ArrayCount(k_blueprint_editor_outputs)));
		++idx)
	{
		if(cstr_compare(NameText(node->function), k_blueprint_editor_outputs[idx].function))
		{
			return k_blueprint_editor_outputs[idx].outputs[output];
		}
	}
	return BlueprintEditorKind(node)->outputs[output];
}

/** What it shows under its title. */
internal_f void
BlueprintEditorBuildRows(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node)
{
	u32 row = 1;
	if(BlueprintEditorKind(node)->output_count > 1)
	{
		// Of a loop that is going on, which turn it is in.
		char each[BLUEPRINT_EDITOR_TEXT_MAX];
		blueprint_loop_t *loop = BlueprintEditorLoopGoingOn(blueprint_editor, node->id);
		text_format(each, sizeof(each), (char*)(loop ? "%s (%u of %u)" : "%s"), BlueprintEditorOutputName(node, 0), loop ? (u32)loop->index + 1 : 0,
		            loop ? loop->count : 0);
		if(BlueprintEditorKind(node)->kind == BlueprintFunction_Loop)
		{
			BlueprintEditorBuildStop(blueprint_editor, ui, node);
		}
		BlueprintEditorBuildRow(blueprint_editor, ui, row++, each, BLUEPRINT_EDITOR_YES, true);
		BlueprintEditorBuildRow(blueprint_editor, ui, row++, BlueprintEditorOutputName(node, 1), BLUEPRINT_EDITOR_NO, true);
	}
	char text[BLUEPRINT_EDITOR_TEXT_MAX];
	if(BlueprintEditorHasTarget(node))
	{
		// Whom it is about: who a wire brings, another one by its name, or itself.
		char *target_name = BlueprintEditorTargetName(node);
		b32 b_widget = cstr_compare(target_name, (char*)BLUEPRINT_TARGET_WIDGET);
		name_t target = NameFromText(blueprint_editor->string_table, target_name);
		blueprint_value_t *value = BlueprintFindValue(node, target_name);
		blueprint_node_t *source = value ? BlueprintFindNode(blueprint_editor->working, value->from) : 0;
		b32 b_itself = !source && NameIsNone(node->target);
		char given[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "of %s", source ? BlueprintEditorGivenName(source, value, given, sizeof(given)) :
		            b_itself ? (char*)(b_widget ? "this widget" : "itself") : NameText(node->target));
		BlueprintEditorBuildRow(blueprint_editor, ui, row++, text, b_itself ? ui->theme.text_weak : ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, target, b_widget ? MetaType_widget_handle_t : MetaType_actor_handle_t, false);
	}
	type_definition *type = BlueprintEditorParameters(node);
	b32 b_event = (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	blueprint_editor_line_t line;
	for(u32 idx = 0;
		BlueprintEditorLine(blueprint_editor, node, idx, &line);
		++idx)
	{
		// Part of a struct it gives: only its name, and its square.
		member_definition *member = line.member;
		char wire_name[BLUEPRINT_EDITOR_TEXT_MAX];
		name_t gives = NameFromText(blueprint_editor->string_table, BlueprintEditorLineName(&line, wire_name, sizeof(wire_name)));
		if(line.b_gives && (line.of || !b_event))
		{
			b32 b_result = (member == &line.of_loop) && cstr_compare(member->name, (char*)BLUEPRINT_RESULT);
			EditorToolShownName((char*)member->name, text, sizeof(text));
			BlueprintEditorBuildRow(blueprint_editor, ui, row++, b_result ? BlueprintEditorTypeName(member->meta_type, wire_name, sizeof(wire_name)) : text, ui->theme.text, false,
			                        BLUEPRINT_EDITOR_VALUE_HANDLE);
			BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, gives, member->meta_type, true, (member->flags & MemberFlag_IsArray) != 0);
			continue;
		}
		blueprint_value_t *value = line.b_input ? BlueprintFindInputValue(node, &line.input) : BlueprintFindValue(node, wire_name);
		blueprint_node_t *source = value ? BlueprintFindNode(blueprint_editor->working, value->from) : 0;
		b32 b_wait = !line.b_input && cstr_compare(member->name, (char*)BLUEPRINT_WAIT);
		b32 b_in_struct = !line.b_input && !b_wait; // where the visits keep what it was
		char name[BLUEPRINT_EDITOR_TEXT_MAX];
		EditorToolShownName(b_wait ? (char*)BLUEPRINT_EDITOR_WAIT : (char*)member->name, name, sizeof(name));
		if(source)
		{
			// By a wire: from whom and, a moment after it is done, what it was.
			blueprint_visit_t *visit = BlueprintEditorLastVisit(blueprint_editor, node->id);
			char calculated[BLUEPRINT_VALUE_TEXT_MAX] = {};
			if(visit && b_in_struct && (ReflectionFindType(visit->parameters_type) == type) && (BlueprintEditorNodeLight(blueprint_editor, node->id, 0) > 0.0f))
			{
				BlueprintWriteValueText(member, visit->parameters, calculated, sizeof(calculated));
				// An actor, by its name if it has one.
				actor_t *actor = (member->meta_type == MetaType_actor_handle_t) ?
				                 ActorManagerFindActor(SUBSYSTEM(blueprint_editor->shared_data, ActorManager), *(actor_handle_t*)((u8*)visit->parameters + member->offset)) : 0;
				if(actor && !NameIsNone(actor->name))
				{
					text_format(calculated, sizeof(calculated), "%s", NameText(actor->name));
				}
			}
			char shown[BLUEPRINT_EDITOR_TEXT_MAX];
			BlueprintEditorGivenName(source, value, shown, sizeof(shown));
			if(calculated[0])
			{
				text_format(text, sizeof(text), "%s = %s (%s)", name, calculated, shown); // first what it was: the end may not fit
			}
			else
			{
				text_format(text, sizeof(text), "%s: %s", name, shown);
			}
			BlueprintEditorBuildRow(blueprint_editor, ui, row++, text, ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		else
		{
			// An asset by its name: the path does not fit.
			name_t written = value ? value->text : NAME_NONE;
			char shown[BLUEPRINT_VALUE_TEXT_MAX] = "-";
			if(!NameIsNone(written))
			{
				EditorAssetShownName(NameText(written), shown, sizeof(shown));
			}
			else if(line.b_input)
			{
				// What its asset says, if it is known.
				BlueprintInputWriteDefault(BlueprintEditorAssets(blueprint_editor), node, BlueprintEditorFunction(node), &line.input, shown, sizeof(shown));
				if((shown[0] == 0) && cstr_compare(line.input.name, (char*)BLUEPRINT_ANIMATION_ELEMENT))
				{
					text_format(shown, sizeof(shown), "the whole widget"); // the animation says none either
				}
			}
			else if(b_wait)
			{
				text_format(shown, sizeof(shown), "false");
			}
			else if(!b_event && (member->meta_type == MetaType_widget_handle_t))
			{
				text_format(shown, sizeof(shown), "this one");
			}
			else if(!b_event && (member->meta_type == MetaType_name_t) && !BlueprintValueMustBeWritten(BlueprintEditorFunction(node), member))
			{
				text_format(shown, sizeof(shown), BlueprintEditorIsElement(BlueprintEditorFunction(node), member) ? (char*)"the whole widget" : (char*)"(nothing)");
			}
			else if(!b_event && !BlueprintValueMustBeWritten(BlueprintEditorFunction(node), member) && (member->meta_type != MetaType_blueprint_list_t))
			{
				// Not written: what it is worth.
				SCRATCH_ARENA(&g_memory.transient);
				BlueprintWriteValueText(member, push_size_zeroed(temp_arena, type->size), shown, sizeof(shown));
			}
			// The object of an event has nothing to be written: its name, with its Inputs under it.
			b32 b_object = (member->meta_type == MetaType_object_handle_t);
			text_format(text, sizeof(text), b_object ? (char*)"%s" : (char*)"%s: %s", name, shown);
			BlueprintEditorBuildRow(blueprint_editor, ui, row++, text, NameIsNone(written) ? ui->theme.text_weak : ui->theme.text, false,
			                        b_event ? 0.0f : BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, gives, member->meta_type, b_event, false, member);
	}
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	if(function && (function->kind == BlueprintFunction_Value))
	{
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, NAME_NONE, function->result, true);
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
	BlueprintEditorPickAndMove(blueprint_editor, ui, &signal, node->id, false);
	if(signal.b_right_clicked)
	{
		if(!BlueprintEditorIsPicked(blueprint_editor, node->id))
		{
			BlueprintEditorPickNothing(blueprint_editor);
			blueprint_editor->selected = node->id;
		}
		blueprint_editor->menu_node = node->id;
		BlueprintEditorReleaseWire(blueprint_editor);
		UIPopupOpen(ui, UIKeyFromString(0, "###blueprint_menu"));
	}

	// Its place and its frame: red if something is wrong with it, lit while it is done.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	box->fixed_position[UIAxis_X] = rect.x0 - blueprint_editor->graph_rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0 - blueprint_editor->graph_rect.y0;
	box->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0, 1.0f);
	box->background_color = ui->theme.panel_background | 0xFF000000;
	box->border_color = BlueprintEditorIsPicked(blueprint_editor, node->id) ? ui->theme.accent :
	                    blueprint_editor->b_hover_nodes[idx] ? ui->theme.text : ui->theme.border;
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintEditorNodeProblem(blueprint_editor, node, problem))
	{
		box->border_color = EDITOR_TOOL_RED;
	}
	f32 light = BlueprintEditorNodeLight(blueprint_editor, node->id, 0);
	box->border_color = BlueprintEditorMixColors(box->border_color, BLUEPRINT_EDITOR_LIGHT, light);
	blueprint_error_t *error = BlueprintEditorLastError(blueprint_editor, node->id);
	if(error)
	{
		box->border_color = EDITOR_TOOL_RED;
	}

	// Its title, in the colour of its kind, and what is under it.
	UIPushParent(ui, box);
	char title[BLUEPRINT_EDITOR_TEXT_MAX];
	char name[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(title, sizeof(title), "%u  %s", node->id, BlueprintEditorNodeName(node, name, sizeof(name)));
	f32 scale = BlueprintEditorScale(blueprint_editor);
	f32 bar_right = F32Round(BLUEPRINT_EDITOR_NODE_WIDTH * scale) - 1.0f;
	ui_box_t *bar = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, "", { 1.0f, 1.0f, bar_right, F32Round(BLUEPRINT_EDITOR_NODE_ROW * scale) });
	b32 b_square = (BlueprintEditorKind(node)->output_count == 1) || (BlueprintEditorKind(node)->kind == BlueprintFunction_Value);
	if(k_blueprint_editor_zooms[blueprint_editor->zoom].b_text)
	{
		EditorToolSetTextCut(ui, bar, title, bar_right - 1.0f - (b_square ? ((BLUEPRINT_EDITOR_HANDLE + 2.0f) * scale) : 0.0f) - 2.0f * bar->text_padding);
	}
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

	// What went wrong in it while it played, under it.
	if(error && k_blueprint_editor_zooms[blueprint_editor->zoom].b_text)
	{
		ui_rect_t graph = blueprint_editor->graph_rect;
		ui_box_t *said = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_NoMouse, "",
		                              { rect.x0 - graph.x0, rect.y1 - graph.y0, rect.x1 - graph.x0, rect.y1 - graph.y0 + F32Round(BLUEPRINT_EDITOR_NODE_ROW * scale) });
		said->background_color = BLUEPRINT_EDITOR_ERROR;
		EditorToolSetTextCut(ui, said, error->text, rect.x1 - rect.x0 - 2.0f * said->text_padding);
	}
}

/** The comments: a rectangle each, that lets the mouse through but for its title (it moves it, with the boxes in it) and its corner (its size). */
internal_f void
BlueprintEditorBuildComments(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	f32 scale = BlueprintEditorScale(blueprint_editor);
	ui_rect_t graph = blueprint_editor->graph_rect;
	for(u32 idx = 0;
		(idx < BLUEPRINT_COMMENTS_MAX) && (blueprint_editor->working->comments[idx].width > 0.0f);
		++idx)
	{
		blueprint_comment_t *comment = &blueprint_editor->working->comments[idx];
		char key[32];
		text_format(key, sizeof(key), "###comment_%u", idx);
		ui_rect_t rect = BlueprintEditorToWindow(blueprint_editor, comment->x, comment->y, comment->width, comment->height);
		rect = { rect.x0 - graph.x0, rect.y0 - graph.y0, rect.x1 - graph.x0, rect.y1 - graph.y0 };
		b32 b_picked = (blueprint_editor->comment_selected == idx + 1);
		ui_box_t *body = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_NoMouse, "", rect);
		body->background_color = UI_COLOR(120, 130, 170, 28);
		body->border_color = b_picked ? ui->theme.accent : UI_COLOR(120, 130, 170, 120);

		// Its title: seen from far too, as it says what there is.
		f32 bar_height = F32Round(BLUEPRINT_EDITOR_NODE_ROW * scale);
		bar_height = (bar_height > 12.0f) ? bar_height : 12.0f;
		ui_box_t *bar = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, key,
		                             { rect.x0 + 1.0f, rect.y0 + 1.0f, rect.x1 - 1.0f, rect.y0 + bar_height });
		bar->background_color = UI_COLOR(70, 78, 110, 255);
		font_t *small_font = blueprint_editor->zoom_fonts[BlueprintEditorZoom_50];
		if(!k_blueprint_editor_zooms[blueprint_editor->zoom].b_text && small_font)
		{
			bar->font = small_font;
		}
		EditorToolSetTextCut(ui, bar, NameIsNone(comment->text) ? (char*)"Comment" : NameText(comment->text), rect.x1 - rect.x0 - 2.0f - 2.0f * bar->text_padding);
		ui_signal_t move = UISignalFromBox(ui, bar);
		if(move.b_pressed)
		{
			BlueprintEditorPickNothing(blueprint_editor);
			blueprint_editor->comment_selected = idx + 1;
			blueprint_editor->drag_x = comment->x;
			blueprint_editor->drag_y = comment->y;

			// The boxes that are whole in it go with it.
			blueprint_editor->carried_count = 0;
			u32 count = BlueprintEditorNodeCount(blueprint_editor);
			for(u32 node_idx = 0;
				node_idx < count;
				++node_idx)
			{
				blueprint_node_t *node = &blueprint_editor->working->nodes[node_idx];
				if((node->x >= comment->x) && (node->x + BLUEPRINT_EDITOR_NODE_WIDTH <= comment->x + comment->width) &&
				   (node->y >= comment->y) && (node->y + BlueprintEditorNodeHeight(blueprint_editor, node) <= comment->y + comment->height))
				{
					blueprint_editor->carried[blueprint_editor->carried_count++] = { node->id, false, node->x, node->y };
				}
			}

			// And the bridges.
			for(u32 at = 0;
				(at < BLUEPRINT_REROUTES_MAX) && (blueprint_editor->working->reroutes[at].id != 0);
				++at)
			{
				blueprint_reroute_t *reroute = &blueprint_editor->working->reroutes[at];
				if((reroute->x >= comment->x) && (reroute->x <= comment->x + comment->width) && (reroute->y >= comment->y) && (reroute->y <= comment->y + comment->height))
				{
					blueprint_editor->carried[blueprint_editor->carried_count++] = { reroute->id, true, reroute->x, reroute->y };
				}
			}
		}
		if((move.b_dragging || move.b_released) && move.b_drag_started)
		{
			comment->x = F32Round(blueprint_editor->drag_x + move.drag_delta_x / scale);
			comment->y = F32Round(blueprint_editor->drag_y + move.drag_delta_y / scale);
			BlueprintEditorMovePlaces(blueprint_editor, blueprint_editor->carried, blueprint_editor->carried_count, move.drag_delta_x / scale, move.drag_delta_y / scale);
		}

		// Its corner.
		text_format(key, sizeof(key), "###comment_size_%u", idx);
		ui_box_t *corner = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects, key,
		                                { rect.x1 - 12.0f, rect.y1 - 12.0f, rect.x1 - 1.0f, rect.y1 - 1.0f });
		corner->background_color = UI_COLOR(120, 130, 170, 160);
		ui_signal_t size = UISignalFromBox(ui, corner);
		if(size.b_pressed)
		{
			BlueprintEditorPickNothing(blueprint_editor);
			blueprint_editor->comment_selected = idx + 1;
			blueprint_editor->drag_x = comment->width;
			blueprint_editor->drag_y = comment->height;
		}
		if((size.b_dragging || size.b_released) && size.b_drag_started)
		{
			f32 width = F32Round(blueprint_editor->drag_x + size.drag_delta_x / scale);
			f32 height = F32Round(blueprint_editor->drag_y + size.drag_delta_y / scale);
			comment->width = (width > BLUEPRINT_EDITOR_COMMENT_MIN) ? width : BLUEPRINT_EDITOR_COMMENT_MIN;
			comment->height = (height > BLUEPRINT_EDITOR_COMMENT_MIN) ? height : BLUEPRINT_EDITOR_COMMENT_MIN;
		}
	}
}

/** The square by a bridge: from it another wire is pulled, of what goes through the bridge and through the same ones up to there. A value can go to
 * several boxes; what comes after, only to one: there the wire changes where it goes. */
internal_f void
BlueprintEditorBuildReroutePull(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_reroute_t *reroute, ui_rect_t rect, ui_color_t color)
{
	char key[32];
	text_format(key, sizeof(key), "###reroute_pull_%u", reroute->id);
	ui_box_t *square = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key, rect);
	square->background_color = ui->theme.field_background;
	square->border_color = color;
	ui_signal_t pull = UISignalFromBox(ui, square);
	if(pull.b_hovering)
	{
		blueprint_editor->hover_square = { BlueprintEditorHover_Reroute, reroute->id, 0, NAME_NONE };
	}
	if(pull.b_pressed)
	{
		BlueprintEditorPickNothing(blueprint_editor);
		blueprint_editor->reroute_selected = reroute->id;
	}

	// It brings what any of the wires that go through the bridge does: all come out of the same place.
	blueprint_asset_t *working = blueprint_editor->working;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		pull.b_dragging && pull.b_drag_started && (blueprint_editor->wire_from == 0) && (idx < count * BLUEPRINT_EDITOR_WIRE_SLOTS);
		++idx)
	{
		blueprint_editor_wire_t wire;
		if(!BlueprintEditorFindWire(working, &working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire))
		{
			continue;
		}
		blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
		u32 reroute_count = BlueprintEditorWireReroutes(working, *wire.through, reroutes);
		for(u32 at = 0;
			at < reroute_count;
			++at)
		{
			if(reroutes[at] == reroute)
			{
				BlueprintEditorReleaseWire(blueprint_editor);
				blueprint_editor->wire_from = wire.from->id;
				blueprint_editor->wire_output = wire.output;
				blueprint_editor->b_wire_value = (wire.value != 0);
				blueprint_editor->wire_value = wire.value ? wire.value->output : NAME_NONE;
				blueprint_editor->wire_through = reroute->id;
			}
		}
	}
	if(pull.b_released && (blueprint_editor->wire_from != 0))
	{
		BlueprintEditorDropWire(blueprint_editor, ui);
	}
}

/** The bridges, over the boxes so that none can be lost under one: a square each, of the colour of its wire. Dragged, it moves; the right button takes
 * it off, and the wire stays. */
internal_f void
BlueprintEditorBuildReroutes(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_asset_t *working = blueprint_editor->working;
	if(working->reroutes[0].id == 0)
	{
		return;
	}

	// The colour of each one: the one of a wire that goes through it, of the picked ones if there is. 0 = none does (that wire is being pulled).
	ui_color_t colors[BLUEPRINT_REROUTES_MAX] = {};
	b32 b_bright[BLUEPRINT_REROUTES_MAX] = {};
	b32 b_lists[BLUEPRINT_REROUTES_MAX] = {}; // it carries a list: its square is cut in three, as the ones of the boxes
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_editor_wire_t wire;
		blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
		u32 reroute_count = 0;
		if(BlueprintEditorFindWire(working, &working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire))
		{
			reroute_count = BlueprintEditorWireReroutes(working, *wire.through, reroutes);
		}
		if(reroute_count == 0)
		{
			continue;
		}
		b32 b_dim = BlueprintEditorWireIsDim(blueprint_editor, &wire);
		ui_color_t color = BlueprintEditorWireColor(blueprint_editor, &wire, b_dim, ui->theme.field_background);
		b32 b_list = wire.value && (BlueprintNodeOutputType(working, wire.from, wire.value->output) == MetaType_blueprint_list_t);
		for(u32 at = 0;
			at < reroute_count;
			++at)
		{
			u32 place = (u32)(reroutes[at] - working->reroutes);
			b_lists[place] = b_lists[place] || b_list;
			if((colors[place] == 0) || (!b_dim && !b_bright[place]))
			{
				colors[place] = color;
				b_bright[place] = !b_dim;
			}
		}
	}

	f32 scale = BlueprintEditorScale(blueprint_editor);
	f32 side = F32Round(BLUEPRINT_EDITOR_REROUTE * scale);
	side = (side > 8.0f) ? side : 8.0f; // from far it is still picked
	u32 deleted = 0;
	for(u32 idx = 0;
		(idx < BLUEPRINT_REROUTES_MAX) && (working->reroutes[idx].id != 0);
		++idx)
	{
		blueprint_reroute_t *reroute = &working->reroutes[idx];
		if(colors[idx] == 0)
		{
			continue;
		}
		char key[32];
		text_format(key, sizeof(key), "###reroute_%u", reroute->id);
		ui_rect_t at = BlueprintEditorToWindow(blueprint_editor, reroute->x, reroute->y, 0.0f, 0.0f);
		f32 left = at.x0 - blueprint_editor->graph_rect.x0 - F32Round(side * 0.5f);
		f32 top = at.y0 - blueprint_editor->graph_rect.y0 - F32Round(side * 0.5f);
		ui_box_t *square = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects, key,
		                                { left, top, left + side, top + side });
		square->custom_draw = b_lists[idx] ? BlueprintEditorDrawListSquare : 0;
		square->background_color = colors[idx];
		square->border_color = BlueprintEditorIsPlacePicked(blueprint_editor, reroute->id, true) ? UI_COLOR(255, 255, 255, 255) : ui->theme.field_background;
		ui_signal_t signal = UISignalFromBox(ui, square);
		if(signal.b_hovering)
		{
			blueprint_editor->hover_square = { BlueprintEditorHover_Reroute, reroute->id, 0, NAME_NONE };
		}
		BlueprintEditorPickAndMove(blueprint_editor, ui, &signal, reroute->id, true);
		deleted = signal.b_right_clicked ? reroute->id : deleted;

		// By the one that the mouse is on, or picked alone: the square to pull another wire from.
		b32 b_hovered = (blueprint_editor->hover.kind == BlueprintEditorHover_Reroute) && (blueprint_editor->hover.node == reroute->id);
		if(b_hovered || (blueprint_editor->reroute_selected == reroute->id))
		{
			BlueprintEditorBuildReroutePull(blueprint_editor, ui, reroute, { left + side, top, left + 2.0f * side, top + side }, colors[idx]);
		}
	}
	if(deleted != 0)
	{
		BlueprintEditorDeleteReroute(blueprint_editor, deleted); // after them all: the ones after it move
	}
}

/** What the mouse is on, with wires: the square of the frame before or, where there is nothing else, the nearest wire. Not while something is dragged or
 * chosen in a menu. */
internal_f void
BlueprintEditorFindHover(blueprint_editor_t *blueprint_editor, ui_state_t *ui, b32 b_on_graph)
{
	blueprint_editor->hover = blueprint_editor->hover_square;
	blueprint_editor->hover_square = {};
	bytes_set(blueprint_editor->b_hover_nodes, 0, sizeof(blueprint_editor->b_hover_nodes));
	if((ui->active_key != 0) || (ui->popup_key != 0) || (blueprint_editor->wire_from != 0) || (blueprint_editor->wire_to != 0))
	{
		blueprint_editor->hover = {};
		return;
	}
	if(b_on_graph)
	{
		blueprint_editor_wire_t wire;
		u32 stretch = 0;
		editor_tool_point_t place = {};
		blueprint_editor->hover = {};
		if(BlueprintEditorWireAt(blueprint_editor, blueprint_editor->mouse_x, blueprint_editor->mouse_y, &wire, &stretch, &place))
		{
			blueprint_editor->hover.kind = BlueprintEditorHover_Wire;
			blueprint_editor->hover.node = wire.value ? wire.to->id : wire.from->id;
			blueprint_editor->hover.slot = wire.value ? (u32)(wire.value - wire.to->values) : (BLUEPRINT_NODE_VALUES_MAX + wire.output);
		}
	}
	if(blueprint_editor->hover.kind == BlueprintEditorHover_None)
	{
		return;
	}

	// The boxes that its wires join. A square without any is nothing: the rest is seen as it was.
	b32 b_any = false;
	blueprint_asset_t *working = blueprint_editor->working;
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count * BLUEPRINT_EDITOR_WIRE_SLOTS;
		++idx)
	{
		blueprint_editor_wire_t wire;
		if(BlueprintEditorFindWire(working, &working->nodes[idx / BLUEPRINT_EDITOR_WIRE_SLOTS], idx % BLUEPRINT_EDITOR_WIRE_SLOTS, &wire) &&
		   BlueprintEditorWireIsHovered(blueprint_editor, &wire))
		{
			b_any = true;
			blueprint_editor->b_hover_nodes[wire.from - working->nodes] = true;
			blueprint_editor->b_hover_nodes[wire.to - working->nodes] = true;
		}
	}
	if(!b_any)
	{
		blueprint_editor->hover = {};
	}
}

/** On each edge of the graph, how many boxes (and bridges) are out of sight that way: a click shows them. */
internal_f void
BlueprintEditorBuildOutside(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	ui_rect_t graph = blueprint_editor->graph_rect;
	f32 width = graph.x1 - graph.x0;
	f32 height = graph.y1 - graph.y0;
	u32 outside[4] = {};
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count + BLUEPRINT_REROUTES_MAX;
		++idx)
	{
		ui_rect_t rect = {};
		if(idx < count)
		{
			rect = BlueprintEditorNodeRect(blueprint_editor, &blueprint_editor->working->nodes[idx]);
		}
		else
		{
			blueprint_reroute_t *reroute = &blueprint_editor->working->reroutes[idx - count];
			rect = BlueprintEditorToWindow(blueprint_editor, reroute->x, reroute->y, 0.0f, 0.0f);
			if(reroute->id == 0)
			{
				continue;
			}
		}
		if(rect.x1 <= graph.x0)
		{
			++outside[0];
		}
		else if(rect.x0 >= graph.x1)
		{
			++outside[1];
		}
		else if(rect.y1 <= graph.y0)
		{
			++outside[2];
		}
		else if(rect.y0 >= graph.y1)
		{
			++outside[3];
		}
	}
	char *texts[] = { (char*)"< %u more###outside_left", (char*)"%u more >###outside_right", (char*)"^ %u more###outside_up", (char*)"v %u more###outside_down" };
	f32 lefts[] = { 6.0f, width - 86.0f, F32Round(width * 0.5f) - 40.0f, F32Round(width * 0.5f) - 40.0f };
	f32 tops[] = { F32Round(height * 0.5f), F32Round(height * 0.5f), 34.0f, height - 30.0f };
	for(u32 side = 0;
		side < ArrayCount(outside);
		++side)
	{
		if(outside[side] == 0)
		{
			continue;
		}
		char text[64];
		text_format(text, sizeof(text), texts[side], outside[side]);
		ui_box_t *button = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects |
		                                UIBoxFlag_TextCenterX, text, { lefts[side], tops[side], lefts[side] + 80.0f, tops[side] + 24.0f });
		button->background_color = ui->theme.button_background | 0xFF000000;
		button->border_color = ui->theme.border;
		if(UISignalFromBox(ui, button).b_clicked)
		{
			BlueprintEditorSeeSide(blueprint_editor, side);
		}
	}
}

internal_f void
BlueprintEditorBuildGraph(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font)
{
	// The menu of the wire was closed without picking anything: everything is as it was.
	if(blueprint_editor->b_wire_menu && !UIPopupIsOpen(ui, UIKeyFromString(0, "###blueprint_menu")))
	{
		BlueprintEditorReleaseWire(blueprint_editor);
	}

	// Dragging where there is nothing moves the whole of it; so does the middle button, wherever it is.
	ui_box_t *graph = EditorToolCanvas(ui, "###graph", blueprint_editor->graph_rect, BlueprintEditorDrawWires);
	ui_signal_t signal = UISignalFromBox(ui, graph);
	if(signal.b_pressed)
	{
		BlueprintEditorPickNothing(blueprint_editor);
		blueprint_editor->drag_x = blueprint_editor->graph_x;
		blueprint_editor->drag_y = blueprint_editor->graph_y;
		blueprint_editor->b_picking = IsKeyPressed(InputKey_Shift);
		blueprint_editor->pick_x = blueprint_editor->mouse_x;
		blueprint_editor->pick_y = blueprint_editor->mouse_y;
	}
	ui_rect_t pick = { blueprint_editor->pick_x, blueprint_editor->pick_y, blueprint_editor->mouse_x, blueprint_editor->mouse_y };
	if(blueprint_editor->b_picking && (signal.b_dragging || signal.b_released))
	{
		// With Shift, a rectangle: what it touches is picked, from any of its corners.
		pick = { (pick.x0 < pick.x1) ? pick.x0 : pick.x1, (pick.y0 < pick.y1) ? pick.y0 : pick.y1,
		         (pick.x0 < pick.x1) ? pick.x1 : pick.x0, (pick.y0 < pick.y1) ? pick.y1 : pick.y0 };
		BlueprintEditorPickRect(blueprint_editor, pick);
		blueprint_editor->b_picking = !signal.b_released;
	}
	else if(signal.b_dragging && signal.b_drag_started)
	{
		blueprint_editor->graph_x = blueprint_editor->drag_x + signal.drag_delta_x;
		blueprint_editor->graph_y = blueprint_editor->drag_y + signal.drag_delta_y;
	}
	if(signal.b_double_clicked)
	{
		BlueprintEditorAddReroute(blueprint_editor, blueprint_editor->mouse_x, blueprint_editor->mouse_y); // nothing, if there is no wire there
	}
	if(signal.b_right_clicked && !NameIsNone(blueprint_editor->file))
	{
		BlueprintEditorReleaseWire(blueprint_editor);
		BlueprintEditorOpenMenu(blueprint_editor, ui);
	}

	BlueprintEditorFindHover(blueprint_editor, ui, signal.b_hovering);

	// The comments behind the boxes, all in the letters of this zoom.
	UIPushParent(ui, graph);
	font_t *zoom_font = blueprint_editor->zoom_fonts[blueprint_editor->zoom];
	UIPushFont(ui, zoom_font ? zoom_font : font);
	UIPushTextPadding(ui, F32Round(4.0f * BlueprintEditorScale(blueprint_editor)));
	BlueprintEditorBuildComments(blueprint_editor, ui);
	u32 count = BlueprintEditorNodeCount(blueprint_editor);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		BlueprintEditorBuildNode(blueprint_editor, ui, idx);
	}
	BlueprintEditorBuildReroutes(blueprint_editor, ui);
	UIPopTextPadding(ui);
	UIPopFont(ui);
	if(blueprint_editor->b_picking)
	{
		ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_NoMouse, "",
		                             { pick.x0 - blueprint_editor->graph_rect.x0, pick.y0 - blueprint_editor->graph_rect.y0, pick.x1 - blueprint_editor->graph_rect.x0, pick.y1 - blueprint_editor->graph_rect.y0 });
		box->background_color = UI_COLOR(255, 140, 0, 30);
		box->border_color = ui->theme.accent;
	}
	BlueprintEditorBuildOutside(blueprint_editor, ui);

	// Last: over the boxes.
	char *help = (count == 0) ? (char*)"Right click: add the first box, an event" : (char*)"Right click: add a box, or cut a wire   Double click a wire: a bridge   Shift + drag: pick   Wheel: zoom   F: see all";
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText | UIBoxFlag_NoMouse, "", { 8.0f, 8.0f, 880.0f, 30.0f });
	UIBoxSetText(ui, line, help, cstr_size(help));
	line->text_color = ui->theme.text_weak;
	UIPopParent(ui);
}

/** The parameter that takes the value of the wire that waits for the menu: the first one of its type or, of an actor, whom the function is about.
 * 0 = none, or it brings no value. */
internal_f member_definition*
BlueprintEditorWireParameter(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function)
{
	blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, blueprint_editor->wire_from);
	type_definition *type = ReflectionFindType(function->parameters);
	if(!source || !blueprint_editor->b_wire_value || (function->kind == BlueprintFunction_Event))
	{
		return 0;
	}
	u32 meta_type = BlueprintNodeOutputType(blueprint_editor->working, source, blueprint_editor->wire_value);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		if(BlueprintWireFits(blueprint_editor->working, source, blueprint_editor->wire_value, function, (member_definition*)&type->members[idx]))
		{
			return (member_definition*)&type->members[idx];
		}
	}
	return (meta_type == MetaType_actor_handle_t) ? BlueprintFindParameter(function, (char*)BLUEPRINT_TARGET) :
	       (meta_type == MetaType_widget_handle_t) ? BlueprintFindParameter(function, (char*)BLUEPRINT_TARGET_WIDGET) : 0;
}

/** If it is about a widget, asks for one or gives one. The ones of the properties go apart. */
internal_f b32
BlueprintEditorFunctionIsOfWidget(blueprint_function_desc_t *function)
{
	if(BlueprintPropertyTypeOfFunction(function))
	{
		return false;
	}
	b32 b_widget = BlueprintFunctionIsAboutWidget(function) || (function->result == MetaType_widget_handle_t);
	type_definition *type = ReflectionFindType(function->parameters);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		b_widget = b_widget || (type->members[idx].meta_type == MetaType_widget_handle_t);
	}
	return b_widget;
}

/** If the menu can have this function, whatever its group: all of them or, with a wire waiting, the ones it can go to. */
internal_f b32
BlueprintEditorMenuFits(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function)
{
	if((function->kind == BlueprintFunction_Event) && (function->asset_type != 0) && blueprint_editor->actor)
	{
		return false; // of a Data Asset, a game mode or a widget: an actor never hears them
	}
	if(!blueprint_editor->b_wire_menu)
	{
		return true;
	}
	if(blueprint_editor->wire_to != 0)
	{
		return BlueprintEditorFunctionGives(blueprint_editor, function);
	}
	if(blueprint_editor->b_wire_value)
	{
		return BlueprintEditorWireParameter(blueprint_editor, function) != 0;
	}
	return (function->kind != BlueprintFunction_Event) && (function->kind != BlueprintFunction_Value);
}

/** If the menu has this function: it can, and it is of the group picked. What is done with a property is of none: it goes apart. */
internal_f b32
BlueprintEditorMenuHas(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function)
{
	if(!BlueprintEditorMenuFits(blueprint_editor, function))
	{
		return false;
	}
	return NameIsNone(blueprint_editor->menu_category) ||
	       (!BlueprintPropertyTypeOfFunction(function) &&
	        cstr_compare(BlueprintFunctionCategory(blueprint_editor->shared_data, function), NameText(blueprint_editor->menu_category)));
}

/** Which one goes first in the alphabet: under 0 = a, 0 = they are the same. */
internal_f s32
BlueprintEditorTextOrder(char *a, char *b)
{
	u32 idx = 0;
	while(a[idx] && (a[idx] == b[idx]))
	{
		++idx;
	}
	return (s32)(u8)a[idx] - (s32)(u8)b[idx];
}

/** A button for each group of functions there is in the menu, by their names: pressed, only its functions; again, all of them. True if one was. */
internal_f b32
BlueprintEditorBuildMenuCategories(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	// The groups, each once, in the order of the alphabet.
	char *categories[BLUEPRINT_EDITOR_CATEGORIES_MAX];
	u32 count = 0;
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		if(BlueprintPropertyTypeOfFunction(function) || !BlueprintEditorMenuFits(blueprint_editor, function))
		{
			continue;
		}
		char *category = BlueprintFunctionCategory(blueprint_editor->shared_data, function);
		u32 at = 0;
		while((at < count) && (BlueprintEditorTextOrder(categories[at], category) < 0))
		{
			++at;
		}
		if((count == ArrayCount(categories)) || ((at < count) && cstr_compare(categories[at], category)))
		{
			continue;
		}
		for(u32 move = count;
			move > at;
			--move)
		{
			categories[move] = categories[move - 1];
		}
		categories[at] = category;
		++count;
	}
	if(count < 2)
	{
		return false; // nothing to choose
	}

	b32 b_clicked = false;
	u32 row_count = 1;
	f32 x = 4.0f;
	UIRowBegin(ui, "");
	UISpacer(ui, 4.0f);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "%s###category_%s", categories[idx], categories[idx]);
		EditorToolButtonRoom(ui, text, BLUEPRINT_EDITOR_MENU_WIDTH - 24.0f, &x, &row_count);
		b32 b_on = !NameIsNone(blueprint_editor->menu_category) && cstr_compare(NameText(blueprint_editor->menu_category), categories[idx]);
		ui_signal_t signal = UIButton(ui, text);
		signal.box->text_color = b_on ? ui->theme.accent : ui->theme.text;
		if(signal.b_clicked)
		{
			blueprint_editor->menu_category = b_on ? NAME_NONE : NameFromText(blueprint_editor->string_table, categories[idx]);
			b_clicked = true;
		}
		UISpacer(ui, 4.0f);
	}
	UIRowEnd(ui);
	return b_clicked;
}

/** The function picked in the menu (of a property: which one): its box, and the wire that waits, into it. 0 = there is no room for it. */
internal_f blueprint_node_t*
BlueprintEditorAddFromMenu(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function, name_t property = NAME_NONE)
{
	b32 b_gives = blueprint_editor->b_wire_menu && (blueprint_editor->wire_to != 0);
	f32 x = blueprint_editor->menu_x - (b_gives ? BLUEPRINT_EDITOR_NODE_WIDTH : 0.0f); // who gives it, at the left of the mouse: its square is on its right
	blueprint_node_t *node = BlueprintEditorAddNode(blueprint_editor, function->name, x, blueprint_editor->menu_y);
	if(node && !NameIsNone(property))
	{
		node->values[0].name = NameFromText(blueprint_editor->string_table, (char*)BLUEPRINT_PROPERTY);
		node->values[0].text = property;
	}
	name_t given;
	if(node && b_gives && BlueprintEditorFindGiven(blueprint_editor, node, -1, &given))
	{
		BlueprintEditorConnectValue(blueprint_editor, node->id, given, blueprint_editor->wire_to, blueprint_editor->wire_parameter);
	}
	if(b_gives)
	{
		BlueprintEditorReleaseWire(blueprint_editor);
		return node;
	}
	member_definition *parameter = BlueprintEditorWireParameter(blueprint_editor, function);
	if(node && blueprint_editor->b_wire_menu && parameter)
	{
		BlueprintEditorConnectPulled(blueprint_editor, node->id, NameFromText(blueprint_editor->string_table, (char*)parameter->name), false);
	}
	else if(node && blueprint_editor->b_wire_menu)
	{
		BlueprintEditorConnectPulled(blueprint_editor, node->id, NAME_NONE, false);
	}
	BlueprintEditorReleaseWire(blueprint_editor);
	return node;
}

/** The same text, whatever its capitals. */
internal_f b32
BlueprintEditorSameText(char *a, char *b)
{
	u32 idx = 0;
	while(a[idx] && (EditorBrowserLowerCase(a[idx]) == EditorBrowserLowerCase(b[idx])))
	{
		++idx;
	}
	return a[idx] == b[idx];
}

/** One line of the menu. The first one of what is searched has the colour of the one picked: Enter picks it. True if it was picked. */
internal_f b32
BlueprintEditorMenuItem(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *text)
{
	b32 b_first = (blueprint_editor->menu_count++ == 0) && (blueprint_editor->search[0] != 0);
	b32 b_clicked = UIDropdownItem(ui, text, b_first);
	if(b_first && blueprint_editor->b_menu_enter)
	{
		UIPopupClose(ui);
		return true;
	}
	return b_clicked;
}

/** If something of the menu goes in this turn: each one in the first turn it is good for. Without a search everything is in the first one.
 * code: its name in C++, 0 = it has none; help: the rest of what it is found by. */
internal_f b32
BlueprintEditorMenuTurnHas(blueprint_editor_t *blueprint_editor, char *shown, char *code, char *help)
{
	char *search = blueprint_editor->search;
	char names[BLUEPRINT_EDITOR_TEXT_MAX * 2];
	text_format(names, sizeof(names), "%s %s", shown, code ? code : (char*)"");
	u32 turn = BlueprintMenuTurn_Num;
	if((search[0] == 0) || BlueprintEditorSameText(shown, search) || (code && BlueprintEditorSameText(code, search)))
	{
		turn = BlueprintMenuTurn_Called;
	}
	else if(EditorBrowserMatches(names, search))
	{
		turn = BlueprintMenuTurn_InName;
	}
	else if(EditorBrowserMatches(help, search))
	{
		turn = BlueprintMenuTurn_InHelp;
	}
	return turn == blueprint_editor->menu_turn;
}

/** A function in the menu, if it is one of the searched: by how it is shown, its name in the code, its help and whose it is. The first one that
 * goes under a title brings it. True if it was picked. */
internal_f b32
BlueprintEditorBuildMenuFunction(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_function_desc_t *function, char *title, char *owner,
                                 char *after, b32 *b_title)
{
	char shown[BLUEPRINT_EDITOR_TEXT_MAX];
	BlueprintEditorFunctionName(function, NAME_NONE, shown, sizeof(shown));
	char name[BLUEPRINT_EDITOR_TEXT_MAX];
	EditorToolShownName(function->name, name, sizeof(name));
	char text[SERIALIZER_ERROR_MAX * 3];
	text_format(text, sizeof(text), "%s %s %s %s %s %s %s", shown, name, function->name, title, owner, function->help,
	            BlueprintFunctionCategory(blueprint_editor->shared_data, function));
	if(!BlueprintEditorMenuTurnHas(blueprint_editor, shown, function->name, text))
	{
		return false;
	}
	if(!*b_title)
	{
		*b_title = true;
		UILabel(ui, title).box->text_color = ui->theme.text_weak;
	}
	char item[BLUEPRINT_EDITOR_TEXT_MAX * 2];
	text_format(item, sizeof(item), "  %s%s###add_%s", shown, after, function->name);
	b32 b_picked = BlueprintEditorMenuItem(blueprint_editor, ui, item);
	if(b_picked)
	{
		BlueprintEditorAddFromMenu(blueprint_editor, function);
	}
	if(ui->popup_box->last->key == ui->hot_key)
	{
		blueprint_editor->menu_function = function;
	}
	return b_picked;
}

/** The functions about the widget whose blueprint it is. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuWidget(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	b32 b_picked = false;
	b32 b_title = false;
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	char *title = (char*)(BlueprintNeedsAreOfWidget(&needs) ? "This widget, or another" : "Widgets");
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		if((function->kind != BlueprintFunction_Event) && BlueprintEditorFunctionIsOfWidget(function) && BlueprintEditorMenuHas(blueprint_editor, function))
		{
			b_picked = BlueprintEditorBuildMenuFunction(blueprint_editor, ui, function, title, (char*)"", (char*)"", &b_title) || b_picked;
		}
	}
	return b_picked;
}

/** The event of this button, 0 if there is none yet. */
internal_f blueprint_node_t*
BlueprintEditorFindButton(blueprint_editor_t *blueprint_editor, name_t button)
{
	for(u32 idx = 0;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		blueprint_node_t *node = &blueprint_editor->working->nodes[idx];
		if((node->id != 0) && !NameIsNone(button) && NameEquals(BlueprintNodeButton(node), button))
		{
			return node;
		}
	}
	return 0;
}

internal_f void
BlueprintEditorSetButton(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, name_t button)
{
	node->values[0].name = NameFromText(blueprint_editor->string_table, (char*)BLUEPRINT_BUTTON);
	node->values[0].text = button;
}

global_f void
BlueprintEditorShowButton(blueprint_editor_t *blueprint_editor, name_t button)
{
	blueprint_node_t *node = BlueprintEditorFindButton(blueprint_editor, button);
	if(!node)
	{
		// Under all the rest, where the first ones are.
		f32 x = 40.0f;
		f32 y = 60.0f;
		u32 count = BlueprintEditorNodeCount(blueprint_editor);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			blueprint_node_t *other = &blueprint_editor->working->nodes[idx];
			f32 under = other->y + BlueprintEditorNodeHeight(blueprint_editor, other) + 2.0f * BLUEPRINT_EDITOR_NODE_ROW;
			x = ((idx == 0) || (other->x < x)) ? other->x : x;
			y = ((idx == 0) || (under > y)) ? under : y;
		}
		node = BlueprintEditorAddNode(blueprint_editor, (char*)BLUEPRINT_BUTTON_EVENT, x, y);
		if(!node)
		{
			return;
		}
		BlueprintEditorSetButton(blueprint_editor, node, button);
	}
	BlueprintEditorShowNode(blueprint_editor, node->id);
}

/** An event for each button of the widget. The one of a button that has it already goes to it: one each. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuButtons(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_function_desc_t *function, char *title, b32 *b_title)
{
	b32 b_picked = false;
	for(u32 idx = 0;
		idx < blueprint_editor->element_count;
		++idx)
	{
		name_t button = blueprint_editor->elements[idx].name;
		if(blueprint_editor->elements[idx].part != BlueprintEditorPart_Button)
		{
			continue;
		}
		char shown[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(shown, sizeof(shown), "When %s is pressed", NameText(button));
		char text[SERIALIZER_ERROR_MAX * 2];
		text_format(text, sizeof(text), "%s %s %s", shown, title, function->help);
		if(!BlueprintEditorMenuTurnHas(blueprint_editor, shown, function->name, text))
		{
			continue;
		}
		if(!*b_title)
		{
			*b_title = true;
			UILabel(ui, title).box->text_color = ui->theme.text_weak;
		}
		blueprint_node_t *node = BlueprintEditorFindButton(blueprint_editor, button);
		char item[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		text_format(item, sizeof(item), "  %s%s###add_button_%u", shown, (char*)(node ? " (go to it)" : ""), idx);
		b32 b_this = BlueprintEditorMenuItem(blueprint_editor, ui, item);
		if(ui->popup_box->last->key == ui->hot_key)
		{
			blueprint_editor->menu_function = function;
		}
		if(b_this && node)
		{
			BlueprintEditorReleaseWire(blueprint_editor);
			BlueprintEditorShowNode(blueprint_editor, node->id);
		}
		else if(b_this)
		{
			node = BlueprintEditorAddFromMenu(blueprint_editor, function);
			if(node)
			{
				BlueprintEditorSetButton(blueprint_editor, node, button);
			}
		}
		b_picked = b_picked || b_this;
	}
	return b_picked;
}

/** Every event, whoever it is of: a blueprint begins with one. One of a component that the actor has not says so. The ones of a Data Asset, only
 * if it was not opened from an actor: an actor never hears them. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuEvents(blueprint_editor_t *blueprint_editor, ui_state_t *ui, b32 b_of_widget)
{
	b32 b_picked = false;
	b32 b_title = false;
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		if((function->kind != BlueprintFunction_Event) || (BlueprintFunctionIsAboutWidget(function) != b_of_widget) ||
		   !BlueprintEditorMenuHas(blueprint_editor, function))
		{
			continue;
		}
		char *title = (char*)(b_of_widget ? "Events of the widget" : "Events");
		if(b_of_widget && !blueprint_editor->b_wire_menu && cstr_compare((char*)function->name, (char*)BLUEPRINT_BUTTON_EVENT))
		{
			b_picked = BlueprintEditorBuildMenuButtons(blueprint_editor, ui, function, title, &b_title) || b_picked;
		}
		component_type_desc_t *component = function->component ? ComponentFindType(function->component) : 0;
		char *owner = BlueprintFunctionOwnerName(blueprint_editor->shared_data, function);
		char after[BLUEPRINT_EDITOR_TEXT_MAX] = {};
		if(component && blueprint_editor->actor && !ActorFindComponent(blueprint_editor->actor, (u8)component->type))
		{
			text_format(after, sizeof(after), " (needs %s)", owner);
		}
		b_picked = BlueprintEditorBuildMenuFunction(blueprint_editor, ui, function, title, owner, after, &b_title) || b_picked;
	}
	return b_picked;
}

/** The functions of the menu that go under one title, but the events: the ones of this component (0 = of none), and of those only the values
 * (b_values) or only the rest. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuFunctions(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *title, u32 component, b32 b_values)
{
	b32 b_picked = false;
	b32 b_title = false;
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		b32 b_apart = (function->component == 0) && (function->kind == BlueprintFunction_Value);
		if((function->kind == BlueprintFunction_Event) || BlueprintEditorFunctionIsOfWidget(function) || (b_apart != b_values) || (function->component != component) ||
		   !BlueprintEditorMenuHas(blueprint_editor, function) || BlueprintPropertyTypeOfFunction(function))
		{
			continue;
		}
		b_picked = BlueprintEditorBuildMenuFunction(blueprint_editor, ui, function, title, (char*)"", (char*)"", &b_title) || b_picked;
	}
	return b_picked;
}

/** To count, for who does not know yet that it takes a property: a new one called "times", and the box that adds 1 to it. Only while there is no
 * number, and not for a wire that brings a value. True if it was picked. */
internal_f b32
BlueprintEditorBuildMenuCount(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	if(!NameIsNone(blueprint_editor->menu_category))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < BLUEPRINT_PROPERTIES_MAX;
		++idx)
	{
		blueprint_property_t *property = &blueprint_editor->working->properties[idx];
		if(!NameIsNone(property->name) && (property->type == BlueprintProperty_Number))
		{
			return false;
		}
	}
	char *searched = (char*)"Count how many times, a new property: remember, a counter, visits, first second third time, again";
	if((blueprint_editor->b_wire_menu && (blueprint_editor->b_wire_value || (blueprint_editor->wire_to != 0))) ||
	   !BlueprintEditorMenuTurnHas(blueprint_editor, (char*)"Count how many times", 0, searched))
	{
		return false;
	}
	UILabel(ui, "Properties").box->text_color = ui->theme.text_weak;
	if(!BlueprintEditorMenuItem(blueprint_editor, ui, (char*)"  Count how many times (a new property)###menu_count"))
	{
		return false;
	}

	// The box is picked after it: what is shown on the right is how much it adds.
	blueprint_property_t *property = BlueprintEditorAddProperty(blueprint_editor, (char*)"times");
	blueprint_function_desc_t *function = BlueprintFunctionFind(BlueprintPropertyType(BlueprintProperty_Number)->functions[BlueprintPropertyFunction_Add]);
	if(property && function)
	{
		blueprint_node_t *node = BlueprintEditorAddFromMenu(blueprint_editor, function, property->name);
		if(node)
		{
			node->values[1].name = NameFromText(blueprint_editor->string_table, (char*)"amount");
			node->values[1].text = NameFromText(blueprint_editor->string_table, (char*)"1");
		}
	}
	return true;
}

/** What can be done with each property of the blueprint. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuProperties(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	b32 b_picked = BlueprintEditorBuildMenuCount(blueprint_editor, ui);
	b32 b_title = false;
	for(u32 idx = 0;
		(idx < BLUEPRINT_PROPERTIES_MAX) && !NameIsNone(blueprint_editor->working->properties[idx].name);
		++idx)
	{
		blueprint_property_t *property = &blueprint_editor->working->properties[idx];
		blueprint_property_type_desc_t *type = BlueprintPropertyType(property->type);
		for(u32 which = 0;
			which < BlueprintPropertyFunction_Num;
			++which)
		{
			blueprint_function_desc_t *function = type->functions[which] ? BlueprintFunctionFind(type->functions[which]) : 0;
			char shown[BLUEPRINT_EDITOR_TEXT_MAX];
			char text[SERIALIZER_ERROR_MAX * 2];
			if(!function || !BlueprintEditorMenuHas(blueprint_editor, function))
			{
				continue;
			}
			BlueprintEditorFunctionName(function, property->name, shown, sizeof(shown));
			text_format(text, sizeof(text), "%s Properties %s %s", shown, function->name, function->help);
			if(!BlueprintEditorMenuTurnHas(blueprint_editor, shown, function->name, text))
			{
				continue;
			}
			if(!b_title)
			{
				b_title = true;
				UILabel(ui, "Properties").box->text_color = ui->theme.text_weak;
			}
			text_format(text, sizeof(text), "  %s###property_%u_%u", shown, idx, which);
			if(BlueprintEditorMenuItem(blueprint_editor, ui, text))
			{
				BlueprintEditorAddFromMenu(blueprint_editor, function, property->name);
				b_picked = true;
			}
			if(ui->popup_box->last->key == ui->hot_key)
			{
				blueprint_editor->menu_function = function;
				blueprint_editor->menu_property = property->name;
			}
		}
	}
	return b_picked;
}

/** The functions of the menu of each component: with an actor, only of the ones it has, or only of the ones it has not. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuComponents(blueprint_editor_t *blueprint_editor, ui_state_t *ui, b32 b_has)
{
	b32 b_picked = false;
	for(u32 idx = 0;
		idx < ComponentTypeCount();
		++idx)
	{
		component_type_desc_t *component = ComponentTypeAt(idx);
		if(!component)
		{
			continue;
		}
		b32 b_actor_has = blueprint_editor->actor && ActorFindComponent(blueprint_editor->actor, (u8)component->type);
		if((b_actor_has != 0) == (b_has != 0))
		{
			b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, component->name, component->type, false) || b_picked;
		}
	}
	return b_picked;
}

/** What is not a box: paste, and a comment. Not for a wire. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuActions(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	if(!NameIsNone(blueprint_editor->menu_category))
	{
		return false;
	}
	b32 b_picked = false;
	if(!blueprint_editor->b_wire_menu && (g_blueprint_clipboard.node_count > 0) && 
	   BlueprintEditorMenuTurnHas(blueprint_editor, (char*)"Paste here", 0, (char*)"Paste here") &&
	   BlueprintEditorMenuItem(blueprint_editor, ui, (char*)"Paste here (Ctrl+V)###menu_paste"))
	{
		BlueprintEditorPaste(blueprint_editor, blueprint_editor->menu_x, blueprint_editor->menu_y);
		b_picked = true;
	}
	if(!blueprint_editor->b_wire_menu && 
	   BlueprintEditorMenuTurnHas(blueprint_editor, (char*)"Add a comment", 0, (char*)"Add a comment, a note") &&
	   BlueprintEditorMenuItem(blueprint_editor, ui, (char*)"Add a comment###menu_add_comment"))
	{
		BlueprintEditorAddComment(blueprint_editor, blueprint_editor->menu_x, blueprint_editor->menu_y);
		b_picked = true;
	}
	return b_picked;
}

/** The menu of the right button: what can be done with a box, or every function there is. */
internal_f void
BlueprintEditorBuildMenu(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_editor->menu_function = 0;
	blueprint_editor->menu_property = NAME_NONE;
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
			BlueprintEditorDuplicatePicked(blueprint_editor);
		}
		if(UIDropdownItem(ui, "Copy (Ctrl+C)###menu_copy", false))
		{
			BlueprintEditorCopy(blueprint_editor);
		}
		if(UIDropdownItem(ui, "Put a comment round###menu_comment", false))
		{
			BlueprintEditorAddComment(blueprint_editor, 0.0f, 0.0f);
		}
		if(UIDropdownItem(ui, "Cut its wires###menu_cut", false))
		{
			BlueprintEditorCutPicked(blueprint_editor);
		}
		if(UIDropdownItem(ui, "Delete (Backspace)###menu_delete", false))
		{
			BlueprintEditorDeletePicked(blueprint_editor);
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
	if(BlueprintEditorBuildMenuCategories(blueprint_editor, ui) && field)
	{
		UISetFocus(ui, field, blueprint_editor->search, cstr_size(blueprint_editor->search)); // what is typed still goes to the search
	}
	blueprint_editor->menu_count = 0;
	blueprint_editor->b_menu_enter = ui->input.b_enter_pressed && (blueprint_editor->search[0] != 0);

	// What it begins with, always; and what the actor it was opened from can do, looked at each frame: a component added meanwhile is here at once.
	// Then what is of nobody.
	b32 b_searched = (blueprint_editor->search[0] != 0);
	b32 b_others = !blueprint_editor->actor || blueprint_editor->b_menu_others || b_searched || !NameIsNone(blueprint_editor->menu_category);
	b32 b_picked = false;
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	b32 b_widget_first = BlueprintNeedsAreOfWidget(&needs);
	for(blueprint_editor->menu_turn = 0;
		blueprint_editor->menu_turn < (u32)(b_searched ? BlueprintMenuTurn_Num : 1);
		++blueprint_editor->menu_turn)
	{
		b_picked = BlueprintEditorBuildMenuActions(blueprint_editor, ui) || b_picked;

		// Of a widget, or of an animation, what is of the widget goes first. Its events, only its own blueprint hears.
		if(blueprint_editor->b_of_widget)
		{
			b_picked = BlueprintEditorBuildMenuEvents(blueprint_editor, ui, true) || b_picked;
		}
		if(b_widget_first)
		{
			b_picked = BlueprintEditorBuildMenuWidget(blueprint_editor, ui) || b_picked;
		}
		b_picked = BlueprintEditorBuildMenuEvents(blueprint_editor, ui, false) || b_picked;
		b_picked = BlueprintEditorBuildMenuComponents(blueprint_editor, ui, true) || b_picked;
		b_picked = BlueprintEditorBuildMenuProperties(blueprint_editor, ui) || b_picked;
		b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"General", 0, false) || b_picked;
		b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"Values", 0, true) || b_picked;

		// The rest: with an actor, only if it is asked for or searched (they are good for a box about another one, or about a widget).
		if(b_others && !b_widget_first)
		{
			b_picked = BlueprintEditorBuildMenuEvents(blueprint_editor, ui, true) || b_picked;
			b_picked = BlueprintEditorBuildMenuWidget(blueprint_editor, ui) || b_picked;
		}
		if(b_others)
		{
			b_picked = BlueprintEditorBuildMenuComponents(blueprint_editor, ui, false) || b_picked;
		}
	}
	if(!b_others)
	{
		UISeparator(ui);
		blueprint_editor->b_menu_others = UIButton(ui, "Other components, and widgets...###menu_others").b_clicked;
	}

	// Nothing: it says so, and what is typed still goes to its search after an Enter.
	if(blueprint_editor->menu_count == 0)
	{
		UILabel(ui, "Nothing found").box->text_color = ui->theme.text_weak;
		if(blueprint_editor->b_menu_enter && field)
		{
			UISetFocus(ui, field, blueprint_editor->search, cstr_size(blueprint_editor->search));
		}
	}
	UIPopupEnd(ui);
	if(b_picked)
	{
		UIClearFocus(ui);
	}
}

/** What a function is (of a property: which one): its name (as the box has it, if it is of one), its kind, whose it is and its help. */
internal_f void
BlueprintEditorBuildFunction(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, blueprint_function_desc_t *function, name_t property, f32 width,
                             blueprint_node_t *node = 0)
{
	char shown[BLUEPRINT_EDITOR_TEXT_MAX];
	UILabel(ui, node ? BlueprintEditorNodeName(node, shown, sizeof(shown)) : BlueprintEditorFunctionName(function, property, shown, sizeof(shown)));
	char *owner = BlueprintFunctionOwnerName(blueprint_editor->shared_data, function);
	char kind[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(kind, sizeof(kind), "%s%s%s", k_blueprint_editor_kinds[function->kind].name, (char*)(owner[0] ? ". Of " : ""), owner);
	UILabel(ui, kind).box->text_color = ui->theme.text_weak;
	if(function->result != MetaType_none)
	{
		text_format(kind, sizeof(kind), "Gives: %s", BlueprintEditorTypeName(function->result, shown, sizeof(shown)));
		UILabel(ui, kind).box->text_color = BlueprintEditorTypeColor(function->result);
	}
	EditorToolBuildText(ui, font, function->help ? function->help : (char*)"", width, ui->theme.text);

	// What it is called in the code: the menu finds it by it too.
	text_format(kind, sizeof(kind), "In C++: %s", function->name);
	UILabel(ui, kind).box->text_color = ui->theme.text_weak;
}

/** If this actor has the blueprint that is open. */
internal_f b32
BlueprintEditorActorUsesIt(blueprint_editor_t *blueprint_editor, actor_t *actor)
{
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		if((actor->components[idx].type == ComponentType_Blueprint) &&
		   NameEquals(((blueprint_component_t*)actor->components[idx].component)->blueprint, blueprint_editor->file))
		{
			return true;
		}
	}
	return false;
}

/** What it needs of whoever has it, and the actors of the level that have it and lack something: a click picks one there. */
internal_f void
BlueprintEditorBuildNeeds(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, f32 width)
{
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	if((needs.component_count == 0) && !needs.asset_event)
	{
		return;
	}
	char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
	char names[BLUEPRINT_EDITOR_TEXT_MAX];
	if(BlueprintNeedsWriteMissing(&needs, 0, names, sizeof(names)) > 0)
	{
		text_format(text, sizeof(text), "Needs: %s", names);
		EditorToolBuildText(ui, font, text, width, ui->theme.text);
	}

	// The actors that have it.
	SCRATCH_ARENA(&g_memory.transient);
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_editor->shared_data, ActorManager);
	u32 alive_count = 0;
	actor_handle_t *alive = actor_manager ? ActorManagerAliveActors(temp_arena, actor_manager, &alive_count) : 0;
	actor_t **users = push_array(temp_arena, alive_count + 1, actor_t*);
	u32 user_count = 0;
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		if(BlueprintEditorActorUsesIt(blueprint_editor, actor))
		{
			users[user_count++] = actor;
		}
	}
	if(needs.asset_event && (user_count > 0))
	{
		text_format(text, sizeof(text), "%s is not an actor's: the %u that have this blueprint never hear it", needs.asset_event, user_count);
		EditorToolBuildText(ui, font, text, width, EDITOR_TOOL_RED);
	}

	// Of each component, who lacks it: the first ones by their name.
	for(u32 idx = 0;
		idx < needs.component_count;
		++idx)
	{
		component_type_desc_t *component = ComponentFindType(needs.components[idx]);
		u32 lacking_count = 0;
		for(u32 user = 0;
			component && (user < user_count);
			++user)
		{
			lacking_count += ActorFindComponent(users[user], (u8)component->type) ? 0 : 1;
		}
		if(lacking_count == 0)
		{
			continue;
		}
		text_format(text, sizeof(text), "%u of %u actors %s no %s:", lacking_count, user_count, (char*)((lacking_count == 1) ? "has" : "have"), component->name);
		EditorToolBuildText(ui, font, text, width, EDITOR_TOOL_RED);
		u32 shown = 0;
		for(u32 user = 0;
			(user < user_count) && (shown < BLUEPRINT_EDITOR_LACKING_MAX);
			++user)
		{
			if(ActorFindComponent(users[user], (u8)component->type))
			{
				continue;
			}
			text_format(names, sizeof(names), "Actor %u", users[user]->id);
			text_format(text, sizeof(text), "%s###lacking_%u_%u", NameIsNone(users[user]->name) ? names : NameText(users[user]->name),
			            component->type, users[user]->id);
			if(UIButton(ui, text).b_clicked)
			{
				blueprint_editor->ask_select = ActorHandleOf(users[user]);
			}
			++shown;
		}
		if(shown < lacking_count)
		{
			text_format(text, sizeof(text), "and %u more", lacking_count - shown);
			UILabel(ui, text).box->text_color = ui->theme.text_weak;
		}
	}
	UISeparator(ui);
}

/** A value that comes by a wire: from whom, and a button to let go of it. */
internal_f void
BlueprintEditorBuildWired(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, blueprint_value_t *value, char *name, u32 meta_type)
{
	blueprint_node_t *source = BlueprintFindNode(blueprint_editor->working, value->from);
	char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
	char source_name[BLUEPRINT_EDITOR_TEXT_MAX];
	char output_name[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(source_name, sizeof(source_name), "(not there)");
	if(source)
	{
		BlueprintEditorNodeName(source, source_name, sizeof(source_name));
	}
	EditorToolShownName(NameIsNone(value->output) ? (char*)"" : NameText(value->output), output_name, sizeof(output_name));
	text_format(text, sizeof(text), "%s: from %u %s%s%s", name, value->from, source_name, (char*)(output_name[0] ? ", " : ""), output_name);
	UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(meta_type);
	text_format(text, sizeof(text), "Take its wire off###unwire_%s", NameText(value->name));
	if(UIButton(ui, text).b_clicked)
	{
		BlueprintNodeWireValue(node, value->name, 0, NAME_NONE);
	}
}

/** Whom a box is about: itself, or another one, picked from the named actors of the level (of a component, the ones that have it), or by its
 * name, written: one that is born later is not there yet. */
internal_f void
BlueprintEditorBuildTarget(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, blueprint_function_desc_t *function)
{
	if(BlueprintFunctionIsAboutWidget(function))
	{
		if(BlueprintNodeWidgetIsWired(node))
		{
			BlueprintEditorBuildWired(blueprint_editor, ui, node, BlueprintFindValue(node, (char*)BLUEPRINT_TARGET_WIDGET), (char*)"Widget", MetaType_widget_handle_t);
			return;
		}
		UILabel(ui, "Widget: this one, or another by a wire").box->text_color = BlueprintEditorTypeColor(MetaType_widget_handle_t);
		return;
	}
	if(BlueprintNodeTargetIsWired(node))
	{
		BlueprintEditorBuildWired(blueprint_editor, ui, node, BlueprintFindValue(node, (char*)BLUEPRINT_TARGET), (char*)"Actor", MetaType_actor_handle_t);
		return;
	}
	char *shown = NameIsNone(node->target) ? (char*)"(itself)" : NameText(node->target);
	if(!UIDropdownBegin(ui, "Actor###target_list", shown, cstr_size(shown)))
	{
		return;
	}
	if(UIDropdownItem(ui, "(itself)###target_itself", NameIsNone(node->target)))
	{
		node->target = NAME_NONE;
	}

	SCRATCH_ARENA(&g_memory.transient);
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_editor->shared_data, ActorManager);
	u32 alive_count = 0;
	actor_handle_t *alive = actor_manager ? ActorManagerAliveActors(temp_arena, actor_manager, &alive_count) : 0;
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		// Of the ones with the same name, the first one: it is who the name finds.
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		b32 b_shown = !NameIsNone(actor->name) && (!function->component || ActorFindComponent(actor, (u8)function->component));
		if(!b_shown || !ActorHandleEqual(ActorManagerFindActorByName(actor_manager, actor->name), alive[idx]))
		{
			continue;
		}
		char item[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(item, sizeof(item), "%s###target_%u", NameText(actor->name), actor->id);
		if(UIDropdownItem(ui, item, NameEquals(actor->name, node->target)))
		{
			node->target = actor->name;
		}
	}

	// Written.
	UILabel(ui, "Or its name:").box->text_color = ui->theme.text_weak;
	char *target = NameIsNone(node->target) ? (char*)"" : NameText(node->target);
	if(UITextField(ui, "###target", target, cstr_size(target)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		char typed[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(typed, sizeof(typed), "%.*s", (s32)length, text);
		node->target = typed[0] ? NameFromText(blueprint_editor->string_table, typed) : NAME_NONE;
		UIPopupClose(ui);
	}
	UIDropdownEnd(ui);
}

/** An element of the widget, in a list: of a "button", only the buttons; of a "timeline", its timelines; and in an event it can be any of them. One that is not there is said in red.
 * True if another one was picked. */
internal_f b32
BlueprintEditorBuildElementPicker(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *name, u32 wanted, char *none, name_t *element)
{
	b32 b_missing = !NameIsNone(*element) && !BlueprintEditorFindPart(blueprint_editor, *element, wanted);
	char label[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(label, sizeof(label), "%s###element_list", name);
	char shown[BLUEPRINT_EDITOR_TEXT_MAX * 2];
	text_format(shown, sizeof(shown), "%s%s", NameIsNone(*element) ? (none ? none : (char*)"(pick one)") : NameText(*element), (char*)(b_missing ? " (not there)" : ""));
	ui_color_t text_color = ui->theme.text;
	ui->theme.text = b_missing ? EDITOR_TOOL_RED : text_color;
	b32 b_open = UIDropdownBegin(ui, label, shown, cstr_size(shown));
	ui->theme.text = text_color;
	if(!b_open)
	{
		return false;
	}
	b32 b_picked = false;
	char none_item[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(none_item, sizeof(none_item), "%s###element_any", none ? none : (char*)"");
	if(none && UIDropdownItem(ui, none_item, NameIsNone(*element)))
	{
		*element = NAME_NONE;
		b_picked = true;
	}
	u32 count = 0;
	for(u32 idx = 0;
		idx < blueprint_editor->element_count;
		++idx)
	{
		blueprint_editor_element_t *it = &blueprint_editor->elements[idx];
		if(!BlueprintEditorPartFits(it->part, wanted))
		{
			continue;
		}
		++count;
		char item[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		text_format(item, sizeof(item), "%s###element_%u", NameText(it->name), idx);
		if(UIDropdownItem(ui, item, NameEquals(it->name, *element)))
		{
			*element = it->name;
			b_picked = true;
		}
	}
	if(count == 0)
	{
		char *empty = (wanted == BlueprintEditorPart_Button) ? (char*)"The widget has no buttons" :
		              (wanted == BlueprintEditorPart_Timeline) ? (char*)"The widget has no timelines: they are made in it, under its drawing" : (char*)"The widget is empty";
		UILabel(ui, empty).box->text_color = ui->theme.text_weak;
	}
	UIDropdownEnd(ui);
	return b_picked;
}

/** A type of component, from a list. If another one was picked. */
internal_f b32
BlueprintEditorBuildComponentPicker(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *name, name_t *component)
{
	char label[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(label, sizeof(label), "%s###component_list", name);
	char shown[BLUEPRINT_EDITOR_TEXT_MAX] = "(pick one)";
	if(!NameIsNone(*component))
	{
		EditorToolShownName(NameText(*component), shown, sizeof(shown));
	}
	if(!UIDropdownBegin(ui, label, shown, cstr_size(shown)))
	{
		return false;
	}
	b32 b_picked = false;
	for(u32 idx = 0;
		idx < ComponentTypeCount();
		++idx)
	{
		component_type_desc_t *type = ComponentTypeAt(idx);
		if(type->type == ComponentType_None)
		{
			continue;
		}
		char title[BLUEPRINT_EDITOR_TEXT_MAX];
		char item[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		text_format(item, sizeof(item), "%s###component_%u", EditorToolShownName(type->name, title, sizeof(title)), (u32)type->type);
		if(UIDropdownItem(ui, item, !NameIsNone(*component) && cstr_compare(NameText(*component), type->name)))
		{
			*component = NameFromText(blueprint_editor->string_table, type->name);
			b_picked = true;
		}
	}
	UIDropdownEnd(ui);
	return b_picked;
}

/** Which property a box uses: one of the ones of its type. True if another one was picked. */
internal_f b32
BlueprintEditorBuildPropertyPicker(blueprint_editor_t *blueprint_editor, ui_state_t *ui, u32 type, name_t *property)
{
	char *shown = NameIsNone(*property) ? (char*)"(none)" : NameText(*property);
	if(!UIDropdownBegin(ui, "property###property_picker", shown, cstr_size(shown)))
	{
		return false;
	}
	b32 b_picked = false;
	for(u32 idx = 0;
		(idx < BLUEPRINT_PROPERTIES_MAX) && !NameIsNone(blueprint_editor->working->properties[idx].name);
		++idx)
	{
		blueprint_property_t *other = &blueprint_editor->working->properties[idx];
		char item[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(item, sizeof(item), "%s###property_pick_%u", NameText(other->name), idx);
		if(((u32)other->type == type) && UIDropdownItem(ui, item, NameEquals(other->name, *property)))
		{
			*property = other->name;
			b_picked = true;
		}
	}
	UIDropdownEnd(ui);
	return b_picked;
}

/** The property picked: its name, its type and how it begins. */
internal_f void
BlueprintEditorBuildProperty(blueprint_editor_t *blueprint_editor, ui_state_t *ui, u32 idx)
{
	blueprint_property_t *property = &blueprint_editor->working->properties[idx];
	blueprint_property_type_desc_t *type = BlueprintPropertyType(property->type);
	char text[BLUEPRINT_EDITOR_TEXT_MAX];

	// The keys hang from this box: another one picked while something is typed lets go of it.
	text_format(text, sizeof(text), "###picked_property_%u", idx);
	UIColumnBegin(ui, text);
	UILabel(ui, "Property").box->text_color = ui->theme.text_weak;
	if(UITextField(ui, "name###property_name", NameText(property->name), cstr_size(NameText(property->name))).b_committed)
	{
		u32 length = 0;
		char *typed = UIEditText(ui, &length);
		text_format(text, sizeof(text), "%.*s", (s32)length, typed);
		BlueprintEditorRenameProperty(blueprint_editor, idx, text);
	}

	// Its type. What it was worth does not fit in another one.
	char shown[BLUEPRINT_EDITOR_TEXT_MAX];
	char *type_name = type->list ? type->list : BlueprintEditorTypeName(type->meta_type, shown, sizeof(shown)); // not always in shown
	if(UIDropdownBegin(ui, "type###property_type", type_name, cstr_size(type_name)))
	{
		for(u32 other = 0;
			other < BlueprintProperty_Num;
			++other)
		{
			char other_name[BLUEPRINT_EDITOR_TEXT_MAX];
			char item[BLUEPRINT_EDITOR_TEXT_MAX];
			blueprint_property_type_desc_t *other_type = BlueprintPropertyType(other);
			text_format(item, sizeof(item), "%s###property_type_%u",
			            other_type->list ? other_type->list : BlueprintEditorTypeName(other_type->meta_type, other_name, sizeof(other_name)), other);
			if(UIDropdownItem(ui, item, other == (u32)property->type) && (other != (u32)property->type))
			{
				BlueprintEditorSetPropertyType(blueprint_editor, idx, other);
			}
		}
		UIDropdownEnd(ui);
	}

	// How it begins.
	type = BlueprintPropertyType(property->type);
	u64 value = 0;
	BlueprintPropertyReadStart(property, &value);
	if(type->list || (type->type == BlueprintProperty_Actor) || (type->type == BlueprintProperty_Widget))
	{
		UILabel(ui, (char*)(type->list ? "It begins empty" : (type->type == BlueprintProperty_Actor) ? "It begins as nobody" : "It begins as none")).box->text_color = ui->theme.text_weak;
	}
	else
	{
		editor_property_context_t context = {};
		context.string_table = blueprint_editor->string_table;
		if(EditorDrawEditableValue(ui, (char*)"begins as###property_start", (char*)"text", type->meta_type, &value, &context))
		{
			member_definition member = { "text", type->meta_type, 0, 0, 0 };
			BlueprintWriteValueText(&member, &value, text, sizeof(text));
			property->text = NameFromText(blueprint_editor->string_table, text);
		}
	}
	// An Input, in the blueprint of something that is made with them (a camera effect); a list cannot be one.
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	blueprint_function_desc_t *event = needs.asset_event ? BlueprintFunctionFind(needs.asset_event) : 0;
	b32 b_can_input = !type->list && event && AssetTypeHasInputs(event->asset_type);
	char *said = (char*)"Each actor has its own, and it begins the same for all";
	if(b_can_input || property->b_input)
	{
		b32 b_input = property->b_input;
		if(UICheckbox(ui, "Input###property_input", &b_input).b_clicked)
		{
			property->b_input = (b_input != 0);
		}
		said = (char*)(b_input ? "The box that uses it shows this one, and can change how it begins" : "Only of this blueprint: mark Input so that the box that uses it can change it");
	}
	EditorToolBuildText(ui, UI_STACK_TOP(ui, font), said, BLUEPRINT_EDITOR_RIGHT_WIDTH - 40.0f, ui->theme.text_weak);
	if(UIButton(ui, "Delete###property_delete").b_clicked)
	{
		BlueprintEditorDeleteProperty(blueprint_editor, idx);
	}
	UIColumnEnd(ui);
}

/** What the blueprint keeps for the actor it was opened from or, without one, for the first that has it; 0 if the game does not play, or none of its
 * properties was used yet. */
internal_f blueprint_memory_t*
BlueprintEditorMemory(blueprint_editor_t *blueprint_editor)
{
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager);
	if(blueprint_editor->actor)
	{
		return BlueprintManagerFindMemory(blueprint_manager, blueprint_editor->file, ActorHandleOf(blueprint_editor->actor));
	}
	for(u32 idx = 0;
		blueprint_manager && (idx < blueprint_manager->memory_count);
		++idx)
	{
		if(NameEquals(blueprint_manager->memories[idx].blueprint, blueprint_editor->file))
		{
			return &blueprint_manager->memories[idx];
		}
	}
	return 0;
}

/** The properties of the blueprint: a line each, with how it begins or, while the game plays, what it is worth now. A click picks it. */
internal_f void
BlueprintEditorBuildProperties(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Properties###properties", rect);
	blueprint_memory_t *memory = BlueprintEditorMemory(blueprint_editor);
	for(u32 idx = 0;
		(idx < BLUEPRINT_PROPERTIES_MAX) && !NameIsNone(blueprint_editor->working->properties[idx].name);
		++idx)
	{
		blueprint_property_t *property = &blueprint_editor->working->properties[idx];
		u32 meta_type = BlueprintPropertyType(property->type)->meta_type;
		u64 value = 0;
		BlueprintPropertyReadStart(property, &value);

		// Now, if its asset is played as it is here.
		b32 b_now = false;
		for(u32 at = 0;
			memory && (at < memory->value_count);
			++at)
		{
			if(NameEquals(memory->values[at].name, property->name) && (memory->values[at].type == (u32)property->type))
			{
				value = memory->values[at].value;
				b_now = true;
			}
		}
		char shown[BLUEPRINT_VALUE_TEXT_MAX];
		member_definition member = { "value", meta_type, 0, 0, 0 };
		if(BlueprintPropertyType(property->type)->list)
		{
			text_format(shown, sizeof(shown), (char*)((value > 0) ? "%u in it" : "empty"), (u32)value);
		}
		else
		{
			BlueprintWriteValueText(&member, &value, shown, sizeof(shown));
		}
		actor_t *actor = (property->type == BlueprintProperty_Actor) ?
		                 ActorManagerFindActor(SUBSYSTEM(blueprint_editor->shared_data, ActorManager), *(actor_handle_t*)&value) : 0;
		char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		text_format(text, sizeof(text), "%s = %s%s###property_%u", NameText(property->name),
		            (actor && !NameIsNone(actor->name)) ? NameText(actor->name) : shown, (char*)(b_now ? "  (now)" : ""), idx);
		ui_signal_t line = UIButton(ui, text);
		line.box->text_color = BlueprintEditorTypeColor(meta_type);
		if((blueprint_editor->selected == 0) && (blueprint_editor->property_selected == idx + 1))
		{
			line.box->border_color = ui->theme.accent;
		}
		if(line.b_clicked)
		{
			BlueprintEditorPickNothing(blueprint_editor);
			blueprint_editor->property_selected = idx + 1;
		}
	}
	if(UIButton(ui, "+ Add property###property_add").b_clicked)
	{
		BlueprintEditorAddProperty(blueprint_editor, (char*)"value");
	}
	UIPanelEnd(ui);
}

/** The comment that is picked: its text. */
internal_f void
BlueprintEditorBuildComment(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, f32 text_width, u32 idx)
{
	blueprint_comment_t *comment = &blueprint_editor->working->comments[idx];
	char key[32];
	text_format(key, sizeof(key), "###picked_comment_%u", idx);
	UIColumnBegin(ui, key);
	UILabel(ui, "Comment");
	EditorToolBuildText(ui, font, (char*)"It does nothing: it is for whoever reads this.", text_width, ui->theme.text_weak);
	char *text = NameIsNone(comment->text) ? (char*)"" : NameText(comment->text);
	ui_signal_t field = UITextField(ui, "text###comment_text", text, cstr_size(text));
	if(blueprint_editor->b_comment_new)
	{
		UISetFocus(ui, field.box, (char*)"", 0);
		blueprint_editor->b_comment_new = false;
	}
	else if(field.b_committed)
	{
		u32 length = 0;
		char *edited = UIEditText(ui, &length);
		char typed[UI_EDIT_MAX + 1];
		text_format(typed, sizeof(typed), "%.*s", (s32)length, edited);
		comment->text = typed[0] ? NameFromText(blueprint_editor->string_table, typed) : NAME_NONE;
	}
	if(UIButton(ui, "Delete###comment_delete").b_clicked)
	{
		BlueprintEditorDeleteComment(blueprint_editor, idx);
	}
	UIColumnEnd(ui);
}

/** While the game plays, the blueprints that are waiting, of all: whose, in which box and for how long. A click goes to the box or, of another
 * blueprint, opens it. */
internal_f void
BlueprintEditorBuildRunning(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "Going on now###running", rect);
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(blueprint_editor->shared_data, BlueprintManager);
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_editor->shared_data, ActorManager);
	u32 run_count = blueprint_manager ? blueprint_manager->run_count : 0;
	if(run_count == 0)
	{
		UILabel(ui, "No blueprint is waiting").box->text_color = ui->theme.text_weak;
	}
	u32 shown = (run_count > BLUEPRINT_EDITOR_RUNNING_MAX) ? (BLUEPRINT_EDITOR_RUNNING_MAX - 1) : run_count; // the last line says how many more
	for(u32 idx = 0;
		idx < shown;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		b32 b_this = NameEquals(run->blueprint, blueprint_editor->file);
		blueprint_asset_t *blueprint = b_this ? blueprint_editor->working : BlueprintManagerAsset(blueprint_manager, run->blueprint);
		blueprint_node_t *node = blueprint ? BlueprintFindNode(blueprint, run->node) : 0;
		char name[BLUEPRINT_EDITOR_TEXT_MAX] = "a box that went";
		if(node)
		{
			BlueprintEditorNodeName(node, name, sizeof(name));
		}
		actor_t *actor = ActorManagerFindActor(actor_manager, run->actor);
		char *who = (actor && !NameIsNone(actor->name)) ? NameText(actor->name) : EditorFileName(NameText(run->blueprint));
		char text[BLUEPRINT_EDITOR_TEXT_MAX * 3];
		text_format(text, sizeof(text), "%.1f s  %s: %s###running_%u", run->seconds, who, name, idx);
		ui_signal_t line = UIButton(ui, text);
		line.box->text_color = b_this ? ui->theme.text : ui->theme.text_weak;
		if(line.b_clicked && b_this)
		{
			BlueprintEditorShowNode(blueprint_editor, run->node);
		}
		else if(line.b_clicked)
		{
			blueprint_editor->open_asset.path = run->blueprint;
			blueprint_editor->open_asset.actor = run->actor;
		}
	}
	if(shown < run_count)
	{
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "and %u more", run_count - shown);
		UILabel(ui, text).box->text_color = ui->theme.text_weak;
	}
	UIPanelEnd(ui);
}

/** The Inputs of what this box makes, by the asset that is picked in it: written, by a wire, or as the asset says; and whether it waits. */
internal_f void
BlueprintEditorBuildInputs(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, blueprint_function_desc_t *function,
                           editor_property_context_t *context)
{
	blueprint_inputs_t inputs;
	BlueprintNodeInputs(blueprint_editor->working, BlueprintEditorAssets(blueprint_editor), node, function, &inputs);
	for(u32 idx = 0;
		idx <= inputs.count;
		++idx)
	{
		// The last one is whether it waits.
		b32 b_wait = (idx == inputs.count);
		blueprint_input_t *input = b_wait ? 0 : &inputs.inputs[idx];
		member_definition member = b_wait ? *BlueprintFindParameter(function, (char*)BLUEPRINT_WAIT) : input->member;
		member.offset = 0;
		name_t value_name = NameFromText(blueprint_editor->string_table, b_wait ? (char*)BLUEPRINT_WAIT : input->name);
		blueprint_value_t *value = b_wait ? BlueprintFindValue(node, (char*)BLUEPRINT_WAIT) : BlueprintFindInputValue(node, input);
		value_name = value ? value->name : value_name; // it may say it by a name it had
		char name[BLUEPRINT_EDITOR_TEXT_MAX];
		EditorToolShownName(b_wait ? (char*)BLUEPRINT_EDITOR_WAIT : (char*)member.name, name, sizeof(name));
		if(value && (value->from != 0))
		{
			BlueprintEditorBuildWired(blueprint_editor, ui, node, value, name, member.meta_type);
			continue;
		}
		char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		if((member.meta_type == MetaType_actor_handle_t) || (member.meta_type == MetaType_widget_handle_t))
		{
			text_format(text, sizeof(text), (char*)((member.meta_type == MetaType_actor_handle_t) ? "%s: an actor, by a wire" : "%s: a widget, by a wire"), name);
			UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member.meta_type);
			continue;
		}

		// The element of an animation, picked from the ones of this widget, if it is played on this one.
		blueprint_value_t *widget = BlueprintFindValue(node, (char*)"widget");
		if(input && (blueprint_editor->widget_count > 0) && cstr_compare(input->name, (char*)BLUEPRINT_ANIMATION_ELEMENT) && (!widget || (widget->from == 0)))
		{
			name_t element = value ? value->text : NAME_NONE;
			if(BlueprintEditorBuildElementPicker(blueprint_editor, ui, name, false, (char*)"(as the animation says)", &element))
			{
				BlueprintNodeSayValue(node, value_name, element);
			}
			continue;
		}

		// What it says or, without it, what the asset does.
		char written[BLUEPRINT_VALUE_TEXT_MAX] = {};
		b32 b_said = value && !NameIsNone(value->text);
		if(b_said)
		{
			text_format(written, sizeof(written), "%s", NameText(value->text));
		}
		else if(input)
		{
			BlueprintInputWriteDefault(BlueprintEditorAssets(blueprint_editor), node, function, input, written, sizeof(written));
		}
		u64 read[4] = {};
		char error[SERIALIZER_ERROR_MAX];
		type_definition *type = ReflectionFindType(member.meta_type);
		if(!type || (type->size > sizeof(read)))
		{
			continue;
		}
		if(written[0])
		{
			BlueprintReadValue(blueprint_editor->string_table, &member, NameFromText(blueprint_editor->string_table, written), read, error);
		}
		text_format(text, sizeof(text), "%s###input_%s", name, NameText(value_name));
		if(EditorDrawEditableValue(ui, text, member.name, member.meta_type, read, context))
		{
			BlueprintWriteValueText(&member, read, written, sizeof(written));
			b32 b_nothing = b_wait && !*(bool*)read;
			if(!BlueprintNodeSayValue(node, value_name, b_nothing ? NAME_NONE : NameFromText(blueprint_editor->string_table, written)))
			{
				EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "That box says %u values already, no more fit", BLUEPRINT_NODE_VALUES_MAX);
			}
		}
		else if(b_said && input)
		{
			// Back to what the asset says.
			text_format(text, sizeof(text), "As its asset says###input_reset_%s", NameText(value_name));
			if(UIButton(ui, text).b_clicked)
			{
				BlueprintNodeSayValue(node, value_name, NAME_NONE);
			}
		}
	}

	// The ones that what it asks for has not: in red, to take them off.
	for(u32 idx = 0;
		inputs.b_all && (idx < ArrayCount(node->values));
		++idx)
	{
		blueprint_value_t *value = &node->values[idx];
		if(NameIsNone(value->name) || !BlueprintNameIsInput(value->name) || ((value->from == 0) && NameIsNone(value->text)) ||
		   BlueprintFindInput(&inputs, NameText(value->name)))
		{
			continue;
		}
		char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
		text_format(text, sizeof(text), "%s = %s: there is no such Input", NameText(value->name),
		            (value->from != 0) ? (char*)"a wire" : NameText(value->text));
		UILabel(ui, text).box->text_color = EDITOR_TOOL_RED;
		text_format(text, sizeof(text), "Take it off###input_off_%s", NameText(value->name));
		if(UIButton(ui, text).b_clicked)
		{
			// Its wire, or what it says.
			name_t gone = value->name;
			BlueprintNodeWireValue(node, gone, 0, NAME_NONE);
			BlueprintNodeSayValue(node, gone, NAME_NONE);
			break;
		}
	}
}

/** The box picked: what it does and what it is given. With the menu open, the function under the mouse. */
internal_f void
BlueprintEditorBuildPicked(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, ui_rect_t rect)
{
	UIPanelBegin(ui, "Box###box", rect);
	UIPushLabelWidth(ui, EDITOR_UI_LABEL_WIDTH);
	f32 text_width = rect.x1 - rect.x0 - 24.0f;
	BlueprintEditorBuildNeeds(blueprint_editor, ui, font, text_width);
	if(blueprint_editor->menu_function)
	{
		BlueprintEditorBuildFunction(blueprint_editor, ui, font, blueprint_editor->menu_function, blueprint_editor->menu_property, text_width);
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, blueprint_editor->selected);
	if(node)
	{
		blueprint_editor->property_selected = 0;
	}
	if(!node && (blueprint_editor->property_selected != 0))
	{
		BlueprintEditorBuildProperty(blueprint_editor, ui, blueprint_editor->property_selected - 1);
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	if(!node && (blueprint_editor->comment_selected != 0))
	{
		BlueprintEditorBuildComment(blueprint_editor, ui, font, text_width, blueprint_editor->comment_selected - 1);
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	if(!node && (blueprint_editor->reroute_selected != 0))
	{
		UILabel(ui, "Bridge");
		EditorToolBuildText(ui, font, (char*)"Its wire goes through it: drag it to where it is clear. It changes nothing of what the blueprint does. From the square by it, another wire is pulled.", text_width, ui->theme.text_weak);
		if(UIButton(ui, "Take it off###reroute_delete").b_clicked)
		{
			BlueprintEditorDeleteReroute(blueprint_editor, blueprint_editor->reroute_selected);
		}
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	if(!node && (blueprint_editor->picked_count > 0))
	{
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		u32 bridge_count = 0;
		for(u32 idx = 0;
			idx < blueprint_editor->picked_count;
			++idx)
		{
			bridge_count += blueprint_editor->picked[idx].b_reroute ? 1 : 0;
		}
		u32 box_count = blueprint_editor->picked_count - bridge_count;
		text_format(text, sizeof(text), "%u box%s picked", box_count, (char*)((box_count == 1) ? "" : "es"));
		if(bridge_count > 0)
		{
			text_format(text, sizeof(text), "%u box%s and %u bridge%s picked", box_count, (char*)((box_count == 1) ? "" : "es"), bridge_count, (char*)((bridge_count == 1) ? "" : "s"));
		}
		UILabel(ui, text);
		EditorToolBuildText(ui, font, (char*)"Drag one: they all move. The right button: copy, delete or put a comment round them.", text_width, ui->theme.text_weak);
		UIPopLabelWidth(ui);
		UIPanelEnd(ui);
		return;
	}
	if(!node)
	{
		UILabel(ui, "Nothing picked");
		UIPopLabelWidth(ui);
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
		BlueprintEditorBuildFunction(blueprint_editor, ui, font, function, BlueprintEditorNodeProperty(node), text_width, node);
	}
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintEditorNodeProblem(blueprint_editor, node, problem))
	{
		EditorToolBuildText(ui, font, problem, text_width, EDITOR_TOOL_RED);
	}
	blueprint_error_t *error = BlueprintEditorLastError(blueprint_editor, node->id);
	if(error)
	{
		// While it played: of whom, and how many times.
		char text[SERIALIZER_ERROR_MAX * 2];
		char times[32] = {};
		if(error->count > 1)
		{
			text_format(times, sizeof(times), ", %u times", error->count);
		}
		text_format(text, sizeof(text), "Playing%s%s%s: %s", (char*)(error->who[0] ? ", " : ""), error->who, times, error->text);
		EditorToolBuildText(ui, font, text, text_width, EDITOR_TOOL_RED);
	}
	UISeparator(ui);

	// Whom it is about.
	if(function && (function->kind != BlueprintFunction_Event) && BlueprintEditorHasTarget(node))
	{
		BlueprintEditorBuildTarget(blueprint_editor, ui, node, function);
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
		context.open_asset = &blueprint_editor->open_asset;
		context.shared_data = blueprint_editor->shared_data;
		b32 b_changed = false;
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			// One that comes by a wire is not written here: from whom, and a button to let go of it.
			member_definition *member = (member_definition*)&type->members[idx];
			blueprint_value_t *value = BlueprintFindValue(node, member->name);
			char name[BLUEPRINT_EDITOR_TEXT_MAX];
			EditorToolShownName((char*)member->name, name, sizeof(name));
			blueprint_property_type_desc_t *property_type = BlueprintPropertyTypeOfFunction(function);
			if(property_type && cstr_compare(member->name, (char*)BLUEPRINT_PROPERTY))
			{
				b_changed = BlueprintEditorBuildPropertyPicker(blueprint_editor, ui, property_type->type, (name_t*)((u8*)parameters + member->offset)) || b_changed;
				continue;
			}
			if(value && (value->from != 0))
			{
				BlueprintEditorBuildWired(blueprint_editor, ui, node, value, name, member->meta_type);
				continue;
			}
			if(member->meta_type == MetaType_object_handle_t)
			{
				char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
				text_format(text, sizeof(text), "%s: the one that was applied, for the boxes after it", name);
				EditorToolBuildText(ui, font, text, text_width, BlueprintEditorTypeColor(member->meta_type));
				continue;
			}
			if(member->meta_type == MetaType_widget_handle_t)
			{
				char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
				text_format(text, sizeof(text), "%s: this one, or another by a wire", name);
				UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member->meta_type);
				continue;
			}
			if(member->meta_type == MetaType_blueprint_list_t)
			{
				char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
				text_format(text, sizeof(text), "%s: a list, by a wire", name);
				UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member->meta_type);
				continue;
			}
			if(member->meta_type == MetaType_actor_handle_t)
			{
				char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
				b32 b_event = (function->kind == BlueprintFunction_Event);
				char *how = b_event ? (char*)"%s: an actor, for the boxes after it" : (char*)"%s: an actor, by a wire";
				text_format(text, sizeof(text), how, name);
				UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member->meta_type);
				continue;
			}

			// An element, one of the ones that the widget has; with no widget to look at, it is typed.
			if(BlueprintEditorIsElement(function, member) && (blueprint_editor->widget_count > 0) && !BlueprintNodeWidgetIsWired(node))
			{
				char *none = (function->kind == BlueprintFunction_Event) ? (char*)"(any)" : !BlueprintValueMustBeWritten(function, member) ? (char*)BLUEPRINT_EDITOR_WHOLE_WIDGET : 0;
				b_changed = BlueprintEditorBuildElementPicker(blueprint_editor, ui, name, BlueprintEditorPartOfParameter((char*)member->name), none, (name_t*)((u8*)parameters + member->offset)) || b_changed;
				continue;
			}

			// A component, one of the ones there are.
			if((member->meta_type == MetaType_name_t) && cstr_compare(member->name, (char*)BLUEPRINT_COMPONENT))
			{
				b_changed = BlueprintEditorBuildComponentPicker(blueprint_editor, ui, name, (name_t*)((u8*)parameters + member->offset)) || b_changed;
				continue;
			}

			// An asset, only of the class its function says.
			context.soft_asset_type = function->asset_types[idx] ? function->asset_types[idx] : EditorSoftAssetClass(function->parameters, (char*)member->name);
			char label[BLUEPRINT_EDITOR_TEXT_MAX * 2];
			text_format(label, sizeof(label), "%s###%s", name, member->name);
			if(EditorDrawEditableValue(ui, label, member->name, member->meta_type, (u8*)parameters + member->offset, &context))
			{
				b_changed = true;
			}
		}
		if(b_changed)
		{
			// Another asset may have other Inputs: the ones that are called the same stay.
			BlueprintNodeWriteValues(blueprint_editor->string_table, node, function, parameters);
			BlueprintNodeDropInputs(blueprint_editor->working, BlueprintEditorAssets(blueprint_editor), blueprint_editor->string_table, node, function);
		}
		if(BlueprintFunctionMayWait(function))
		{
			BlueprintEditorBuildInputs(blueprint_editor, ui, node, function, &context);
		}
	}
	UIColumnEnd(ui);
	UIPopLabelWidth(ui);
	UIPanelEnd(ui);
}

internal_f void
BlueprintEditorBuildFilePanel(blueprint_editor_t *blueprint_editor, ui_state_t *ui, f32 width)
{
	editor_file_panel_t panel = {};

	// Of a Data Asset (a quest, a game mode by its rules): it says so, as it is no actor's.
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint_editor->working, &needs);
	blueprint_function_desc_t *event = needs.asset_event ? BlueprintFunctionFind(needs.asset_event) : 0;
	char *owner = event ? BlueprintFunctionOwnerName(blueprint_editor->shared_data, event) : (char*)"";
	char title[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(title, sizeof(title), "Blueprint%s%s###blueprint_file", (char*)(owner[0] ? " of: " : ""), owner);
	panel.title = title;
	panel.margin = BLUEPRINT_EDITOR_MARGIN;
	panel.width = width;
	panel.file = blueprint_editor->file;
	panel.b_dirty = BlueprintEditorIsDirty(blueprint_editor);
	panel.history = &blueprint_editor->history;
	panel.error = blueprint_editor->problem;
	u32 error_node = blueprint_editor->problem_node;

	// With nothing wrong in it, what went wrong while it played.
	blueprint_error_t *error = blueprint_editor->problem[0] ? 0 : BlueprintEditorLastError(blueprint_editor, 0);
	char error_text[SERIALIZER_ERROR_MAX * 2];
	if(error)
	{
		text_format(error_text, sizeof(error_text), "Playing, box %u: %s", error->node, error->text);
		panel.error = error_text;
		error_node = error->node;
	}
	panel.error_color = EDITOR_TOOL_RED;
	panel.b_error_button = true;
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
		case EditorFileAction_Error:
		{
			BlueprintEditorShowNode(blueprint_editor, error_node);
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
			BlueprintEditorDuplicatePicked(blueprint_editor);
		}
		if(IsKeyJustPressed(InputKey_A))
		{
			BlueprintEditorPickRect(blueprint_editor, { -1.0e9f, -1.0e9f, 1.0e9f, 1.0e9f });
		}
		if(IsKeyJustPressed(InputKey_C))
		{
			BlueprintEditorCopy(blueprint_editor);
		}
		if(IsKeyJustPressed(InputKey_V))
		{
			// Where the mouse is or, out of the graph, in its corner.
			f32 x = blueprint_editor->mouse_x;
			f32 y = blueprint_editor->mouse_y;
			ui_rect_t graph = blueprint_editor->graph_rect;
			if((x < graph.x0) || (x >= graph.x1) || (y < graph.y0) || (y >= graph.y1))
			{
				x = graph.x0 + BLUEPRINT_EDITOR_SEE_LEFT;
				y = graph.y0 + BLUEPRINT_EDITOR_SEE_TOP;
			}
			BlueprintEditorToGraph(blueprint_editor, &x, &y);
			BlueprintEditorPaste(blueprint_editor, x, y);
		}
		return;
	}
	if(IsKeyJustPressed(InputKey_Backspace) || IsKeyJustPressed(InputKey_Delete))
	{
		BlueprintEditorDeletePicked(blueprint_editor);
	}
	if(IsKeyJustPressed(InputKey_F))
	{
		BlueprintEditorSeeAll(blueprint_editor);
	}
}

global_f void
BlueprintEditorUpdate(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt)
{
	TRACE(BlueprintEditorUpdate);
	blueprint_editor->open_asset = {};
	blueprint_editor->ask_select = ACTOR_HANDLE_NONE;
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_blueprint_editor_drawn = blueprint_editor;
	BlueprintEditorReadAgain(blueprint_editor, dt);
	BlueprintEditorReadWidgets(blueprint_editor, dt);

	// The middle button moves the boxes, whatever is under it.
	if(IsMouseButtonPressed(MouseButton_Middle) && !IsMouseButtonJustPressed(MouseButton_Middle))
	{
		blueprint_editor->graph_x += input->mouse_x - blueprint_editor->mouse_x;
		blueprint_editor->graph_y += input->mouse_y - blueprint_editor->mouse_y;
	}
	blueprint_editor->mouse_x = input->mouse_x;
	blueprint_editor->mouse_y = input->mouse_y;
	ui_rect_t graph = blueprint_editor->graph_rect; // the one that was drawn
	if((input->wheel != 0.0f) && !input->b_mouse_elsewhere && !UIPopupIsOpen(ui, UIKeyFromString(0, "###blueprint_menu")) && (ui->active_key == 0) &&
	   (input->mouse_x >= graph.x0) && (input->mouse_x < graph.x1) && (input->mouse_y >= graph.y0) && (input->mouse_y < graph.y1))
	{
		BlueprintEditorZoomWheel(blueprint_editor, input->wheel);
	}

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	// The boxes on the left, the one picked on the right.
	f32 margin = BLUEPRINT_EDITOR_MARGIN;
	f32 bottom = input->window_height - margin;
	f32 right = input->window_width - margin - BLUEPRINT_EDITOR_RIGHT_WIDTH;
	blueprint_editor->graph_rect = { margin, BLUEPRINT_EDITOR_TOP, right - margin, bottom };
	u32 property_count = BlueprintEditorPropertyCount(blueprint_editor);
	blueprint_editor->property_selected = (blueprint_editor->property_selected <= property_count) ? blueprint_editor->property_selected : 0; // undone
	f32 properties_top = bottom - BLUEPRINT_EDITOR_PROPERTY_ROW * (f32)(property_count + 2) - 8.0f;
	f32 running_top = blueprint_editor->b_playing ? (properties_top - margin - BLUEPRINT_EDITOR_PROPERTY_ROW * (f32)(BLUEPRINT_EDITOR_RUNNING_MAX + 1) - 8.0f) : properties_top;
	ui_rect_t picked = { right, BLUEPRINT_EDITOR_TOP, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, running_top - margin };
	ui_rect_t running = { right, running_top, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, properties_top - margin };
	ui_rect_t properties = { right, properties_top, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, bottom };

	if(!NameIsNone(blueprint_editor->ask_button))
	{
		BlueprintEditorShowButton(blueprint_editor, blueprint_editor->ask_button);
		blueprint_editor->ask_button = NAME_NONE;
	}
	if(blueprint_editor->ask_show != 0)
	{
		BlueprintEditorShowNode(blueprint_editor, blueprint_editor->ask_show);
		blueprint_editor->ask_show = 0;
	}
	BlueprintEditorCheckPicked(blueprint_editor);
	BlueprintEditorUpdateKeys(blueprint_editor, ui);
	EditorToolBackground(ui, input);
	BlueprintEditorCheck(blueprint_editor);
	BlueprintEditorBuildFilePanel(blueprint_editor, ui, input->window_width);
	BlueprintEditorBuildGraph(blueprint_editor, ui, font);
	BlueprintEditorBuildMenu(blueprint_editor, ui);
	BlueprintEditorBuildPicked(blueprint_editor, ui, font, picked);
	if(blueprint_editor->b_playing)
	{
		BlueprintEditorBuildRunning(blueprint_editor, ui, running);
	}
	BlueprintEditorBuildProperties(blueprint_editor, ui, properties);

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
