/** With every id free: a stack, taken from the top, with the lowest ids on top, so they go 0, 1, 2... whatever max_actors
 * is. */
internal_f void
ActorManagerSortFreeIds(actor_manager_t *actor_manager)
{
	// A stack: the highest first, so the lowest is the next one taken.
	actor_manager->current_free_actors = 0;
	for(u32 idx = actor_manager->max_actors;
		idx > 0;
		--idx)
	{
		if(actor_manager->slots[idx - 1].flags == 0)
		{
			actor_manager->free_actors[actor_manager->current_free_actors++] = idx - 1;
		}
	}
}

/** Nobody of a level is alive: only the ones that stay from one to another. */
internal_f b32
ActorManagerOnlyPersistent(actor_manager_t *actor_manager)
{
	for(u32 idx = 0;
		idx < actor_manager->live_count;
		++idx)
	{
		if(!(actor_manager->slots[actor_manager->live_ids[idx]].flags & ActorFlag_Persistent))
		{
			return false;
		}
	}
	return true;
}

global_f u64
ActorManagerMemoryFor(u32 max_actors)
{
	u64 per_actor = sizeof(actor_t) + sizeof(actor_slot_t) + 4 * sizeof(u32) +
	                MAX_COMPONENTS_PER_ACTOR * (sizeof(component_memory_t) + MAX_COMPONENT_SIZE);
	return (u64)max_actors * per_actor + Kilobyte(4); // and what aligning each array may take
}

global_f b32
ActorManagerInit(actor_manager_t *actor_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	config_Engine_t *config = CONFIG(shared_data, Engine);
	u32 max_actors = config ? config->limits.max_actors : 0;
	if(max_actors == 0)
	{
		LOG(LogActor, Error, "The actor manager has no configuration (limits.max_actors)");
		return false;
	}
	return ActorManagerInitWorld(actor_manager, memory, shared_data, max_actors, HandleKind_Actor);
}

global_f b32
ActorManagerInitWorld(actor_manager_t *actor_manager, arena_t *memory, engine_shared_data_t *shared_data, u32 max_actors, u32 handle_kind)
{
	actor_manager->shared_data = shared_data;
	actor_manager->handle_kind = handle_kind;
	// push_size asserts when the arena is full: checked first, it fails softly.
	if(memory->used + ActorManagerMemoryFor(max_actors) > memory->size)
	{
		LOG(LogActor, Error, "The actor manager's sandbox has no room for %u actors (memory.actor_manager)", max_actors);
		return false;
	}
	arena_t *actors_memory = memory;
	actor_manager->max_actors = max_actors;
	actor_manager->actors = (actor_t*)push_size(actors_memory, sizeof(actor_t) * max_actors);
	actor_manager->slots = push_array(actors_memory, max_actors, actor_slot_t);
	actor_manager->free_actors = (u32*)push_size(actors_memory, sizeof(u32) * max_actors);
	actor_manager->live_ids = (u32*)push_size(actors_memory, sizeof(u32) * max_actors);
	actor_manager->quarantine_ids = (u32*)push_size(actors_memory, sizeof(u32) * max_actors);
	actor_manager->quarantine_frames = (u32*)push_size(actors_memory, sizeof(u32) * max_actors);
	actor_manager->components = (component_memory_t*)push_size(actors_memory,
	                                                     sizeof(component_memory_t) * MAX_COMPONENTS_PER_ACTOR * max_actors);
	actor_manager->components_memory = (u8*)push_size(actors_memory, (u64)max_actors * MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE);

	actor_manager->current_free_actors = actor_manager->max_actors;
	actor_manager->live_count = 0;
	actor_manager->quarantine_count = 0;
	for(u32 idx = 0;
		idx < actor_manager->max_actors;
		++idx)
	{
		actor_manager->actors[idx] = {};
		actor_manager->slots[idx] = {};
		actor_manager->slots[idx].actor = &actor_manager->actors[idx];
		actor_manager->slots[idx].version = 1;
	}
	ActorManagerSortFreeIds(actor_manager);
	return true;
}

global_f actor_handle_t
ActorManagerCreateActor(actor_manager_t *actor_manager, transform_t *transform)
{
	if(!actor_manager)
	{
		LOG(LogActor, Warning, "ActorManagerCreateActor: no actor manager");
		return ACTOR_HANDLE_NONE;
	}
	if(actor_manager->current_free_actors == 0)
	{
		LOG(LogActor, Warning, "ActorManagerCreateActor: no free actor (%u alive, %u waiting to be reused)", actor_manager->live_count,
		             actor_manager->quarantine_count);
		return ACTOR_HANDLE_NONE;
	}

	// free_actors is a stack of unused ids: take the one on top.
	u32 actor_id = actor_manager->free_actors[--actor_manager->current_free_actors];
	actor_slot_t *slot = &actor_manager->slots[actor_id];
	slot->flags = ActorFlag_Alive;
	actor_t *actor = &actor_manager->actors[actor_id];
	*actor = {};
	actor->id = actor_id;
	actor->handle = ActorHandleMake(actor_manager->handle_kind, slot->version, actor_id);
	actor->transform = *transform;
	actor->components_num = 0;

	// The id's own block: the same memory every time this id is created. Every slot is free (*actor = {}): the id
	// itself waited ACTOR_REUSE_DELAY_FRAMES after being destroyed.
	actor->components = actor_manager->components + actor_id * MAX_COMPONENTS_PER_ACTOR;
	actor->component_slots = actor_manager->components_memory + actor_id * MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE;

	actor_manager->live_ids[actor_manager->live_count++] = actor_id;
	return actor->handle;
}

/** The slot the handle names now, 0 if none: another kind, out of range, or another version (its actor is gone). */
internal_f actor_slot_t*
ActorManagerSlotOf(actor_manager_t *actor_manager, actor_handle_t handle)
{
	u32 index = ActorHandleSlot(handle);
	if(!actor_manager || (ActorHandleKind(handle) != actor_manager->handle_kind) || (index >= actor_manager->max_actors))
	{
		return 0;
	}
	actor_slot_t *slot = &actor_manager->slots[index];
	if(slot->version != ActorHandleVersion(handle))
	{
		return 0;
	}
	return slot;
}

global_f actor_t*
ActorManagerFindActor(actor_manager_t *actor_manager, actor_handle_t handle)
{
	actor_slot_t *slot = ActorManagerSlotOf(actor_manager, handle);
	if(!slot || !(slot->flags & ActorFlag_Alive))
	{
		return 0;
	}
	return slot->actor;
}

global_f u32
ActorManagerActorFlags(actor_manager_t *actor_manager, actor_handle_t handle)
{
	actor_slot_t *slot = ActorManagerSlotOf(actor_manager, handle);
	return slot ? slot->flags : 0;
}

global_f b32
ActorManagerActorIsAlive(actor_manager_t *actor_manager, actor_handle_t handle)
{
	return (ActorManagerActorFlags(actor_manager, handle) & ActorFlag_Alive) != 0;
}

global_f u32
ActorManagerDestroySpawned(actor_manager_t *actor_manager)
{
	u32 count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		if(ActorManagerActorFlags(actor_manager, alive[idx]) & ActorFlag_Spawned)
		{
			ActorManagerDestroyActor(actor_manager, alive[idx]);
			++count;
		}
	}
	return count;
}

global_f b32
ActorManagerActorAddFlags(actor_manager_t *actor_manager, actor_handle_t handle, u32 flags)
{
	actor_slot_t *slot = ActorManagerSlotOf(actor_manager, handle);
	if(!slot || !(slot->flags & ActorFlag_Alive))
	{
		return false;
	}
	slot->flags |= flags;
	return true;
}

global_f void
ActorManagerDestroyActor(actor_manager_t *actor_manager, actor_handle_t handle)
{
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	if(!actor)
	{
		LOG(LogActor, Warning, "ActorManagerDestroyActor: the handle names no actor (0x%08x)", handle.value);
		return;
	}

	// The End of the game's components, while the actor is whole. One of them may have destroyed it already.
	ComponentManagerEndActor(SUBSYSTEM(actor_manager->shared_data, ComponentManager), actor);
	if(!ActorManagerFindActor(actor_manager, handle))
	{
		return;
	}

	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_memory_t *component = &actor->components[idx];
		component_type_desc_t *desc = ComponentFindType(component->type);
		if(desc && desc->on_destroy)
		{
			desc->on_destroy(actor_manager->shared_data, actor, component->component);
		}
	}
	// Its handles name nobody from now on, also while its id waits.
	actor_slot_t *slot = &actor_manager->slots[actor->id];
	slot->flags = ActorFlag_Quarantined;
	slot->version = (slot->version == ACTOR_HANDLE_VERSION_MAX) ? 1 : (slot->version + 1);

	// Out of the creation order, keeping the order of the rest (the level file is saved in it).
	for(u32 idx = 0;
		idx < actor_manager->live_count;
		++idx)
	{
		if(actor_manager->live_ids[idx] == actor->id)
		{
			for(u32 move = idx;
				move + 1 < actor_manager->live_count;
				++move)
			{
				actor_manager->live_ids[move] = actor_manager->live_ids[move + 1];
			}
			--actor_manager->live_count;
			break;
		}
	}

	actor_manager->quarantine_ids[actor_manager->quarantine_count] = actor->id;
	actor_manager->quarantine_frames[actor_manager->quarantine_count] = ACTOR_REUSE_DELAY_FRAMES;
	++actor_manager->quarantine_count;
}

global_f actor_handle_t
ActorManagerDuplicateActor(actor_manager_t *actor_manager, actor_handle_t source_handle)
{
	actor_t *source = ActorManagerFindActor(actor_manager, source_handle);
	if(!source)
	{
		return ACTOR_HANDLE_NONE;
	}

	actor_t *actor = ActorManagerFindActor(actor_manager, ActorManagerCreateActor(actor_manager, &source->transform));
	if(!actor)
	{
		return ACTOR_HANDLE_NONE;
	}
	actor->type = source->type;
	actor->name = source->name; // the same label: names are not identities (people rename the copy if they want)

	for(u32 idx = 0;
		idx < source->components_num;
		++idx)
	{
		component_memory_t *component = &source->components[idx];
		component_type_desc_t *type = ComponentFindType(component->type);
		if(!type || (type->meta_type == MetaType_none))
		{
			continue; // not a component of the table (nothing to copy it with)
		}

		u8 data[MAX_COMPONENT_SIZE];
		ComponentCopySaved(type, data, component->component);
		ActorManagerActorAddComponent(actor_manager, actor->handle, type->type, data);
	}
	return actor->handle;
}

global_f void
ActorManagerBeginFrame(actor_manager_t *actor_manager)
{
	for(u32 live = 0;
		live < actor_manager->live_count;
		++live)
	{
		ActorComponentSlotsBeginFrame(&actor_manager->actors[actor_manager->live_ids[live]]);
	}

	u32 idx = 0;
	while(idx < actor_manager->quarantine_count)
	{
		--actor_manager->quarantine_frames[idx];
		if(actor_manager->quarantine_frames[idx] == 0)
		{
			actor_manager->slots[actor_manager->quarantine_ids[idx]].flags = 0;
			actor_manager->free_actors[actor_manager->current_free_actors++] = actor_manager->quarantine_ids[idx];

			// The last entry takes its place: the order of the waiting ones does not matter.
			--actor_manager->quarantine_count;
			actor_manager->quarantine_ids[idx] = actor_manager->quarantine_ids[actor_manager->quarantine_count];
			actor_manager->quarantine_frames[idx] = actor_manager->quarantine_frames[actor_manager->quarantine_count];
		}
		else
		{
			++idx;
		}
	}

	// The world was emptied (another level is coming): its actors get their ids in order, as if it was the first one.
	if((actor_manager->quarantine_count == 0) && ActorManagerOnlyPersistent(actor_manager))
	{
		ActorManagerSortFreeIds(actor_manager);
	}
}

global_f u32
ActorManagerLiveCount(actor_manager_t *actor_manager)
{
	return actor_manager ? actor_manager->live_count : 0;
}

global_f u32
ActorManagerLiveIndex(actor_manager_t *actor_manager, actor_t *actor)
{
	for(u32 idx = 0;
		idx < actor_manager->live_count;
		++idx)
	{
		if(actor && (actor_manager->live_ids[idx] == actor->id) && ActorManagerActorIsAlive(actor_manager, actor->handle))
		{
			return idx;
		}
	}
	return actor_manager->live_count;
}

global_f void
ActorManagerMoveLive(actor_manager_t *actor_manager, actor_t *actor, u32 index)
{
	u32 from = ActorManagerLiveIndex(actor_manager, actor);
	if((from >= actor_manager->live_count) || (index >= actor_manager->live_count))
	{
		return;
	}
	while(from > index)
	{
		actor_manager->live_ids[from] = actor_manager->live_ids[from - 1];
		--from;
	}
	while(from < index)
	{
		actor_manager->live_ids[from] = actor_manager->live_ids[from + 1];
		++from;
	}
	actor_manager->live_ids[index] = actor->id;
}

global_f actor_handle_t*
ActorManagerAliveActors(arena_t *arena, actor_manager_t *actor_manager, u32 *out_count)
{
	*out_count = 0;
	u32 count = ActorManagerLiveCount(actor_manager);
	if(count == 0)
	{
		return 0;
	}
	// push_size asserts when the arena is full: checked first, it fails softly.
	u64 size = (u64)count * sizeof(actor_handle_t);
	if(arena->used + size > arena->size)
	{
		LOG(LogActor, Error, "ActorManagerAliveActors: no room in the arena for the %u live actors", count);
		return 0;
	}
	actor_handle_t *alive = (actor_handle_t*)push_size(arena, size);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		alive[idx] = actor_manager->actors[actor_manager->live_ids[idx]].handle;
	}
	*out_count = count;
	return alive;
}

global_f b32
ActorManagerActorSetTransform(actor_manager_t *actor_manager, actor_handle_t handle, transform_t *transform)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	if(!actor)
	{
		LOG(LogActor, Warning, "ActorManagerActorSetTransform: the handle names no actor (0x%08x)", handle.value);
		return false;
	}
	actor->transform = *transform;
	
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_memory_t *component = &actor->components[idx];
		component_type_desc_t *desc = ComponentFindType(component->type);
		if(desc && desc->on_transform)
		{
			desc->on_transform(actor_manager->shared_data, actor, component->component);
		}
	}
	return true;
}

global_f b32
ActorManagerActorAddComponent(actor_manager_t *actor_manager, actor_handle_t handle, u32 type, void *data)
{
	component_type_desc_t *desc = (type < 256) ? ComponentFindType((u8)type) : 0;
	if(!desc || (desc->type == ComponentType_None))
	{
		LOG(LogActor, Error, "ActorManagerActorAddComponent: there is no component type %u", type);
		return false;
	}
	u8 component[MAX_COMPONENT_SIZE];
	if(data)
	{
		bytes_copy(component, data, desc->size);
	}
	else
	{
		ComponentTypeInit(desc, component);
	}
	return ActorManagerActorAttachComponent(actor_manager, handle, component, desc->size, desc->type, desc->on_attached);
}

global_f b32
ActorManagerActorAttachComponent(actor_manager_t *actor_manager, actor_handle_t handle, void *to_add_component, u32 size, u8 type,
                                 component_attached_callback_t callback)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	if(!actor)
	{
		LOG(LogActor, Warning, "ActorManagerActorAttachComponent: the handle names no actor (0x%08x)", handle.value);
		return false;
	}
	if(size > MAX_COMPONENT_SIZE)
	{
		LOG(LogActor, Warning, "ActorManagerActorAttachComponent: component of %u bytes, MAX_COMPONENT_SIZE is %u", size, MAX_COMPONENT_SIZE);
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
		LOG(LogActor, Warning, "ActorManagerActorAttachComponent: actor %u has no free component slot (type %u not attached)", actor->id, type);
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
		callback(actor_manager->shared_data, actor, component);
	}
	return true;
}

global_f b32
ActorManagerActorRemoveComponent(actor_manager_t *actor_manager, actor_handle_t handle, u32 idx)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	if(!actor)
	{
		LOG(LogActor, Warning, "ActorManagerActorRemoveComponent: the handle names no actor (0x%08x)", handle.value);
		return false;
	}
	if(idx >= actor->components_num)
	{
		return false;
	}

	// Its End, if the game's code had begun it: it may take away the actor, or others of its components.
	void *data = actor->components[idx].component;
	ComponentManagerEndComponent(SUBSYSTEM(actor_manager->shared_data, ComponentManager), actor, &actor->components[idx]);
	if(!ActorManagerFindActor(actor_manager, handle))
	{
		return true;
	}
	idx = 0;
	while((idx < actor->components_num) && (actor->components[idx].component != data))
	{
		++idx;
	}
	if(idx == actor->components_num)
	{
		return true;
	}

	component_memory_t *component = &actor->components[idx];
	component_type_desc_t *desc = ComponentFindType(component->type);
	if(desc && desc->on_destroy)
	{
		desc->on_destroy(actor_manager->shared_data, actor, component->component);
	}

	b32 b_animation = (component->type == ComponentType_Animation);
	u32 slot = (u32)(((u8*)component->component - actor->component_slots) / MAX_COMPONENT_SIZE);
	actor->component_slot_state[slot] = ACTOR_REUSE_DELAY_FRAMES;

	for(u32 move = idx;
		move + 1 < actor->components_num;
		++move)
	{
		actor->components[move] = actor->components[move + 1];
	}
	--actor->components_num;

	// The sprite goes back to its own texture. Not in the animation's on_destroy: there it is still in the actor, and when
	// the whole actor is destroyed its sprite may be gone already, and would come back.
	if(b_animation)
	{
		SpritesRefresh(actor_manager->shared_data, actor);
	}
	return true;
}

global_f actor_handle_t
ActorManagerFindActorByName(actor_manager_t *actor_manager, name_t name)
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
