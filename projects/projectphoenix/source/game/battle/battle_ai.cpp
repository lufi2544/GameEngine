/* date = December 20th 2026 */

global_f u32
BattleAiPickTarget(battle_units_t *units, u32 unit)
{
	u32 best = BATTLE_NO_UNIT;
	for(u32 target = 0;
		target < units->count;
		++target)
	{
		if(!BattleUnitsCanAttack(units, unit, units->units[unit].tile, target))
		{
			continue;
		}
		if((best == BATTLE_NO_UNIT) || (units->units[target].health < units->units[best].health))
		{
			best = target;
		}
	}
	return best;
}

/* Tiles from a tile to the nearest hero alive of the other team. */
internal_f u32
BattleAiDistanceToFoe(battle_units_t *units, u32 unit, battle_tile_t tile)
{
	u32 best = 0xFFFFFFFF;
	for(u32 other = 0;
		other < units->count;
		++other)
	{
		battle_unit_t *it = &units->units[other];
		if(!it->b_alive || (it->team == units->units[unit].team))
		{
			continue;
		}
		u32 distance = BattleTileDistance(tile, it->tile);
		best = (distance < best) ? distance : best;
	}
	return best;
}

global_f battle_order_t
BattleAiPickMove(battle_board_t *board, battle_units_t *units, u32 unit)
{
	battle_order_t order = {};
	if(BattleAiPickTarget(units, unit) != BATTLE_NO_UNIT)
	{
		return order; // it hits from where it is
	}
	battle_unit_t *it = &units->units[unit];
	battle_reach_t reach;
	BattleBoardReach(board, it->tile, it->move_range, &reach);
	battle_tile_t best = it->tile;
	u32 best_distance = BattleAiDistanceToFoe(units, unit, it->tile);
	s32 best_steps = 0;
	for(u32 z = 0;
		z < board->depth;
		++z)
	{
		for(u32 x = 0;
			x < board->width;
			++x)
		{
			battle_tile_t tile = { (s32)x, (s32)z };
			if(!BattleReachHas(board, &reach, tile))
			{
				continue;
			}
			u32 distance = BattleAiDistanceToFoe(units, unit, tile);
			s32 steps = reach.steps[BattleBoardIndex(board, tile)];
			if((distance < best_distance) || ((distance == best_distance) && (steps < best_steps)))
			{
				best = tile;
				best_distance = distance;
				best_steps = steps;
			}
		}
	}
	if((best.x == it->tile.x) && (best.z == it->tile.z))
	{
		return order;
	}
	order.type = BattleOrder_Move;
	order.unit = unit;
	order.path_count = BattleReachPath(board, &reach, best, order.path);
	return order;
}

global_f b32
BattleAiSummon(battle_board_t *board, battle_units_t *units, u32 unit, engine_shared_data_t *shared_data)
{
	battle_unit_t *it = &units->units[unit];
	if((it->summon_every == 0) || (it->turns_acted % it->summon_every != 0) ||
	   (BattleUnitsAliveCount(units, it->team) > it->summon_max) || (units->count >= BATTLE_UNITS_MAX))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_battle_neighbours);
		++idx)
	{
		battle_tile_t tile = { it->tile.x + k_battle_neighbours[idx].x, it->tile.z + k_battle_neighbours[idx].z };
		if(!BattleBoardIsFree(board, tile))
		{
			continue;
		}
		transform_t transform = TransformIdentity();
		transform.position = BattleBoardTileCentre(board, tile);
		transform.position.y = 0.0f; // the asset has its own height
		actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
		actor_handle_t actor = ActorManagerSpawnActor(actor_manager, NameText(it->summon_actor.path), &transform);
		if(ActorHandleIsNone(actor))
		{
			return false; // the engine said why
		}
		u32 added = BattleUnitsAddActor(units, board, shared_data, actor);
		if(added == BATTLE_NO_UNIT)
		{
			ActorManagerDestroyActor(actor_manager, actor);
			return false;
		}
		BattleActionFaceNearestFoe(board, units, added, shared_data);
		units->units[added].b_stunned = true; // it arrives now, it acts from the next turn
		return true;
	}
	return false;
}

global_f void
BattleAiBegin(battle_ai_t *ai)
{
	*ai = {};
	ai->stage = BattleAiStage_Think;
}

/* Its attack, if it has whom to hit; else on to the next. */
internal_f void
BattleAiStartAttack(battle_ai_t *ai, battle_board_t *board, battle_units_t *units, battle_action_t *action, engine_shared_data_t *shared_data)
{
	u32 target = BattleAiPickTarget(units, ai->next);
	if(target == BATTLE_NO_UNIT)
	{
		++ai->next;
		ai->stage = BattleAiStage_Think;
		ai->seconds = 0.0f;
		return;
	}
	battle_order_t attack = {};
	attack.type = BattleOrder_Attack;
	attack.unit = ai->next;
	attack.target = target;
	attack.damage = units->units[ai->next].attack_damage + units->units[ai->next].damage_bonus;
	BattleActionStart(action, board, units, &attack, shared_data);
	ai->stage = BattleAiStage_Attacking;
}

global_f b32
BattleAiUpdate(battle_ai_t *ai, battle_board_t *board, battle_units_t *units, battle_action_t *action, engine_shared_data_t *shared_data, f32 dt)
{
	ai->seconds += dt;
	if(ai->stage == BattleAiStage_Think)
	{
		// The next enemy alive.
		while((ai->next < units->count) && (!units->units[ai->next].b_alive || (units->units[ai->next].team != UnitTeam_Enemy)))
		{
			++ai->next;
		}
		if(ai->next >= units->count)
		{
			return true;
		}
		if(ai->seconds < BATTLE_AI_THINK_SECONDS)
		{
			return false;
		}
		battle_unit_t *it = &units->units[ai->next];
		if(it->b_stunned)
		{
			it->b_stunned = false;
			++ai->next;
			ai->seconds = 0.0f;
			return false;
		}
		++it->turns_acted;
		BattleAiSummon(board, units, ai->next, shared_data);
		battle_order_t move = BattleAiPickMove(board, units, ai->next);
		if(move.type == BattleOrder_Move)
		{
			BattleActionStart(action, board, units, &move, shared_data);
			ai->stage = BattleAiStage_Moving;
			return false;
		}
		BattleAiStartAttack(ai, board, units, action, shared_data);
		return false;
	}
	if(action->b_running)
	{
		return false;
	}
	if(ai->stage == BattleAiStage_Moving)
	{
		BattleAiStartAttack(ai, board, units, action, shared_data);
		return false;
	}
	// Its attack is over.
	++ai->next;
	ai->stage = BattleAiStage_Think;
	ai->seconds = 0.0f;
	return false;
}
