/* date = December 20th 2026 */

/* The units of a battle: who fights, on which tile, how much health it has left, and what it did this turn. Read from the level's
 * actors when the battle begins (Unit + Health): the components keep the starting values, what changes during the fight is here.
 * The rules (moving, damage, who is where) do not call the engine: the tests use them as they are. */

#define BATTLE_UNITS_MAX 16
#define BATTLE_NO_UNIT   BATTLE_NO_OCCUPANT

struct battle_unit_t
{
	actor_handle_t actor;
	name_t name;       // its actor's, none = it has none
	u32 team;          // enum_unit_team
	battle_tile_t tile;
	f32 ground_y;      // its actor's height when the battle began: it walks at it
	s32 health;
	s32 max_health;
	u32 move_range;
	u32 attack_range;
	s32 attack_damage;
	u32 attack_push;           // tiles its attack pushes the one it hits
	f32 bar_height;            // where its health bar goes, 0 = the usual
	soft_asset_t summon_actor; // whom it calls (Summon): every so many turns, up to so many; summon_every 0 = nobody
	u32 summon_every;
	u32 summon_max;
	u32 turns_acted;           // of its own turns, this one too
	s32 damage_bonus;  // this turn: to its attack and its cards
	b32 b_stunned;     // it loses its next turn
	b32 b_lost_turn;   // a hero: this is the turn it loses, it can do nothing, nor play cards
	b32 b_alive;
	b32 b_leaving;     // fallen, and its actor goes when what its OnDied began is over (battle_actions.h)
	b32 b_moved;       // this turn
	b32 b_attacked;    // this turn: it is done
	u32 cards[UNIT_CARDS_MAX]; // enum_card: what it brings to the shared deck (heroes)
};

struct battle_units_t
{
	battle_unit_t units[BATTLE_UNITS_MAX];
	u32 count;
};

/** A unit onto the board at its tile (it has to be free). Its index, BATTLE_NO_UNIT if there is no room or the tile is not free. */
global_f u32
BattleUnitsAdd(battle_units_t *units, battle_board_t *board, battle_unit_t *unit);

/** The unit standing on a tile, BATTLE_NO_UNIT if nobody. */
global_f u32
BattleUnitsAt(battle_units_t *units, battle_board_t *board, battle_tile_t tile);

/** It goes to that tile (free): the board says so at once, its actor walks there after (battle_actions.h). */
global_f void
BattleUnitsMove(battle_units_t *units, battle_board_t *board, u32 unit, battle_tile_t tile);

/** The unit of an actor, alive or fallen; BATTLE_NO_UNIT if it does not fight. */
global_f u32
BattleUnitsOfActor(battle_units_t *units, actor_handle_t actor);

/** Gets health back, up to its most. Nothing if it fell. */
global_f void
BattleUnitsHeal(battle_units_t *units, u32 unit, s32 amount);

/** Takes damage (never below 0). True if it died: it leaves the board. */
global_f b32
BattleUnitsDamage(battle_units_t *units, battle_board_t *board, u32 unit, s32 damage);

/** Pushed so many tiles away from from (negative: pulled toward it, at most until level with it), along the grid's axis it is most away
 * on, until something is in the way. */
global_f void
BattleUnitsPush(battle_units_t *units, battle_board_t *board, u32 unit, battle_tile_t from, s32 tiles);

/** Alive units of a team. */
global_f u32
BattleUnitsAliveCount(battle_units_t *units, u32 team);

/** A unit of the other team, alive, within its attack range from that tile. */
global_f b32
BattleUnitsCanAttack(battle_units_t *units, u32 unit, battle_tile_t from, u32 target);

/** Nothing else it may do this turn: it attacked, or it moved and nobody is in its range. */
global_f b32
BattleUnitsIsDone(battle_units_t *units, u32 unit);

/** A hero's number for the player (1, 2...: in the order of the units), 0 if it is not a hero. */
global_f u32
BattleUnitsHeroNumber(battle_units_t *units, u32 unit);

/** A new turn of that team: its units may move and attack again. A hero that was stunned loses this one (an enemy: battle_ai.cpp). */
global_f void
BattleUnitsBeginTurn(battle_units_t *units, u32 team);

/** The actor (with Unit) into the fight, where it is standing, centred on its tile. Its index, BATTLE_NO_UNIT (logged) if it does not
 * fit. Calls the engine. */
global_f u32
BattleUnitsAddActor(battle_units_t *units, battle_board_t *board, engine_shared_data_t *shared_data, actor_handle_t handle);

/** The board and the units from the level's actors: the first one with BattleGrid, every Obstacle and every Unit (with its Health)
 * on the board. False (logged) if there is no board. Calls the engine. */
global_f b32
BattleUnitsReadLevel(battle_units_t *units, battle_board_t *board, engine_shared_data_t *shared_data, arena_t *arena);
