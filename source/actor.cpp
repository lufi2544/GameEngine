
global_f void
ActorSetTransform(actor_t *actor, transform_t *transform)
{
	actor->transform = *transform;
	
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_memory_t *component = &actor->components[idx];
		component_type_desc_t *desc = ComponentFindType(component->type);
		if(desc && desc->on_transform)
		{
			desc->on_transform(actor, component->component);
		}
	}
}

callback_f void
ActorOnProxySet(void* mesh)
{
	
}

global_f b32
ActorAttachComponent(actor_t *actor, void* to_add_component, u32 size, u8 type, component_attached_callback_t callback)
{
	if(size > MAX_COMPONENT_SIZE)
	{
		MAYORANA_LOG("ActorAttachComponent: component of %u bytes, MAX_COMPONENT_SIZE is %u", size, MAX_COMPONENT_SIZE);
		return false;
	}

	u32 slot = MAX_COMPONENTS_PER_ACTOR;
	for(u32 idx = 0;
		idx < MAX_COMPONENTS_PER_ACTOR;
		++idx)
	{
		if(actor->component_slot_state[idx] == ACTOR_COMPONENT_SLOT_FREE)
		{
			slot = idx;
			break;
		}
	}
	if((slot == MAX_COMPONENTS_PER_ACTOR) || (actor->components_num >= MAX_COMPONENTS_PER_ACTOR))
	{
		MAYORANA_LOG("ActorAttachComponent: actor %u has no free component slot (type %u not attached)", actor->id, type);
		return false;
	}

	actor->component_slot_state[slot] = ACTOR_COMPONENT_SLOT_USED;
	void *component = actor->component_slots + slot * MAX_COMPONENT_SIZE;
	bytes_set(component, 0, MAX_COMPONENT_SIZE);
	bytes_copy(component, to_add_component, size);

	component_memory_t *component_memory = actor->components + actor->components_num++;
	component_memory->component = component;
	component_memory->type = type;

	if(callback)
	{
		callback(actor, component);
	}
	return true;
}

global_f void
ActorRemoveComponent(actor_t *actor, u32 idx)
{
	if(idx >= actor->components_num)
	{
		return;
	}

	component_memory_t *component = &actor->components[idx];
	component_type_desc_t *desc = ComponentFindType(component->type);
	if(desc && desc->on_destroy)
	{
		desc->on_destroy(actor, component->component);
	}

	u32 slot = (u32)(((u8*)component->component - actor->component_slots) / MAX_COMPONENT_SIZE);
	actor->component_slot_state[slot] = ACTOR_REUSE_DELAY_FRAMES;

	for(u32 move = idx;
		move + 1 < actor->components_num;
		++move)
	{
		actor->components[move] = actor->components[move + 1];
	}
	--actor->components_num;
}

global_f void
ActorComponentSlotsBeginFrame(actor_t *actor)
{
	for(u32 idx = 0;
		idx < MAX_COMPONENTS_PER_ACTOR;
		++idx)
	{
		u8 state = actor->component_slot_state[idx];
		if((state != ACTOR_COMPONENT_SLOT_FREE) && (state != ACTOR_COMPONENT_SLOT_USED))
		{
			actor->component_slot_state[idx] = state - 1;
		}
	}
}

