/* date = December 23rd 2026 */

/* The board as the level has it (BattleGrid, Obstacle): for a battle, and for walking around (explore/explore_floor.h). */

/* The tiles an obstacle covers: size_x x size_z around where its actor is (an even side leans to the positive one). */
internal_f void
BattleBoardBlockObstacle(battle_board_t *board, vec3_t position, obstacle_component_t *obstacle)
{
	u32 size_x = (obstacle->size_x > 0) ? obstacle->size_x : 1;
	u32 size_z = (obstacle->size_z > 0) ? obstacle->size_z : 1;
	battle_tile_t centre = {};
	BattleBoardTileAt(board, position, &centre);
	s32 first_x = centre.x - (s32)((size_x - 1) / 2);
	s32 first_z = centre.z - (s32)((size_z - 1) / 2);
	for(u32 z = 0;
		z < size_z;
		++z)
	{
		for(u32 x = 0;
			x < size_x;
			++x)
		{
			battle_tile_t tile = { first_x + (s32)x, first_z + (s32)z };
			if(BattleBoardInside(board, tile))
			{
				board->blocked[BattleBoardIndex(board, tile)] = true;
			}
		}
	}
}

global_f b32
BattleBoardReadLevel(battle_board_t *board, engine_shared_data_t *shared_data, arena_t *arena)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *actors = ActorManagerAliveActors(temp_arena, actor_manager, &count);

	// Where it is, first: the obstacles are placed on it.
	b32 b_board = false;
	for(u32 idx = 0;
		(idx < count) && !b_board;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, actors[idx]);
		battle_grid_component_t *grid = actor ? GAME_ACTOR_FIND_COMPONENT(actor, BattleGrid) : 0;
		if(grid)
		{
			vec3_t at = actor->transform.position;
			BattleBoardInit(board, (s32)F32Floor(at.x + 0.5f), (s32)F32Floor(at.z + 0.5f), grid->width, grid->depth);
			b_board = true;
		}
	}

	for(u32 idx = 0;
		b_board && (idx < count);
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, actors[idx]);
		obstacle_component_t *obstacle = actor ? GAME_ACTOR_FIND_COMPONENT(actor, Obstacle) : 0;
		if(obstacle)
		{
			BattleBoardBlockObstacle(board, actor->transform.position, obstacle);
		}
	}
	return b_board;
}
