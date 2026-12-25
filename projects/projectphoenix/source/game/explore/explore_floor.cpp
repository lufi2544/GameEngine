/* date = December 23rd 2026 */

internal_f void
ExploreFloorRead(explore_floor_t *floor, engine_shared_data_t *shared_data, arena_t *arena, actor_handle_t player)
{
	*floor = {};
	floor->b_board = BattleBoardReadLevel(&floor->board, shared_data, arena);

	// Everybody else: who can be talked to, and who fights.
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		(idx < count) && (floor->people_count < EXPLORE_PEOPLE_MAX);
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		if(!actor || (alive[idx].value == player.value))
		{
			continue;
		}
		if(GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger) || GAME_ACTOR_FIND_COMPONENT(actor, Unit))
		{
			floor->people[floor->people_count++] = actor->transform.position;
		}
	}
}

/* Its feet touch no wall, nor leave the board. */
internal_f b32
ExploreFloorIsClear(explore_floor_t *floor, vec3_t point)
{
	if(!floor->b_board)
	{
		return true;
	}
	for(u32 corner = 0;
		corner < 4;
		++corner)
	{
		vec3_t at = point;
		at.x += (corner & 1) ? EXPLORE_BODY_RADIUS : -EXPLORE_BODY_RADIUS;
		at.z += (corner & 2) ? EXPLORE_BODY_RADIUS : -EXPLORE_BODY_RADIUS;
		battle_tile_t tile = {};
		if(!BattleBoardTileAt(&floor->board, at, &tile) || floor->board.blocked[BattleBoardIndex(&floor->board, tile)])
		{
			return false;
		}
	}
	return true;
}

internal_f b32
ExploreFloorCanGo(explore_floor_t *floor, vec3_t from, vec3_t to)
{
	if(!ExploreFloorIsClear(floor, to) && ExploreFloorIsClear(floor, from))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < floor->people_count;
		++idx)
	{
		vec3_t person = floor->people[idx];
		f32 before_x = from.x - person.x;
		f32 before_z = from.z - person.z;
		f32 after_x = to.x - person.x;
		f32 after_z = to.z - person.z;
		f32 after = after_x * after_x + after_z * after_z;
		if((after < EXPLORE_PEOPLE_RADIUS * EXPLORE_PEOPLE_RADIUS) && (after < before_x * before_x + before_z * before_z))
		{
			return false; // too near, and nearer than it was
		}
	}
	return true;
}

internal_f vec3_t
ExploreFloorStep(explore_floor_t *floor, vec3_t from, f32 step_x, f32 step_z)
{
	vec3_t whole = { from.x + step_x, from.y, from.z + step_z };
	if(ExploreFloorCanGo(floor, from, whole))
	{
		return whole;
	}
	vec3_t along_x = { from.x + step_x, from.y, from.z };
	if((step_x != 0.0f) && ExploreFloorCanGo(floor, from, along_x))
	{
		return along_x;
	}
	vec3_t along_z = { from.x, from.y, from.z + step_z };
	if((step_z != 0.0f) && ExploreFloorCanGo(floor, from, along_z))
	{
		return along_z;
	}
	return from;
}
