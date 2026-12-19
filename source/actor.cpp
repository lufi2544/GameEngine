
global_f void*
ActorFindComponent(actor_t *actor, u8 type)
{
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		if(actor->components[idx].type == type)
		{
			return actor->components[idx].component;
		}
	}
	return 0;
}

global_f void**
ActorFindComponents(arena_t *arena, actor_t *actor, u8 type, u32 *out_count)
{
	*out_count = 0;
	u32 count = 0;
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		count += (actor->components[idx].type == type) ? 1 : 0;
	}
	if(count == 0)
	{
		return 0;
	}

	// push_size asserts when the arena is full: checked first, it fails softly.
	u64 size = (u64)count * sizeof(void*);
	if(arena->used + size > arena->size)
	{
		LOG(LogActor, Error, "ActorFindComponents: no room in the arena for the %u components of actor %u", count, actor->id);
		return 0;
	}
	void **result = (void**)push_size(arena, size);
	u32 filled = 0;
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		if(actor->components[idx].type == type)
		{
			result[filled++] = actor->components[idx].component;
		}
	}
	*out_count = count;
	return result;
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

