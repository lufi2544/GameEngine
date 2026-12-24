/* date = December 20th 2026 */

/* action_manager.h. */

global_f b32
ActionManagerInit(action_manager_t *action_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	action_manager->shared_data = shared_data;
	action_manager->string_table = SUBSYSTEM(shared_data, StringTable);
	if(!action_manager->string_table)
	{
		LOG(LogInput, Error, "The action manager needs the string table: the game gets no actions");
		return false;
	}
	return true;
}

internal_f b32
ActionManagerNameIs(name_t name, char *text)
{
	return !NameIsNone(name) && text && cstr_compare(NameText(name), text);
}

global_f action_set_t*
ActionManagerFindSet(action_manager_t *action_manager, char *name)
{
	for(u32 idx = 0;
		action_manager && (idx < action_manager->set_count);
		++idx)
	{
		if(ActionManagerNameIs(action_manager->sets[idx].name, name))
		{
			return &action_manager->sets[idx];
		}
	}
	return 0;
}

global_f action_t*
ActionSetFindAction(action_set_t *set, u32 action)
{
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		if(set->actions[idx].action == action)
		{
			return &set->actions[idx];
		}
	}
	return 0;
}

global_f u32
ActionSetBindActions(action_set_t *set, event_manager_t *event_manager, action_callback_desc_t *callbacks, u32 count, void *context,
                     u32 owner)
{
	u32 bound = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		action_t *action = ActionSetFindAction(set, callbacks[idx].action);
		if(!action)
		{
			LOG(LogInput, Warning, "ActionSetBindActions: the set %s has no action %u", (set && !NameIsNone(set->name)) ? NameText(set->name) : "(none)",
			    callbacks[idx].action);
			continue;
		}
		bound += EventManagerBind(event_manager, action->on_action, callbacks[idx].callback, context, owner).value ? 1 : 0;
	}
	return bound;
}

/** The name the set's table gives this action; "action <n>" if it has none. */
internal_f char*
ActionManagerActionName(action_set_desc_t *desc, u32 action, char *buffer, u32 capacity)
{
	for(u32 idx = 0;
		desc->action_names && (idx < desc->action_name_count);
		++idx)
	{
		if((desc->action_names[idx].action == action) && desc->action_names[idx].name)
		{
			return desc->action_names[idx].name;
		}
	}
	text_format(buffer, capacity, "action %u", action);
	return buffer;
}

/** Its events gone, and the set empty. */
internal_f void
ActionManagerFreeSet(event_manager_t *event_manager, action_set_t *set)
{
	for(u32 idx = 0;
		idx < set->count;
		++idx)
	{
		EventManagerDestroyEvent(event_manager, set->actions[idx].on_action);
	}
	*set = {};
}

global_f action_set_t*
ActionManagerRegisterSet(action_manager_t *action_manager, event_manager_t *event_manager, action_set_desc_t *desc)
{
	if(!desc || !desc->name)
	{
		LOG(LogInput, Error, "ActionManagerRegisterSet: a set needs a name");
		return 0;
	}
	if(ActionManagerFindSet(action_manager, desc->name))
	{
		LOG(LogInput, Error, "There is already an action set called %s", desc->name);
		return 0;
	}
	if(action_manager->set_count >= ACTION_MANAGER_MAX_SETS)
	{
		LOG(LogInput, Error, "No room for the action set %s (ACTION_MANAGER_MAX_SETS is %u)", desc->name, ACTION_MANAGER_MAX_SETS);
		return 0;
	}
	action_set_t *set = &action_manager->sets[action_manager->set_count];
	*set = {};
	set->name = NameFromText(action_manager->string_table, desc->name);
	for(u32 idx = 0;
		(idx < ACTION_SET_MAX_ACTIONS) && desc->actions[idx].action;
		++idx)
	{
		action_desc_t *action_desc = &desc->actions[idx];
		action_t *action = &set->actions[set->count];
		*action = {};
		char unnamed[24];
		char *action_name = ActionManagerActionName(desc, action_desc->action, unnamed, sizeof(unnamed));
		action->action = action_desc->action;
		action->name = NameFromText(action_manager->string_table, action_name);
		action->type = action_desc->type;
		action->trigger = action_desc->trigger;
		for(u32 binding = 0;
			(binding < ACTION_MAX_BINDINGS) && (action_desc->bindings[binding].device != InputDevice_None);
			++binding)
		{
			action_binding_t *copy = &action->bindings[action->binding_count++];
			*copy = action_desc->bindings[binding];
			copy->scale = (copy->scale != 0.0f) ? copy->scale : 1.0f;
		}
		char event_name[EVENT_NAME_MAX];
		text_format(event_name, sizeof(event_name), "%s.%s", desc->name, action_name);
		action->on_action = EventManagerCreateEvent(event_manager, event_name, EventOwner_Engine);
		++set->count; // counted before the check: freeing it destroys the events made so far
		if(!action->on_action || NameIsNone(set->name) || NameIsNone(action->name))
		{
			LOG(LogInput, Error, "The action set %s could not be registered (no room for its events or names)", desc->name);
			ActionManagerFreeSet(event_manager, set);
			return 0;
		}
	}
	++action_manager->set_count;
	return set;
}

/////////////
/// The sets that are assets (input_asset.h)

/** What a binding of an asset says, with its device's code. */
internal_f action_binding_t
InputBindingRead(input_binding_t *binding)
{
	action_binding_t result = {};
	result.device = binding->device;
	result.scale = (binding->scale != 0.0f) ? binding->scale : 1.0f;
	switch(binding->device)
	{
		case InputDevice_Keyboard:
		{
			result.code = (u32)binding->key;
		} break;
		case InputDevice_Mouse:
		{
			result.code = (u32)binding->mouse;
		} break;
		default:
		{
			result = {};
		} break;
	}
	return result;
}

/** How an action's asset says it is read, and its bindings (the empty ones skipped), into those of an action. */
internal_f void
ActionReadAsset(action_t *action)
{
	action->type = action->asset->type;
	action->trigger = action->asset->trigger;
	action->binding_count = 0;
	bytes_set(action->bindings, 0, sizeof(action->bindings));
	for(u32 idx = 0;
		idx < ACTION_MAX_BINDINGS;
		++idx)
	{
		action_binding_t binding = InputBindingRead(&action->asset->bindings[idx]);
		if(binding.device != InputDevice_None)
		{
			action->bindings[action->binding_count++] = binding;
		}
	}
}

/** A file's name without its folder nor its extension: "../data/input/jump.asset" -> "jump". */
internal_f void
ActionManagerFileStem(char *path, char *out, u32 capacity)
{
	char *begin = path;
	for(char *at = path;
		*at;
		++at)
	{
		if((*at == '/') || (*at == '\\'))
		{
			begin = at + 1;
		}
	}
	u32 length = 0;
	while(begin[length] && (begin[length] != '.'))
	{
		++length;
	}
	text_format(out, capacity, "%.*s", (s32)length, begin);
}

/** The game's number for the action called like this, 0 if it has none. */
internal_f u32
ActionManagerFindActionNumber(action_name_desc_t *action_names, u32 action_name_count, char *name)
{
	for(u32 idx = 0;
		idx < action_name_count;
		++idx)
	{
		if(action_names[idx].name && cstr_compare(action_names[idx].name, name))
		{
			return action_names[idx].action;
		}
	}
	return 0;
}

global_f action_set_t*
ActionManagerRegisterSetAsset(action_manager_t *action_manager, event_manager_t *event_manager, char *path, action_name_desc_t *action_names,
                              u32 action_name_count)
{
	asset_manager_t *asset_manager = SUBSYSTEM(action_manager->shared_data, AssetManager);
	soft_asset_t soft = { NameFromText(action_manager->string_table, path) };
	action_set_asset_t *set_asset = asset_manager ? (action_set_asset_t*)AssetManagerGet(asset_manager, soft, AssetType_ActionSet) : 0;
	if(!set_asset)
	{
		LOG(LogInput, Error, "The action set %s could not be read: the game has no actions", path);
		return 0;
	}

	// Each of its actions by the game's number: how it is read comes after, from its asset.
	char set_name[EVENT_NAME_MAX];
	ActionManagerFileStem(path, set_name, sizeof(set_name));
	action_set_desc_t desc = {};
	desc.name = set_name;
	desc.action_names = action_names;
	desc.action_name_count = action_name_count;
	input_action_asset_t *assets[ACTION_SET_MAX_ACTIONS] = {};
	u32 count = 0;
	for(u32 idx = 0;
		idx < ACTION_SET_MAX_ACTIONS;
		++idx)
	{
		if(NameIsNone(set_asset->actions[idx].path))
		{
			continue;
		}
		char *action_path = NameText(set_asset->actions[idx].path);
		char action_name[EVENT_NAME_MAX];
		ActionManagerFileStem(action_path, action_name, sizeof(action_name));
		u32 number = ActionManagerFindActionNumber(action_names, action_name_count, action_name);
		b32 b_repeated = false;
		for(u32 other = 0;
			other < count;
			++other)
		{
			b_repeated = b_repeated || (desc.actions[other].action == number);
		}
		if(!number || b_repeated)
		{
			LOG(LogInput, Warning, "%s: the action %s is left out: %s", path, action_name,
			    b_repeated ? (char*)"it is there twice" : (char*)"the game has no action called like that");
			continue;
		}
		input_action_asset_t *asset = (input_action_asset_t*)AssetManagerGet(asset_manager, set_asset->actions[idx], AssetType_InputAction);
		if(asset) // if not, it says why
		{
			assets[count] = asset;
			desc.actions[count].action = number;
			++count;
		}
	}

	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, &desc);
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		set->actions[idx].asset = assets[idx];
		ActionReadAsset(&set->actions[idx]);
	}
	return set;
}

/** A device's event: the actions of the active set with that (device, code) take it. */
internal_f void
ActionManagerOnInput(void *context, void *payload)
{
	action_manager_t *action_manager = (action_manager_t*)context;
	input_event_t *input = (input_event_t*)payload;
	action_set_t *set = action_manager->active;
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		action_t *action = &set->actions[idx];
		for(u32 binding_idx = 0;
			binding_idx < action->binding_count;
			++binding_idx)
		{
			action_binding_t *binding = &action->bindings[binding_idx];
			if((binding->device != input->device) || (binding->code != input->code))
			{
				continue;
			}
			b32 b_down = (input->phase == InputPhase_Pressed) || (input->phase == InputPhase_Held);
			if(action->type == ActionType_Axis)
			{
				action->axis += (input->type == InputValue_Float) ? (input->f_value * binding->scale) :
					(b_down ? binding->scale : 0.0f);
				continue;
			}
			b32 b_match = ((action->trigger == ActionTrigger_Pressed) && (input->phase == InputPhase_Pressed)) ||
				((action->trigger == ActionTrigger_Released) && (input->phase == InputPhase_Released)) ||
				((action->trigger == ActionTrigger_Held) && b_down);
			if(b_match)
			{
				action->b_happened = true;
				action->b_down = (input->phase != InputPhase_Released);
			}
		}
	}
}

/** What the active set heard this frame starts again. */
internal_f void
ActionManagerResetFrame(action_set_t *set)
{
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		set->actions[idx].b_happened = false;
		set->actions[idx].b_down = false;
		set->actions[idx].axis = 0.0f;
	}
}

/** Listens to the devices that the bindings of the set use, and to no other. */
internal_f void
ActionManagerListenToDevices(action_manager_t *action_manager, event_manager_t *event_manager, input_manager_t *input_manager, action_set_t *set)
{
	for(u32 device = 0;
		device < InputDevice_Num;
		++device)
	{
		EventManagerUnbind(event_manager, action_manager->device_listeners[device]);
		action_manager->device_listeners[device] = EVENT_HANDLE_NONE;
	}
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		for(u32 binding = 0;
			binding < set->actions[idx].binding_count;
			++binding)
		{
			u32 device = set->actions[idx].bindings[binding].device;
			if((device < InputDevice_Num) && !action_manager->device_listeners[device].value)
			{
				// The action manager's own: the game's are taken away when it stops, not these.
				action_manager->device_listeners[device] = EventManagerBind(event_manager, InputManagerDeviceEvent(input_manager, device),
				                                                     ActionManagerOnInput, action_manager, EventOwner_Engine);
			}
		}
	}
}

global_f void
ActionManagerActivateSet(action_manager_t *action_manager, event_manager_t *event_manager, input_manager_t *input_manager, action_set_t *set)
{
	action_manager->active = set;
	ActionManagerResetFrame(set);
	for(u32 idx = 0;
		set && (idx < set->count);
		++idx)
	{
		set->actions[idx].last_axis = 0.0f;
	}
	ActionManagerListenToDevices(action_manager, event_manager, input_manager, set);
}

/** The actions whose asset was edited while the game runs (the asset manager reads its file again in the same place): their new bindings. */
internal_f void
ActionManagerReadChangedAssets(action_manager_t *action_manager, event_manager_t *event_manager)
{
	b32 b_active_changed = false;
	for(u32 set_idx = 0;
		set_idx < action_manager->set_count;
		++set_idx)
	{
		action_set_t *set = &action_manager->sets[set_idx];
		for(u32 idx = 0;
			idx < set->count;
			++idx)
		{
			action_t *action = &set->actions[idx];
			if(!action->asset)
			{
				continue;
			}
			action_t before = *action;
			ActionReadAsset(action);
			b32 b_changed = !bytes_compare(&before, action, sizeof(before));
			b_active_changed = b_active_changed || (b_changed && (set == action_manager->active));
			if(b_changed)
			{
				LOG(LogInput, Log, "The action %s has other bindings", NameText(action->name));
			}
		}
	}

	// What it heard stays: an axis that was not 0 still says that it goes back to it.
	if(b_active_changed)
	{
		ActionManagerListenToDevices(action_manager, event_manager, SUBSYSTEM(action_manager->shared_data, InputManager), action_manager->active);
	}
}

global_f void
ActionManagerUpdate(action_manager_t *action_manager, event_manager_t *event_manager)
{
	action_set_t *set = action_manager ? action_manager->active : 0;
	if(!set)
	{
		return;
	}
	TRACE(ActionManagerUpdate);
	for(u32 idx = 0;
		idx < set->count;
		++idx)
	{
		// A listener may change the active set: this frame's values are read before.
		action_t *action = &set->actions[idx];
		action_value_t value = {};
		b32 b_broadcast = false;
		if(action->type == ActionType_Axis)
		{
			// Every frame it is not 0, and once when it goes back to 0 (whoever moves has to know it stopped).
			value.value = action->axis;
			value.b_pressed = (action->axis != 0.0f);
			b_broadcast = (action->axis != 0.0f) || (action->last_axis != 0.0f);
			action->last_axis = action->axis;
		}
		else if(action->b_happened)
		{
			value.b_pressed = action->b_down;
			value.value = action->b_down ? 1.0f : 0.0f;
			b_broadcast = true;
		}
		action->b_happened = false;
		action->b_down = false;
		action->axis = 0.0f;
		if(b_broadcast)
		{
			EventManagerBroadcast(event_manager, action->on_action, &value);
		}
	}
	ActionManagerReadChangedAssets(action_manager, event_manager); // the last: they count from the next frame
}

global_f void
ActionManagerClear(action_manager_t *action_manager, event_manager_t *event_manager)
{
	if(!action_manager)
	{
		return;
	}
	ActionManagerActivateSet(action_manager, event_manager, 0, 0);
	for(u32 idx = 0;
		idx < action_manager->set_count;
		++idx)
	{
		ActionManagerFreeSet(event_manager, &action_manager->sets[idx]);
	}
	action_manager->set_count = 0;
}
