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

global_f u32
BattleUnitsOfActor(battle_units_t *units, actor_handle_t actor)
{
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		if(ActorHandleEqual(units->units[idx].actor, actor))
		{
			return idx;
		}
	}
	return BATTLE_NO_UNIT;
}

global_f void
BattleUnitsHeal(battle_units_t *units, u32 unit, s32 amount)
{
	battle_unit_t *it = &units->units[unit];
	if(!it->b_alive || (amount <= 0))
	{
		return;
	}
	s32 missing = it->max_health - it->health;
	it->health += (amount < missing) ? amount : missing;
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

global_f void
BattleUnitsPush(battle_units_t *units, battle_board_t *board, u32 unit, battle_tile_t from, s32 tiles)
{
	battle_unit_t *it = &units->units[unit];
	if(!it->b_alive)
	{
		return; // off the board already
	}
	battle_tile_t at = it->tile;
	s32 dx = at.x - from.x;
	s32 dz = at.z - from.z;
	s32 adx = (dx < 0) ? -dx : dx;
	s32 adz = (dz < 0) ? -dz : dz;
	b32 b_along_x = (adx >= adz);
	s32 away = b_along_x ? ((dx < 0) ? -1 : 1) : ((dz < 0) ? -1 : 1);

	// A pull goes the other way, and never past the one who pulls.
	b32 b_pull = (tiles < 0);
	s32 steps = b_pull ? -tiles : tiles;
	s32 gap = b_along_x ? adx : adz;
	steps = (b_pull && (steps > gap)) ? gap : steps;
	s32 direction = b_pull ? -away : away;

	battle_tile_t to = at;
	for(s32 idx = 0;
		idx < steps;
		++idx)
	{
		battle_tile_t next = to;
		next.x += b_along_x ? direction : 0;
		next.z += b_along_x ? 0 : direction;
		if(!BattleBoardIsFree(board, next))
		{
			break;
		}
		to = next;
	}
	if((to.x != at.x) || (to.z != at.z))
	{
		b32 b_moved = it->b_moved; // pushed is not walked: what it may still do stays
		BattleUnitsMove(units, board, unit, to);
		it->b_moved = b_moved;
	}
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
	return it->b_alive && other->b_alive && (other->team != it->team) && (BattleTileDistance(from, other->tile) <= it->attack_range);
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
		battle_unit_t *unit = &units->units[idx];
		if(unit->team == team)
		{
			unit->damage_bonus = 0;
			unit->b_moved = false;
			unit->b_attacked = false;

			// A stunned hero has done everything already. An enemy's is lost when it comes to it.
			unit->b_lost_turn = unit->b_stunned && (team == UnitTeam_Player);
			if(unit->b_lost_turn)
			{
				unit->b_stunned = false;
				unit->b_moved = true;
				unit->b_attacked = true;
			}
		}
	}
}

/////////////////////
//// From the level (calls the engine)

global_f u32
BattleUnitsAddActor(battle_units_t *units, battle_board_t *board, engine_shared_data_t *shared_data, actor_handle_t handle)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	unit_component_t *unit_component = actor ? GAME_ACTOR_FIND_COMPONENT(actor, Unit) : 0;
	if(!unit_component)
	{
		return BATTLE_NO_UNIT;
	}
	health_component_t *health = GAME_ACTOR_FIND_COMPONENT(actor, Health);
	summon_component_t *summon = GAME_ACTOR_FIND_COMPONENT(actor, Summon);
	battle_unit_t unit = {};
	unit.actor = handle;
	unit.name = actor->name;
	unit.team = unit_component->team;
	unit.ground_y = actor->transform.position.y;
	unit.max_health = (health && (health->max_health > 0)) ? health->max_health : 1;
	unit.health = unit.max_health;
	unit.move_range = unit_component->move_range;
	unit.attack_range = unit_component->attack_range;
	unit.attack_damage = unit_component->attack_damage;
	unit.attack_push = unit_component->attack_push;
	unit.bar_height = unit_component->bar_height;
	if(summon)
	{
		unit.summon_actor = summon->actor;
		unit.summon_every = summon->every_turns;
		unit.summon_max = summon->max;
	}
	for(u32 card = 0;
		card < ArrayCount(unit.cards);
		++card)
	{
		unit.cards[card] = unit_component->cards[card]; // the same size: UNIT_CARDS_MAX, data/game_sizes.config
	}
	u32 added = BATTLE_NO_UNIT;
	if(BattleBoardTileAt(board, actor->transform.position, &unit.tile))
	{
		added = BattleUnitsAdd(units, board, &unit);
	}
	if(added == BATTLE_NO_UNIT)
	{
		LOG(LogGame, Warning, "A unit at (%d, %d) is off the board, on a taken tile, or one too many (%u at most): it does not fight",
		    unit.tile.x, unit.tile.z, BATTLE_UNITS_MAX);
		return BATTLE_NO_UNIT;
	}
	// Right on its tile's centre: where it walks from.
	transform_t transform = actor->transform;
	vec3_t centre = BattleBoardTileCentre(board, unit.tile);
	transform.position.x = centre.x;
	transform.position.z = centre.z;
	ActorManagerActorSetTransform(actor_manager, handle, &transform);
	return added;
}

global_f b32
BattleUnitsReadLevel(battle_units_t *units, battle_board_t *board, engine_shared_data_t *shared_data, arena_t *arena)
{
	*units = {};
	// The board first: the units are placed on it.
	if(!BattleBoardReadLevel(board, shared_data, arena))
	{
		LOG(LogGame, Error, "The battle has no board: the level needs an actor with a BattleGrid component");
		return false;
	}
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *actors = ActorManagerAliveActors(temp_arena, SUBSYSTEM(shared_data, ActorManager), &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		BattleUnitsAddActor(units, board, shared_data, actors[idx]);
	}
	LOG(LogGame, Log, "Battle on %u x %u tiles: %u heroes, %u enemies", board->width, board->depth,
	    BattleUnitsAliveCount(units, UnitTeam_Player), BattleUnitsAliveCount(units, UnitTeam_Enemy));
	return true;
}
