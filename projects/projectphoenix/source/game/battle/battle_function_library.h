/* date = December 25th 2026 */
#pragma once

/* What a fight lends its blueprints (blueprint_types.h). The health left, the turn and who is stunned are in the battle, not in the actors:
 * each function asks for the battle and finds the unit of its actor. Whoever uses a box does not see the battle: the BlueprintManager puts it
 * (battle_state_t is MY_STRUCT(GameMode=Battle)). They only work while the Battle mode is the one in use, and what they
 * change goes the same way as what a card does. */

/////////////////////////////
/// WHAT HAPPENS TO THE BATTLE. In the blueprint of a GameMode whose rules are Battle

/* The fight begins: the units are on the board. Its first turn comes right after it. */
MY_FUNCTION(Event, GameMode=Battle, Title="When the battle starts")
internal_f u32
OnBattleStart(engine_shared_data_t *shared_data, battle_state_t *battle);

/* The player's turn begins, the heroes': which one, from 1. */
MY_FUNCTION(Event, GameMode=Battle, Title="When the player's turn starts")
internal_f u32
OnBattlePlayerTurn(engine_shared_data_t *shared_data, battle_state_t *battle, s32 turn);

/* The enemies' turn begins: which one, from 1. */
MY_FUNCTION(Event, GameMode=Battle, Title="When the enemies' turn starts")
internal_f u32
OnBattleEnemyTurn(engine_shared_data_t *shared_data, battle_state_t *battle, s32 turn);

/* The battle is won, victory: no enemy is left. If the level gives a reward, its screen comes after what is said here. */
MY_FUNCTION(Event, GameMode=Battle, Title="When the battle is won")
internal_f u32
OnBattleWon(engine_shared_data_t *shared_data, battle_state_t *battle);

/* The battle is lost, defeat: no hero is left. */
MY_FUNCTION(Event, GameMode=Battle, Title="When the battle is lost")
internal_f u32
OnBattleLost(engine_shared_data_t *shared_data, battle_state_t *battle);

/////////////////////////////
/// WHAT HAPPENS TO A UNIT

/* The turn of its side begins: which one, from 1. The first one too. */
MY_FUNCTION(Event, Component=Unit, Category=Battle, Title="When its turn starts")
internal_f u32
OnTurnStart(engine_shared_data_t *shared_data, actor_t *actor, s32 turn);

/* Something took health from it in a battle, and it is still alive: how much, and who did it (nobody, if it was a blueprint). */
MY_FUNCTION(Event, Component=Unit, Implementation, Category=Battle, Title="When it gets hit")
internal_f u32
OnHit(engine_shared_data_t *shared_data, actor_t *actor, s32 damage, actor_handle_t attacker); // OnHit_Implementation (its animation): battle_actions.cpp

/* It has no health left, it is killed: who did it (nobody, if it was a blueprint). It does not fight any more, and leaves when this is over. */
MY_FUNCTION(Event, Component=Unit, Category=Battle, Title="When it dies")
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

/* How a unit is in the fight: get its health, its life, whose side it is on, whether it is stunned. */
MY_FUNCTION(Category=Battle, Title="How the unit is")
internal_f unit_info_t
UnitInfo(battle_state_t *battle, actor_t *actor, unit_component_t *unit);

/* The units of one side of the fight. */
MY_STRUCT()
struct unit_list_t
{
	MY_PROPERTY()
	actor_handle_t units[BATTLE_UNITS_MAX];
};

/* The units of a side that are still alive: everyone, all the heroes or all the enemies, to go through them. */
MY_FUNCTION(Category=Battle, Title="The units of a side")
internal_f unit_list_t
UnitsAll(battle_state_t *battle, bool b_enemies);

/* Gives health back to a unit: life, a cure, up to its most. */
MY_FUNCTION(Category=Battle, Title="Heal the unit", Required=(amount))
internal_f void
UnitHeal(battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount);

/* Takes health from a unit: damage, an attack. It can fall: be killed. */
MY_FUNCTION(Category=Battle, Title="Hurt the unit", Required=(amount))
internal_f void
UnitDamage(engine_shared_data_t *shared_data, battle_state_t *battle, actor_t *actor, unit_component_t *unit, s32 amount);

/* A unit loses its next turn. */
MY_FUNCTION(Category=Battle, Title="Stun the unit")
internal_f void
UnitStun(battle_state_t *battle, actor_t *actor, unit_component_t *unit);

/* The turn of the fight, from 1: get which one it is, the player's and the enemies' are the same one. */
MY_FUNCTION(Category=Battle, Title="The turn of the battle")
internal_f s32
BattleTurn(battle_state_t *battle);
