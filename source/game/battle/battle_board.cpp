/* date = December 20th 2026 */

global_f void
BattleBoardInit(battle_board_t *board, s32 origin_x, s32 origin_z, u32 width, u32 depth)
{
	board->origin_x = origin_x;
	board->origin_z = origin_z;
	board->width = (width < BATTLE_BOARD_MAX_SIDE) ? width : BATTLE_BOARD_MAX_SIDE;
	board->depth = (depth < BATTLE_BOARD_MAX_SIDE) ? depth : BATTLE_BOARD_MAX_SIDE;
	for(u32 idx = 0;
		idx < BATTLE_TILES_MAX;
		++idx)
	{
		board->blocked[idx] = false;
		board->occupant[idx] = BATTLE_NO_OCCUPANT;
	}
}

global_f b32
BattleBoardInside(battle_board_t *board, battle_tile_t tile)
{
	return (tile.x >= 0) && (tile.z >= 0) && ((u32)tile.x < board->width) && ((u32)tile.z < board->depth);
}

global_f u32
BattleBoardIndex(battle_board_t *board, battle_tile_t tile)
{
	return (u32)tile.z * BATTLE_BOARD_MAX_SIDE + (u32)tile.x;
}

global_f b32
BattleBoardTileAt(battle_board_t *board, vec3_t point, battle_tile_t *out_tile)
{
	battle_tile_t tile = {};
	tile.x = (s32)F32Floor(point.x - (f32)board->origin_x + 0.5f);
	tile.z = (s32)F32Floor(point.z - (f32)board->origin_z + 0.5f);
	*out_tile = tile;
	return BattleBoardInside(board, tile);
}

global_f vec3_t
BattleBoardTileCentre(battle_board_t *board, battle_tile_t tile)
{
	vec3_t centre = { (f32)(board->origin_x + tile.x), 0.0f, (f32)(board->origin_z + tile.z) };
	return centre;
}

global_f b32
BattleBoardIsFree(battle_board_t *board, battle_tile_t tile)
{
	if(!BattleBoardInside(board, tile))
	{
		return false;
	}
	u32 index = BattleBoardIndex(board, tile);
	return !board->blocked[index] && (board->occupant[index] == BATTLE_NO_OCCUPANT);
}

global_f u32
BattleTileDistance(battle_tile_t a, battle_tile_t b)
{
	s32 dx = a.x - b.x;
	s32 dz = a.z - b.z;
	return (u32)(((dx < 0) ? -dx : dx) + ((dz < 0) ? -dz : dz));
}

/* The four tiles next to one: right, left, up, down. */
static const battle_tile_t k_battle_neighbours[] =
{
	{  1,  0 },
	{ -1,  0 },
	{  0,  1 },
	{  0, -1 },
};

global_f void
BattleBoardReach(battle_board_t *board, battle_tile_t start, u32 max_steps, battle_reach_t *reach)
{
	reach->start = start;
	reach->max_steps = max_steps;
	for(u32 idx = 0;
		idx < BATTLE_TILES_MAX;
		++idx)
	{
		reach->steps[idx] = -1;
		reach->from[idx] = -1;
	}
	if(!BattleBoardInside(board, start))
	{
		return;
	}

	// Breadth first: a tile is reached by the fewest steps the first time it is seen.
	u16 queue[BATTLE_TILES_MAX];
	u32 head = 0;
	u32 tail = 0;
	u32 start_index = BattleBoardIndex(board, start);
	reach->steps[start_index] = 0;
	queue[tail++] = (u16)start_index;
	while(head < tail)
	{
		u32 index = queue[head++];
		battle_tile_t tile = { (s32)(index % BATTLE_BOARD_MAX_SIDE), (s32)(index / BATTLE_BOARD_MAX_SIDE) };
		s16 steps = reach->steps[index];
		if((u32)steps >= max_steps)
		{
			continue;
		}
		for(u32 neighbour = 0;
			neighbour < ArrayCount(k_battle_neighbours);
			++neighbour)
		{
			battle_tile_t next = { tile.x + k_battle_neighbours[neighbour].x, tile.z + k_battle_neighbours[neighbour].z };
			if(!BattleBoardIsFree(board, next))
			{
				continue;
			}
			u32 next_index = BattleBoardIndex(board, next);
			if(reach->steps[next_index] >= 0)
			{
				continue;
			}
			reach->steps[next_index] = (s16)(steps + 1);
			reach->from[next_index] = (s16)index;
			queue[tail++] = (u16)next_index;
		}
	}
}

global_f b32
BattleReachHas(battle_board_t *board, battle_reach_t *reach, battle_tile_t tile)
{
	if(!BattleBoardInside(board, tile))
	{
		return false;
	}
	return reach->steps[BattleBoardIndex(board, tile)] > 0;
}

global_f u32
BattleReachPath(battle_board_t *board, battle_reach_t *reach, battle_tile_t target, battle_tile_t *out_path)
{
	if(!BattleReachHas(board, reach, target))
	{
		return 0;
	}
	// Backwards from the target, then the other way round.
	u32 count = (u32)reach->steps[BattleBoardIndex(board, target)];
	if(count > BATTLE_PATH_MAX)
	{
		return 0;
	}
	s32 index = (s32)BattleBoardIndex(board, target);
	for(u32 at = count;
		at > 0;
		--at)
	{
		out_path[at - 1].x = index % BATTLE_BOARD_MAX_SIDE;
		out_path[at - 1].z = index / BATTLE_BOARD_MAX_SIDE;
		index = reach->from[index];
	}
	return count;
}
