/* date = December 24th 2026 */

/* blueprint.h. */

/////////////////////////////
/// THE COMPONENT

global_f void
BlueprintComponentInit(void *component)
{
	*(blueprint_component_t*)component = {};
}

global_f void
blueprint_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing: the BlueprintManager looks for the ones there are while the game plays.
}

global_f void
blueprint_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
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

global_f u32
BlueprintFunctionCount()
{
	return ArrayCount(k_blueprint_functions_reflected) + g_blueprint_functions_added.count;
}

global_f blueprint_function_desc_t*
BlueprintFunctionAt(u32 idx)
{
	u32 engine_count = ArrayCount(k_blueprint_functions_reflected);
	if(idx < engine_count)
	{
		return (blueprint_function_desc_t*)&k_blueprint_functions_reflected[idx]; // the table is const: the one cast for it
	}
	u32 added = idx - engine_count;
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

/** The parameter of this function with this name, 0 if it has none. */
internal_f member_definition*
BlueprintFindParameter(blueprint_function_desc_t *function, char *name)
{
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

global_f u32
BlueprintNodeOutputType(blueprint_node_t *node, name_t output)
{
	blueprint_function_desc_t *function = NameIsNone(node->function) ? 0 : BlueprintFunctionFind(NameText(node->function));
	if(!function)
	{
		return MetaType_none;
	}
	if(function->kind == BlueprintFunction_Event)
	{
		member_definition *member = NameIsNone(output) ? 0 : BlueprintFindParameter(function, NameText(output));
		return member ? member->meta_type : (u32)MetaType_none;
	}
	return NameIsNone(output) ? function->result : (u32)MetaType_none; // only a value has a result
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
			text_format(error, SERIALIZER_ERROR_MAX, "%s has no parameter %s", function->name, NameText(value->name));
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
			text_format(problem, SERIALIZER_ERROR_MAX, "%s has no parameter %s", function->name, name);
			return true;
		}
		blueprint_node_t *source = BlueprintFindNode(blueprint, value->from);
		u32 type = source ? BlueprintNodeOutputType(source, value->output) : (u32)MetaType_none;
		if(type == MetaType_none)
		{
			text_format(problem, SERIALIZER_ERROR_MAX, (char*)(source ? "%s comes from box %u, that does not give it" : "%s comes from box %u, that is not there"),
			            name, value->from);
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

	// Its values.
	SCRATCH_ARENA(&g_memory.transient);
	type_definition *type = ReflectionFindType(function->parameters);
	void *parameters = type ? push_size_zeroed(temp_arena, type->size) : 0;
	if(!BlueprintNodeReadValues(string_table, node, function, parameters, problem))
	{
		return true;
	}
	if(BlueprintNodeWiresProblem(blueprint, node, function, problem))
	{
		return true;
	}

	// Its wires: only a question has two, and a value none.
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
			text_format(problem, SERIALIZER_ERROR_MAX, "%s gives a value: nothing goes on after it", name);
			return true;
		}
		if((output > 0) && (function->kind != BlueprintFunction_Question))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, "%s has only one way out, and two wires", name);
			return true;
		}
		blueprint_node_t *next = BlueprintFindNode(blueprint, node->next[output]);
		blueprint_function_desc_t *next_function = (next && !NameIsNone(next->function)) ? BlueprintFunctionFind(NameText(next->function)) : 0;
		if(!next || (next_function && (next_function->kind == BlueprintFunction_Event)))
		{
			text_format(problem, SERIALIZER_ERROR_MAX, (char*)(next ? "It goes on to an event, that nobody calls" : "It goes on to a box that is not there"));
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
		if(b_asked && !bytes_compare(wanted + member->offset, (u8*)parameters + member->offset, member_type->size))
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
		   BlueprintManagerIsRunning(blueprint_manager, path, actor, node->id) ||
		   !BlueprintNodeHearsEvent(blueprint_manager, path, node, event, parameters))
		{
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

global_f u32
BlueprintManagerSendEvent(blueprint_manager_t *blueprint_manager, blueprint_call_t *call, char *event, void *parameters)
{
	blueprint_function_desc_t *function = blueprint_manager ? BlueprintFunctionFind(event) : 0;
	if(!function)
	{
		return 0;
	}

	// To one blueprint...
	if(!NameIsNone(call->blueprint.path))
	{
		return BlueprintManagerStartRuns(blueprint_manager, call->blueprint.path, call->actor, false, function, parameters);
	}

	// ... or to the actor's.
	u32 started = 0;
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(blueprint_manager->shared_data, ActorManager), call->actor);
	for(u32 idx = 0;
		actor && (idx < actor->components_num);
		++idx)
	{
		blueprint_component_t *component = (blueprint_component_t*)actor->components[idx].component;
		if((actor->components[idx].type == ComponentType_Blueprint) && !NameIsNone(component->blueprint))
		{
			started += BlueprintManagerStartRuns(blueprint_manager, component->blueprint, call->actor, true, function, parameters);
		}
	}
	return started;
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
		if((*begun == alive[idx].value) || !ACTOR_FIND_COMPONENT(ActorManagerFindActor(actor_manager, alive[idx]), Blueprint))
		{
			continue;
		}
		*begun = alive[idx].value;
		blueprint_call_t call = {};
		call.shared_data = blueprint_manager->shared_data;
		call.actor = alive[idx];
		OnBegin(&call);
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

/** Calls the box's function with these parameters: its code, and its component if it is of one. result: where a value goes. False, with
 * error, if it cannot be. */
internal_f b32
BlueprintManagerCallFunction(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_node_t *node, blueprint_function_desc_t *function,
                             void *parameters, void *result, b32 *answer, char *error)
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

	// Who it is about, and its component.
	if(!NameIsNone(node->target))
	{
		call.actor = BlueprintFindActorByName(actor_manager, node->target);
		if(ActorHandleIsNone(call.actor))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "there is no actor called %s", NameText(node->target));
			return false;
		}
	}
	void *component = 0;
	if(function->component)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, call.actor);
		component = actor ? ActorFindComponent(actor, (u8)function->component) : 0;
		if(!component)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s is of %s, and the actor has none", function->name,
			            ComponentFindType((u8)function->component)->name);
			return false;
		}
	}
	*answer = bridge(&call, component, parameters, result);
	return true;
}

/** Fills the parameters of a box (parameters: its struct, 0 if it has none): its texts and, over them, what comes by its wires, from the event
 * or from the boxes that give a value, which are filled first the same way. values_left: how many more may be called for the box whose turn
 * it is, so wires that go round end. False, with error, if something is not right. */
internal_f b32
BlueprintManagerFillParameters(blueprint_manager_t *blueprint_manager, blueprint_run_t *run, blueprint_asset_t *blueprint, blueprint_node_t *node,
                               blueprint_function_desc_t *function, void *parameters, u32 *values_left, char *error)
{
	if(!BlueprintNodeReadValues(SUBSYSTEM(blueprint_manager->shared_data, StringTable), node, function, parameters, error))
	{
		return false;
	}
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
		if(!member || !source || (BlueprintNodeOutputType(source, value->output) != member->meta_type))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "%s does not come from box %u: it is not there, or gives something else", name, value->from);
			return false;
		}
		u8 *at = (u8*)parameters + member->offset;
		blueprint_function_desc_t *source_function = BlueprintFunctionFind(NameText(source->function));

		// Of the event it began with: what it said.
		if(source_function->kind == BlueprintFunction_Event)
		{
			if((source->id != run->event_node) || (run->event_type != source_function->parameters))
			{
				text_format(error, SERIALIZER_ERROR_MAX, "%s comes from %s (box %u), and it did not begin there", name, source_function->name, source->id);
				return false;
			}
			member_definition *said = BlueprintFindParameter(source_function, NameText(value->output));
			bytes_copy(at, (u8*)run->event_parameters + said->offset, ReflectionFindType(member->meta_type)->size);
			continue;
		}

		// Of a box that gives it: called now, with its own ones filled.
		if(*values_left == 0)
		{
			text_format(error, SERIALIZER_ERROR_MAX, "it needs more than %u values, or they go round (BLUEPRINT_VALUES_PER_BOX)", BLUEPRINT_VALUES_PER_BOX);
			return false;
		}
		--*values_left;
		SCRATCH_ARENA(&g_memory.transient);
		type_definition *type = ReflectionFindType(source_function->parameters);
		void *source_parameters = type ? push_size_zeroed(temp_arena, type->size) : 0;
		b32 answer = false;
		if(!BlueprintManagerFillParameters(blueprint_manager, run, blueprint, source, source_function, source_parameters, values_left, error) ||
		   !BlueprintManagerCallFunction(blueprint_manager, run, source, source_function, source_parameters, at, &answer, error))
		{
			return false;
		}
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
	if(!type)
	{
		run->parameters_type = MetaType_none;
		return BlueprintManagerCallFunction(blueprint_manager, run, node, function, 0, 0, answer, error);
	}
	void *parameters = push_size_zeroed(temp_arena, type->size);

	// A Wait that was entered already: what came by its wires then is still what it has (a random number is not another one each frame). Its
	// texts are read again: its file may have changed.
	if(run->b_entered && (run->parameters_type == function->parameters))
	{
		if(!BlueprintNodeReadValues(SUBSYSTEM(blueprint_manager->shared_data, StringTable), node, function, parameters, error))
		{
			return false;
		}
		for(u32 idx = 0;
			idx < type->member_count;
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
		if(!BlueprintManagerFillParameters(blueprint_manager, run, blueprint, node, function, parameters, &values_left, error))
		{
			return false;
		}
	}
	run->parameters_type = function->parameters;
	bytes_copy(run->parameters, parameters, type->size);
	return BlueprintManagerCallFunction(blueprint_manager, run, node, function, parameters, 0, answer, error);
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
		if(!value || (value->from == 0))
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
	++blueprint_manager->visit_count;

	char *answer = (char*)"";
	if(function->kind == BlueprintFunction_Question)
	{
		answer = (output == 0) ? (char*)" = Yes" : (char*)" = No";
	}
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
		box < BLUEPRINT_BOXES_PER_FRAME;
		++box)
	{
		if(run->node == 0)
		{
			return false; // nothing comes after the last one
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

		// Called, but for the one it began in: that one already happened.
		b32 result = true;
		if(node->id != run->event_node)
		{
			char error[SERIALIZER_ERROR_MAX];
			if(!BlueprintManagerCallNode(blueprint_manager, run, blueprint, node, function, &result, error))
			{
				LOG(LogBlueprint, Error, "%s, box %u: %s", NameText(run->blueprint), node->id, error);
				return false;
			}
			if((function->kind == BlueprintFunction_Wait) && !result)
			{
				run->b_entered = true;
				return true;
			}
		}

		// Done: the next one.
		u32 output = ((function->kind == BlueprintFunction_Question) && !result) ? 1 : 0;
		BlueprintManagerVisit(blueprint_manager, run, node, function, output);
		run->node = node->next[output];
		run->seconds = 0.0f;
		run->b_entered = false;
	}
	LOG(LogBlueprint, Error, "%s: %u boxes in a frame, it goes round without anything that waits: it ends there", NameText(run->blueprint),
	    BLUEPRINT_BOXES_PER_FRAME);
	return false;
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

	// The ones that are over go; the rest keep their order.
	u32 kept = 0;
	for(u32 idx = 0;
		idx < blueprint_manager->run_count;
		++idx)
	{
		if(!NameIsNone(blueprint_manager->runs[idx].blueprint))
		{
			blueprint_manager->runs[kept++] = blueprint_manager->runs[idx];
		}
	}
	blueprint_manager->run_count = kept;
}
