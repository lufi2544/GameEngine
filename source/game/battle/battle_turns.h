/* date = December 20th 2026 */

/* Whose turn it is: the player's side, then the enemies', until one side has nobody left. Only rules. */

enum enum_battle_phase
{
	BattlePhase_PlayerTurn,
	BattlePhase_EnemyTurn,
	BattlePhase_Victory, // no enemy left
	BattlePhase_Defeat,  // no hero left

	BattlePhase_Num
};

struct battle_turns_t
{
	u32 phase;    // enum_battle_phase
	u32 turn;     // 1 = the first player's turn; each side's turn counts
};

/** The first turn: the player's. */
global_f void
BattleTurnsBegin(battle_turns_t *turns, battle_units_t *units);

/** The other side's turn (its units may act again). Nothing once the battle is over. */
global_f void
BattleTurnsEnd(battle_turns_t *turns, battle_units_t *units);

/** Victory or defeat if a side has nobody left. True if the battle is over (now or before). */
global_f b32
BattleTurnsCheckEnd(battle_turns_t *turns, battle_units_t *units);

/** The turn's number for the player: his and the enemies' are the same one, from 1. */
global_f u32
BattleTurnsRound(battle_turns_t *turns);

global_f b32
BattleTurnsIsOver(battle_turns_t *turns);
