/* date = December 20th 2026 */

global_f u32
BattleUnitsAdd(battle_units_t *units, battle_board_t *board, battle_unit_t *unit)
{
	if((units->count >= BATTLE_UNITS_MAX) || !BattleBoardIsFree(board, unit->tile))
	{
		return BATTLE_NO_UNIT;
	}
	u32 index = units->count++;
	units->units[index] = *unit;
	units->units[index].b_alive = true;
	board->occupant[BattleBoardIndex(board, unit->tile)] = (u8)index;
	return index;
}

global_f u32
BattleUnitsAt(battle_units_t *units, battle_board_t *board, battle_tile_t tile)
{
	if(!BattleBoardInside(board, tile))
	{
		return BATTLE_NO_UNIT;
	}
	return board->occupant[BattleBoardIndex(board, tile)];
}

global_f void
BattleUnitsMove(battle_units_t *units, battle_board_t *board, u32 unit, battle_tile_t tile)
{
	battle_unit_t *it = &units->units[unit];
	board->occupant[BattleBoardIndex(board, it->tile)] = BATTLE_NO_OCCUPANT;
	board->occupant[BattleBoardIndex(board, tile)] = (u8)unit;
	it->tile = tile;
	it->b_moved = true;
}

global_f b32
BattleUnitsDamage(battle_units_t *units, battle_board_t *board, u32 unit, s32 damage)
{
	battle_unit_t *it = &units->units[unit];
	if(!it->b_alive)
	{
		return false;
	}
	it->health -= damage;
	if(it->health > 0)
	{
		return false;
	}
	it->health = 0;
	it->b_alive = false;
	board->occupant[BattleBoardIndex(board, it->tile)] = BATTLE_NO_OCCUPANT;
	return true;
}

global_f u32
BattleUnitsAliveCount(battle_units_t *units, u32 team)
{
	u32 count = 0;
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		if(units->units[idx].b_alive && (units->units[idx].team == team))
		{
			++count;
		}
	}
	return count;
}

global_f b32
BattleUnitsCanAttack(battle_units_t *units, u32 unit, battle_tile_t from, u32 target)
{
	if((unit >= units->count) || (target >= units->count))
	{
		return false;
	}
	battle_unit_t *it = &units->units[unit];
	battle_unit_t *other = &units->units[target];
	return other->b_alive && (other->team != it->team) && (BattleTileDistance(from, other->tile) <= it->attack_range);
}

global_f b32
BattleUnitsIsDone(battle_units_t *units, u32 unit)
{
	battle_unit_t *it = &units->units[unit];
	if(!it->b_alive || it->b_attacked)
	{
		return true;
	}
	if(!it->b_moved)
	{
		return false;
	}
	for(u32 target = 0;
		target < units->count;
		++target)
	{
		if(BattleUnitsCanAttack(units, unit, it->tile, target))
		{
			return false;
		}
	}
	return true;
}

global_f u32
BattleUnitsHeroNumber(battle_units_t *units, u32 unit)
{
	if((unit >= units->count) || (units->units[unit].team != UnitTeam_Player))
	{
		return 0;
	}
	u32 number = 1;
	for(u32 idx = 0;
		idx < unit;
		++idx)
	{
		if(units->units[idx].team == UnitTeam_Player)
		{
			++number;
		}
	}
	return number;
}

global_f void
BattleUnitsBeginTurn(battle_units_t *units, u32 team)
{
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		if(units->units[idx].team == team)
		{
			units->units[idx].b_moved = false;
			units->units[idx].b_attacked = false;
		}
	}
}

/////////////////////
//// From the level (calls the engine)

/* The tiles an obstacle covers: size_x x size_z around where its actor is (an even side leans to the positive one). */
internal_f void
BattleUnitsBlockObstacle(battle_board_t *board, vec3_t position, obstacle_component_t *obstacle)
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
BattleUnitsReadLevel(battle_units_t *units, battle_board_t *board, engine_shared_data_t *shared_data, arena_t *temp)
{
	*units = {};
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	u32 count = 0;
	actor_handle_t *actors = ActorManagerAliveActors(temp, actor_manager, &count);

	// The board first: the rest is placed on it.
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
	if(!b_board)
	{
		LOG(LogGame, Error, "The battle has no board: the level needs an actor with a BattleGrid component");
		return false;
	}

	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, actors[idx]);
		obstacle_component_t *obstacle = actor ? GAME_ACTOR_FIND_COMPONENT(actor, Obstacle) : 0;
		if(obstacle)
		{
			BattleUnitsBlockObstacle(board, actor->transform.position, obstacle);
		}
	}

	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, actors[idx]);
		unit_component_t *unit_component = actor ? GAME_ACTOR_FIND_COMPONENT(actor, Unit) : 0;
		if(!unit_component)
		{
			continue;
		}
		health_component_t *health = GAME_ACTOR_FIND_COMPONENT(actor, Health);
		battle_unit_t unit = {};
		unit.actor = actors[idx];
		unit.team = unit_component->team;
		unit.ground_y = actor->transform.position.y;
		unit.max_health = (health && (health->max_health > 0)) ? health->max_health : 1;
		unit.health = unit.max_health;
		unit.move_range = unit_component->move_range;
		unit.attack_range = unit_component->attack_range;
		unit.attack_damage = unit_component->attack_damage;
		for(u32 card = 0;
			card < ArrayCount(unit.cards);
			++card)
		{
			unit.cards[card] = unit_component->cards[card]; // the same size: UNIT_CARDS_MAX, data/game_sizes.config
		}
		if(!BattleBoardTileAt(board, actor->transform.position, &unit.tile) || (BattleUnitsAdd(units, board, &unit) == BATTLE_NO_UNIT))
		{
			LOG(LogGame, Warning, "A unit at (%d, %d) is off the board, on a taken tile, or one too many (%u at most): it does not fight",
			    unit.tile.x, unit.tile.z, BATTLE_UNITS_MAX);
			continue;
		}
		// Right on its tile's centre: where it walks from.
		transform_t transform = actor->transform;
		vec3_t centre = BattleBoardTileCentre(board, unit.tile);
		transform.position.x = centre.x;
		transform.position.z = centre.z;
		ActorManagerActorSetTransform(actor_manager, unit.actor, &transform);
	}
	LOG(LogGame, Log, "Battle on %u x %u tiles: %u heroes, %u enemies", board->width, board->depth,
	    BattleUnitsAliveCount(units, UnitTeam_Player), BattleUnitsAliveCount(units, UnitTeam_Enemy));
	return true;
}
