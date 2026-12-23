/* date = December 23rd 2026 */

/* The end of a battle in a level that says what comes after it (a BattleReward in any of its actors): a screen with what was won, and
 * when it is closed, the next level. Lost: the same level again, nothing changes. Calls the engine. */

#define BATTLE_RESULT_ASSET "../data/widgets/battle_result.asset"

/* The elements of battle_result.asset it uses. */
enum enum_battle_result_id
{
	BattleResultId_Title,
	BattleResultId_Line,    // the credits, or what to do
	BattleResultId_Text,    // what the card does
	BattleResultId_Continue,

	BattleResultId_Num
};

struct battle_result_t
{
	b32 b_reward;                    // the level has one
	battle_reward_component_t reward;
	widget_handle_t widget;          // none until the battle is over
	widget_handle_t card;            // the card won
	event_handle_t widget_event;
	b32 b_continue;                  // its button was clicked
	b32 b_done;                      // the next level has been asked for
};

/** Looks for the level's BattleReward. */
internal_f void
BattleResultBegin(battle_result_t *result, engine_shared_data_t *shared_data, arena_t *arena);

/** Every frame once the battle is over: its screen, and when it is closed (its button, or b_accept) what was won and the next level.
 * Nothing without a BattleReward. */
internal_f void
BattleResultUpdate(battle_result_t *result, engine_shared_data_t *shared_data, progress_t *progress, b32 b_victory, b32 b_accept);

internal_f void
BattleResultEnd(battle_result_t *result, engine_shared_data_t *shared_data);
