/* date = December 20th 2026 */

internal_f void
BattleActionAnimate(engine_shared_data_t *shared_data, battle_unit_t *unit, u32 state)
{
	// One without an Animation says no: nothing to do.
	AnimationsManagerActorSetState(SUBSYSTEM(shared_data, AnimationsManager), SUBSYSTEM(shared_data, ActorManager), unit->actor, state);
}

/* Its actor at a world point of the ground (at its own height). */
internal_f void
BattleActionPlace(engine_shared_data_t *shared_data, battle_unit_t *unit, f32 x, f32 z)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	actor_t *actor = ActorManagerFindActor(actor_manager, unit->actor);
	if(!actor)
	{
		return;
	}
	transform_t transform = actor->transform;
	transform.position.x = x;
	transform.position.y = unit->ground_y;
	transform.position.z = z;
	ActorManagerActorSetTransform(actor_manager, unit->actor, &transform);
}

/* It looks at a tile (its own: as it was). */
internal_f void
BattleActionFaceTile(engine_shared_data_t *shared_data, battle_board_t *board, battle_unit_t *unit, battle_tile_t tile)
{
	if((tile.x != unit->tile.x) || (tile.z != unit->tile.z))
	{
		CharacterFacePoint(shared_data, unit->actor, BattleBoardTileCentre(board, tile));
	}
}

global_f void
BattleActionFaceNearestFoe(battle_board_t *board, battle_units_t *units, u32 unit, engine_shared_data_t *shared_data)
{
	battle_unit_t *it = &units->units[unit];
	u32 nearest = BATTLE_NO_UNIT;
	u32 nearest_distance = 0;
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		battle_unit_t *other = &units->units[idx];
		if(!other->b_alive || (other->team == it->team))
		{
			continue;
		}
		u32 distance = BattleTileDistance(it->tile, other->tile);
		if((nearest == BATTLE_NO_UNIT) || (distance < nearest_distance))
		{
			nearest = idx;
			nearest_distance = distance;
		}
	}
	if(nearest != BATTLE_NO_UNIT)
	{
		BattleActionFaceTile(shared_data, board, it, units->units[nearest].tile);
	}
}

global_f void
BattleActionStart(battle_action_t *action, battle_board_t *board, battle_units_t *units, battle_order_t *order,
                  engine_shared_data_t *shared_data)
{
	*action = {};
	if((order->type == BattleOrder_None) || (order->unit >= units->count))
	{
		return;
	}
	action->order = *order;
	action->b_running = true;
	battle_unit_t *unit = &units->units[order->unit];
	if(order->type == BattleOrder_Move)
	{
		if(order->path_count == 0)
		{
			action->b_running = false;
			return;
		}
		action->from = unit->tile;
		BattleUnitsMove(units, board, order->unit, order->path[order->path_count - 1]);
		BattleActionAnimate(shared_data, unit, CharacterState_Walk);
		return;
	}
	if(order->type == BattleOrder_Attack)
	{
		unit->b_attacked = true;
		BattleActionFaceTile(shared_data, board, unit, units->units[order->target].tile);
	}
	else
	{
		BattleActionFaceTile(shared_data, board, unit, order->tile); // where the card goes
	}
	BattleActionAnimate(shared_data, unit, CharacterState_Shoot);
}

internal_f b32
BattleActionWalk(battle_action_t *action, battle_board_t *board, battle_units_t *units, engine_shared_data_t *shared_data)
{
	battle_order_t *order = &action->order;
	battle_unit_t *unit = &units->units[order->unit];
	f32 progress = action->seconds * BATTLE_WALK_TILES_PER_SECOND;
	if(progress >= (f32)order->path_count)
	{
		vec3_t end = BattleBoardTileCentre(board, order->path[order->path_count - 1]);
		BattleActionPlace(shared_data, unit, end.x, end.z);
		BattleActionAnimate(shared_data, unit, CharacterState_Idle);
		BattleActionFaceNearestFoe(board, units, order->unit, shared_data);
		return false;
	}
	// Between the tile it left and the next one.
	u32 segment = (u32)progress;
	f32 t = progress - (f32)segment;
	battle_tile_t a = (segment == 0) ? action->from : order->path[segment - 1];
	battle_tile_t b = order->path[segment];
	vec3_t from = BattleBoardTileCentre(board, a);
	vec3_t to = BattleBoardTileCentre(board, b);
	CharacterFaceDirection(shared_data, unit->actor, { to.x - from.x, 0.0f, to.z - from.z });
	BattleActionPlace(shared_data, unit, from.x + (to.x - from.x) * t, from.z + (to.z - from.z) * t);
	return true;
}

/* The units that fell (a bit each) leave the level. */
internal_f void
BattleActionRemoveFallen(battle_units_t *units, engine_shared_data_t *shared_data, u32 fallen)
{
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		if(fallen & (1u << idx))
		{
			LOG(LogGame, Log, "A unit of team %u falls", units->units[idx].team);
			ActorManagerDestroyActor(SUBSYSTEM(shared_data, ActorManager), units->units[idx].actor);
		}
	}
}

/* What a hit did: the fallen go, every unit stands on its tile (a card may push), and who was hurt shows it. */
internal_f void
BattleActionHit(battle_action_t *action, battle_board_t *board, battle_units_t *units, engine_shared_data_t *shared_data)
{
	battle_order_t *order = &action->order;
	s32 health_before[BATTLE_UNITS_MAX];
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		health_before[idx] = units->units[idx].health;
	}
	u32 fallen = 0;
	if(order->type == BattleOrder_Card)
	{
		BattleCardApply(board, units, order->unit, order->card, order->tile, &fallen);
	}
	else if(BattleUnitsDamage(units, board, order->target, order->damage))
	{
		fallen = (1u << order->target);
	}
	else if(units->units[order->unit].attack_push > 0)
	{
		BattleUnitsPush(units, board, order->target, units->units[order->unit].tile, (s32)units->units[order->unit].attack_push);
	}
	BattleActionRemoveFallen(units, shared_data, fallen);
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		battle_unit_t *unit = &units->units[idx];
		if(unit->b_alive)
		{
			vec3_t centre = BattleBoardTileCentre(board, unit->tile);
			BattleActionPlace(shared_data, unit, centre.x, centre.z);
			if(unit->health < health_before[idx])
			{
				BattleActionAnimate(shared_data, unit, CharacterState_Hurt); // back to idle by itself
			}
		}
	}
}

internal_f b32
BattleActionAttack(battle_action_t *action, battle_board_t *board, battle_units_t *units, engine_shared_data_t *shared_data)
{
	battle_order_t *order = &action->order;
	if(!action->b_hit && (action->seconds >= BATTLE_ATTACK_HIT_SECONDS))
	{
		action->b_hit = true;
		BattleActionHit(action, board, units, shared_data);
	}
	if(action->seconds >= BATTLE_ATTACK_SECONDS)
	{
		BattleActionAnimate(shared_data, &units->units[order->unit], CharacterState_Idle);
		return false;
	}
	return true;
}

global_f b32
BattleActionUpdate(battle_action_t *action, battle_board_t *board, battle_units_t *units, engine_shared_data_t *shared_data, f32 dt)
{
	if(!action->b_running)
	{
		return false;
	}
	action->seconds += dt;
	if(action->order.type == BattleOrder_Move)
	{
		action->b_running = BattleActionWalk(action, board, units, shared_data);
	}
	else
	{
		action->b_running = BattleActionAttack(action, board, units, shared_data);
	}
	return action->b_running;
}
