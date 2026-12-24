/* date = December 21st 2026 */

internal_f dialog_trigger_component_t*
DialogTriggerNear(engine_shared_data_t *shared_data, arena_t *scratch_arena, vec3_t position, actor_handle_t except)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(scratch_arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	dialog_trigger_component_t *nearest = 0;
	f32 nearest_squared = 0.0f;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(alive[idx].value == except.value)
		{
			continue;
		}
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		dialog_trigger_component_t *trigger = actor ? GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger) : 0;
		if(!trigger)
		{
			continue;
		}
		f32 dx = actor->transform.position.x - position.x;
		f32 dz = actor->transform.position.z - position.z;
		f32 squared = dx * dx + dz * dz;
		if((squared <= trigger->radius * trigger->radius) && (!nearest || (squared < nearest_squared)))
		{
			nearest = trigger;
			nearest_squared = squared;
		}
	}
	return nearest;
}
