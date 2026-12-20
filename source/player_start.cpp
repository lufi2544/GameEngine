/* date = December 20th 2026 */

/* player_start.h. */

global_f void
PlayerStartComponentInit(void *component)
{
	player_start_component_t *player_start = (player_start_component_t*)component;
	*player_start = {};
}

global_f void
player_start_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing: it is read when the game starts.
}

global_f void
player_start_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

global_f actor_handle_t
ActorManagerSpawnAtPlayerStart(actor_manager_t *actors, string_table_t *strings)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actors, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actors, alive[idx]);
		player_start_component_t *player_start = ACTOR_FIND_COMPONENT(actor, PlayerStart);
		if(!player_start)
		{
			continue;
		}
		if(!player_start->actor_type)
		{
			LOG(LogActor, Warning, "The player start (actor %u) says no actor_type: nobody is born", actor->id);
			return ACTOR_HANDLE_NONE;
		}
		// Its place: position and rotation (the scale is the asset's).
		transform_t place = actor->transform;
		return ActorManagerSpawnActor(actors, strings, player_start->actor_type->to_cstr(), &place);
	}
	return ACTOR_HANDLE_NONE;
}
