/* date = December 24th 2026 */

/* blueprint.h. */

/////////////////////////////
/// THE COMPONENT

internal_f void
BlueprintOnChanged(engine_shared_data_t *shared_data, actor_t *actor, blueprint_component_t *blueprint)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

/////////////////////////////
/// ITS FUNCTIONS

struct blueprint_functions_added_t
{
	blueprint_function_desc_t *rows;
	u32 count;
};

global blueprint_functions_added_t g_blueprint_functions_added;

/* The ones that are not a call to somebody's code: the BlueprintManager does them (BlueprintManagerTurnLoop). */
#define BLUEPRINT_FOR_EACH_LIST "list"
static const blueprint_function_desc_t k_blueprint_loop_functions[] =
{
	{ BlueprintFunction_Loop, (char*)"ForEach", (char*)"Goes through a list: a loop. What comes after \"Each one\" is done once for each, with its element. A wire into its \"Stop\" ends it before: break. Then, when it is done, what comes after that.",
	  0, 0, false, 0, MetaType_blueprint_for_each_t, MetaType_none, {}, 0, 0, (char*)"For each one in a list", (char*)"Flow" },
	{ BlueprintFunction_Loop, (char*)"Repeat", (char*)"The same so many times: a loop, for a number. What comes after \"Each one\" is done that many times. A wire into its \"Stop\" ends it before: break. Then, when it is done, what comes after that.",
	  0, 0, false, 0, MetaType_blueprint_repeat_t, MetaType_none, {}, 0, 0, (char*)"Repeat some times", (char*)"Flow" },
};

global_f u32
BlueprintFunctionEngineCount()
{
	return ArrayCount(k_blueprint_functions_reflected) + ArrayCount(k_blueprint_loop_functions);
}

global_f u32
BlueprintFunctionCount()
{
	return BlueprintFunctionEngineCount() + g_blueprint_functions_added.count;
}

global_f blueprint_function_desc_t*
BlueprintFunctionAt(u32 idx)
{
	// The tables are const: the one cast for them.
	u32 reflected_count = ArrayCount(k_blueprint_functions_reflected);
	if(idx < reflected_count)
	{
		return (blueprint_function_desc_t*)&k_blueprint_functions_reflected[idx];
	}
	if(idx < BlueprintFunctionEngineCount())
	{
		return (blueprint_function_desc_t*)&k_blueprint_loop_functions[idx - reflected_count];
	}
	u32 added = idx - BlueprintFunctionEngineCount();
	return (added < g_blueprint_functions_added.count) ? &g_blueprint_functions_added.rows[added] : 0;
}

global_f blueprint_function_desc_t*
BlueprintFunctionFind(char *name)
{
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		if(cstr_compare(function->name, name))
		{
			return function;
		}
	}
	return 0;
}

global_f void
BlueprintFunctionsAdd(blueprint_function_desc_t *rows, u32 count)
{
	g_blueprint_functions_added.rows = rows;
	g_blueprint_functions_added.count = count;
}

global_f void
BlueprintFunctionsRemoveAdded()
{
	g_blueprint_functions_added = {};
}

/////////////////////////////
/// THE ASSET

global_f blueprint_node_t*
BlueprintFindNode(blueprint_asset_t *blueprint, u32 id)
{
	for(u32 idx = 0;
		(id != 0) && (idx < ArrayCount(blueprint->nodes));
		++idx)
	{
		if(blueprint->nodes[idx].id == id)
		{
			return &blueprint->nodes[idx];
		}
	}
	return 0;
}

global_f blueprint_value_t*
BlueprintFindValue(blueprint_node_t *node, char *name)
{
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		if(!NameIsNone(node->values[idx].name) && cstr_compare(NameText(node->values[idx].name), name))
		{
			return &node->values[idx];
		}
	}
	return 0;
}

global_f name_t
BlueprintNodeValue(blueprint_node_t *node, char *name)
{
	blueprint_value_t *value = BlueprintFindValue(node, name);
	return value ? value->text : NAME_NONE;
}

static const blueprint_property_type_desc_t k_blueprint_property_types[] =
{
	{ BlueprintProperty_Number,  MetaType_s32,            0, { "PropertyGetNumber",  "PropertySetNumber",  "PropertyAddNumber" } },
	{ BlueprintProperty_Decimal, MetaType_f32,            0, { "PropertyGetDecimal", "PropertySetDecimal" } },
	{ BlueprintProperty_YesNo,   MetaType_bool,           0, { "PropertyGetYesNo",   "PropertySetYesNo" } },
	{ BlueprintProperty_Actor,   MetaType_actor_handle_t, 0, { "PropertyGetActor",   "PropertySetActor" } },
	{ BlueprintProperty_Numbers, MetaType_s32,            "a list of numbers",
	  { "PropertyGetNumbers", 0, "PropertyListAddNumber", "PropertyListTakeNumber", "PropertyListHasNumber", "PropertyListEmptyNumbers" } },
	{ BlueprintProperty_Actors,  MetaType_actor_handle_t, "a list of actors",
	  { "PropertyGetActors",  0, "PropertyListAddActor",  "PropertyListTakeActor",  "PropertyListHasActor",  "PropertyListEmptyActors" } },
};
static_assert((ArrayCount(k_blueprint_property_types)) == BlueprintProperty_Num, "A row per type of property, in enum order");

/* What each one does, before the name of the property: "Add to times". */
static const char *k_blueprint_property_words[] = { "Get", "Set", "Add to", "Take from", "If it is in", "Empty" };
static_assert((ArrayCount(k_blueprint_property_words)) == BlueprintPropertyFunction_Num, "The words of each function, in enum order");

/** Which of the functions of this type it is, BlueprintPropertyFunction_Num if none. */
internal_f u32
BlueprintPropertyWhichFunction(blueprint_property_type_desc_t *type, char *function)
{
	u32 which = 0;
	while((which < BlueprintPropertyFunction_Num) && !(type->functions[which] && cstr_compare(type->functions[which], function)))
	{
		++which;
	}
	return which;
}

global_f blueprint_property_type_desc_t*
BlueprintPropertyType(u32 type)
{
	return (blueprint_property_type_desc_t*)&k_blueprint_property_types[(type < BlueprintProperty_Num) ? type : 0];
}

global_f blueprint_property_type_desc_t*
BlueprintPropertyTypeOfFunction(blueprint_function_desc_t *function)
{
	for(u32 idx = 0;
		function && (idx < ArrayCount(k_blueprint_property_types));
		++idx)
	{
		blueprint_property_type_desc_t *desc = (blueprint_property_type_desc_t*)&k_blueprint_property_types[idx];
		if(BlueprintPropertyWhichFunction(desc, function->name) != BlueprintPropertyFunction_Num)
		{
			return desc;
		}
	}
	return 0;
}

global_f blueprint_property_t*
BlueprintFindProperty(blueprint_asset_t *blueprint, name_t name)
{
	for(u32 idx = 0;
		!NameIsNone(name) && (idx < ArrayCount(blueprint->properties));
		++idx)
	{
		if(NameEquals(blueprint->properties[idx].name, name))
		{
			return &blueprint->properties[idx];
		}
	}
	return 0;
}

global_f char*
BlueprintFunctionWriteName(blueprint_function_desc_t *function, name_t property, char *text, u32 text_size)
{
	blueprint_property_type_desc_t *type = BlueprintPropertyTypeOfFunction(function);
	if(!type)
	{
		text_format(text, text_size, "%s", function->title ? function->title : function->name);
		return text;
	}
	char *what = (char*)k_blueprint_property_words[BlueprintPropertyWhichFunction(type, function->name)];
	text_format(text, text_size, "%s %s", what, NameIsNone(property) ? (char*)"(nothing)" : NameText(property));
	return text;
}

/** How a box is called where people read it: its title, or what it does with which property. */
internal_f char*
BlueprintNodeWriteName(blueprint_node_t *node, blueprint_function_desc_t *function, char *text, u32 text_size)
{
	blueprint_value_t *property = BlueprintFindValue(node, (char*)BLUEPRINT_PROPERTY);
	return BlueprintFunctionWriteName(function, property ? property->text : NAME_NONE, text, text_size);
}

/* Whom a box is about, as one more parameter: only for its wire, it is not in the struct of the rest. */
static const member_definition k_blueprint_target_member = { BLUEPRINT_TARGET, MetaType_actor_handle_t, 0, 0, 0 };

global_f b32
BlueprintFunctionIsAboutActor(blueprint_function_desc_t *function)
{
	return (function->kind != BlueprintFunction_Event) && (function->b_actor || (function->component != 0));
}

global_f b32
BlueprintNodeTargetIsWired(blueprint_node_t *node)
{
	blueprint_value_t *value = BlueprintFindValue(node, (char*)BLUEPRINT_TARGET);
	return value && (value->from != 0);
}

/** The parameter of this function with this name, or whom it is about (BLUEPRINT_TARGET); 0 if it has none. */
internal_f member_definition*
BlueprintFindParameter(blueprint_function_desc_t *function, char *name)
{
	if(BlueprintFunctionIsAboutActor(function) && cstr_compare(name, (char*)BLUEPRINT_TARGET))
	{
		return (member_definition*)&k_blueprint_target_member;
	}
	type_definition *type = ReflectionFindType(function->parameters);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		if(cstr_compare(type->members[idx].name, name))
		{
			return (member_definition*)&type->members[idx]; // the generated tables are const
		}
	}
	return 0;
}

global_f type_definition*
BlueprintBrokenType(u32 meta_type)
{
	type_definition *type = ReflectionFindType(meta_type);
	b32 b_value = (meta_type == MetaType_name_t) || (meta_type == MetaType_soft_asset_t) || (meta_type == MetaType_actor_handle_t) ||
	              (meta_type == MetaType_blueprint_list_t);
	return (type && (type->flags & TypeFlag_IsStruct) && !b_value) ? type : 0;
}

/** The member of a struct called like the first `length` chars of name, 0 if there is none. */
internal_f member_definition*
BlueprintFindMember(type_definition *type, char *name, u32 length)
{
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx]; // the generated tables are const
		if((cstr_size(member->name) == length) && bytes_compare(member->name, name, length))
		{
			return member;
		}
	}
	return 0;
}

/* What a wire takes of what its box gives. */
struct blueprint_output_t
{
	u32 meta_type;             // MetaType_none = there is nothing like that
	u32 offset;                // of a value, in the struct (or the number) its function returns; of an event, in the struct of its parameters
	member_definition *list;   // it is an array: which one, 0 = it is not
	type_definition *of;       // ... of this struct
	u32 of_offset;             // ... that is there

	b32 b_index;               // of a loop: its index. The rest of what it gives is in the element of the turn, and the offsets are from there
	u32 loop_element_type;     // the type of that element
};

/** One more step into what a box gives: this member of the struct that is at `offset`. */
internal_f void
BlueprintOutputEnter(blueprint_output_t *output, type_definition *type, member_definition *member)
{
	output->list = (member->flags & MemberFlag_IsArray) ? member : 0;
	output->of = type;
	output->of_offset = output->offset;
	output->offset += (u32)member->offset;
	output->meta_type = member->meta_type;
}

internal_f blueprint_output_t
BlueprintNodeFindOutput(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output, u32 depth = 0);

/** What a loop gives: its index, or its element, that is of what the list that comes to it has. */
internal_f blueprint_output_t
BlueprintLoopFindOutput(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output, u32 depth)
{
	blueprint_output_t found = {};
	char *word = NameIsNone(output) ? (char*)"" : NameText(output);
	if(cstr_compare(word, (char*)BLUEPRINT_LOOP_INDEX))
	{
		found.meta_type = MetaType_s32;
		found.b_index = true;
		return found;
	}

	// "element", or "element.member".
	u32 length = cstr_size((char*)BLUEPRINT_LOOP_ELEMENT);
	b32 b_element = (cstr_size(word) >= length) && bytes_compare(word, (char*)BLUEPRINT_LOOP_ELEMENT, length) && (!word[length] || (word[length] == '.'));
	blueprint_value_t *value = BlueprintFindValue(node, (char*)BLUEPRINT_FOR_EACH_LIST);
	blueprint_node_t *source = (value && (value->from != 0)) ? BlueprintFindNode(blueprint, value->from) : 0;

	// Its list may be part of the element of another loop, and that one's... As many as there can be; more, they go round.
	if(!b_element || !source || (depth == BLUEPRINT_LOOPS_MAX))
	{
		return found;
	}
	blueprint_output_t list = BlueprintNodeFindOutput(blueprint, source, value->output, depth + 1);
	if(!list.list)
	{
		return found;
	}
	found.meta_type = list.meta_type;
	found.loop_element_type = list.meta_type;
	if(word[length])
	{
		word += length + 1;
		type_definition *type = BlueprintBrokenType(list.meta_type);
		member_definition *member = BlueprintFindMember(type, word, cstr_size(word));
		if(!member)
		{
			return {};
		}
		BlueprintOutputEnter(&found, type, member);
	}
	return found;
}

internal_f blueprint_output_t
BlueprintNodeFindOutput(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output, u32 depth)
{
	blueprint_output_t found = {};
	blueprint_function_desc_t *function = NameIsNone(node->function) ? 0 : BlueprintFunctionFind(NameText(node->function));
	if(function && (function->kind == BlueprintFunction_Loop))
	{
		return BlueprintLoopFindOutput(blueprint, node, output, depth);
	}
	b32 b_event = function && (function->kind == BlueprintFunction_Event);
	if(!function || (!b_event && (function->kind != BlueprintFunction_Value)))
	{
		return found;
	}
	if(NameIsNone(output))
	{
		found.meta_type = b_event ? (u32)MetaType_none : function->result;
		return found;
	}

	// The first word: a parameter of the event, or a member of the result.
	char *word = NameText(output);
	u32 length = 0;
	while(word[length] && (word[length] != '.'))
	{
		++length;
	}
	type_definition *type = b_event ? ReflectionFindType(function->parameters) : BlueprintBrokenType(function->result);
	member_definition *member = BlueprintFindMember(type, word, length);
	if(!member)
	{
		return found;
	}
	BlueprintOutputEnter(&found, type, member);
	if(!word[length])
	{
		return found;
	}

	// The second one, only of an event: a member of that parameter.
	word += length + 1;
	type = (b_event && !found.list) ? BlueprintBrokenType(member->meta_type) : 0;
	member = BlueprintFindMember(type, word, cstr_size(word));
	if(!member)
	{
		return {};
	}
	BlueprintOutputEnter(&found, type, member);
	return found;
}

global_f u32
BlueprintNodeOutputType(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output)
{
	blueprint_output_t found = BlueprintNodeFindOutput(blueprint, node, output);
	return found.list ? (u32)MetaType_blueprint_list_t : found.meta_type;
}

global_f u32
BlueprintNodeOutputElementType(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output)
{
	return BlueprintNodeFindOutput(blueprint, node, output).meta_type;
}

global_f blueprint_list_t
BlueprintListOfArray(type_definition *type, member_definition *member, void *struct_data)
{
	blueprint_list_t list = {};
	list.element_type = member->meta_type;
	list.elements = (u8*)struct_data + member->offset;

	// The one that says how many, never more than there can be.
	char name[BLUEPRINT_NAME_MAX];
	text_format(name, sizeof(name), "%s_count", member->name);
	member_definition *count = BlueprintFindMember(type, name, cstr_size(name));
	if(count && !(count->flags & MemberFlag_IsArray) && ((count->meta_type == MetaType_u32) || (count->meta_type == MetaType_s32)))
	{
		s32 said = *(s32*)((u8*)struct_data + count->offset);
		list.count = (said < 0) ? 0 : ((u32)said > member->array_count) ? member->array_count : (u32)said;
		return list;
	}
	list.count = SerializerArrayUsed(member, struct_data);
	return list;
}

/** What a wire takes, from what its box gave to the parameter it goes to. A list is not copied: it points to where it was given. */
internal_f void
BlueprintTakeOutput(blueprint_output_t *output, void *given, void *parameter)
{
	if(output->list)
	{
		*(blueprint_list_t*)parameter = BlueprintListOfArray(output->of, output->list, (u8*)given + output->of_offset);
		return;
	}
	bytes_copy(parameter, (u8*)given + output->offset, ReflectionFindType(output->meta_type)->size);
}

global_f b32
BlueprintNodeWireValue(blueprint_node_t *node, name_t name, u32 from, name_t output)
{
	// Its own place, or an empty one.
	blueprint_value_t *value = BlueprintFindValue(node, NameText(name));
	for(u32 idx = 0;
		!value && (from != 0) && (idx < ArrayCount(node->values));
		++idx)
	{
		if(NameIsNone(node->values[idx].name))
		{
			value = &node->values[idx];
			value->name = name;
		}
	}
	if(!value)
	{
		return from == 0; // it had no wire
	}
	value->from = from;
	value->output = (from != 0) ? output : NAME_NONE;
	value->through = 0; // another wire: straight

	// Neither a wire nor a text: it is not there, and the rest are one after the other.
	if((from == 0) && NameIsNone(value->text))
	{
		for(u32 idx = (u32)(value - node->values);
			idx + 1 < ArrayCount(node->values);
			++idx)
		{
			node->values[idx] = node->values[idx + 1];
		}
		node->values[ArrayCount(node->values) - 1] = {};
	}
	return true;
}

/** From this box back, by its wires of values; the ones already looked at, by their place in the blueprint, are not looked at again. */
internal_f b32
BlueprintNodeNeedsFrom(blueprint_asset_t *blueprint, blueprint_node_t *node, u32 id, b32 *looked)
{
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		if(node->values[idx].from == 0)
		{
			continue;
		}
		if(node->values[idx].from == id)
		{
			return true;
		}
		blueprint_node_t *source = BlueprintFindNode(blueprint, node->values[idx].from);
		if(source && !looked[source - blueprint->nodes])
		{
			looked[source - blueprint->nodes] = true;
			if(BlueprintNodeNeedsFrom(blueprint, source, id, looked))
			{
				return true;
			}
		}
	}
	return false;
}

global_f b32
BlueprintNodeNeeds(blueprint_asset_t *blueprint, blueprint_node_t *node, u32 id)
{
	b32 looked[BLUEPRINT_NODES_MAX] = {};
	return BlueprintNodeNeedsFrom(blueprint, node, id, looked);
}

/** A name, or a soft asset (its path): its text goes as it is, without quotes. */
internal_f b32
BlueprintParameterIsName(member_definition *member)
{
	return (member->meta_type == MetaType_name_t) || (member->meta_type == MetaType_soft_asset_t);
}

/** One text into its member of the parameters. */
internal_f b32
BlueprintReadValue(string_table_t *string_table, member_definition *member, name_t text, void *parameters, char *error)
{
	u8 *at = (u8*)parameters + member->offset;
	if(BlueprintParameterIsName(member))
	{
		*(name_t*)at = text; // a soft asset is its path (asset_types.h)
		return true;
	}

	if(member->meta_type == MetaType_actor_handle_t)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s is an actor: it comes by a wire, it cannot be written", member->name);
		return false;
	}
	if(member->meta_type == MetaType_blueprint_list_t)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s is a list: it comes by a wire, it cannot be written", member->name);
		return false;
	}

	// As in a file: the serializer reads it.
	buffer_t buffer = {};
	buffer.data = (u8*)NameText(text);
	buffer.size = cstr_size(NameText(text));
	serializer_reader_t reader = SerializerReaderBegin(buffer, string_table);
	if(!SerializerReadValue(&reader, member->meta_type, at) || !SerializerReaderAtEnd(&reader))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s cannot be \"%s\"", member->name, NameText(text));
		return false;
	}
	return true;
}

global_f b32
BlueprintPropertyReadStart(blueprint_property_t *property, u64 *value)
{
	*value = 0;
	if(NameIsNone(property->text) || BlueprintPropertyType(property->type)->list)
	{
		return true;
	}
	member_definition member = { "it", BlueprintPropertyType(property->type)->meta_type, 0, 0, 0 };
	char error[SERIALIZER_ERROR_MAX];
	if(!BlueprintReadValue(0, &member, property->text, value, error))
	{
		*value = 0;
		return false;
	}
	return true;
}

/** Of a box that uses a property: whether it says one that is there, of the type of its function. */
internal_f b32
BlueprintNodePropertyProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, blueprint_function_desc_t *function, char *problem)
{
	blueprint_property_type_desc_t *type = BlueprintPropertyTypeOfFunction(function);
	if(!type)
	{
		return false;
	}
	blueprint_value_t *value = BlueprintFindValue(node, (char*)BLUEPRINT_PROPERTY);
	if(!value || (value->from != 0) || NameIsNone(value->text))
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "It does not say which property");
		return true;
	}
	blueprint_property_t *property = BlueprintFindProperty(blueprint, value->text);
	if(!property)
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "The blueprint has no property %s", NameText(value->text));
		return true;
	}
	if((u32)property->type != type->type)
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "The property %s is of another type now", NameText(value->text));
		return true;
	}
	return false;
}

global_f b32
BlueprintNodeReadValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters, char *error)
{
	error[0] = 0;
	type_definition *type = ReflectionFindType(function->parameters);
	if(type)
	{
		bytes_set(parameters, 0, type->size);
	}

	b32 b_ok = true;
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		blueprint_value_t *value = &node->values[idx];
		if(NameIsNone(value->name) || NameIsNone(value->text))
		{
			continue;
		}
		member_definition *member = BlueprintFindParameter(function, NameText(value->name));
		if(!member)
		{
			char shown[BLUEPRINT_NAME_MAX];
			text_format(error, SERIALIZER_ERROR_MAX, "\"%s\" has no parameter %s", BlueprintNodeWriteName(node, function, shown, sizeof(shown)),
			            NameText(value->name));
			b_ok = false;
			continue;
		}
		if(value->from != 0)
		{
			// Its text does not count now: one that cannot be read is nothing wrong.
			char ignored[SERIALIZER_ERROR_MAX];
			BlueprintReadValue(string_table, member, value->text, parameters, ignored);
			continue;
		}
		b_ok = BlueprintReadValue(string_table, member, value->text, parameters, error) && b_ok;
	}
	return b_ok;
}

global_f void
BlueprintWriteValueText(member_definition *member, void *parameters, char *text, u32 text_size)
{
	u8 *at = (u8*)parameters + member->offset;
	text[0] = 0;
	if(BlueprintParameterIsName(member))
	{
		name_t name = *(name_t*)at;
		text_format(text, text_size, "%s", NameIsNone(name) ? (char*)"" : NameText(name));
		return;
	}

	if(member->meta_type == MetaType_actor_handle_t)
	{
		actor_handle_t handle = *(actor_handle_t*)at;
		text_format(text, text_size, ActorHandleIsNone(handle) ? (char*)"nobody" : (char*)"actor %u", ActorHandleSlot(handle));
		return;
	}

	if(member->meta_type == MetaType_blueprint_list_t)
	{
		text_format(text, text_size, "%u in it", ((blueprint_list_t*)at)->count); // its elements may be gone already
		return;
	}

	// "x 1.5": what comes after the name, in one line.
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, BLUEPRINT_VALUE_TEXT_MAX);
	SerializerWriteValue(&writer, (char*)"x", member->meta_type, at);
	buffer_t written = SerializerWriterResult(&writer);
	u32 length = 0;
	for(u64 from = 1;
		!writer.b_error && (from < written.size) && (length + 1 < text_size);
		++from)
	{
		char c = (char)written.data[from];
		b32 b_space = (c == ' ') || (c == '\t') || (c == '\n');
		if(!b_space)
		{
			text[length++] = c;
		}
		else if((length > 0) && (text[length - 1] != ' '))
		{
			text[length++] = ' ';
		}
	}
	while((length > 0) && (text[length - 1] == ' '))
	{
		--length;
	}
	text[length] = 0;
}

global_f void
BlueprintNodeWriteValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters)
{
	blueprint_node_t before = *node; // its wires stay
	bytes_set(node->values, 0, sizeof(node->values));
	type_definition *type = ReflectionFindType(function->parameters);
	u32 used = 0;
	for(u32 idx = 0;
		type && (idx < type->member_count) && (used < ArrayCount(node->values));
		++idx)
	{
		// Zero is what one that is not there has.
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *member_type = ReflectionFindType(member->meta_type);
		u8 *at = (u8*)parameters + member->offset;
		b32 b_zero = true;
		for(u32 byte = 0;
			member_type && (byte < member_type->size);
			++byte)
		{
			b_zero = b_zero && (at[byte] == 0);
		}
		blueprint_value_t *wired = BlueprintFindValue(&before, (char*)member->name);
		wired = (wired && (wired->from != 0)) ? wired : 0;
		if(b_zero && !wired)
		{
			continue;
		}

		name_t text = NAME_NONE;
		if(BlueprintParameterIsName(member))
		{
			text = *(name_t*)at;
		}
		else if(!b_zero)
		{
			char line[BLUEPRINT_VALUE_TEXT_MAX];
			BlueprintWriteValueText(member, parameters, line, sizeof(line));
			text = NameFromText(string_table, line);
		}
		node->values[used].name = NameFromText(string_table, (char*)member->name);
		node->values[used].text = text;
		node->values[used].from = wired ? wired->from : 0;
		node->values[used].output = wired ? wired->output : NAME_NONE;
		++used;
	}

	// Whom it is about is not one of them.
	blueprint_value_t *target = BlueprintFindValue(&before, (char*)BLUEPRINT_TARGET);
	if(target && (used < ArrayCount(node->values)))
	{
		node->values[used] = *target;
	}
}

/** What is wrong with the wires that bring values to this box. False if nothing is. */
internal_f b32
BlueprintNodeWiresProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, blueprint_function_desc_t *function, char *problem)
{
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		blueprint_value_t *value = &node->values[idx];
		if(value->from == 0)
		{
			continue;
		}
		if(function->kind == BlueprintFunction_Event)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "What an event has is a filter: it cannot come from a wire");
			return true;
		}
		char *name = NameIsNone(value->name) ? (char*)"" : NameText(value->name);
		member_definition *member = BlueprintFindParameter(function, name);
		if(!member)
		{
			char shown[BLUEPRINT_NAME_MAX];
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" has no parameter %s", BlueprintNodeWriteName(node, function, shown, sizeof(shown)), name);
			return true;
		}
		blueprint_node_t *source = BlueprintFindNode(blueprint, value->from);
		u32 type = source ? BlueprintNodeOutputType(blueprint, source, value->output) : (u32)MetaType_none;
		if(type == MetaType_none)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, (char*)(source ? "%s comes from box %u, that does not give it: %s" : "%s comes from box %u, that is not there"),
			            name, value->from, NameIsNone(value->output) ? (char*)"it is not a value" : NameText(value->output));
			return true;
		}
		if(type != member->meta_type)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "%s is %s, and box %u gives %s", name, ReflectionFindType(member->meta_type)->name, value->from,
			            ReflectionFindType(type)->name);
			return true;
		}
	}
	if(BlueprintNodeNeeds(blueprint, node, node->id))
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "Its values go round: it needs itself");
		return true;
	}
	return false;
}

global_f b32
BlueprintValueMustBeWritten(member_definition *member)
{
	return (member->meta_type == MetaType_soft_asset_t) || (member->meta_type == MetaType_name_t);
}

/** Of a parameter that cannot be zero (MemberFlag_IsRequired): what is written is a zero, however it is written ("0", "0.00"). */
internal_f b32
BlueprintTextIsZero(name_t text)
{
	char *at = NameIsNone(text) ? (char*)"" : NameText(text);
	while((*at == '0') || (*at == '.') || (*at == '-'))
	{
		++at;
	}
	return *at == 0;
}

/** A text, an asset or a number that cannot be zero of the box is neither written nor comes by a wire: which one, in problem. An event asks for nothing: what is written in
 * it only chooses what it hears. */
internal_f b32
BlueprintNodeLacksValue(blueprint_node_t *node, blueprint_function_desc_t *function, char *problem)
{
	type_definition *type = ReflectionFindType(function->parameters);
	char shown[BLUEPRINT_NAME_MAX];
	BlueprintNodeWriteName(node, function, shown, sizeof(shown));
	for(u32 idx = 0;
		type && (function->kind != BlueprintFunction_Event) && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		blueprint_value_t *value = BlueprintFindValue(node, member->name);
		if(value && (value->from != 0))
		{
			continue;
		}
		if(!BlueprintValueMustBeWritten(member))
		{
			if((member->flags & MemberFlag_IsRequired) && BlueprintTextIsZero(value ? value->text : NAME_NONE))
			{
				text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" needs its %s: a number that is not 0", shown, member->name);
				return true;
			}
			continue;
		}
		if(value && !NameIsNone(value->text))
		{
			continue;
		}
		asset_type_desc_t *asset_type = function->asset_types[idx] ? AssetTypeDesc(function->asset_types[idx]) : 0;
		text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" needs its %s: %s%s", shown, member->name,
		            (char*)((member->meta_type == MetaType_name_t) ? "write it" : asset_type ? "pick a " : "pick an asset"),
		            asset_type ? asset_type->file_name : (char*)"");
		return true;
	}
	return false;
}

/** If going on from `from` it gets to `to`, without coming back to `without`. */
internal_f b32
BlueprintNodeGoesTo(blueprint_asset_t *blueprint, u32 from, u32 to, u32 without)
{
	// Each box once: the ones found and not looked at yet, in ids. Two wires each, so no more than twice them.
	b32 looked[BLUEPRINT_NODES_MAX] = {};
	u32 found[BLUEPRINT_NODES_MAX * 2 + 1];
	u32 found_count = 0;
	found[found_count++] = from;
	while(found_count > 0)
	{
		blueprint_node_t *node = BlueprintFindNode(blueprint, found[--found_count]);
		if(!node || (node->id == without) || looked[node - blueprint->nodes])
		{
			continue;
		}
		if(node->id == to)
		{
			return true;
		}
		looked[node - blueprint->nodes] = true;
		found[found_count++] = node->next[0];
		found[found_count++] = node->next[1];
	}
	return false;
}

/** If it is the box of a loop. Asked for each two boxes in every frame of the editor: only its table is looked at, not every function. */
internal_f b32
BlueprintNodeIsLoop(blueprint_node_t *node)
{
	for(u32 idx = 0;
		(node->id != 0) && !NameIsNone(node->function) && (idx < ArrayCount(k_blueprint_loop_functions));
		++idx)
	{
		if((k_blueprint_loop_functions[idx].kind == BlueprintFunction_Loop) && cstr_compare(k_blueprint_loop_functions[idx].name, NameText(node->function)))
		{
			return true;
		}
	}
	return false;
}

/** A box that needs what a loop gives, or that stops one, has to be in its turns: after its "Each one". */
internal_f b32
BlueprintNodeLoopProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, blueprint_function_desc_t *function, char *problem)
{
	if((function->kind == BlueprintFunction_Value) || (function->kind == BlueprintFunction_Event))
	{
		return false; // whoever takes that value says it
	}
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		blueprint_node_t *loop = &blueprint->nodes[idx];
		if((loop == node) || !BlueprintNodeIsLoop(loop))
		{
			continue;
		}
		b32 b_needs = BlueprintNodeNeeds(blueprint, node, loop->id);
		b32 b_stops = (node->b_next_stops[0] && (node->next[0] == loop->id)) || (node->b_next_stops[1] && (node->next[1] == loop->id));
		if(!b_needs && !b_stops)
		{
			continue;
		}
		if(!BlueprintNodeGoesTo(blueprint, loop->next[0], node->id, loop->id))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "It %s box %u%s, and it is not after its \"Each one\"", (char*)(b_needs ? "uses what" : "stops the loop of"), loop->id,
			            (char*)(b_needs ? " goes through" : ""));
			return true;
		}
	}
	return false;
}

global_f b32
BlueprintNodeProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, string_table_t *string_table, char *problem)
{
	problem[0] = 0;

	// Its function.
	char *name = NameIsNone(node->function) ? (char*)"" : NameText(node->function);
	blueprint_function_desc_t *function = BlueprintFunctionFind(name);
	if(!function)
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "There is no function %s", name[0] ? name : "in it");
		return true;
	}

	char shown[BLUEPRINT_NAME_MAX];
	BlueprintNodeWriteName(node, function, shown, sizeof(shown));

	// Its values.
	SCRATCH_ARENA(&g_memory.transient);
	type_definition *type = ReflectionFindType(function->parameters);
	void *parameters = type ? push_size_zeroed(temp_arena, type->size) : 0;
	if(!BlueprintNodeReadValues(string_table, node, function, parameters, problem))
	{
		return true;
	}
	if(BlueprintNodePropertyProblem(blueprint, node, function, problem) || BlueprintNodeWiresProblem(blueprint, node, function, problem))
	{
		return true;
	}

	// The actors and the lists it asks for: only a wire gives them.
	for(u32 idx = 0;
		type && (function->kind != BlueprintFunction_Event) && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		blueprint_value_t *value = BlueprintFindValue(node, member->name);
		if((member->meta_type == MetaType_actor_handle_t) && (!value || (value->from == 0)))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" needs its %s: pull a wire from a box that gives an actor (This actor)", shown, member->name);
			return true;
		}
		if((member->meta_type == MetaType_blueprint_list_t) && (!value || (value->from == 0)))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" needs its %s: pull a wire from a box that gives one", shown, member->name);
			return true;
		}
	}

	// The texts and assets it cannot do without.
	if(BlueprintNodeLacksValue(node, function, problem))
	{
		return true;
	}

	// A component there is.
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		blueprint_value_t *value = BlueprintFindValue(node, member->name);
		if((member->meta_type == MetaType_name_t) && cstr_compare(member->name, (char*)BLUEPRINT_COMPONENT) && value && (value->from == 0) &&
		   !ComponentFindTypeByName(NameText(value->text), cstr_size(NameText(value->text))))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\": there is no component %s", shown, NameText(value->text));
			return true;
		}
	}

	if(BlueprintNodeLoopProblem(blueprint, node, function, problem))
	{
		return true;
	}

	// Its wires: only a question and a loop have two, and a value none.
	for(u32 output = 0;
		output < ArrayCount(node->next);
		++output)
	{
		if(node->next[output] == 0)
		{
			continue;
		}
		if(function->kind == BlueprintFunction_Value)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" gives a value: nothing goes on after it", shown);
			return true;
		}
		if((output > 0) && (function->kind != BlueprintFunction_Question) && (function->kind != BlueprintFunction_Loop))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "\"%s\" has only one way out, and two wires", shown);
			return true;
		}
		blueprint_node_t *next = BlueprintFindNode(blueprint, node->next[output]);
		blueprint_function_desc_t *next_function = (next && !NameIsNone(next->function)) ? BlueprintFunctionFind(NameText(next->function)) : 0;
		if(!next || (next_function && (next_function->kind == BlueprintFunction_Event)))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, (char*)(next ? "It goes on to an event, that nobody calls" : "It goes on to a box that is not there"));
			return true;
		}
		if(node->b_next_stops[output] && !BlueprintNodeIsLoop(next))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "It stops box %u, that is not a loop", next->id);
			return true;
		}
		if(next_function && (next_function->kind == BlueprintFunction_Value))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "It goes on to a value, that is only for the parameters of others");
			return true;
		}
	}

	// Somebody needs the value it gives.
	if(function->kind == BlueprintFunction_Value)
	{
		for(u32 idx = 0;
			idx < ArrayCount(blueprint->nodes);
			++idx)
		{
			for(u32 value = 0;
				value < ArrayCount(blueprint->nodes[idx].values);
				++value)
			{
				if((blueprint->nodes[idx].id != 0) && (blueprint->nodes[idx].values[value].from == node->id))
				{
					return false;
				}
			}
		}
		text_format(problem, SERIALIZER_ERROR_MAX, "Nobody needs it: its value goes nowhere");
		return true;
	}

	// Somebody comes to it: an event begins by itself.
	b32 b_reached = (function->kind == BlueprintFunction_Event);
	for(u32 idx = 0;
		(idx < ArrayCount(blueprint->nodes)) && !b_reached;
		++idx)
	{
		blueprint_node_t *other = &blueprint->nodes[idx];
		b_reached = (other->id != 0) && (other->id != node->id) && ((other->next[0] == node->id) || (other->next[1] == node->id));
	}
	if(!b_reached)
	{
		text_format(problem, SERIALIZER_ERROR_MAX, "Nobody comes to it: no wire ends here");
	}
	return !b_reached;
}

global_f b32
BlueprintFindProblem(blueprint_asset_t *blueprint, string_table_t *string_table, u32 *node, char *problem)
{
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		char node_problem[SERIALIZER_ERROR_MAX];
		if((blueprint->nodes[idx].id != 0) && BlueprintNodeProblem(blueprint, &blueprint->nodes[idx], string_table, node_problem))
		{
			*node = blueprint->nodes[idx].id;
			text_format(problem, SERIALIZER_ERROR_MAX, "Box %u: %s", *node, node_problem);
			return true;
		}
	}
	*node = 0;
	problem[0] = 0;
	return false;
}

global_f void
BlueprintNeeds(blueprint_asset_t *blueprint, blueprint_needs_t *needs)
{
	*needs = {};
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		blueprint_function_desc_t *function = ((node->id != 0) && !NameIsNone(node->function)) ? BlueprintFunctionFind(NameText(node->function)) : 0;
		if(!function)
		{
			continue;
		}
		if((function->asset_type != 0) && !needs->asset_event)
		{
			needs->asset_event = function->name;
			needs->asset_type = function->asset_type;
		}

		// Of a component, and about itself: an event always is.
		b32 b_itself = (NameIsNone(node->target) && !BlueprintNodeTargetIsWired(node)) || (function->kind == BlueprintFunction_Event);
		b32 b_new = (function->component != 0) && b_itself;
		for(u32 other = 0;
			other < needs->component_count;
			++other)
		{
			b_new = b_new && (needs->components[other] != function->component);
		}
		if(b_new && (needs->component_count < ArrayCount(needs->components)))
		{
			needs->components[needs->component_count++] = function->component;
		}
	}
}

global_f char*
BlueprintFindEventNotOfMode(blueprint_asset_t *blueprint, u32 game_mode)
{
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		blueprint_function_desc_t *function = ((node->id != 0) && !NameIsNone(node->function)) ? BlueprintFunctionFind(NameText(node->function)) : 0;
		if(!function || (function->kind != BlueprintFunction_Event))
		{
			continue;
		}
		if((function->asset_type != AssetType_GameMode) || ((function->game_mode != 0) && (function->game_mode != game_mode)))
		{
			return function->name;
		}
	}
	return 0;
}

global_f char*
BlueprintFunctionOwnerName(engine_shared_data_t *shared_data, blueprint_function_desc_t *function)
{
	component_type_desc_t *component = function->component ? ComponentFindType(function->component) : 0;
	if(component)
	{
		return component->name;
	}
	b32 b_of_mode = (function->kind == BlueprintFunction_Event) && (function->game_mode != 0);
	char *mode = b_of_mode ? GameModeManagerModeName(SUBSYSTEM(shared_data, GameModeManager), function->game_mode) : 0;
	if(mode)
	{
		return mode;
	}
	asset_type_desc_t *asset_type = function->asset_type ? AssetTypeDesc(function->asset_type) : 0;
	return asset_type ? asset_type->file_name : (char*)"";
}

global_f char*
BlueprintFunctionCategory(engine_shared_data_t *shared_data, blueprint_function_desc_t *function)
{
	if(function->category)
	{
		return function->category;
	}
	char *owner = BlueprintFunctionOwnerName(shared_data, function);
	return owner[0] ? owner : (char*)"General";
}

global_f u32
BlueprintNeedsWriteMissing(blueprint_needs_t *needs, actor_t *actor, char *text, u32 text_size)
{
	text[0] = 0;
	u32 count = 0;
	for(u32 idx = 0;
		idx < needs->component_count;
		++idx)
	{
		component_type_desc_t *component = ComponentFindType(needs->components[idx]);
		if(!component || (actor && ActorFindComponent(actor, (u8)component->type)))
		{
			continue;
		}
		u32 used = cstr_size(text);
		text_format(text + used, text_size - used, "%s%s", (char*)(count ? ", " : ""), component->name);
		++count;
	}
	return count;
}

/////////////////////////////
/// RUNNING THEM

global_f b32
BlueprintManagerInit(blueprint_manager_t *blueprint_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	bytes_set(blueprint_manager, 0, sizeof(*blueprint_manager));
	blueprint_manager->shared_data = shared_data;
	blueprint_manager->random = (u32)PlatformOSTimer() | 1; // never 0
	return true;
}

global_f u32
BlueprintManagerRandom(blueprint_manager_t *blueprint_manager)
{
	u32 x = blueprint_manager->random;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	blueprint_manager->random = x;
	return x;
}

global_f void
BlueprintManagerRegister(blueprint_manager_t *blueprint_manager, blueprint_function_code_t *rows, u32 count, void *context)
{
	if(!blueprint_manager)
	{
		return;
	}
	blueprint_manager->registered = rows;
	blueprint_manager->registered_count = count;
	blueprint_manager->context = context;
}

global_f void
BlueprintManagerClear(blueprint_manager_t *blueprint_manager)
{
	if(!blueprint_manager)
	{
		return;
	}
	engine_shared_data_t *shared_data = blueprint_manager->shared_data;
	u32 random = blueprint_manager->random; // the next game is another one
	bytes_set(blueprint_manager, 0, sizeof(*blueprint_manager));
	blueprint_manager->shared_data = shared_data;
	blueprint_manager->random = random;
}

/** The blueprint at this path, 0 (logged) if it is not one. */
internal_f blueprint_asset_t*
BlueprintManagerAsset(blueprint_manager_t *blueprint_manager, name_t path)
{
	soft_asset_t soft = { path };
	return (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(blueprint_manager->shared_data, AssetManager), soft, AssetType_Blueprint);
}

/** What the event says is what this box asks for: every value it has is the same. One that cannot be read (logged) hears nothing. */
internal_f b32
BlueprintNodeHearsEvent(blueprint_manager_t *blueprint_manager, name_t path, blueprint_node_t *node, blueprint_function_desc_t *event, void *parameters)
{
	type_definition *type = ReflectionFindType(event->parameters);
	if(!type)
	{
		return true;
	}
	SCRATCH_ARENA(&g_memory.transient);
	u8 *wanted = (u8*)push_size_zeroed(temp_arena, type->size);
	char error[SERIALIZER_ERROR_MAX];
	if(!BlueprintNodeReadValues(SUBSYSTEM(blueprint_manager->shared_data, StringTable), node, event, wanted, error))
	{
		LOG(LogBlueprint, Error, "%s, box %u: %s", NameText(path), node->id, error);
		return false;
	}
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		type_definition *member_type = ReflectionFindType(member->meta_type);
		b32 b_asked = !NameIsNone(BlueprintNodeValue(node, (char*)member->name));
		if(!b_asked)
		{
			continue;
		}
		// Of a struct, its members: what is between them says nothing.
		u8 *said = (u8*)parameters + member->offset;
		b32 b_same = BlueprintBrokenType(member->meta_type) ? SerializerMembersEqual(member->meta_type, wanted + member->offset, said) :
		                                                      bytes_compare(wanted + member->offset, said, member_type->size);
		if(!b_same)
		{
			return false;
		}
	}
	return true;
}

/** A run of this blueprint for this actor that began in this box is still going on. */
internal_f b32
BlueprintManagerIsRunning(blueprint_manager_t *blueprint_manager, name_t path, actor_handle_t actor, u32 event_node)
{
	for(u32 idx = 0;
		idx < blueprint_manager->run_count;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if(NameEquals(run->blueprint, path) && ActorHandleEqual(run->actor, actor) && (run->event_node == event_node))
		{
			return true;
		}
	}
	return false;
}

/** The boxes of this event in one blueprint. */
internal_f u32
BlueprintManagerStartRuns(blueprint_manager_t *blueprint_manager, name_t path, actor_handle_t actor, b32 b_of_actor,
                          blueprint_function_desc_t *event, void *parameters)
{
	blueprint_asset_t *blueprint = BlueprintManagerAsset(blueprint_manager, path);
	u32 started = 0;
	for(u32 idx = 0;
		blueprint && (idx < ArrayCount(blueprint->nodes));
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		if((node->id == 0) || NameIsNone(node->function) || !cstr_compare(NameText(node->function), event->name) ||
		   !BlueprintNodeHearsEvent(blueprint_manager, path, node, event, parameters))
		{
			continue;
		}
		if(BlueprintManagerIsRunning(blueprint_manager, path, actor, node->id))
		{
			LOG(LogBlueprint, Log, "%s, box %u: %s is not heard, what it began the last time is still going on", NameText(path), node->id, event->name);
			continue;
		}
		if(blueprint_manager->run_count == ArrayCount(blueprint_manager->runs))
		{
			LOG(LogBlueprint, Error, "%s: %s is lost, %u blueprints are going on (BLUEPRINT_RUNS_MAX)", NameText(path), event->name,
			    BLUEPRINT_RUNS_MAX);
			return started;
		}
		blueprint_run_t *run = &blueprint_manager->runs[blueprint_manager->run_count++];
		*run = {};
		run->blueprint = path;
		run->actor = actor;
		run->b_of_actor = b_of_actor;
		run->event_node = node->id;
		run->event = node->function;
		run->node = node->id;

		// What it says, for the boxes that take it from the event.
		type_definition *type = ReflectionFindType(event->parameters);
		if(type && (type->size <= sizeof(run->event_parameters)))
		{
			run->event_type = event->parameters;
			bytes_copy(run->event_parameters, parameters, type->size);
		}
		++started;
	}
	return started;
}

global_f blueprint_memory_t*
BlueprintManagerFindMemory(blueprint_manager_t *blueprint_manager, name_t blueprint, actor_handle_t actor)
{
	for(u32 idx = 0;
		blueprint_manager && (idx < blueprint_manager->memory_count);
		++idx)
	{
		blueprint_memory_t *memory = &blueprint_manager->memories[idx];
		if(NameEquals(memory->blueprint, blueprint) && ActorHandleEqual(memory->actor, actor))
		{
			return memory;
		}
	}
	return 0;
}

global_f blueprint_memory_value_t*
BlueprintMemoryFind(blueprint_memory_t *memory, name_t property)
{
	for(u32 idx = 0;
		idx < memory->value_count;
		++idx)
	{
		if(NameEquals(memory->values[idx].name, property))
		{
			return &memory->values[idx];
		}
	}
	LOG(LogBlueprint, Error, "%s keeps no property %s: nobody looked before asking", NameText(memory->blueprint), NameText(property));
	return &memory->values[0];
}

global_f u64*
BlueprintMemoryValue(blueprint_memory_t *memory, name_t property)
{
	return &BlueprintMemoryFind(memory, property)->value;
}

global_f b32
BlueprintManagerIsDoing(blueprint_manager_t *blueprint_manager, actor_handle_t actor, char *event)
{
	for(u32 idx = 0;
		blueprint_manager && (idx < blueprint_manager->run_count);
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if(run->b_of_actor && ActorHandleEqual(run->actor, actor) && !NameIsNone(run->event) && cstr_compare(NameText(run->event), event))
		{
			return true;
		}
	}
	return false;
}

global_f u32
BlueprintManagerSendEvent(blueprint_manager_t *blueprint_manager, actor_handle_t actor, soft_asset_t blueprint, char *event, void *parameters)
{
	blueprint_function_desc_t *function = blueprint_manager ? BlueprintFunctionFind(event) : 0;
	if(!function)
	{
		return 0;
	}

	// To one blueprint...
	if(!NameIsNone(blueprint.path))
	{
		return BlueprintManagerStartRuns(blueprint_manager, blueprint.path, actor, false, function, parameters);
	}

	// ... or to the actor's.
	u32 started = 0;
	actor_t *listener = ActorManagerFindActor(SUBSYSTEM(blueprint_manager->shared_data, ActorManager), actor);
	for(u32 idx = 0;
		listener && (idx < listener->components_num);
		++idx)
	{
		blueprint_component_t *component = (blueprint_component_t*)listener->components[idx].component;
		if((listener->components[idx].type == ComponentType_Blueprint) && !NameIsNone(component->blueprint))
		{
			started += BlueprintManagerStartRuns(blueprint_manager, component->blueprint, actor, true, function, parameters);
		}
	}
	return started;
}

/** Said once, when it begins: what this actor's blueprints need and it has not. They run all the same, up to the box that needs it. */
internal_f void
BlueprintManagerWarnNeeds(blueprint_manager_t *blueprint_manager, actor_t *actor)
{
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		blueprint_component_t *component = (blueprint_component_t*)actor->components[idx].component;
		if((actor->components[idx].type != ComponentType_Blueprint) || NameIsNone(component->blueprint))
		{
			continue;
		}
		blueprint_asset_t *blueprint = BlueprintManagerAsset(blueprint_manager, component->blueprint);
		if(!blueprint)
		{
			continue;
		}
		char *actor_name = NameIsNone(actor->name) ? (char*)"without a name" : NameText(actor->name);
		blueprint_needs_t needs;
		BlueprintNeeds(blueprint, &needs);
		char missing[BLUEPRINT_VALUE_TEXT_MAX];
		if(BlueprintNeedsWriteMissing(&needs, actor, missing, sizeof(missing)) > 0)
		{
			LOG(LogBlueprint, Warning, "%s needs %s, and actor %u (%s) has not", NameText(component->blueprint), missing, actor->id, actor_name);
		}
		if(needs.asset_event)
		{
			LOG(LogBlueprint, Warning, "%s: %s is never heard by an actor, and actor %u (%s) has it", NameText(component->blueprint), needs.asset_event,
			    actor->id, actor_name);
		}
	}
}

/** Whoever has a blueprint and is new in the game gets its OnBegin. */
internal_f void
BlueprintManagerBeginActors(blueprint_manager_t *blueprint_manager)
{
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_manager->shared_data, ActorManager);
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u32 *begun = &blueprint_manager->begun[ActorHandleSlot(alive[idx])];
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		if((*begun == alive[idx].value) || !ACTOR_FIND_COMPONENT(actor, Blueprint))
		{
			continue;
		}
		*begun = alive[idx].value;
		BlueprintManagerWarnNeeds(blueprint_manager, actor);
		OnBegin(blueprint_manager->shared_data, actor);
	}
}

/** The first live actor with this name, in creation order. */
internal_f actor_handle_t
BlueprintFindActorByName(actor_manager_t *actor_manager, name_t name)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(NameEquals(ActorManagerFindActor(actor_manager, alive[idx])->name, name))
		{
			return alive[idx];
		}
	}
	return ACTOR_HANDLE_NONE;
}

/** The code of a function: its own, or the registered one with its name. 0 if nobody has registered it. */
internal_f blueprint_bridge_t*
BlueprintManagerBridge(blueprint_manager_t *blueprint_manager, blueprint_function_desc_t *function, void **context)
{
	*context = 0;
	if(function->bridge)
	{
		return function->bridge;
	}
	*context = blueprint_manager->context;
	for(u32 idx = 0;
		idx < blueprint_manager->registered_count;
		++idx)
	{
		if(cstr_compare(blueprint_manager->registered[idx].name, function->name))
		{
			return blueprint_manager->registered[idx].bridge;
		}
	}
	return 0;
}

/** What the blueprint keeps for whoever runs it, with the properties its asset has now: one that is new begins, the rest stay as they were.
 * 0 if there is no room. */
internal_f blueprint_memory_t*
BlueprintManagerRunMemory(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_asset_t *blueprint)
{
	actor_handle_t actor = run->b_of_actor ? run->actor : ACTOR_HANDLE_NONE;
	blueprint_memory_t *memory = BlueprintManagerFindMemory(blueprint_manager, run->blueprint, actor);
	if(!memory)
	{
		if(blueprint_manager->memory_count == ArrayCount(blueprint_manager->memories))
		{
			return 0;
		}
		memory = &blueprint_manager->memories[blueprint_manager->memory_count++];
		*memory = {};
		memory->blueprint = run->blueprint;
		memory->actor = actor;
	}

	// The same ones, in the same order: almost always.
	u32 count = 0;
	b32 b_same = true;
	for(u32 idx = 0;
		(idx < ArrayCount(blueprint->properties)) && !NameIsNone(blueprint->properties[idx].name);
		++idx)
	{
		blueprint_property_t *property = &blueprint->properties[idx];
		b_same = b_same && NameEquals(memory->values[idx].name, property->name) && (memory->values[idx].type == (u32)property->type);
		++count;
	}
	if(b_same && (memory->value_count == count))
	{
		return memory;
	}

	// The file changed, or it is the first time.
	blueprint_memory_t before = *memory;
	memory->value_count = count;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_property_t *property = &blueprint->properties[idx];
		blueprint_memory_value_t *value = &memory->values[idx];
		*value = {};
		value->name = property->name;
		value->type = property->type;
		if(!BlueprintPropertyReadStart(property, &value->value))
		{
			LOG(LogBlueprint, Warning, "%s: %s cannot begin as \"%s\", it begins as nothing", NameText(run->blueprint), NameText(property->name),
			    NameText(property->text));
		}
		for(u32 old = 0;
			old < before.value_count;
			++old)
		{
			if(NameEquals(before.values[old].name, value->name) && (before.values[old].type == value->type))
			{
				*value = before.values[old];
			}
		}
	}
	return memory;
}

/** Calls the box's function with these parameters: its code, and the pointers it asks for. target: whom it is about, if it came by a wire. result: where a value goes. False, with
 * error, if it cannot be. */
internal_f b32
BlueprintManagerCallFunction(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_node_t *node, blueprint_function_desc_t *function,
                             void *parameters, void *result, b32 *answer, char *error, actor_handle_t target = ACTOR_HANDLE_NONE)
{
	engine_shared_data_t *shared_data = blueprint_manager->shared_data;
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	blueprint_call_t call = {};
	call.shared_data = shared_data;
	call.actor = run->actor;
	call.seconds = run->seconds;
	call.b_first = !run->b_entered;

	// Its code.
	blueprint_bridge_t *bridge = BlueprintManagerBridge(blueprint_manager, function, &call.context);
	if(!bridge)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s cannot be called (an event in the middle, or nobody registered its code)", function->name);
		return false;
	}

	// Who it is about: itself, or another one by a wire or by its name.
	if(BlueprintNodeTargetIsWired(node))
	{
		call.actor = target;
		if(!ActorManagerActorIsAlive(actor_manager, target))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s is about the actor that a wire gives, and %s", function->name,
			            (char*)(ActorHandleIsNone(target) ? "it gives nobody" : "it is not there any more"));
			return false;
		}
	}
	else if(!NameIsNone(node->target))
	{
		call.actor = BlueprintFindActorByName(actor_manager, node->target);
		if(ActorHandleIsNone(call.actor))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "there is no actor called %s", NameText(node->target));
			return false;
		}
	}

	// What it asks for by its pointers.
	blueprint_given_t given = {};
	if(function->b_actor || function->component)
	{
		given.actor = ActorManagerFindActor(actor_manager, call.actor);
		if(!given.actor)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s is about an actor, and there is none", function->name);
			return false;
		}
	}
	if(function->component)
	{
		given.component = ActorFindComponent(given.actor, (u8)function->component);
		if(!given.component)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s is of %s, and the actor has none", function->name,
			            ComponentFindType((u8)function->component)->name);
			return false;
		}
	}
	if(function->game_mode)
	{
		game_mode_manager_t *game_mode_manager = SUBSYSTEM(shared_data, GameModeManager);
		given.mode_state = GameModeManagerActiveState(game_mode_manager, function->game_mode);
		if(!given.mode_state)
		{
			char *name = game_mode_manager ? GameModeManagerModeName(game_mode_manager, function->game_mode) : 0;
			text_format(error, SERIALIZER_ERROR_MAX, "%s is only for the game mode %s, and it is not the one in use", function->name, name ? name : (char*)"?");
			return false;
		}
	}

	// What the blueprint keeps, if it uses one of its properties.
	if(BlueprintPropertyTypeOfFunction(function))
	{
		blueprint_asset_t *blueprint = BlueprintManagerAsset(blueprint_manager, run->blueprint);
		if(!blueprint || BlueprintNodePropertyProblem(blueprint, node, function, error))
		{
			return false;
		}
		given.memory = BlueprintManagerRunMemory(blueprint_manager, run, blueprint);
		if(!given.memory)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s: %u blueprints keep something already (BLUEPRINT_MEMORIES_MAX)", function->name,
			            BLUEPRINT_MEMORIES_MAX);
			return false;
		}
	}

	// The Data Assets it gets read.
	type_definition *type = ReflectionFindType(function->parameters);
	for(u32 idx = 0;
		type && (idx < function->loaded_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		soft_asset_t soft = *(soft_asset_t*)((u8*)parameters + member->offset);
		given.assets[idx] = NameIsNone(soft.path) ? 0 : AssetManagerGet(SUBSYSTEM(shared_data, AssetManager), soft, function->asset_types[idx]);
		if(!given.assets[idx])
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s needs its %s, a %s, and it %s", function->name, member->name,
			            AssetTypeDesc(function->asset_types[idx])->file_name, (char*)(NameIsNone(soft.path) ? "has none" : "could not be read"));
			return false;
		}
	}
	*answer = bridge(&call, &given, parameters, result);
	return true;
}

/** The loop of this box, if the run is in it; 0 if it is not. */
internal_f blueprint_loop_t*
BlueprintRunFindLoop(blueprint_run_t *run, u32 node)
{
	for(u32 idx = 0;
		idx < run->loop_count;
		++idx)
	{
		if(run->loops[idx].node == node)
		{
			return &run->loops[idx];
		}
	}
	return 0;
}

/** Fills the parameters of a box (parameters: its struct, 0 if it has none): its texts and, over them, what comes by its wires, from the event
 * or from the boxes that give a value, which are filled first the same way. values_left: how many more may be called for the box whose turn
 * it is, so wires that go round end. arena: where what the
 * boxes give is left, as a list points into it: it has to be there until the box is called. False, with error, if something is not right. */
internal_f b32
BlueprintManagerFillParameters(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_asset_t *blueprint, blueprint_node_t *node,
                               blueprint_function_desc_t *function, void *parameters, actor_handle_t *target, u32 *values_left, char *error, arena_t *arena)
{
	if(!BlueprintNodeReadValues(SUBSYSTEM(blueprint_manager->shared_data, StringTable), node, function, parameters, error) ||
	   BlueprintNodeLacksValue(node, function, error))
	{
		return false;
	}

	// What each box called here gave: two wires from the same one are of the same call.
	void *results[ArrayCount(node->values)] = {};
	for(u32 idx = 0;
		idx < ArrayCount(node->values);
		++idx)
	{
		// What it gives has to be of the same type: it is copied as it is.
		blueprint_value_t *value = &node->values[idx];
		if(value->from == 0)
		{
			continue;
		}
		char *name = NameIsNone(value->name) ? (char*)"" : NameText(value->name);
		member_definition *member = BlueprintFindParameter(function, name);
		blueprint_node_t *source = BlueprintFindNode(blueprint, value->from);
		blueprint_output_t output = {};
		if(source)
		{
			output = BlueprintNodeFindOutput(blueprint, source, value->output);
		}
		if(!member || !source || ((output.list ? (u32)MetaType_blueprint_list_t : output.meta_type) != member->meta_type))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s does not come from box %u: it is not there, or gives something else", name, value->from);
			return false;
		}
		u8 *at = (member == &k_blueprint_target_member) ? (u8*)target : ((u8*)parameters + member->offset);
		blueprint_function_desc_t *source_function = BlueprintFunctionFind(NameText(source->function));

		// Of the event it began with: what it said.
		if(source_function->kind == BlueprintFunction_Event)
		{
			if((source->id != run->event_node) || (run->event_type != source_function->parameters))
			{
				text_format(error, SERIALIZER_ERROR_MAX, "%s comes from %s (box %u), and it did not begin there", name, source_function->name, source->id);
				return false;
			}
			BlueprintTakeOutput(&output, run->event_parameters, at);
			continue;
		}

		// Of a loop: what its turn has.
		if(source_function->kind == BlueprintFunction_Loop)
		{
			blueprint_loop_t *loop = BlueprintRunFindLoop(run, source->id);
			if(!loop || (!output.b_index && (loop->element_type != output.loop_element_type)))
			{
				text_format(error, SERIALIZER_ERROR_MAX, "%s comes from the loop of box %u, and it is not in it", name, source->id);
				return false;
			}
			void *given = &loop->index;
			if(!output.b_index)
			{
				given = (u8*)loop->elements + (u64)loop->index * ReflectionFindType(loop->element_type)->size;
			}
			BlueprintTakeOutput(&output, given, at);
			continue;
		}

		// Of a box that was called already for this one.
		for(u32 before = 0;
			(before < idx) && !results[idx];
			++before)
		{
			results[idx] = (node->values[before].from == value->from) ? results[before] : 0;
		}
		if(results[idx])
		{
			BlueprintTakeOutput(&output, results[idx], at);
			continue;
		}

		// Of another one: called now, with its own ones filled.
		if(*values_left == 0)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "it needs more than %u values, or they go round (BLUEPRINT_VALUES_PER_BOX)", BLUEPRINT_VALUES_PER_BOX);
			return false;
		}
		--*values_left;
		results[idx] = push_size_zeroed(arena, ReflectionFindType(source_function->result)->size);
		type_definition *type = ReflectionFindType(source_function->parameters);
		void *source_parameters = type ? push_size_zeroed(arena, type->size) : 0;
		b32 answer = false;
		actor_handle_t source_target = ACTOR_HANDLE_NONE;
		if(!BlueprintManagerFillParameters(blueprint_manager, run, blueprint, source, source_function, source_parameters, &source_target, values_left, error, arena) ||
		   !BlueprintManagerCallFunction(blueprint_manager, run, source, source_function, source_parameters, results[idx], &answer, error, source_target))
		{
			return false;
		}
		BlueprintTakeOutput(&output, results[idx], at);
	}
	return true;
}

/** The box whose turn it is: filled and called. What it was given stays in the run. False, with error, if it cannot be. */
internal_f b32
BlueprintManagerCallNode(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_asset_t *blueprint, blueprint_node_t *node,
                         blueprint_function_desc_t *function, b32 *answer, char *error)
{
	if(function->kind == BlueprintFunction_Value)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s gives a value, it is only for the parameters of others", function->name);
		return false;
	}
	SCRATCH_ARENA(&g_memory.transient);
	type_definition *type = ReflectionFindType(function->parameters);
	void *parameters = type ? push_size_zeroed(temp_arena, type->size) : 0;

	// A Latent that was entered already: what came by its wires then is still what it has (a random number is not another one each frame). Its
	// texts are read again: its file may have changed.
	if(run->b_entered && (run->parameters_type == function->parameters))
	{
		if(!BlueprintNodeReadValues(SUBSYSTEM(blueprint_manager->shared_data, StringTable), node, function, parameters, error))
		{
			return false;
		}
		for(u32 idx = 0;
			type && (idx < type->member_count);
			++idx)
		{
			member_definition *member = (member_definition*)&type->members[idx];
			blueprint_value_t *value = BlueprintFindValue(node, member->name);
			if(value && (value->from != 0))
			{
				bytes_copy((u8*)parameters + member->offset, (u8*)run->parameters + member->offset, ReflectionFindType(member->meta_type)->size);
			}
		}
	}
	else
	{
		u32 values_left = BLUEPRINT_VALUES_PER_BOX;
		run->target = ACTOR_HANDLE_NONE;
		if(!BlueprintManagerFillParameters(blueprint_manager, run, blueprint, node, function, parameters, &run->target, &values_left, error, temp_arena))
		{
			return false;
		}
	}
	run->parameters_type = function->parameters;
	if(type)
	{
		bytes_copy(run->parameters, parameters, type->size);
	}
	return BlueprintManagerCallFunction(blueprint_manager, run, node, function, parameters, 0, answer, error, run->target);
}

/** The box of a loop: it begins or, if the run is in it already, its next turn. b_each: there is one more; false, it is over. False, with error, if
 * something is not right. */
internal_f b32
BlueprintManagerTurnLoop(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_asset_t *blueprint, blueprint_node_t *node,
                         blueprint_function_desc_t *function, b32 *b_each, char *error)
{
	blueprint_loop_t *loop = BlueprintRunFindLoop(run, node->id);
	if(run->b_stop)
	{
		// Into its "Stop": it is over, and the ones inside it too.
		if(!loop)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "there is no loop to stop, it is not in it");
			return false;
		}
		run->loop_count = (u32)(loop - run->loops);
		run->boxes = loop->boxes;
		run->parameters_type = MetaType_none;
		*b_each = false;
		return true;
	}
	if(loop)
	{
		// Also by a wire that goes back to it: the ones inside it are over. What its last turn did does not count for the next one.
		run->loop_count = (u32)(loop - run->loops) + 1;
		run->boxes = loop->boxes;
		++loop->index;
		run->parameters_type = MetaType_none; // what it was given was said when it began
	}
	else
	{
		if(run->loop_count == ArrayCount(run->loops))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "it is inside %u loops already (BLUEPRINT_LOOPS_MAX)", BLUEPRINT_LOOPS_MAX);
			return false;
		}
		SCRATCH_ARENA(&g_memory.transient);
		void *parameters = push_size_zeroed(temp_arena, ReflectionFindType(function->parameters)->size);
		u32 values_left = BLUEPRINT_VALUES_PER_BOX;
		if(!BlueprintManagerFillParameters(blueprint_manager, run, blueprint, node, function, parameters, &run->target, &values_left, error, temp_arena))
		{
			return false;
		}
		run->parameters_type = function->parameters;
		bytes_copy(run->parameters, parameters, ReflectionFindType(function->parameters)->size);

		// How many turns, and its own copy of what it goes through.
		loop = &run->loops[run->loop_count];
		loop->node = node->id;
		loop->index = 0;
		loop->boxes = run->boxes;
		loop->element_type = MetaType_none;
		if(function->parameters == MetaType_blueprint_repeat_t)
		{
			s32 times = ((blueprint_repeat_t*)parameters)->times;
			loop->count = (times > 0) ? (u32)times : 0;
		}
		else
		{
			blueprint_list_t *list = &((blueprint_for_each_t*)parameters)->list;
			type_definition *type = ReflectionFindType(list->element_type);
			u64 size = type ? ((u64)list->count * type->size) : 0;
			if(!type || (size > sizeof(loop->elements)))
			{
				text_format(error, SERIALIZER_ERROR_MAX, "its list does not fit: %u of %s, %u bytes at most (BLUEPRINT_LOOP_SIZE_MAX)", list->count,
				            type ? type->name : (char*)"nothing", BLUEPRINT_LOOP_SIZE_MAX);
				return false;
			}
			loop->count = list->count;
			loop->element_type = list->element_type;
			bytes_copy(loop->elements, list->elements, size);
		}
		++run->loop_count;
	}

	// An actor that is not there any more has no turn.
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_manager->shared_data, ActorManager);
	while((loop->element_type == MetaType_actor_handle_t) && ((u32)loop->index < loop->count) &&
	      !ActorManagerActorIsAlive(actor_manager, ((actor_handle_t*)loop->elements)[loop->index]))
	{
		++loop->index;
	}
	*b_each = ((u32)loop->index < loop->count);
	if(!*b_each)
	{
		--run->loop_count;
	}
	return true;
}

global_f void
BlueprintVisitWriteAnswer(blueprint_function_desc_t *function, blueprint_visit_t *visit, char *text, u32 text_size)
{
	text[0] = 0;
	if(function->kind == BlueprintFunction_Question)
	{
		text_format(text, text_size, (char*)((visit->output == 0) ? " = Yes" : " = No"));
	}
	else if((function->kind == BlueprintFunction_Loop) && (visit->output == 0))
	{
		text_format(text, text_size, " = %u", visit->turn);
	}
	else if(function->kind == BlueprintFunction_Loop)
	{
		text_format(text, text_size, " = Done");
	}
}

global_f void
BlueprintVisitWriteValues(blueprint_node_t *node, blueprint_visit_t *visit, char *text, u32 text_size)
{
	text[0] = 0;
	u32 length = 0;
	type_definition *type = ReflectionFindType(visit->parameters_type);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		blueprint_value_t *value = BlueprintFindValue(node, member->name);
		b32 b_property = value && cstr_compare(member->name, (char*)BLUEPRINT_PROPERTY) && BlueprintPropertyTypeOfFunction(BlueprintFunctionFind(NameText(node->function)));
		if(!value || ((value->from == 0) && !b_property))
		{
			continue;
		}
		char shown[BLUEPRINT_VALUE_TEXT_MAX];
		BlueprintWriteValueText(member, visit->parameters, shown, sizeof(shown));
		text_format(text + length, text_size - length, "%s%s = %s", (char*)(length ? ", " : "("), member->name, shown);
		length = (u32)cstr_size(text);
	}
	if(length > 0)
	{
		text_format(text + length, text_size - length, ")");
	}
}

/** A box was done: written down for the editor, and said in the log. */
internal_f void
BlueprintManagerVisit(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_node_t *node, blueprint_function_desc_t *function, u32 output)
{
	blueprint_visit_t *visit = &blueprint_manager->visits[blueprint_manager->visit_count % BLUEPRINT_VISITS_MAX];
	visit->blueprint = run->blueprint;
	visit->node = run->node;
	visit->output = output;
	visit->seconds = blueprint_manager->seconds;
	visit->parameters_type = run->parameters_type;
	bytes_copy(visit->parameters, run->parameters, sizeof(visit->parameters));
	blueprint_loop_t *loop = BlueprintRunFindLoop(run, run->node);
	visit->turn = loop ? (u32)loop->index : 0;
	++blueprint_manager->visit_count;

	char answer[32];
	BlueprintVisitWriteAnswer(function, visit, answer, sizeof(answer));
	char values[BLUEPRINT_VALUE_TEXT_MAX];
	BlueprintVisitWriteValues(node, visit, values, sizeof(values));
	LOG(LogBlueprint, Log, "%s: %u %s%s%s%s", NameText(run->blueprint), run->node, function->name, values[0] ? " " : "", values, answer);
}

/** From box to box until one waits (true) or it is over (false). */
internal_f b32
BlueprintManagerAdvanceRun(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, f32 dt)
{
	actor_manager_t *actor_manager = SUBSYSTEM(blueprint_manager->shared_data, ActorManager);
	run->seconds += run->b_entered ? dt : 0.0f;
	for(u32 box = 0;
		box < BLUEPRINT_LOOP_BOXES_PER_FRAME;
		++box)
	{
		// Nothing comes after the last one: it is over or, in a loop, that turn is.
		b32 b_turn_over = (run->node == 0);
		if(b_turn_over)
		{
			if(run->loop_count == 0)
			{
				return false;
			}
			run->node = run->loops[run->loop_count - 1].node;
		}
		if(run->b_of_actor && !ActorManagerActorIsAlive(actor_manager, run->actor))
		{
			return false; // it went with its actor
		}

		// The box, read again each time: its file may have changed.
		blueprint_asset_t *blueprint = BlueprintManagerAsset(blueprint_manager, run->blueprint);
		blueprint_node_t *node = blueprint ? BlueprintFindNode(blueprint, run->node) : 0;
		if(!node)
		{
			LOG(LogBlueprint, Warning, "%s: there is no box %u, it ends there", NameText(run->blueprint), run->node);
			return false;
		}
		char *name = NameIsNone(node->function) ? (char*)"" : NameText(node->function);
		blueprint_function_desc_t *function = BlueprintFunctionFind(name);
		if(!function)
		{
			LOG(LogBlueprint, Error, "%s, box %u: there is no function %s", NameText(run->blueprint), node->id, name);
			return false;
		}

		if(b_turn_over && (function->kind != BlueprintFunction_Loop))
		{
			LOG(LogBlueprint, Warning, "%s: box %u was a loop and is not any more, it ends there", NameText(run->blueprint), node->id);
			return false;
		}

		// Called, but for the one it began in, that already happened, and the ones of the loops, that are nobody's.
		b32 result = true;
		char error[SERIALIZER_ERROR_MAX];
		if(function->kind == BlueprintFunction_Loop)
		{
			if(!BlueprintManagerTurnLoop(blueprint_manager, run, blueprint, node, function, &result, error))
			{
				LOG(LogBlueprint, Error, "%s, box %u: %s", NameText(run->blueprint), node->id, error);
				return false;
			}
		}
		else if(node->id != run->event_node)
		{
			if(!BlueprintManagerCallNode(blueprint_manager, run, blueprint, node, function, &result, error))
			{
				LOG(LogBlueprint, Error, "%s, box %u: %s", NameText(run->blueprint), node->id, error);
				return false;
			}
			if((function->kind == BlueprintFunction_Latent) && !result)
			{
				run->b_entered = true;

				// It waits, so it does not go round without stopping.
				run->boxes = 0;
				for(u32 idx = 0;
					idx < run->loop_count;
					++idx)
				{
					run->loops[idx].boxes = 0;
				}
				return true;
			}
		}

		// Done: the next one.
		b32 b_two_ways = (function->kind == BlueprintFunction_Question) || (function->kind == BlueprintFunction_Loop);
		u32 output = (b_two_ways && !result) ? 1 : 0;
		BlueprintManagerVisit(blueprint_manager, run, node, function, output);
		run->node = node->next[output];
		run->b_stop = node->b_next_stops[output];
		run->seconds = 0.0f;
		run->b_entered = false;
		if(++run->boxes == BLUEPRINT_BOXES_PER_FRAME)
		{
			LOG(LogBlueprint, Error, "%s: %u boxes in a frame, it goes round without anything that waits: it ends there", NameText(run->blueprint),
			    BLUEPRINT_BOXES_PER_FRAME);
			return false;
		}
	}
	return true; // its loops have many turns: the rest, the next frame
}

/** The runs that are over go; the rest keep their order. */
internal_f void
BlueprintManagerRemoveOver(blueprint_manager_t *blueprint_manager)
{
	u32 kept = 0;
	for(u32 idx = 0;
		idx < blueprint_manager->run_count;
		++idx)
	{
		if(!NameIsNone(blueprint_manager->runs[idx].blueprint))
		{
			if(kept != idx)
			{
				blueprint_manager->runs[kept] = blueprint_manager->runs[idx];
			}
			++kept;
		}
	}
	blueprint_manager->run_count = kept;
}

/** The runs of this blueprint that are of no actor. */
internal_f b32
BlueprintRunIsOfAsset(blueprint_run_t *run, name_t blueprint)
{
	return !run->b_of_actor && NameEquals(run->blueprint, blueprint);
}

global_f void
BlueprintManagerEnd(blueprint_manager_t *blueprint_manager, soft_asset_t blueprint)
{
	if(!blueprint_manager || NameIsNone(blueprint.path))
	{
		return;
	}

	// The ones that have not left their event yet do what they can now: there is no next frame for them.
	u32 count = blueprint_manager->run_count;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if(BlueprintRunIsOfAsset(run, blueprint.path) && (run->node == run->event_node) && !run->b_entered)
		{
			BlueprintManagerAdvanceRun(blueprint_manager, run, 0.0f);
		}
	}

	// All of them are over, the ones those began too.
	for(u32 idx = 0;
		idx < blueprint_manager->run_count;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if(BlueprintRunIsOfAsset(run, blueprint.path))
		{
			run->blueprint = NAME_NONE;
		}
	}
	BlueprintManagerRemoveOver(blueprint_manager);

	// Its properties: the next time they begin again.
	blueprint_memory_t *memory = BlueprintManagerFindMemory(blueprint_manager, blueprint.path, ACTOR_HANDLE_NONE);
	if(memory)
	{
		*memory = blueprint_manager->memories[--blueprint_manager->memory_count];
	}
}

global_f void
BlueprintManagerUpdate(blueprint_manager_t *blueprint_manager, f32 dt)
{
	if(!blueprint_manager)
	{
		return;
	}
	TRACE(BlueprintManagerUpdate);
	blueprint_manager->seconds += dt;
	BlueprintManagerBeginActors(blueprint_manager);

	// The ones there are now: one that starts meanwhile waits for the next frame, so an event that calls itself does not hang it.
	u32 count = blueprint_manager->run_count;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager->runs[idx];
		if(!BlueprintManagerAdvanceRun(blueprint_manager, run, dt))
		{
			run->blueprint = NAME_NONE;
		}
	}

	// What was kept for an actor goes with it.
	for(u32 idx = blueprint_manager->memory_count;
		idx > 0;
		--idx)
	{
		blueprint_memory_t *memory = &blueprint_manager->memories[idx - 1];
		if(!ActorHandleIsNone(memory->actor) && !ActorManagerActorIsAlive(SUBSYSTEM(blueprint_manager->shared_data, ActorManager), memory->actor))
		{
			*memory = blueprint_manager->memories[--blueprint_manager->memory_count];
		}
	}

	BlueprintManagerRemoveOver(blueprint_manager);
}
