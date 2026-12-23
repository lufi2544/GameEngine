/* date = December 20th 2026 */

/* The enemies' turn: one after another, each walks toward the nearest hero and hits the weakest one in its range. Choosing (where to
 * go, whom to hit) is only rules; the turn itself starts actions (battle_actions.h) and waits for them, with a pause between, so the
 * player sees what happens. A stunned one loses its turn; one with Summon calls others before it acts. */

#define BATTLE_AI_THINK_SECONDS 0.35f

enum enum_battle_ai_stage
{
	BattleAiStage_Think,     // the next enemy, after a pause
	BattleAiStage_Moving,
	BattleAiStage_Attacking,
};

struct battle_ai_t
{
	u32 next;    // the unit it looks at now
	u32 stage;   // enum_battle_ai_stage
	f32 seconds; // in this stage
};

/** Whom that unit hits from where it stands: the hero in its range with the least health (the first one on a tie). BATTLE_NO_UNIT if none. */
global_f u32
BattleAiPickTarget(battle_units_t *units, u32 unit);

/** Where it walks: the tile it reaches nearest to a hero (fewest steps on a tie), as an order. BattleOrder_None if it stays: a hero is
 * already in its range, or nothing it reaches is nearer. */
global_f battle_order_t
BattleAiPickMove(battle_board_t *board, battle_units_t *units, u32 unit);

/** One who calls others (Summon) has a new one next to it, if it is its turn for it and there is room: it waits a turn before it acts.
 * True if it came. Calls the engine. */
global_f b32
BattleAiSummon(battle_board_t *board, battle_units_t *units, u32 unit, engine_shared_data_t *shared_data);

global_f void
BattleAiBegin(battle_ai_t *ai);

/** The enemies' turn, a frame of it. True when every enemy has acted. */
global_f b32
BattleAiUpdate(battle_ai_t *ai, battle_board_t *board, battle_units_t *units, battle_action_t *action, engine_shared_data_t *shared_data, f32 dt);
