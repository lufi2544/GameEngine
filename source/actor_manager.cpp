
global_f void
ActorManagerInit(actor_manager_t *manager)
{
	actor_manager_t result;
	
	arena_t* actors_memory = EngineRequestMemory(enum_memory_sandbox_actors);	
	manager->current_actors = 0;
	manager->max_actors = MAX_ACTORS;
	manager->actors = (actor_t*)push_size(actors_memory, sizeof(actor_t) * MAX_ACTORS);
	
	manager->free_actors = (u32*)push_size(actors_memory, sizeof(u32) * MAX_ACTORS);
	manager->current_free_actors = manager->max_actors;
	
	for(u32 idx = 0; 
		idx < manager->max_actors;
		++idx)
	{
		manager->free_actors[idx] = idx;
	}
	
	manager->current_components = 0;
	manager->max_components = MAX_COMPONENTS_PER_ACTOR * MAX_ACTORS;
	manager->components = (component_memory_t*)push_size(actors_memory, sizeof(component_memory_t) * MAX_COMPONENTS_PER_ACTOR * MAX_ACTORS);		
	manager->components_memory = push_arena(actors_memory, MAX_ACTORS * MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE);
}


global_f component_memory_t*
ActorManagerRequestComponentMemory(actor_manager_t *manager, u32 max)
{
	if(manager->current_components + max > manager->max_components)
	{
		printf("Not enough space for more components\n");
		assert(false);
	}

	// Each actor gets its own block of `max` slots, the next actor starts after it (not just one slot later,
	// or two actors would share slots).
	component_memory_t *result = manager->components + manager->current_components;
	manager->current_components += max;
	return result;
}

global_f actor_t*
ActorManagerCreateActor(actor_manager_t *manager, transform_t *transform, u32 components_max)
{
	if(manager->current_free_actors == 0)
	{
		return 0;
	}
	
	if(components_max > MAX_COMPONENTS_PER_ACTOR)
	{
		printf(" Requesting actor with more components than MAX_COMPONENTS_PER_ACTOR \n");
		assert(false);
	}
	
	// free_actors is a stack of unused ids: take the one on top. (Using the counter itself as the id gave
	// MAX_ACTORS for the first actor, one past the end of the array.)
	u32 actor_id = manager->free_actors[--manager->current_free_actors];
	actor_t *free_actor =  &manager->actors[actor_id];
	free_actor->id = actor_id;
	free_actor->components_num = 0;
	free_actor->components_max = components_max;
	free_actor->transform = *transform;
	
	free_actor->components = ActorManagerRequestComponentMemory(manager, components_max);
	
	arena_t *actors_memory = EngineRequestMemory(enum_memory_sandbox_actors);		
	free_actor->components_memory = push_arena(&manager->components_memory, MAX_COMPONENT_SIZE * components_max);
	
	return free_actor;
}

/* free_actors is a stack: CreateActor takes the id on top, so the ids already taken are the slots above
 * current_free_actors, the first created one at the very end. There is no destroy yet, so these are exactly the live
 * actors, in creation order. When actors can be destroyed this has to change (the stack gets ids back). */
global_f u32
ActorManagerLiveCount(actor_manager_t *manager)
{
	return manager->max_actors - manager->current_free_actors;
}

global_f actor_t*
ActorManagerLiveActor(actor_manager_t *manager, u32 idx)
{
	u32 actor_id = manager->free_actors[manager->max_actors - 1 - idx];
	return &manager->actors[actor_id];
}
