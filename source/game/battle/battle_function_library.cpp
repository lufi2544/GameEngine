/* date = December 25th 2026 */

/* battle_function_library.h. (OnHit_Implementation: battle_actions.cpp, with what a hit shows.) */

/* The unit of an actor, 0 (logged) if it does not fight: it has a Unit, but it is off the board. */
internal_f battle_unit_t*
BattleBlueprintUnit(battle_state_t *battle, actor_t *actor)
{
	u32 unit = BattleUnitsOfActor(&battle->units, actor->handle);
	if(unit == BATTLE_NO_UNIT)
	{
		LOG(LogGame, Warning, "A blueprint is about %s, that is not in the fight", NameIsNone(actor->name) ? (char*)"an actor" : NameText(actor->name));
		return 0;
	}
	return &battle->units.units[unit];
}

internal_f unit_info_t
UnitInfo(battle_state_t *battle, actor_t *actor, unit_component_t *unit)
{
	unit_info_t info = {};
	battle_unit_t *it = BattleBlueprintUnit(battle, actor);
	if(it)
	{
		info.health = it->health;
		info.max_health = it->max_health;
		info.health_percent = (s32)(((s64)it->health * 100) / it->max_health);
		info.b_enemy = (it->team == UnitTeam_Enemy);
		info.b_stunned = it->b_stunned || it->b_lost_turn;
	}
	return info;
}

internal_f unit_list_t
UnitsAll(battle_state_t *battle, bool b_enemies)
{
	unit_list_t list = {};
	u32 count = 0;
	for(u32 idx = 0;
		idx < battle->units.count;
		++idx)
	{
		battle_unit_t *unit = &battle->units.units[idx];
		if(unit->b_alive && ((unit->team == UnitTeam_Enemy) == b_enemies))
		{
			list.units[count++] = unit->actor;
		}
	}
	return list;
}

internal_f void
UnitHeal(battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount)
{
	battle_unit_t *it = BattleBlueprintUnit(battle, actor);
	if(it)
	{
		BattleUnitsHeal(&battle->units, (u32)(it - battle->units.units), amount);
	}
}

internal_f void
UnitDamage(engine_shared_data_t *shared_data, battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount)
{
	battle_unit_t *it = BattleBlueprintUnit(battle, actor);
	if(it)
	{
		BattleActionDamageUnit(&battle->board, &battle->units, (u32)(it - battle->units.units), amount, shared_data);
	}
}

internal_f void
UnitStun(battle_state_t *battle, actor_t *actor, unit_component_t *unit)
{
	battle_unit_t *it = BattleBlueprintUnit(battle, actor);
	if(it && it->b_alive)
	{
		it->b_stunned = true;
	}
}

internal_f s32
BattleTurn(battle_state_t *battle)
{
	return battle->b_ready ? (s32)BattleTurnsRound(&battle->turns) : 0;
}
