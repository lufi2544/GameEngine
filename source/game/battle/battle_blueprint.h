/* date = December 25th 2026 */
#pragma once

/* What a fight lends its blueprints (blueprint_types.h). The health left, the turn and who is stunned are in the battle, not in the actors:
 * each function asks for the battle and finds the unit of its actor. They only work while the Battle mode is the one in use, and what they
 * change goes the same way as what a card does. */

/////////////////////////////
/// WHAT HAPPENS TO A UNIT

/* The turn of its side begins: which one, from 1. The first one too. */
MY_FUNCTION(Event, Class=Unit)
internal_f u32
OnTurnStart(engine_shared_data_t *shared_data, actor_t *actor, s32 turn);

/* Something took health from it in a battle, and it is still alive: how much, and who did it (nobody, if it was a blueprint). */
MY_FUNCTION(Event, Class=Unit, Implementation)
internal_f u32
OnHit(engine_shared_data_t *shared_data, actor_t *actor, s32 damage, actor_handle_t attacker);

/* It has no health left: who did it (nobody, if it was a blueprint). It does not fight any more, and leaves when this is over. */
MY_FUNCTION(Event, Class=Unit)
internal_f u32
OnDied(engine_shared_data_t *shared_data, actor_t *actor, actor_handle_t killer);

/////////////////////////////
/// WHAT IS DONE TO A UNIT

/* How a unit is, in the middle of a fight. */
MY_STRUCT()
struct unit_info_t
{
	MY_PROPERTY()
	s32 health;

	MY_PROPERTY()
	s32 max_health;

	MY_PROPERTY()
	s32 health_percent; // 100 = all of it

	MY_PROPERTY()
	bool b_enemy;

	MY_PROPERTY()
	bool b_stunned; // it loses its next turn, or it is losing this one
};

/* How a unit is in the fight: its health, whose side it is on, whether it is stunned. */
MY_FUNCTION()
internal_f unit_info_t
UnitInfo(battle_state_t *battle, actor_t *actor, unit_component_t *unit);

/* Gives health back to a unit, up to its most. */
MY_FUNCTION()
internal_f void
UnitHeal(battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount);

/* Takes health from a unit: it can fall. */
MY_FUNCTION()
internal_f void
UnitDamage(engine_shared_data_t *shared_data, battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount);

/* A unit loses its next turn. */
MY_FUNCTION()
internal_f void
UnitStun(battle_state_t *battle, actor_t *actor, unit_component_t *unit);

/* The turn of the fight, from 1: the player's and the enemies' are the same one. */
MY_FUNCTION()
internal_f s32
BattleTurn(battle_state_t *battle);
