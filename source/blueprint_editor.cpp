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
	char *name; // for people
	ui_color_t color;
};

static const blueprint_editor_type_color_t k_blueprint_editor_type_colors[] =
{
	{ MetaType_s32,          "a whole number", UI_COLOR(70, 200, 190, 255)  },
	{ MetaType_f32,          "a number",       UI_COLOR(150, 215, 80, 255)  },
	{ MetaType_bool,         "yes or no",      UI_COLOR(215, 70, 70, 255)   },
	{ MetaType_name_t,       "a text",         UI_COLOR(225, 110, 205, 255) },
	{ MetaType_soft_asset_t, "an asset",       UI_COLOR(90, 150, 240, 255)  },
	{ MetaType_actor_handle_t, "an actor",     UI_COLOR(245, 205, 80, 255)  },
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


global_f char*
BlueprintEditorShownName(char *name, char *text, u32 text_size)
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
	BlueprintEditorShownName((char*)type->name, text, text_size);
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

global_f void
BlueprintEditorShowNode(blueprint_editor_t *blueprint_editor, u32 id)
{
	blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, id);
	if(!node)
	{
		return;
	}
	blueprint_editor->selected = id;
	ui_rect_t graph = blueprint_editor->graph_rect;
	blueprint_editor->graph_x = F32Round((graph.x1 - graph.x0 - BLUEPRINT_EDITOR_NODE_WIDTH) * 0.5f - node->x);
	blueprint_editor->graph_y = F32Round((graph.y1 - graph.y0 - BLUEPRINT_EDITOR_NODE_ROW) * 0.5f - node->y);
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
	blueprint_editor->b_wire_menu = false;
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
	blueprint_editor->problem_node = 0;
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
			blueprint_editor->problem_node = node->id;
		}
	}
}

global_f b32
BlueprintEditorWriteNew(string_table_t *string_table, char *path)
{
	SCRATCH_ARENA(&g_memory.transient);
	blueprint_asset_t *blueprint = push_struct_zeroed(temp_arena, blueprint_asset_t);
	blueprint->nodes[0].id = 1;
	blueprint->nodes[0].function = NameFromText(string_table, (char*)"OnBegin");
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
		char shown[BLUEPRINT_EDITOR_TEXT_MAX];
		char takes[BLUEPRINT_EDITOR_TEXT_MAX];
		char gives[BLUEPRINT_EDITOR_TEXT_MAX];
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "%s is %s, and that is %s: only the same type can be wired",
		                BlueprintEditorShownName((char*)member->name, shown, sizeof(shown)), BlueprintEditorTypeName(member->meta_type, takes, sizeof(takes)),
		                BlueprintEditorTypeName(type, gives, sizeof(gives)));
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
BlueprintEditorAddProperty(blueprint_editor_t *blueprint_editor)
{
	u32 count = BlueprintEditorPropertyCount(blueprint_editor);
	if(NameIsNone(blueprint_editor->file) || (count == BLUEPRINT_PROPERTIES_MAX))
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Error, "No room for more properties (BLUEPRINT_PROPERTIES_MAX is %u)", BLUEPRINT_PROPERTIES_MAX);
		return 0;
	}

	// A name nobody has.
	name_t name = NameFromText(blueprint_editor->string_table, (char*)"value");
	for(u32 number = 2;
		BlueprintFindProperty(blueprint_editor->working, name);
		++number)
	{
		char text[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "value_%u", number);
		name = NameFromText(blueprint_editor->string_table, text);
	}
	blueprint_property_t *property = &blueprint_editor->working->properties[count];
	*property = {};
	property->name = name;
	blueprint_editor->selected = 0;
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
	property->name = renamed;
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

		// "Add to" stays as it is if the new type has none: it says what is wrong.
		char *function = NameText(user->function);
		b32 b_get = cstr_compare(function, before->get);
		if(b_get || cstr_compare(function, before->set))
		{
			user->function = NameFromText(blueprint_editor->string_table, b_get ? after->get : after->set);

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

/** The name of a function as it is shown: "Sprite Set Mirrored" or, of a property, "Get times", "Set times", "Add to times". Into text. */
internal_f char*
BlueprintEditorFunctionName(blueprint_function_desc_t *function, name_t property, char *text, u32 text_size)
{
	blueprint_property_type_desc_t *type = BlueprintPropertyTypeOfFunction(function);
	if(!type)
	{
		return BlueprintEditorShownName(function->name, text, text_size);
	}
	char *what = cstr_compare(function->name, type->get) ? (char*)"Get" : cstr_compare(function->name, type->set) ? (char*)"Set" : (char*)"Add to";
	text_format(text, text_size, "%s %s", what, NameIsNone(property) ? (char*)"(nothing)" : NameText(property));
	return text;
}

/** The title of a box. Into text. */
internal_f char*
BlueprintEditorNodeName(blueprint_node_t *node, char *text, u32 text_size)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	if(function)
	{
		return BlueprintEditorFunctionName(function, BlueprintEditorNodeProperty(node), text, text_size);
	}
	return BlueprintEditorShownName(NameIsNone(node->function) ? (char*)"(nothing)" : NameText(node->function), text, text_size);
}

/** If it has a line for whom it is about: its function is about an actor, or somebody wrote one. */
internal_f b32
BlueprintEditorHasTarget(blueprint_node_t *node)
{
	blueprint_function_desc_t *function = BlueprintEditorFunction(node);
	return (function && BlueprintFunctionIsAboutActor(function)) || !NameIsNone(node->target);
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
	member_definition *of; // the parameter of an event it is a part of, 0 = of none
	b32 b_gives;           // a wire starts in it, not ends
};

/** The idx-th line: its parameters (of an event, each one with its parts after it) and then the parts of its result, if they are structs.
 * False after the last one. */
internal_f b32
BlueprintEditorLine(blueprint_node_t *node, u32 idx, blueprint_editor_line_t *line)
{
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
		*line = { member, 0, b_event };
		if(at++ == idx)
		{
			return true;
		}
		type_definition *broken = b_event ? BlueprintBrokenType(member->meta_type) : 0;
		for(u32 part = 0;
			broken && (part < broken->member_count);
			++part)
		{
			*line = { (member_definition*)&broken->members[part], member, true };
			if((line->member->array_count == 0) && (at++ == idx))
			{
				return true;
			}
		}
	}
	type_definition *result = (function && (function->kind == BlueprintFunction_Value)) ? BlueprintBrokenType(function->result) : 0;
	for(u32 part = 0;
		result && (part < result->member_count);
		++part)
	{
		*line = { (member_definition*)&result->members[part], 0, true };
		if((line->member->array_count == 0) && (at++ == idx))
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
	text_format(text, text_size, "%s%s%s", line->of ? (char*)line->of->name : (char*)"", (char*)(line->of ? "." : ""), line->member->name);
	return text;
}

/** The lines under its title: those, what it is given and the parts of what it gives. */
internal_f u32
BlueprintEditorNodeRows(blueprint_node_t *node)
{
	blueprint_editor_line_t line;
	u32 count = 0;
	while(BlueprintEditorLine(node, count, &line))
	{
		++count;
	}
	return BlueprintEditorFirstValueRow(node) - 1 + count;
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
BlueprintEditorValuePoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, name_t parameter, f32 *x, f32 *y, b32 b_gives)
{
	// Its result, by the title; the rest, each one in its line.
	b32 b_right = b_gives || NameIsNone(parameter) || (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	u32 row = 0;
	if(!NameIsNone(parameter) && cstr_compare(NameText(parameter), (char*)BLUEPRINT_TARGET))
	{
		row = BlueprintEditorFirstValueRow(node) - 1;
	}
	blueprint_editor_line_t line;
	for(u32 idx = 0;
		!NameIsNone(parameter) && (row == 0) && BlueprintEditorLine(node, idx, &line);
		++idx)
	{
		char name[BLUEPRINT_EDITOR_TEXT_MAX];
		if(((line.b_gives != 0) == (b_right != 0)) && cstr_compare(BlueprintEditorLineName(&line, name, sizeof(name)), NameText(parameter)))
		{
			row = BlueprintEditorFirstValueRow(node) + idx;
		}
	}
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
		BlueprintEditorValuePoint(blueprint_editor, source, value->output, &x0, &y0, true);
		BlueprintEditorValuePoint(blueprint_editor, node, value->name, &x1, &y1);
		ui_color_t color = BlueprintEditorTypeColor(BlueprintNodeOutputType(source, value->output));
		color = BlueprintEditorMixColors(color, BLUEPRINT_EDITOR_LIGHT, BlueprintEditorNodeLight(blueprint_editor, node->id, 0));
		EditorToolDrawArrow(draw, x0, y0, x1, y1, BlueprintEditorWireLane(BlueprintEditorNodeRect(blueprint_editor, source), to, (f32)idx * 6.0f), color);
	}
}

/** Where the wire that is being pulled ends: the mouse or, while the menu is open, where it was let go of. */
internal_f void
BlueprintEditorWireEnd(blueprint_editor_t *blueprint_editor, f32 *x, f32 *y)
{
	*x = blueprint_editor->mouse_x;
	*y = blueprint_editor->mouse_y;
	if(blueprint_editor->b_wire_menu)
	{
		*x = blueprint_editor->graph_rect.x0 + blueprint_editor->graph_x + blueprint_editor->menu_x;
		*y = blueprint_editor->graph_rect.y0 + blueprint_editor->graph_y + blueprint_editor->menu_y;
	}
}

/** The wires, under the boxes. */
internal_f void
BlueprintEditorDrawWires(ui_draw_list_t *draw, ui_box_t *box)
{
	blueprint_editor_t *blueprint_editor = g_blueprint_editor_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	f32 half_row = BLUEPRINT_EDITOR_NODE_ROW * 0.5f;
	f32 end_x = 0.0f;
	f32 end_y = 0.0f;
	BlueprintEditorWireEnd(blueprint_editor, &end_x, &end_y);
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
			BlueprintEditorValuePoint(blueprint_editor, node, blueprint_editor->wire_value, &x, &y, true);
			EditorToolDrawArrow(draw, x, y, end_x, end_y, from.y1 + 10.0f,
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
				EditorToolDrawArrow(draw, x, y, end_x, end_y, from.y1 + 10.0f, orange);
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

/** No wire is being pulled. */
internal_f void
BlueprintEditorReleaseWire(blueprint_editor_t *blueprint_editor)
{
	blueprint_editor->wire_from = 0;
	blueprint_editor->b_wire_value = false;
	blueprint_editor->b_wire_taken = false;
	blueprint_editor->b_wire_menu = false;
}

/** The menu of the functions there are, at the mouse: the one picked is a box there. */
internal_f void
BlueprintEditorOpenMenu(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	blueprint_editor->menu_node = 0;
	blueprint_editor->menu_x = blueprint_editor->mouse_x - blueprint_editor->graph_rect.x0 - blueprint_editor->graph_x;
	blueprint_editor->menu_y = blueprint_editor->mouse_y - blueprint_editor->graph_rect.y0 - blueprint_editor->graph_y;
	blueprint_editor->b_menu_opened = true;
	blueprint_editor->b_menu_others = false;
	blueprint_editor->search[0] = 0;
	UIPopupOpen(ui, UIKeyFromString(0, "###blueprint_menu"));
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
		BlueprintEditorConnect(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_output, under->id);
	}
	else if(under)
	{
		s32 row = (s32)((blueprint_editor->mouse_y - BlueprintEditorNodeRect(blueprint_editor, under).y0) / BLUEPRINT_EDITOR_NODE_ROW);
		s32 idx = row - (s32)BlueprintEditorFirstValueRow(under);
		blueprint_editor_line_t line;
		if((idx == -1) && BlueprintEditorHasTarget(under))
		{
			BlueprintEditorConnectValue(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_value, under->id,
			                            NameFromText(blueprint_editor->string_table, (char*)BLUEPRINT_TARGET));
		}
		else if((idx >= 0) && BlueprintEditorLine(under, (u32)idx, &line) && !line.of && (!line.b_gives || (BlueprintEditorKind(under)->kind == BlueprintFunction_Event)))
		{
			BlueprintEditorConnectValue(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_value, under->id,
			                            NameFromText(blueprint_editor->string_table, (char*)line.member->name));
		}
	}
	BlueprintEditorReleaseWire(blueprint_editor);
}

/** The square of a value: of a parameter or, with b_gives, of something the box gives (its result, parameter = NAME_NONE). A wire is pulled from the ones that give it; from
 * one that has a wire, that wire is taken off; the right button cuts it. While one is pulled, only the ones where it fits have their colour. */
internal_f void
BlueprintEditorBuildValueSquare(blueprint_editor_t *blueprint_editor, ui_state_t *ui, blueprint_node_t *node, name_t parameter, u32 meta_type, b32 b_gives)
{
	blueprint_value_t *value = b_gives ? 0 : BlueprintFindValue(node, NameText(parameter));
	b32 b_wired = value && (value->from != 0);

	// On the edge of the box, inside.
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, node);
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, node, parameter, &x, &y, b_gives);
	x += (b_gives ? (-BLUEPRINT_EDITOR_VALUE_HANDLE - 2.0f) : 2.0f) - rect.x0;
	y -= rect.y0 + BLUEPRINT_EDITOR_VALUE_HANDLE * 0.5f;
	char key[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(key, sizeof(key), (char*)(b_gives ? "###gives_%s" : "###value_%s"), NameIsNone(parameter) ? (char*)"" : NameText(parameter));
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
		blueprint_editor->b_wire_taken = false;
		blueprint_editor->b_wire_menu = false;
	}
	else if(pull.b_dragging && pull.b_drag_started && b_wired)
	{
		blueprint_editor->wire_from = value->from;
		blueprint_editor->b_wire_value = true;
		blueprint_editor->wire_value = value->output;
		blueprint_editor->b_wire_taken = true;
		blueprint_editor->b_wire_menu = false;
		BlueprintNodeWireValue(node, parameter, 0, NAME_NONE);
	}
	if(pull.b_released && b_pulling)
	{
		BlueprintEditorDropWire(blueprint_editor, ui);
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
BlueprintEditorBuildRow(ui_state_t *ui, u32 row, char *text, ui_color_t color, b32 b_right, f32 indent = 0.0f)
{
	f32 top = BLUEPRINT_EDITOR_NODE_ROW * (f32)row;
	f32 right = BLUEPRINT_EDITOR_NODE_WIDTH - 4.0f - (b_right ? BLUEPRINT_EDITOR_HANDLE : 0.0f);
	f32 left = b_right ? (right - 40.0f) : (4.0f + indent);
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText, "", { left, top, right, top + BLUEPRINT_EDITOR_NODE_ROW });
	UIBoxSetText(ui, line, text, cstr_size(text));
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
	char *given = !NameIsNone(value->output) ? NameText(value->output) : NameIsNone(source->function) ? (char*)"" : NameText(source->function);
	return BlueprintEditorShownName(given, text, text_size);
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
	if(BlueprintEditorHasTarget(node))
	{
		// Whom it is about: who a wire brings, another one by its name, or itself.
		name_t target = NameFromText(blueprint_editor->string_table, (char*)BLUEPRINT_TARGET);
		blueprint_value_t *value = BlueprintFindValue(node, (char*)BLUEPRINT_TARGET);
		blueprint_node_t *source = value ? BlueprintFindNode(blueprint_editor->working, value->from) : 0;
		b32 b_itself = !source && NameIsNone(node->target);
		char given[BLUEPRINT_EDITOR_TEXT_MAX];
		text_format(text, sizeof(text), "of %s", source ? BlueprintEditorGivenName(source, value, given, sizeof(given)) :
		            b_itself ? (char*)"itself" : NameText(node->target));
		BlueprintEditorBuildRow(ui, row++, text, b_itself ? ui->theme.text_weak : ui->theme.accent, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, target, MetaType_actor_handle_t, false);
	}
	type_definition *type = BlueprintEditorParameters(node);
	b32 b_event = (BlueprintEditorKind(node)->kind == BlueprintFunction_Event);
	blueprint_editor_line_t line;
	for(u32 idx = 0;
		BlueprintEditorLine(node, idx, &line);
		++idx)
	{
		// Part of a struct it gives: only its name, and its square.
		member_definition *member = line.member;
		char wire_name[BLUEPRINT_EDITOR_TEXT_MAX];
		name_t gives = NameFromText(blueprint_editor->string_table, BlueprintEditorLineName(&line, wire_name, sizeof(wire_name)));
		if(line.b_gives && (line.of || !b_event))
		{
			BlueprintEditorShownName((char*)member->name, text, sizeof(text));
			BlueprintEditorBuildRow(ui, row++, text, ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
			BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, gives, member->meta_type, true);
			continue;
		}
		blueprint_value_t *value = BlueprintFindValue(node, (char*)member->name);
		blueprint_node_t *source = value ? BlueprintFindNode(blueprint_editor->working, value->from) : 0;
		char name[BLUEPRINT_EDITOR_TEXT_MAX];
		BlueprintEditorShownName((char*)member->name, name, sizeof(name));
		if(source)
		{
			// By a wire: from whom and, a moment after it is done, what it was.
			blueprint_visit_t *visit = BlueprintEditorLastVisit(blueprint_editor, node->id);
			char calculated[BLUEPRINT_VALUE_TEXT_MAX] = {};
			if(visit && (ReflectionFindType(visit->parameters_type) == type) && (BlueprintEditorNodeLight(blueprint_editor, node->id, 0) > 0.0f))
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
			text_format(text, sizeof(text), "%s: %s%s%s", name, BlueprintEditorGivenName(source, value, shown, sizeof(shown)), (char*)(calculated[0] ? " = " : ""), calculated);
			BlueprintEditorBuildRow(ui, row++, text, ui->theme.text, false, BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		else
		{
			// An asset by its file's name: the path does not fit.
			name_t written = value ? value->text : NAME_NONE;
			char *shown = NameIsNone(written) ? (char*)"-" : EditorFileName(NameText(written));
			text_format(text, sizeof(text), "%s: %s", name, shown);
			BlueprintEditorBuildRow(ui, row++, text, NameIsNone(written) ? ui->theme.text_weak : ui->theme.text, false,
			                        b_event ? 0.0f : BLUEPRINT_EDITOR_VALUE_HANDLE);
		}
		BlueprintEditorBuildValueSquare(blueprint_editor, ui, node, gives, member->meta_type, b_event);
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
	char name[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(title, sizeof(title), "%u  %s", node->id, BlueprintEditorNodeName(node, name, sizeof(name)));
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
		blueprint_editor->selected = 0;
		blueprint_editor->property_selected = 0;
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
		BlueprintEditorReleaseWire(blueprint_editor);
		BlueprintEditorOpenMenu(blueprint_editor, ui);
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
	char *help = (count == 0) ? (char*)"Right click: add the first box, an event" : (char*)"Right click: add a box, or cut the wire of a square   F: back to the first one";
	ui_box_t *line = UIBuildBoxAt(ui, UIBoxFlag_DrawText | UIBoxFlag_NoMouse, "", { 8.0f, 8.0f, 700.0f, 30.0f });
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
	u32 meta_type = BlueprintNodeOutputType(source, blueprint_editor->wire_value);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		if(type->members[idx].meta_type == meta_type)
		{
			return (member_definition*)&type->members[idx];
		}
	}
	return (meta_type == MetaType_actor_handle_t) ? BlueprintFindParameter(function, (char*)BLUEPRINT_TARGET) : 0;
}

/** If the menu has this function: all of them or, with a wire waiting, the ones it can go to. */
internal_f b32
BlueprintEditorMenuHas(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function)
{
	if(!blueprint_editor->b_wire_menu)
	{
		return true;
	}
	if(blueprint_editor->b_wire_value)
	{
		return BlueprintEditorWireParameter(blueprint_editor, function) != 0;
	}
	return (function->kind != BlueprintFunction_Event) && (function->kind != BlueprintFunction_Value);
}

/** The function picked in the menu (of a property: which one): its box, and the wire that waits, into it. */
internal_f void
BlueprintEditorAddFromMenu(blueprint_editor_t *blueprint_editor, blueprint_function_desc_t *function, name_t property = NAME_NONE)
{
	blueprint_node_t *node = BlueprintEditorAddNode(blueprint_editor, function->name, blueprint_editor->menu_x, blueprint_editor->menu_y);
	if(node && !NameIsNone(property))
	{
		node->values[0].name = NameFromText(blueprint_editor->string_table, (char*)BLUEPRINT_PROPERTY);
		node->values[0].text = property;
	}
	member_definition *parameter = BlueprintEditorWireParameter(blueprint_editor, function);
	if(node && blueprint_editor->b_wire_menu && parameter)
	{
		BlueprintEditorConnectValue(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_value, node->id,
		                            NameFromText(blueprint_editor->string_table, (char*)parameter->name));
	}
	else if(node && blueprint_editor->b_wire_menu)
	{
		BlueprintEditorConnect(blueprint_editor, blueprint_editor->wire_from, blueprint_editor->wire_output, node->id);
	}
	BlueprintEditorReleaseWire(blueprint_editor);
}

/** The functions of the menu that go under one title: the ones of this component or this class of Data Asset (0 = of none), of one kind only
 * (enum_blueprint_function_kind) or, with BlueprintFunction_None, of the ones that have no title of their own. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuFunctions(blueprint_editor_t *blueprint_editor, ui_state_t *ui, char *title, u32 component, u32 asset_type, u32 kind)
{
	b32 b_picked = false;
	b32 b_title = false;
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		b32 b_apart = (function->component == 0) && (function->asset_type == 0) &&
		              ((function->kind == BlueprintFunction_Event) || (function->kind == BlueprintFunction_Value));
		if(((b_apart ? function->kind : (u32)BlueprintFunction_None) != kind) || (function->component != component) || (function->asset_type != asset_type) ||
		   !BlueprintEditorMenuHas(blueprint_editor, function) || BlueprintPropertyTypeOfFunction(function))
		{
			continue;
		}

		// Searched by its name, as it is shown and as the code has it, its help and its component's.
		char shown[BLUEPRINT_EDITOR_TEXT_MAX];
		BlueprintEditorShownName(function->name, shown, sizeof(shown));
		char text[SERIALIZER_ERROR_MAX * 2];
		text_format(text, sizeof(text), "%s %s %s %s", shown, function->name, title, function->help);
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
		text_format(item, sizeof(item), "  %s###add_%s", shown, function->name);
		if(UIDropdownItem(ui, item, false))
		{
			BlueprintEditorAddFromMenu(blueprint_editor, function);
			b_picked = true;
		}
		if(ui->popup_box->last->key == ui->hot_key)
		{
			blueprint_editor->menu_function = function;
		}
	}
	return b_picked;
}

/** What can be done with each property of the blueprint. True if one was picked. */
internal_f b32
BlueprintEditorBuildMenuProperties(blueprint_editor_t *blueprint_editor, ui_state_t *ui)
{
	b32 b_picked = false;
	b32 b_title = false;
	for(u32 idx = 0;
		(idx < BLUEPRINT_PROPERTIES_MAX) && !NameIsNone(blueprint_editor->working->properties[idx].name);
		++idx)
	{
		blueprint_property_t *property = &blueprint_editor->working->properties[idx];
		blueprint_property_type_desc_t *type = BlueprintPropertyType(property->type);
		char *functions[] = { type->get, type->set, type->add };
		for(u32 which = 0;
			which < ArrayCount(functions);
			++which)
		{
			blueprint_function_desc_t *function = functions[which] ? BlueprintFunctionFind(functions[which]) : 0;
			char shown[BLUEPRINT_EDITOR_TEXT_MAX];
			char text[SERIALIZER_ERROR_MAX];
			if(!function || !BlueprintEditorMenuHas(blueprint_editor, function))
			{
				continue;
			}
			BlueprintEditorFunctionName(function, property->name, shown, sizeof(shown));
			text_format(text, sizeof(text), "%s Properties", shown);
			if(!EditorBrowserMatches(text, blueprint_editor->search))
			{
				continue;
			}
			if(!b_title)
			{
				b_title = true;
				UILabel(ui, "Properties").box->text_color = ui->theme.text_weak;
			}
			text_format(text, sizeof(text), "  %s###property_%u_%u", shown, idx, which);
			if(UIDropdownItem(ui, text, false))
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
			b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, component->name, component->type, 0, BlueprintFunction_None) || b_picked;
		}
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

	// What the actor it was opened from can do, looked at each frame: a component added meanwhile is here at once. Then what is of nobody.
	b32 b_picked = BlueprintEditorBuildMenuComponents(blueprint_editor, ui, true);
	b_picked = BlueprintEditorBuildMenuProperties(blueprint_editor, ui) || b_picked;
	b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"Events", 0, 0, BlueprintFunction_Event) || b_picked;
	b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"General", 0, 0, BlueprintFunction_None) || b_picked;
	b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, (char*)"Values", 0, 0, BlueprintFunction_Value) || b_picked;

	// The rest: with an actor, only if it is asked for or searched (they are good for a box about another one).
	b32 b_others = !blueprint_editor->actor || blueprint_editor->b_menu_others || (blueprint_editor->search[0] != 0);
	if(!b_others)
	{
		UISeparator(ui);
		blueprint_editor->b_menu_others = UIButton(ui, "Other components...###menu_others").b_clicked;
	}
	else
	{
		b_picked = BlueprintEditorBuildMenuComponents(blueprint_editor, ui, false) || b_picked;
		for(u32 idx = 0;
			idx < AssetTypeCount();
			++idx)
		{
			asset_type_desc_t *asset_type = AssetTypeAt(idx);
			if(asset_type && (asset_type->asset_type != AssetType_None))
			{
				b_picked = BlueprintEditorBuildMenuFunctions(blueprint_editor, ui, asset_type->name, 0, asset_type->asset_type, BlueprintFunction_None) || b_picked;
			}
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

/** What a function is (of a property: which one): its name, its kind, whose it is and its help. */
internal_f void
BlueprintEditorBuildFunction(ui_state_t *ui, font_t *font, blueprint_function_desc_t *function, name_t property, f32 width)
{
	char shown[BLUEPRINT_EDITOR_TEXT_MAX];
	UILabel(ui, BlueprintEditorFunctionName(function, property, shown, sizeof(shown)));
	component_type_desc_t *component = function->component ? ComponentFindType(function->component) : 0;
	asset_type_desc_t *asset_type = function->asset_type ? AssetTypeDesc(function->asset_type) : 0;
	char *owner = component ? component->name : asset_type ? asset_type->name : (char*)"";
	char kind[BLUEPRINT_EDITOR_TEXT_MAX];
	text_format(kind, sizeof(kind), "%s%s%s", k_blueprint_editor_kinds[function->kind].name, (char*)(owner[0] ? ". Of " : ""), owner);
	UILabel(ui, kind).box->text_color = ui->theme.text_weak;
	if(function->kind == BlueprintFunction_Value)
	{
		text_format(kind, sizeof(kind), "Gives: %s", BlueprintEditorTypeName(function->result, shown, sizeof(shown)));
		UILabel(ui, kind).box->text_color = BlueprintEditorTypeColor(function->result);
	}
	BlueprintEditorBuildText(ui, font, function->help ? function->help : (char*)"", width, ui->theme.text);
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
		BlueprintEditorBuildText(ui, font, text, width, ui->theme.text);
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
		BlueprintEditorBuildText(ui, font, text, width, EDITOR_TOOL_RED);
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
		BlueprintEditorBuildText(ui, font, text, width, EDITOR_TOOL_RED);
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
	BlueprintEditorShownName(NameIsNone(value->output) ? (char*)"" : NameText(value->output), output_name, sizeof(output_name));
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
		if(!b_shown || !ActorHandleEqual(BlueprintFindActorByName(actor_manager, actor->name), alive[idx]))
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
BlueprintEditorBuildProperty(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *mono_font, u32 idx)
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
	BlueprintEditorTypeName(type->meta_type, shown, sizeof(shown));
	if(UIDropdownBegin(ui, "type###property_type", shown, cstr_size(shown)))
	{
		for(u32 other = 0;
			other < BlueprintProperty_Num;
			++other)
		{
			char item[BLUEPRINT_EDITOR_TEXT_MAX];
			text_format(item, sizeof(item), "%s###property_type_%u", BlueprintEditorTypeName(BlueprintPropertyType(other)->meta_type, shown, sizeof(shown)), other);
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
	if(type->type == BlueprintProperty_Actor)
	{
		UILabel(ui, "It begins as nobody").box->text_color = ui->theme.text_weak;
	}
	else
	{
		editor_property_context_t context = {};
		context.string_table = blueprint_editor->string_table;
		if(EditorDrawEditableValue(ui, (char*)"begins as###property_start", (char*)"text", type->meta_type, &value, mono_font, &context))
		{
			member_definition member = { "text", type->meta_type, 0, 0, 0 };
			BlueprintWriteValueText(&member, &value, text, sizeof(text));
			property->text = NameFromText(blueprint_editor->string_table, text);
		}
	}
	UILabel(ui, "Each actor has its own, and it begins the same for all").box->text_color = ui->theme.text_weak;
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
		BlueprintWriteValueText(&member, &value, shown, sizeof(shown));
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
			blueprint_editor->selected = 0;
			blueprint_editor->property_selected = idx + 1;
		}
	}
	if(UIButton(ui, "+ Add property###property_add").b_clicked)
	{
		BlueprintEditorAddProperty(blueprint_editor);
	}
	UIPanelEnd(ui);
}

/** The box picked: what it does and what it is given. With the menu open, the function under the mouse. */
internal_f void
BlueprintEditorBuildPicked(blueprint_editor_t *blueprint_editor, ui_state_t *ui, font_t *font, font_t *mono_font, ui_rect_t rect)
{
	UIPanelBegin(ui, "Box###box", rect);
	f32 text_width = rect.x1 - rect.x0 - 24.0f;
	BlueprintEditorBuildNeeds(blueprint_editor, ui, font, text_width);
	if(blueprint_editor->menu_function)
	{
		BlueprintEditorBuildFunction(ui, font, blueprint_editor->menu_function, blueprint_editor->menu_property, text_width);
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
		BlueprintEditorBuildProperty(blueprint_editor, ui, mono_font, blueprint_editor->property_selected - 1);
		UIPanelEnd(ui);
		return;
	}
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
		BlueprintEditorBuildFunction(ui, font, function, BlueprintEditorNodeProperty(node), text_width);
	}
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintNodeProblem(blueprint_editor->working, node, blueprint_editor->string_table, problem))
	{
		BlueprintEditorBuildText(ui, font, problem, text_width, EDITOR_TOOL_RED);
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
		b32 b_changed = false;
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			// One that comes by a wire is not written here: from whom, and a button to let go of it.
			member_definition *member = (member_definition*)&type->members[idx];
			blueprint_value_t *value = BlueprintFindValue(node, member->name);
			char name[BLUEPRINT_EDITOR_TEXT_MAX];
			BlueprintEditorShownName((char*)member->name, name, sizeof(name));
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
			if(member->meta_type == MetaType_actor_handle_t)
			{
				char text[BLUEPRINT_EDITOR_TEXT_MAX * 2];
				b32 b_event = (function->kind == BlueprintFunction_Event);
				text_format(text, sizeof(text), (char*)(b_event ? "%s: an actor, for the boxes after it" : "%s: an actor, by a wire"), name);
				UILabel(ui, text).box->text_color = BlueprintEditorTypeColor(member->meta_type);
				continue;
			}

			// An asset, only of the class its function says.
			context.soft_asset_type = function->asset_types[idx];
			char label[BLUEPRINT_EDITOR_TEXT_MAX * 2];
			text_format(label, sizeof(label), "%s###%s", name, member->name);
			if(EditorDrawEditableValue(ui, label, member->name, member->meta_type, (u8*)parameters + member->offset, mono_font, &context))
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
			BlueprintEditorShowNode(blueprint_editor, blueprint_editor->problem_node);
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
	blueprint_editor->open_asset = {};
	blueprint_editor->ask_select = ACTOR_HANDLE_NONE;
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
	u32 property_count = BlueprintEditorPropertyCount(blueprint_editor);
	blueprint_editor->property_selected = (blueprint_editor->property_selected <= property_count) ? blueprint_editor->property_selected : 0; // undone
	f32 properties_top = bottom - BLUEPRINT_EDITOR_PROPERTY_ROW * (f32)(property_count + 2) - 8.0f;
	ui_rect_t picked = { right, BLUEPRINT_EDITOR_TOP, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, properties_top - margin };
	ui_rect_t properties = { right, properties_top, right + BLUEPRINT_EDITOR_RIGHT_WIDTH, bottom };

	BlueprintEditorUpdateKeys(blueprint_editor, ui);
	EditorToolBackground(ui, input);
	BlueprintEditorCheck(blueprint_editor);
	BlueprintEditorBuildFilePanel(blueprint_editor, ui, input->window_width);
	BlueprintEditorBuildGraph(blueprint_editor, ui);
	BlueprintEditorBuildMenu(blueprint_editor, ui);
	BlueprintEditorBuildPicked(blueprint_editor, ui, font, mono_font, picked);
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
