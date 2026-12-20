/* date = December 20th 2026 */

global_f void
BattleTurnsBegin(battle_turns_t *turns, battle_units_t *units)
{
	*turns = {};
	turns->phase = BattlePhase_PlayerTurn;
	turns->turn = 1;
	BattleUnitsBeginTurn(units, UnitTeam_Player);
	BattleTurnsCheckEnd(turns, units);
}

global_f b32
BattleTurnsIsOver(battle_turns_t *turns)
{
	return (turns->phase == BattlePhase_Victory) || (turns->phase == BattlePhase_Defeat);
}

global_f void
BattleTurnsEnd(battle_turns_t *turns, battle_units_t *units)
{
	if(BattleTurnsCheckEnd(turns, units))
	{
		return;
	}
	b32 b_player = (turns->phase == BattlePhase_PlayerTurn);
	turns->phase = b_player ? BattlePhase_EnemyTurn : BattlePhase_PlayerTurn;
	turns->seconds = 0.0f;
	++turns->turn;
	BattleUnitsBeginTurn(units, b_player ? UnitTeam_Enemy : UnitTeam_Player);
}

global_f b32
BattleTurnsCheckEnd(battle_turns_t *turns, battle_units_t *units)
{
	if(BattleTurnsIsOver(turns))
	{
		return true;
	}
	// Both gone at once: lost (the heroes are who has to stand).
	if(BattleUnitsAliveCount(units, UnitTeam_Player) == 0)
	{
		turns->phase = BattlePhase_Defeat;
		turns->seconds = 0.0f;
		return true;
	}
	if(BattleUnitsAliveCount(units, UnitTeam_Enemy) == 0)
	{
		turns->phase = BattlePhase_Victory;
		turns->seconds = 0.0f;
		return true;
	}
	return false;
}
