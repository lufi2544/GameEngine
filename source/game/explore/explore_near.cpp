/* date = December 23rd 2026 */

/** The farther of the two; a radius nobody wrote (0) is the usual one. */
internal_f f32
ExploreFartherRadius(f32 radius, f32 other)
{
	other = (other > 0.0f) ? other : INTERACT_RADIUS_DEFAULT;
	return (radius > other) ? radius : other;
}

internal_f explore_near_t
ExploreFindNear(engine_shared_data_t *shared_data, arena_t *arena, vec3_t position, actor_handle_t except)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	explore_near_t nearest = {};
	nearest.actor = ACTOR_HANDLE_NONE;
	f32 nearest_squared = 0.0f;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		if(!actor || (alive[idx].value == except.value))
		{
			continue;
		}
		dialog_trigger_component_t *trigger = GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger);
		door_component_t *door = GAME_ACTOR_FIND_COMPONENT(actor, Door);
		interactable_component_t *interactable = GAME_ACTOR_FIND_COMPONENT(actor, Interactable);
		if(!trigger && !door && !interactable)
		{
			continue;
		}
		f32 radius = trigger ? ExploreFartherRadius(0.0f, trigger->radius) : 0.0f;
		radius = door ? ExploreFartherRadius(radius, door->radius) : radius;
		radius = interactable ? ExploreFartherRadius(radius, interactable->radius) : radius;
		f32 dx = actor->transform.position.x - position.x;
		f32 dz = actor->transform.position.z - position.z;
		f32 squared = dx * dx + dz * dz;
		if((squared <= radius * radius) && (ActorHandleIsNone(nearest.actor) || (squared < nearest_squared)))
		{
			nearest.actor = alive[idx];
			nearest.trigger = trigger;
			nearest.door = door;
			nearest.interactable = interactable;
			nearest_squared = squared;
		}
	}
	return nearest;
}

internal_f actor_handle_t
ExploreFindDoor(engine_shared_data_t *shared_data, arena_t *arena, u32 id)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		door_component_t *door = actor ? GAME_ACTOR_FIND_COMPONENT(actor, Door) : 0;
		if(door && (door->id == id))
		{
			return alive[idx];
		}
	}
	return ACTOR_HANDLE_NONE;
}
