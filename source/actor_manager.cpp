/** With every id free: a stack, taken from the top, with the lowest ids on top, so they go 0, 1, 2... whatever MAX_ACTORS
 * is. */
internal_f void
ActorManagerSortFreeIds(actor_manager_t *manager)
{
	for(u32 idx = 0;
		idx < manager->max_actors;
		++idx)
	{
		manager->free_actors[idx] = manager->max_actors - 1 - idx;
	}
}

global_f b32
ActorManagerInit(actor_manager_t *manager, arena_t *memory, engine_t *engine)
{
	arena_t *actors_memory = memory;
	manager->max_actors = MAX_ACTORS;
	manager->actors = (actor_t*)push_size(actors_memory, sizeof(actor_t) * MAX_ACTORS);
	manager->free_actors = (u32*)push_size(actors_memory, sizeof(u32) * MAX_ACTORS);
	manager->live_ids = (u32*)push_size(actors_memory, sizeof(u32) * MAX_ACTORS);
	manager->quarantine_ids = (u32*)push_size(actors_memory, sizeof(u32) * MAX_ACTORS);
	manager->quarantine_frames = (u32*)push_size(actors_memory, sizeof(u32) * MAX_ACTORS);
	manager->components = (component_memory_t*)push_size(actors_memory,
	                                                     sizeof(component_memory_t) * MAX_COMPONENTS_PER_ACTOR * MAX_ACTORS);
	manager->components_memory = (u8*)push_size(actors_memory, MAX_ACTORS * MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE);

	manager->current_free_actors = manager->max_actors;
	manager->live_count = 0;
	manager->quarantine_count = 0;
	for(u32 idx = 0;
		idx < manager->max_actors;
		++idx)
	{
		manager->actors[idx] = {};
	}
	ActorManagerSortFreeIds(manager);
	return true;
}

global_f actor_t*
ActorManagerCreateActor(actor_manager_t *manager, transform_t *transform)
{
	if(manager->current_free_actors == 0)
	{
		LOG(LogActor, Warning, "ActorManagerCreateActor: no free actor (%u alive, %u waiting to be reused)", manager->live_count,
		             manager->quarantine_count);
		return 0;
	}

	// free_actors is a stack of unused ids: take the one on top.
	u32 actor_id = manager->free_actors[--manager->current_free_actors];
	actor_t *actor = &manager->actors[actor_id];
	*actor = {};
	actor->id = actor_id;
	actor->b_alive = true;
	actor->transform = *transform;
	actor->components_num = 0;

	// The id's own block: the same memory every time this id is created. Every slot is free (*actor = {}): the id
	// itself waited ACTOR_REUSE_DELAY_FRAMES after being destroyed.
	actor->components = manager->components + actor_id * MAX_COMPONENTS_PER_ACTOR;
	actor->component_slots = manager->components_memory + actor_id * MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE;

	manager->live_ids[manager->live_count++] = actor_id;
	return actor;
}

global_f void
ActorManagerDestroyActor(actor_manager_t *manager, actor_t *actor)
{
	if(!actor || !actor->b_alive)
	{
		LOG(LogActor, Warning, "ActorManagerDestroyActor: the actor is not alive");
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
			desc->on_destroy(actor, component->component);
		}
	}
	actor->b_alive = false;

	// Out of the creation order, keeping the order of the rest (the level file is saved in it).
	for(u32 idx = 0;
		idx < manager->live_count;
		++idx)
	{
		if(manager->live_ids[idx] == actor->id)
		{
			for(u32 move = idx;
				move + 1 < manager->live_count;
				++move)
			{
				manager->live_ids[move] = manager->live_ids[move + 1];
			}
			--manager->live_count;
			break;
		}
	}

	manager->quarantine_ids[manager->quarantine_count] = actor->id;
	manager->quarantine_frames[manager->quarantine_count] = ACTOR_REUSE_DELAY_FRAMES;
	++manager->quarantine_count;
}

global_f actor_t*
ActorManagerDuplicateActor(actor_manager_t *manager, actor_t *source)
{
	if(!source || !source->b_alive)
	{
		return 0;
	}

	actor_t *actor = ActorManagerCreateActor(manager, &source->transform);
	if(!actor)
	{
		return 0;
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
		ActorAttachComponent(actor, data, type->size, type->type, type->on_attached);
	}
	return actor;
}

global_f void
ActorManagerBeginFrame(actor_manager_t *manager)
{
	for(u32 live = 0;
		live < manager->live_count;
		++live)
	{
		ActorComponentSlotsBeginFrame(&manager->actors[manager->live_ids[live]]);
	}

	u32 idx = 0;
	while(idx < manager->quarantine_count)
	{
		--manager->quarantine_frames[idx];
		if(manager->quarantine_frames[idx] == 0)
		{
			manager->free_actors[manager->current_free_actors++] = manager->quarantine_ids[idx];

			// The last entry takes its place: the order of the waiting ones does not matter.
			--manager->quarantine_count;
			manager->quarantine_ids[idx] = manager->quarantine_ids[manager->quarantine_count];
			manager->quarantine_frames[idx] = manager->quarantine_frames[manager->quarantine_count];
		}
		else
		{
			++idx;
		}
	}

	// The world was emptied (another level is coming): its actors get the same ids as if it was the first one.
	if((manager->current_free_actors == manager->max_actors) && (manager->live_count == 0))
	{
		ActorManagerSortFreeIds(manager);
	}
}

global_f u32
ActorManagerLiveCount(actor_manager_t *manager)
{
	return manager->live_count;
}

global_f u32
ActorManagerLiveIndex(actor_manager_t *manager, actor_t *actor)
{
	for(u32 idx = 0;
		idx < manager->live_count;
		++idx)
	{
		if(actor && (manager->live_ids[idx] == actor->id) && actor->b_alive)
		{
			return idx;
		}
	}
	return manager->live_count;
}

global_f void
ActorManagerMoveLive(actor_manager_t *manager, actor_t *actor, u32 index)
{
	u32 from = ActorManagerLiveIndex(manager, actor);
	if((from >= manager->live_count) || (index >= manager->live_count))
	{
		return;
	}
	while(from > index)
	{
		manager->live_ids[from] = manager->live_ids[from - 1];
		--from;
	}
	while(from < index)
	{
		manager->live_ids[from] = manager->live_ids[from + 1];
		++from;
	}
	manager->live_ids[index] = actor->id;
}

global_f actor_t*
ActorManagerLiveActor(actor_manager_t *manager, u32 idx)
{
	return &manager->actors[manager->live_ids[idx]];
}
