/* date = December 20th 2026 */

/* An order carried out over a few frames, one at a time: the unit walks tile by tile, or attacks or plays a card (its animation, then
 * the hit). The rules change when it starts (a move) or at the hit (an attack, a card): the board is always right, the actors catch
 * up. Calls the engine (transforms, animation, destroying the fallen). */

#define BATTLE_WALK_TILES_PER_SECOND 5.0f
#define BATTLE_ATTACK_HIT_SECONDS    0.3f // the attack lands
#define BATTLE_ATTACK_SECONDS        0.7f // ... and it is over

struct battle_action_t
{
	battle_order_t order;
	b32 b_running;
	f32 seconds;
	battle_tile_t from; // move: where it walks from
	b32 b_hit;          // attack: it landed
};

/** The unit looks at the nearest one of the other team alive (nobody left: as it was). */
global_f void
BattleActionFaceNearestFoe(battle_board_t *board, battle_units_t *units, u32 unit, engine_shared_data_t *shared_data);

/** An order begins (BattleOrder_None: nothing). */
global_f void
BattleActionStart(battle_action_t *action, battle_board_t *board, battle_units_t *units, battle_order_t *order,
                  engine_shared_data_t *shared_data);

/** A unit takes damage outside of an order (a blueprint): as in a hit, it is told and shows it, and if it falls, it leaves. */
global_f void
BattleActionDamageUnit(battle_board_t *board, battle_units_t *units, u32 unit, s32 damage, engine_shared_data_t *shared_data);

/** The actors of the fallen whose blueprint did something in its OnDied leave once it is over: each frame. b_all: now, all of them. */
global_f void
BattleActionRemoveLeaving(battle_units_t *units, engine_shared_data_t *shared_data, b32 b_all);

/** Its frame. True while it is still running. If its unit fell before its hit, it ends there. */
global_f b32
BattleActionUpdate(battle_action_t *action, battle_board_t *board, battle_units_t *units, engine_shared_data_t *shared_data, f32 dt);
