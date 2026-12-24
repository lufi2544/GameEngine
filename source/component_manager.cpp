/* date = December 24th 2026 */

/* component_manager.h. */

global_f b32
ComponentManagerInit(component_manager_t *component_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	component_manager->shared_data = shared_data;
	return true;
}

global_f u32
ComponentManagerRegister(component_manager_t *component_manager, component_play_callbacks_t *callbacks, u32 count, game_memory_t *memory)
{
	if(!component_manager)
	{
		return 0;
	}
	component_manager->memory = memory;
	u32 registered = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u32 type = callbacks[idx].type;
		if((type == ComponentType_None) || (type >= COMPONENT_TYPES_MAX) || !ComponentFindType((u8)type))
		{
			LOG(LogGameModule, Error, "ComponentManagerRegister: there is no component type %u", type);
			continue;
		}
		component_manager->callbacks[type] = callbacks[idx];
		++registered;
	}
	component_manager->registered_count += registered;
	return registered;
}

/** Which of its actor's component slots it is in: it does not change while the component lives, its place in the list does. */
internal_f u32
ComponentManagerSlotOf(actor_t *actor, component_memory_t *component)
{
	return (u32)(((u8*)component->component - actor->component_slots) / MAX_COMPONENT_SIZE);
}

/** The component in that slot, 0 if there is none (now). */
internal_f component_memory_t*
ComponentManagerComponentInSlot(actor_t *actor, u32 slot)
{
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		if(ComponentManagerSlotOf(actor, &actor->components[idx]) == slot)
		{
			return &actor->components[idx];
		}
	}
	return 0;
}

/** Who has begun of this actor; none yet if the slot was another one's. */
internal_f component_manager_begun_t*
ComponentManagerBegunOf(component_manager_t *component_manager, actor_handle_t handle)
{
	component_manager_begun_t *begun = &component_manager->begun[handle.value & ACTOR_HANDLE_SLOT_MASK];
	if(begun->actor.value != handle.value)
	{
		begun->actor = handle;
		begun->components = 0;
	}
	return begun;
}

internal_f void
ComponentManagerCall(component_manager_t *component_manager, component_play_callback_t *callback, actor_t *actor, void *component, f32 dt)
{
	if(callback)
	{
		engine_context_t context = {};
		context.shared_data = component_manager->shared_data;
		context.memory = component_manager->memory;
		context.owner = actor;
		context.dt = dt;
		callback(&context, component);
	}
}

/** Begin of those that have not had it, or Update of those that have. Over a copy of who is alive, and each actor and component looked for
 * again before each call: any call may create or destroy others. */
internal_f void
ComponentManagerForEach(component_manager_t *component_manager, b32 b_begin, f32 dt)
{
	actor_manager_t *actor_manager = SUBSYSTEM(component_manager->shared_data, ActorManager);
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		for(u32 slot = 0;
			slot < MAX_COMPONENTS_PER_ACTOR;
			++slot)
		{
			actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
			if(!actor)
			{
				break;
			}
			component_memory_t *component = ComponentManagerComponentInSlot(actor, slot);
			component_play_callbacks_t *callbacks = component ? &component_manager->callbacks[component->type] : 0;
			if(!callbacks || (callbacks->type == ComponentType_None))
			{
				continue;
			}
			component_manager_begun_t *begun = ComponentManagerBegunOf(component_manager, alive[idx]);
			b32 b_begun = (begun->components & (1u << slot)) != 0;
			if(b_begin && !b_begun)
			{
				begun->components |= (1u << slot); // before the call: if it destroys its actor, it has its End
				ComponentManagerCall(component_manager, callbacks->begin, actor, component->component, 0.0f);
			}
			else if(!b_begin && b_begun)
			{
				ComponentManagerCall(component_manager, callbacks->update, actor, component->component, dt);
			}
		}
	}
}

global_f void
ComponentManagerBeginNew(component_manager_t *component_manager)
{
	if(component_manager && component_manager->registered_count)
	{
		ComponentManagerForEach(component_manager, true, 0.0f);
	}
}

global_f void
ComponentManagerUpdate(component_manager_t *component_manager, f32 dt)
{
	if(component_manager && component_manager->registered_count)
	{
		TRACE(ComponentManagerUpdate);
		ComponentManagerForEach(component_manager, true, 0.0f);
		ComponentManagerForEach(component_manager, false, dt);
	}
}

global_f void
ComponentManagerEndComponent(component_manager_t *component_manager, actor_t *actor, component_memory_t *component)
{
	// Nobody has begun while editing, nor in the world of a tool (its handles are of another kind).
	if(!component_manager || !component_manager->registered_count)
	{
		return;
	}
	actor_handle_t handle = ActorHandleOf(actor);
	component_manager_begun_t *begun = &component_manager->begun[handle.value & ACTOR_HANDLE_SLOT_MASK];
	u32 bit = 1u << ComponentManagerSlotOf(actor, component);
	if((begun->actor.value == handle.value) && (begun->components & bit))
	{
		begun->components &= ~bit; // before the call: only one End, whatever it does
		ComponentManagerCall(component_manager, component_manager->callbacks[component->type].end, actor, component->component, 0.0f);
	}
}

global_f void
ComponentManagerEndActor(component_manager_t *component_manager, actor_t *actor)
{
	if(!component_manager || !component_manager->registered_count)
	{
		return;
	}
	actor_handle_t handle = ActorHandleOf(actor);
	for(u32 slot = 0;
		slot < MAX_COMPONENTS_PER_ACTOR;
		++slot)
	{
		if(!ActorManagerFindActor(SUBSYSTEM(component_manager->shared_data, ActorManager), handle))
		{
			return; // an End destroyed it
		}
		component_memory_t *component = ComponentManagerComponentInSlot(actor, slot);
		if(component)
		{
			ComponentManagerEndComponent(component_manager, actor, component);
		}
	}
}

global_f void
ComponentManagerClear(component_manager_t *component_manager)
{
	if(!component_manager || !component_manager->registered_count)
	{
		return;
	}
	actor_manager_t *actor_manager = SUBSYSTEM(component_manager->shared_data, ActorManager);
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		if(actor)
		{
			ComponentManagerEndActor(component_manager, actor);
		}
	}
	component_manager->memory = 0;
	component_manager->registered_count = 0;
	bytes_set(component_manager->callbacks, 0, sizeof(component_manager->callbacks));
	bytes_set(component_manager->begun, 0, sizeof(component_manager->begun));
}
