/* The battle's rules (source/game/battle/): the board (where a unit walks and by which path), the units (moving, damage, who can hit
 * whom), the turns, a click of the player becoming an order, and what an enemy chooses. Compiled here as they are: the game does not
 * know about the tests. No engine, no GPU. The board is 8 x 6 tiles, tile (0, 0) at world (0, 0). */

#include "game/game_headers.h"
// The bodies of its events and what calls its blueprint functions: only that of its reflection, the rest is the engine's here.
#define REFLECTION_ONLY_FUNCTIONS
#include "game/generated/game_reflection_generated.h"
#undef REFLECTION_ONLY_FUNCTIONS
#include "game/game_code.cpp"

TEST_SUITE_BEGIN("battle");

struct tests_battle_t
{
	battle_board_t board;
	battle_units_t units;
	battle_hand_t hand; // empty unless a test deals one

	tests_battle_t()
	{
		BattleBoardInit(&board, 0, 0, 8, 6);
		units = {};
		hand = {};
	}

	u32 Hero(s32 x, s32 z, u32 card_0, u32 card_1 = Card_None, s32 health = 10)
	{
		u32 unit = Add(UnitTeam_Player, x, z, health);
		units.units[unit].cards[0] = card_0;
		units.units[unit].cards[1] = card_1;
		return unit;
	}

	u32 Add(u32 team, s32 x, s32 z, s32 health = 10, u32 move_range = 3, u32 attack_range = 1, s32 attack_damage = 3)
	{
		battle_unit_t unit = {};
		unit.team = team;
		unit.tile = { x, z };
		unit.health = health;
		unit.max_health = health;
		unit.move_range = move_range;
		unit.attack_range = attack_range;
		unit.attack_damage = attack_damage;
		return BattleUnitsAdd(&units, &board, &unit);
	}

	void Block(s32 x, s32 z)
	{
		board.blocked[BattleBoardIndex(&board, battle_tile_t{ x, z })] = true;
	}
};

static b32
TestsTileIs(battle_tile_t tile, s32 x, s32 z)
{
	return (tile.x == x) && (tile.z == z);
}

TEST_CASE_FIXTURE(tests_battle_t, "the board: a world point is on the nearest tile's centre, and off the board is said")
{
	BattleBoardInit(&board, -5, -4, 10, 8);
	battle_tile_t tile = {};
	CHECK(BattleBoardTileAt(&board, vec3_t{ -5.4f, 0.0f, -3.6f }, &tile));
	CHECK(TestsTileIs(tile, 0, 0));
	CHECK(BattleBoardTileAt(&board, vec3_t{ 4.4f, 0.0f, 3.4f }, &tile));
	CHECK(TestsTileIs(tile, 9, 7));
	CHECK_FALSE(BattleBoardTileAt(&board, vec3_t{ 4.6f, 0.0f, 0.0f }, &tile));
	CHECK_FALSE(BattleBoardTileAt(&board, vec3_t{ -5.6f, 0.0f, 0.0f }, &tile));
	vec3_t centre = BattleBoardTileCentre(&board, battle_tile_t{ 3, 2 });
	CHECK_VEC3(centre, -2.0f, 0.0f, -2.0f);
	CHECK_EQ(BattleTileDistance(battle_tile_t{ 1, 1 }, battle_tile_t{ 4, -1 }), 5u);

	BattleBoardInit(&board, 0, 0, 100, 3); // too wide: the most it can have
	CHECK_EQ(board.width, (u32)BATTLE_BOARD_MAX_SIDE);
}

TEST_CASE_FIXTURE(tests_battle_t, "reach: up to its steps over free tiles, around what blocks; the path goes tile by tile to the target")
{
	// A wall at x = 2 from z = 0 to 4: to the other side, around it by z = 5.
	for(s32 z = 0;
		z <= 4;
		++z)
	{
		Block(2, z);
	}
	battle_reach_t reach;
	BattleBoardReach(&board, battle_tile_t{ 1, 2 }, 3, &reach);
	CHECK(BattleReachHas(&board, &reach, battle_tile_t{ 1, 5 }));  // 3 steps
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 2, 5 })); // 4
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 3, 2 })); // behind the wall
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 2, 2 })); // the wall
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 1, 2 })); // where it is: not a walk

	BattleBoardReach(&board, battle_tile_t{ 1, 2 }, 10, &reach);
	battle_tile_t path[BATTLE_PATH_MAX];
	u32 count = BattleReachPath(&board, &reach, battle_tile_t{ 3, 2 }, path);
	REQUIRE_EQ(count, 8u); // up 3, across 2, down 3
	battle_tile_t at = { 1, 2 };
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		CHECK_EQ(BattleTileDistance(at, path[idx]), 1u); // one tile at a time
		CHECK(BattleBoardIsFree(&board, path[idx]));
		at = path[idx];
	}
	CHECK(TestsTileIs(at, 3, 2));
	CHECK_EQ(BattleReachPath(&board, &reach, battle_tile_t{ 2, 2 }, path), 0u);
}

TEST_CASE_FIXTURE(tests_battle_t, "units: one per tile, nobody walks through another, damage takes them off the board")
{
	u32 hero = Add(UnitTeam_Player, 0, 0);
	u32 enemy = Add(UnitTeam_Enemy, 1, 0, 5);
	REQUIRE(hero != BATTLE_NO_UNIT);
	REQUIRE(enemy != BATTLE_NO_UNIT);
	CHECK_EQ(Add(UnitTeam_Enemy, 1, 0), (u32)BATTLE_NO_UNIT); // taken
	Block(0, 1);
	CHECK_EQ(Add(UnitTeam_Enemy, 0, 1), (u32)BATTLE_NO_UNIT); // blocked
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 1, 0 }), enemy);

	battle_reach_t reach;
	BattleBoardReach(&board, battle_tile_t{ 0, 0 }, 3, &reach);
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 1, 0 }));
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 2, 0 })); // boxed in: the enemy and the block
	CHECK_FALSE(BattleReachHas(&board, &reach, battle_tile_t{ 0, 2 }));

	CHECK(BattleUnitsCanAttack(&units, hero, units.units[hero].tile, enemy));
	CHECK_FALSE(BattleUnitsCanAttack(&units, hero, battle_tile_t{ 3, 3 }, enemy)); // out of range from there
	CHECK_FALSE(BattleUnitsCanAttack(&units, hero, units.units[hero].tile, hero)); // its own team

	CHECK_FALSE(BattleUnitsDamage(&units, &board, enemy, 3));
	CHECK_EQ(units.units[enemy].health, 2);
	CHECK(BattleUnitsDamage(&units, &board, enemy, 3));
	CHECK_EQ(units.units[enemy].health, 0);
	CHECK_FALSE(units.units[enemy].b_alive);
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 1, 0 }), (u32)BATTLE_NO_UNIT);
	CHECK_FALSE(BattleUnitsCanAttack(&units, hero, units.units[hero].tile, enemy)); // the dead are not hit
	CHECK_FALSE(BattleUnitsDamage(&units, &board, enemy, 3)); // nor die twice

	BattleUnitsMove(&units, &board, hero, battle_tile_t{ 2, 0 });
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 2, 0 }), hero);
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 0, 0 }), (u32)BATTLE_NO_UNIT);
	CHECK(units.units[hero].b_moved);
}

TEST_CASE_FIXTURE(tests_battle_t, "turns: the player's first, then the enemy's, each side acts again in its own; one side gone ends it")
{
	u32 hero = Add(UnitTeam_Player, 0, 0);
	u32 enemy = Add(UnitTeam_Enemy, 5, 5, 3);
	battle_turns_t turns;
	BattleTurnsBegin(&turns, &units);
	CHECK_EQ(turns.phase, (u32)BattlePhase_PlayerTurn);
	CHECK_EQ(turns.turn, 1u);

	units.units[hero].b_moved = true;
	units.units[hero].b_attacked = true;
	CHECK(BattleUnitsIsDone(&units, hero));
	BattleTurnsEnd(&turns, &units);
	CHECK_EQ(turns.phase, (u32)BattlePhase_EnemyTurn);
	CHECK(units.units[hero].b_attacked); // the enemies' turn: the heroes' marks stay
	units.units[enemy].b_moved = true;
	BattleTurnsEnd(&turns, &units);
	CHECK_EQ(turns.phase, (u32)BattlePhase_PlayerTurn);
	CHECK_EQ(turns.turn, 3u);
	CHECK_FALSE(units.units[hero].b_attacked);
	CHECK_FALSE(units.units[hero].b_moved);
	CHECK(units.units[enemy].b_moved); // theirs, until their turn

	BattleUnitsDamage(&units, &board, enemy, 3);
	CHECK(BattleTurnsCheckEnd(&turns, &units));
	CHECK_EQ(turns.phase, (u32)BattlePhase_Victory);
	BattleTurnsEnd(&turns, &units);
	CHECK_EQ(turns.phase, (u32)BattlePhase_Victory); // over: nothing changes it
}

TEST_CASE_FIXTURE(tests_battle_t, "a stunned hero loses its next turn, cards too, and only that one; healing stops at the most; the fallen do nothing")
{
	u32 hero = Hero(1, 1, Card_Strike);
	u32 other = Hero(1, 3, Card_Strike);
	u32 enemy = Add(UnitTeam_Enemy, 2, 1);
	battle_turns_t turns;
	BattleTurnsBegin(&turns, &units);
	CHECK_EQ(BattleTurnsRound(&turns), 1u);
	units.units[hero].b_stunned = true;
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Strike, battle_tile_t{ 2, 1 })); // this turn, still
	BattleTurnsEnd(&turns, &units);
	CHECK_EQ(BattleTurnsRound(&turns), 1u);
	BattleTurnsEnd(&turns, &units);
	CHECK_EQ(BattleTurnsRound(&turns), 2u);
	CHECK(BattleUnitsIsDone(&units, hero));
	CHECK_FALSE(units.units[hero].b_stunned);
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Strike, battle_tile_t{ 2, 1 }));
	CHECK_FALSE(BattleUnitsIsDone(&units, other));

	// A card picked goes to the one that can play it.
	hand.cards[0] = Card_Strike;
	hand.count = 1;
	battle_selection_t selection = {};
	selection.unit = hero;
	BattleSelectionPickCard(&selection, &units, &hand, 0);
	CHECK_EQ(selection.unit, other);
	BattleTurnsEnd(&turns, &units);
	BattleTurnsEnd(&turns, &units);
	CHECK_FALSE(BattleUnitsIsDone(&units, hero));

	units.units[hero].health = 7;
	BattleUnitsHeal(&units, hero, 2);
	CHECK_EQ(units.units[hero].health, 9);
	BattleUnitsHeal(&units, hero, 0x7FFFFFFF);
	CHECK_EQ(units.units[hero].health, 10);
	BattleUnitsHeal(&units, hero, -3);
	CHECK_EQ(units.units[hero].health, 10);

	CHECK(BattleUnitsDamage(&units, &board, enemy, 100));
	BattleUnitsHeal(&units, enemy, 5);
	CHECK_EQ(units.units[enemy].health, 0);
	CHECK_FALSE(BattleUnitsCanAttack(&units, enemy, units.units[enemy].tile, hero));
	BattleUnitsPush(&units, &board, enemy, battle_tile_t{ 1, 1 }, 2);
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 4, 1 }), (u32)BATTLE_NO_UNIT); // it is not on the board again
}

TEST_CASE_FIXTURE(tests_battle_t, "no heroes left is a defeat")
{
	u32 hero = Add(UnitTeam_Player, 0, 0, 2);
	Add(UnitTeam_Enemy, 5, 5);
	battle_turns_t turns;
	BattleTurnsBegin(&turns, &units);
	BattleUnitsDamage(&units, &board, hero, 5);
	CHECK(BattleTurnsCheckEnd(&turns, &units));
	CHECK_EQ(turns.phase, (u32)BattlePhase_Defeat);
	CHECK(BattleTurnsIsOver(&turns));
}

TEST_CASE_FIXTURE(tests_battle_t, "a click: picks a hero, walks it to a tile it reaches, hits an enemy in range; anything else lets it go")
{
	u32 hero = Add(UnitTeam_Player, 1, 1, 10, 3, 2, 4);
	u32 other = Add(UnitTeam_Player, 6, 4);
	u32 near_enemy = Add(UnitTeam_Enemy, 3, 1);
	u32 far_enemy = Add(UnitTeam_Enemy, 7, 0);
	battle_selection_t selection;
	BattleSelectionClear(&selection);

	battle_order_t order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 4, 4 }); // nobody picked: nothing
	CHECK_EQ(order.type, (u32)BattleOrder_None);
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 1 });
	CHECK_EQ(order.type, (u32)BattleOrder_None);
	CHECK_EQ(selection.unit, hero);

	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 3, 1 }); // 2 tiles: in range
	CHECK_EQ(order.type, (u32)BattleOrder_Attack);
	CHECK_EQ(order.unit, hero);
	CHECK_EQ(order.target, near_enemy);
	CHECK_EQ(order.damage, 4);

	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 7, 0 }); // out of range, out of reach: let go
	CHECK_EQ(order.type, (u32)BattleOrder_None);
	CHECK_EQ(selection.unit, (u32)BATTLE_NO_UNIT);
	CHECK(far_enemy != BATTLE_NO_UNIT);

	BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 1 });
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 4 }); // 3 steps
	REQUIRE_EQ(order.type, (u32)BattleOrder_Move);
	REQUIRE_EQ(order.path_count, 3u);
	CHECK(TestsTileIs(order.path[2], 1, 4));

	// Moved: it walks no more this turn, but it may still hit.
	BattleUnitsMove(&units, &board, hero, battle_tile_t{ 1, 2 });
	BattleSelectionPick(&selection, &board, &units, hero);
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 3 });
	CHECK_EQ(order.type, (u32)BattleOrder_None);
	BattleSelectionPick(&selection, &board, &units, hero);
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 3, 1 }); // 3 tiles now: out of range 2
	CHECK_EQ(order.type, (u32)BattleOrder_None);

	// Another hero: picked instead.
	BattleSelectionPick(&selection, &board, &units, hero);
	BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 6, 4 });
	CHECK_EQ(selection.unit, other);

	// Attacked: it is done.
	units.units[other].b_attacked = true;
	units.units[other].tile = { 6, 4 };
	CHECK(BattleUnitsIsDone(&units, other));
}

TEST_CASE_FIXTURE(tests_battle_t, "cards: whom each one aims at and how far, the tiles it covers")
{
	u32 hero = Add(UnitTeam_Player, 2, 2);
	u32 ally = Add(UnitTeam_Player, 2, 4);
	u32 enemy = Add(UnitTeam_Enemy, 3, 2);
	Add(UnitTeam_Enemy, 7, 2);
	CHECK(BattleCardDesc(Card_None) == nullptr);
	CHECK(BattleCardDesc(Card_Num) == nullptr);
	REQUIRE(BattleCardDesc(Card_Grenade) != nullptr);
	CHECK(TestsText(BattleCardDesc(Card_Grenade)->name) == "Grenade");

	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Strike, battle_tile_t{ 3, 2 }));
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Strike, battle_tile_t{ 2, 3 })); // nobody there
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Strike, battle_tile_t{ 7, 2 })); // too far
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Snipe, battle_tile_t{ 7, 2 }));     // 5
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Snipe, battle_tile_t{ 2, 4 })); // an ally
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Patch, battle_tile_t{ 2, 4 }));
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Patch, battle_tile_t{ 2, 2 }));      // itself
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Patch, battle_tile_t{ 3, 2 })); // an enemy
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Grenade, battle_tile_t{ 4, 4 }));    // any tile in range
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Grenade, battle_tile_t{ 7, 2 }));
	CHECK(BattleCardCanTarget(&board, &units, hero, Card_Dash, battle_tile_t{ 2, 2 }));
	CHECK_FALSE(BattleCardCanTarget(&board, &units, hero, Card_Dash, battle_tile_t{ 2, 3 }));
	CHECK_FALSE(BattleCardCanTarget(&board, &units, enemy, Card_None, battle_tile_t{ 2, 2 }));
	CHECK(ally != BATTLE_NO_UNIT);

	battle_tile_t area[BATTLE_CARD_AREA_MAX];
	CHECK_EQ(BattleCardArea(&board, Card_Strike, battle_tile_t{ 3, 2 }, area), 1u);
	CHECK_EQ(BattleCardArea(&board, Card_Grenade, battle_tile_t{ 3, 2 }, area), 5u);
	CHECK_EQ(BattleCardArea(&board, Card_Grenade, battle_tile_t{ 0, 0 }, area), 3u); // a corner: what is on the board
}

TEST_CASE_FIXTURE(tests_battle_t, "cards do what their row says: damage to the enemies in the area, healing up to the most, pushes, walking again")
{
	u32 hero = Add(UnitTeam_Player, 2, 2, 10);
	u32 ally = Add(UnitTeam_Player, 4, 3, 10);
	u32 a = Add(UnitTeam_Enemy, 4, 2, 10);
	u32 b = Add(UnitTeam_Enemy, 5, 2, 2);
	u32 fallen = 0;

	// Grenade on (4, 2): a and b (and the ally next to it is not hurt).
	BattleCardApply(&board, &units, hero, Card_Grenade, battle_tile_t{ 4, 2 }, &fallen);
	CHECK_EQ(units.units[a].health, 7);
	CHECK_FALSE(units.units[b].b_alive);
	CHECK_EQ(fallen, 1u << b);
	CHECK_EQ(units.units[ally].health, 10);

	// Patch: up to its most.
	units.units[ally].health = 7;
	BattleCardApply(&board, &units, hero, Card_Patch, battle_tile_t{ 4, 3 }, &fallen);
	CHECK_EQ(units.units[ally].health, 10);
	CHECK_EQ(fallen, 0u);

	// Shove from next to it: 2 tiles away from the hero, along x.
	BattleUnitsMove(&units, &board, hero, battle_tile_t{ 3, 2 });
	BattleCardApply(&board, &units, hero, Card_Shove, battle_tile_t{ 4, 2 }, &fallen);
	CHECK_EQ(units.units[a].health, 5);
	CHECK(TestsTileIs(units.units[a].tile, 6, 2));
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 6, 2 }), a);
	CHECK_EQ(BattleUnitsAt(&units, &board, battle_tile_t{ 4, 2 }), (u32)BATTLE_NO_UNIT);
	// ... and a block stops it.
	BattleUnitsMove(&units, &board, hero, battle_tile_t{ 5, 2 });
	units.units[hero].b_moved = false;
	BattleCardApply(&board, &units, hero, Card_Shove, battle_tile_t{ 6, 2 }, &fallen);
	CHECK(TestsTileIs(units.units[a].tile, 7, 2)); // the board's edge after one

	// Dash: it may walk again; a card out of its rules does nothing.
	units.units[hero].b_moved = true;
	BattleCardApply(&board, &units, hero, Card_Dash, units.units[hero].tile, &fallen);
	CHECK_FALSE(units.units[hero].b_moved);
	s32 before = units.units[a].health;
	BattleCardApply(&board, &units, hero, Card_Snipe, battle_tile_t{ 0, 0 }, &fallen); // nobody there
	CHECK_EQ(units.units[a].health, before);
}

TEST_CASE_FIXTURE(tests_battle_t, "the hand: drawn in the same order for the same seed, 5 in the hand, 3 plays a turn; the played ones come back")
{
	u32 cards[] = { Card_Strike, Card_Snipe, Card_Grenade, Card_Patch, Card_Dash, Card_Shove, Card_Strike };
	BattleHandBegin(&hand, cards, ArrayCount(cards), 1234, 3);
	CHECK_EQ(hand.deck_count, 7u);
	BattleHandBeginTurn(&hand);
	REQUIRE_EQ(hand.count, (u32)BATTLE_HAND_MAX);
	CHECK_EQ(hand.deck_count, 2u);
	CHECK_EQ(hand.plays_left, 3u);

	static battle_hand_t again;
	BattleHandBegin(&again, cards, ArrayCount(cards), 1234, 3);
	BattleHandBeginTurn(&again);
	b32 b_same = true;
	for(u32 idx = 0;
		idx < BATTLE_HAND_MAX;
		++idx)
	{
		b_same = b_same && (again.cards[idx] == hand.cards[idx]);
	}
	CHECK(b_same);

	u32 played = hand.cards[1];
	u32 next = hand.cards[2];
	BattleHandPlay(&hand, 1);
	CHECK_EQ(hand.count, 4u);
	CHECK_EQ(hand.cards[1], next); // the rest close up
	CHECK_EQ(hand.discard_count, 1u);
	CHECK_EQ(hand.discard[0], played);
	BattleHandPlay(&hand, 0);
	BattleHandPlay(&hand, 0);
	CHECK_EQ(hand.plays_left, 0u);
	CHECK_FALSE(BattleHandCanPlay(&hand, 0)); // none left this turn

	// Next turn: plays back, the hand full again (the deck runs out: the played ones come back).
	BattleHandBeginTurn(&hand);
	CHECK_EQ(hand.count, (u32)BATTLE_HAND_MAX);
	CHECK_EQ(hand.plays_left, 3u);
}

TEST_CASE_FIXTURE(tests_battle_t, "what the heroes of a level bring: every card of theirs, none of the enemies'")
{
	Hero(0, 0, Card_Strike, Card_Snipe);
	Hero(0, 1, Card_Grenade);
	u32 enemy = Add(UnitTeam_Enemy, 5, 5);
	units.units[enemy].cards[0] = Card_Nova;
	u32 cards[BATTLE_DECK_MAX];
	REQUIRE_EQ(BattleHandUnitCards(&units, cards), 3u);
	CHECK_EQ(cards[0], (u32)Card_Strike);
	CHECK_EQ(cards[2], (u32)Card_Grenade);
}

TEST_CASE_FIXTURE(tests_battle_t, "Echo: nothing until a card is played; then that one again, without spending a play")
{
	u32 cards[] = { Card_Echo, Card_Echo, Card_Echo, Card_Echo };
	BattleHandBegin(&hand, cards, ArrayCount(cards), 5, 1);
	BattleHandBeginTurn(&hand);
	CHECK_EQ(BattleHandCardPlayed(&hand, 0), (u32)Card_None);
	CHECK_FALSE(BattleHandCanPlay(&hand, 0));

	hand.cards[0] = Card_Snipe;
	BattleHandPlay(&hand, 0);
	CHECK_EQ(hand.plays_left, 0u);
	CHECK_EQ(BattleHandCardPlayed(&hand, 0), (u32)Card_Snipe);
	CHECK(BattleHandCanPlay(&hand, 0)); // with no plays left
	BattleHandPlay(&hand, 0);
	CHECK_EQ(hand.last_card, (u32)Card_Snipe);

	BattleHandBeginTurn(&hand); // another turn: nothing to repeat
	CHECK_EQ(BattleHandCardPlayed(&hand, 0), (u32)Card_None);
}

TEST_CASE_FIXTURE(tests_battle_t, "the shop's cards: a pull that never passes the one who pulls, all around, a cross that heals, a lost turn, hitting harder")
{
	u32 fallen = 0;
	u32 hero = Hero(1, 1, Card_None);
	u32 friend_near = Hero(1, 2, Card_None);
	u32 far = Add(UnitTeam_Enemy, 5, 1, 20);

	BattleCardApply(&board, &units, hero, Card_Hook, battle_tile_t{ 5, 1 }, &fallen);
	CHECK(TestsTileIs(units.units[far].tile, 2, 1)); // three tiles closer: next to it
	CHECK_EQ(units.units[far].health, 18);
	BattleCardApply(&board, &units, hero, Card_Hook, battle_tile_t{ 2, 1 }, &fallen);
	CHECK(TestsTileIs(units.units[far].tile, 2, 1)); // the hero is in the way

	u32 diagonal = Add(UnitTeam_Enemy, 2, 2, 20);
	BattleUnitsPush(&units, &board, diagonal, battle_tile_t{ 1, 3 }, -3);
	CHECK(TestsTileIs(units.units[diagonal].tile, 2, 2)); // (1, 2) is somebody's

	BattleCardApply(&board, &units, hero, Card_Nova, battle_tile_t{ 1, 1 }, &fallen);
	CHECK_EQ(units.units[far].health, 11);      // 18 - 2 of the second hook - 5
	CHECK_EQ(units.units[diagonal].health, 15);
	CHECK_EQ(units.units[hero].health, 10);

	units.units[hero].health = 1;
	units.units[friend_near].health = 1;
	BattleCardApply(&board, &units, hero, Card_FieldKit, battle_tile_t{ 1, 1 }, &fallen);
	CHECK_EQ(units.units[hero].health, 5);
	CHECK_EQ(units.units[friend_near].health, 5);

	BattleCardApply(&board, &units, hero, Card_Emp, battle_tile_t{ 2, 1 }, &fallen);
	CHECK(units.units[far].b_stunned);

	BattleCardApply(&board, &units, hero, Card_Overclock, battle_tile_t{ 1, 1 }, &fallen);
	s32 before = units.units[far].health;
	BattleCardApply(&board, &units, hero, Card_Strike, battle_tile_t{ 2, 1 }, &fallen);
	CHECK_EQ(units.units[far].health, before - 9);
	BattleUnitsBeginTurn(&units, UnitTeam_Player);
	CHECK_EQ(units.units[hero].damage_bonus, 0);
}

TEST_CASE_FIXTURE(tests_battle_t, "a card picked: a click on a tile it can aim at plays it, by the hero picked; elsewhere, it stays picked")
{
	u32 hero = Hero(1, 1, Card_Snipe);
	u32 enemy = Add(UnitTeam_Enemy, 5, 1);
	u32 other = Hero(1, 3, Card_None);
	u32 cards[] = { Card_Snipe };
	BattleHandBegin(&hand, cards, ArrayCount(cards), 7, 3);
	BattleHandBeginTurn(&hand);
	REQUIRE_EQ(hand.count, 1u);
	battle_selection_t selection;
	BattleSelectionClear(&selection);
	BattleSelectionPickCard(&selection, &units, &hand, 0);
	CHECK_EQ(selection.unit, hero); // nobody was picked: the first one
	BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 3 });
	CHECK_EQ(selection.unit, other); // another hero plays it: the card stays picked
	CHECK_EQ(selection.card_slot, 0u);
	BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 1 });
	CHECK_EQ(selection.unit, hero);

	battle_order_t order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 3, 3 });
	CHECK_EQ(order.type, (u32)BattleOrder_None);
	CHECK_EQ(selection.card_slot, 0u);
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 5, 1 });
	REQUIRE_EQ(order.type, (u32)BattleOrder_Card);
	CHECK_EQ(order.unit, hero);
	CHECK_EQ(order.card, (u32)Card_Snipe);
	CHECK_EQ(order.card_slot, 0u);
	CHECK(TestsTileIs(order.tile, 5, 1));
	CHECK_EQ(selection.card_slot, (u32)BATTLE_NO_CARD);
	CHECK(enemy != BATTLE_NO_UNIT);

	hand.plays_left = 0; // no plays left: picked, but it does not play
	BattleSelectionPickCard(&selection, &units, &hand, 0);
	order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 5, 1 });
	CHECK_EQ(order.type, (u32)BattleOrder_None);
}

TEST_CASE_FIXTURE(tests_battle_t, "a card played by another hero: the next click walks from where that one is, not from where the first one could")
{
	u32 hero = Hero(1, 1, Card_Snipe);
	u32 other = Hero(6, 4, Card_None);
	Add(UnitTeam_Enemy, 6, 1);
	u32 cards[] = { Card_Snipe };
	BattleHandBegin(&hand, cards, ArrayCount(cards), 7, 3);
	BattleHandBeginTurn(&hand);
	battle_selection_t selection;
	BattleSelectionClear(&selection);
	BattleSelectionPick(&selection, &board, &units, hero);
	BattleSelectionPickCard(&selection, &units, &hand, 0);
	BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 6, 4 });
	REQUIRE_EQ(selection.unit, other);
	battle_order_t order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 6, 1 });
	REQUIRE_EQ(order.type, (u32)BattleOrder_Card);

	SUBCASE("near the first one: too far for it")
	{
		order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 1, 2 });
		CHECK_EQ(order.type, (u32)BattleOrder_None);
	}
	SUBCASE("near it: it walks")
	{
		order = BattleSelectionClick(&selection, &board, &units, &hand, battle_tile_t{ 6, 3 });
		REQUIRE_EQ(order.type, (u32)BattleOrder_Move);
		CHECK_EQ(order.unit, other);
		CHECK_EQ(order.path_count, 1u);
	}
}

TEST_CASE_FIXTURE(tests_battle_t, "an enemy hits the weakest hero in its range; else it walks to the tile nearest a hero")
{
	u32 enemy = Add(UnitTeam_Enemy, 4, 2, 10, 3, 1, 3);
	u32 strong = Add(UnitTeam_Player, 5, 2, 10);
	u32 weak = Add(UnitTeam_Player, 4, 3, 4);
	CHECK_EQ(BattleAiPickTarget(&units, enemy), weak);
	battle_order_t move = BattleAiPickMove(&board, &units, enemy);
	CHECK_EQ(move.type, (u32)BattleOrder_None); // somebody in range: it stays

	BattleUnitsDamage(&units, &board, weak, 10);
	BattleUnitsDamage(&units, &board, strong, 10);
	u32 far_hero = Add(UnitTeam_Player, 0, 2);
	CHECK_EQ(BattleAiPickTarget(&units, enemy), (u32)BATTLE_NO_UNIT);
	move = BattleAiPickMove(&board, &units, enemy);
	REQUIRE_EQ(move.type, (u32)BattleOrder_Move);
	CHECK_EQ(move.unit, enemy);
	REQUIRE_EQ(move.path_count, 3u);
	CHECK(TestsTileIs(move.path[2], 1, 2)); // next to the hero, 3 steps
	CHECK(far_hero != BATTLE_NO_UNIT);

	// Walled in: nothing nearer to go to.
	BattleBoardInit(&board, 0, 0, 8, 6);
	units = {};
	enemy = Add(UnitTeam_Enemy, 4, 2);
	Add(UnitTeam_Player, 0, 2);
	Block(3, 2);
	Block(5, 2);
	Block(4, 1);
	Block(4, 3);
	move = BattleAiPickMove(&board, &units, enemy);
	CHECK_EQ(move.type, (u32)BattleOrder_None);
}

/* The whole mode, in process, with its own actors, widgets and player: the units are actors with Unit and Health (the real game's
 * types), the clicks go through the player's view like the mouse does, and frames are ticked as the engine ticks the mode. */
/** The game's memory with this state, as GameInit leaves it, and a transient of its own (the engine's is used by what the game calls). */
static game_memory_t
TestsGameMemory(game_state_t *state)
{
	static u8 transient[Megabyte(1)];
	game_memory_t memory = {};
	memory.permanent.data = (u8*)state;
	memory.permanent.size = sizeof(*state);
	memory.permanent.used = sizeof(*state);
	memory.transient.data = transient;
	memory.transient.size = sizeof(transient);
	return memory;
}

struct tests_battle_mode_t
{
	tests_actor_manager_fixture_t actors;
	tests_subsystem_scope_t actor_scope;
	tests_subsystem_scope_t event_scope;
	tests_subsystem_scope_t widget_scope;
	tests_subsystem_scope_t player_scope;
	player_controller_t player_controller;
	camera_t camera;
	game_state_t state;
	battle_state_t battle;
	game_memory_t memory;
	game_mode_frame_t frame;
	debug_draw_list_t *world_overlay;

	tests_battle_mode_t() :
		actor_scope(Subsystem_ActorManager, &actors.actor_manager),
		event_scope(Subsystem_EventManager, TestsWidgetEventManager()),
		widget_scope(Subsystem_WidgetManager, TestsWidgetManager()),
		player_scope(Subsystem_PlayerController, &player_controller)
	{
		*TestsWidgetEventManager() = {};
		REQUIRE(EventManagerInit(TestsWidgetEventManager(), 0, 0));
		REQUIRE(WidgetManagerInit(TestsWidgetManager(), TestsWidgetMemory(), &g_engine->shared_data));
		player_controller = {};
		CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
		static debug_draw_list_t static_world_overlay; // big: not on the stack
		world_overlay = &static_world_overlay;
		state = {};
		battle = {};
		frame = {};
		frame.shared_data = &g_engine->shared_data;
		frame.type = GameModeType_Battle;
		memory = TestsGameMemory(&state);
		frame.memory = &memory;
		frame.camera = &camera;
		frame.world_overlay = world_overlay;
		LookAt(-1, -1); // off the board
	}

	~tests_battle_mode_t()
	{
		BattleModeOnEnd(&frame, &battle);
		WidgetManagerClear(TestsWidgetManager());
		WidgetAssetUnloadUnused(&g_engine->shared_data);
	}

	actor_handle_t Actor(f32 x, f32 z)
	{
		transform_t transform = TransformIdentity();
		transform.position = { x, 0.0f, z };
		return ActorManagerCreateActor(&actors.actor_manager, &transform);
	}

	void Grid(u32 width, u32 depth)
	{
		battle_grid_component_t grid = { width, depth };
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, Actor(0.0f, 0.0f), GameType_BattleGrid, &grid));
	}

	actor_handle_t Unit(u32 team, f32 x, f32 z, s32 health, u32 move_range, u32 attack_range, s32 attack_damage)
	{
		actor_handle_t actor = Actor(x, z);
		unit_component_t unit = { (enum_unit_team)team, move_range, attack_range, attack_damage };
		health_component_t max_health = { health };
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, actor, GameType_Unit, &unit));
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, actor, GameType_Health, &max_health));
		return actor;
	}

	/* The mouse over a tile's centre (tile (x, z) of a board at the world's origin). */
	void LookAt(s32 x, s32 z)
	{
		f32 screen_x = 0.0f;
		f32 screen_y = 0.0f;
		CameraWorldToScreen(&camera, vec3_t{ (f32)x, 0.0f, (f32)z }, 1280, 720, &screen_x, &screen_y);
		PlayerControllerSetView(&player_controller, &camera, 1280, 720, (s32)screen_x, (s32)screen_y);
	}

	void Update(f32 dt = 0.05f)
	{
		frame.dt = dt;
		DebugDrawClear(world_overlay);
		BattleModeOnUpdate(&frame, &battle);
	}

	void Click(s32 x, s32 z)
	{
		LookAt(x, z);
		state.controls.b_select = true;
		Update();
	}

	/* Until what is running ends (at most seconds). */
	void Wait(f32 seconds)
	{
		for(f32 t = 0.0f;
			t < seconds;
			t += 0.05f)
		{
			Update();
		}
	}

	vec3_t Position(actor_handle_t actor)
	{
		actor_t *it = ActorManagerFindActor(&actors.actor_manager, actor);
		REQUIRE(it != nullptr);
		return it->transform.position;
	}
};

TEST_CASE_FIXTURE(tests_battle_mode_t, "a battle: the board and units from the actors, a hero walks and hits, the enemy's turn answers, the last one falls")
{
	Grid(6, 4);
	actor_handle_t hero = Unit(UnitTeam_Player, 0.2f, 0.9f, 10, 3, 1, 4); // off centre: placed on tile (0, 1)
	actor_handle_t enemy = Unit(UnitTeam_Enemy, 5.0f, 1.0f, 6, 2, 1, 3);
	BattleModeOnBegin(&frame, &battle);
	REQUIRE(battle.b_ready);
	CHECK_EQ(battle.units.count, 2u);
	CHECK_VEC3(Position(hero), 0.0f, 0.0f, 1.0f);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
	CHECK(WidgetManagerIsAlive(TestsWidgetManager(), battle.hud.hud));
	Update();
	CHECK(world_overlay->vertex_count > 0); // the grid

	// Pick the hero, walk 3 tiles: it gets there tile by tile.
	Click(0, 1);
	REQUIRE_EQ(battle.selection.unit, 0u);
	Click(3, 1);
	CHECK(battle.action.b_running);
	CHECK_EQ(BattleUnitsAt(&battle.units, &battle.board, battle_tile_t{ 3, 1 }), 0u); // the board says so at once
	Update();
	vec3_t walking = Position(hero);
	CHECK(walking.x > 0.0f);
	CHECK(walking.x < 3.0f);
	Wait(1.0f);
	CHECK_FALSE(battle.action.b_running);
	CHECK_VEC3(Position(hero), 3.0f, 0.0f, 1.0f);

	// The enemy's turn: it walks next to the hero and hits it.
	state.controls.b_end_turn = true;
	Update();
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_EnemyTurn);
	Wait(3.0f);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
	CHECK_VEC3(Position(enemy), 4.0f, 0.0f, 1.0f);
	CHECK_EQ(battle.units.units[0].health, 7);

	// Two hits and it falls: its actor goes, and the heroes win.
	Click(3, 1);
	Click(4, 1);
	Wait(1.0f);
	CHECK_EQ(battle.units.units[1].health, 2);
	state.controls.b_end_turn = true;
	Update();
	Wait(3.0f);
	REQUIRE_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
	Click(3, 1);
	Click(4, 1);
	Wait(1.0f);
	CHECK_FALSE(battle.units.units[1].b_alive);
	CHECK(ActorManagerFindActor(&actors.actor_manager, enemy) == nullptr);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_Victory);
}

TEST_CASE_FIXTURE(tests_battle_mode_t, "cards in a battle: a widget per card of the hand, a click on one picks it, a click on the board plays it")
{
	Grid(6, 4);
	actor_handle_t hero = Unit(UnitTeam_Player, 0.0f, 1.0f, 10, 3, 1, 4);
	actor_t *it = ActorManagerFindActor(&actors.actor_manager, hero); // its cards: Snipe and Grenade
	unit_component_t *unit = GAME_ACTOR_FIND_COMPONENT(it, Unit);
	REQUIRE(unit != nullptr);
	unit->cards[0] = Card_Snipe;
	unit->cards[1] = Card_Grenade;
	actor_handle_t enemy = Unit(UnitTeam_Enemy, 4.0f, 1.0f, 20, 2, 1, 3);
	BattleModeOnBegin(&frame, &battle);
	REQUIRE(battle.b_ready);
	REQUIRE_EQ(battle.hand.count, 2u);
	Update();
	REQUIRE_EQ(battle.hand_widgets.shown_count, 2u);
	CHECK(WidgetManagerIsAlive(TestsWidgetManager(), battle.hand_widgets.cards[0]));
	CHECK(WidgetManagerIsAlive(TestsWidgetManager(), battle.hand_widgets.cards[1]));

	// The snipe's card clicked (the widget manager's event, as a click on it sends).
	u32 snipe = (battle.hand.cards[0] == Card_Snipe) ? 0u : 1u;
	widget_event_t clicked = { battle.hand_widgets.cards[snipe], CardWidgetId_Frame, WidgetEvent_Clicked };
	EventManagerBroadcast(TestsWidgetEventManager(), WidgetManagerEvent(TestsWidgetManager()), &clicked);
	Update();
	CHECK_EQ(battle.selection.card_slot, snipe);
	CHECK(world_overlay->vertex_count > 0);

	Click(4, 1);
	CHECK(battle.action.b_running);
	CHECK_EQ(battle.hand.count, 1u);
	CHECK_EQ(battle.hand.plays_left, k_game_config_default.battle.plays_per_turn - 1);
	Wait(1.0f);
	CHECK_EQ(battle.units.units[1].health, 16);
	Update();
	CHECK_EQ(battle.hand_widgets.shown_count, 1u); // made again: one card left
	CHECK(ActorManagerFindActor(&actors.actor_manager, enemy) != nullptr);
}

TEST_CASE_FIXTURE(tests_battle_mode_t, "a level without a board: no battle, and nothing breaks")
{
	Unit(UnitTeam_Player, 0.0f, 0.0f, 10, 3, 1, 4);
	BattleModeOnBegin(&frame, &battle);
	CHECK_FALSE(battle.b_ready);
	Update();
	CHECK_EQ(world_overlay->vertex_count, 0u);
}

TEST_CASE("a unit's cards are an array: the heroes' files say theirs, the rest of the array empty; an enemy has none")
{
	// Kira: four cards in her file (cards { ... }), the rest of the UNIT_CARDS_MAX empty.
	level_actor_desc_t kira = {};
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)"../data/actors/hero_kira.asset", &kira, error));
	unit_component_t *unit = 0;
	for(u32 idx = 0;
		idx < kira.component_count;
		++idx)
	{
		if(kira.components[idx].type == GameType_Unit)
		{
			unit = (unit_component_t*)kira.components[idx].data;
		}
	}
	REQUIRE(unit != nullptr);
	CHECK_EQ((u32)ArrayCount(unit->cards), (u32)UNIT_CARDS_MAX); // data/game_sizes.config
	CHECK(unit->cards[0] == Card_Snipe);
	CHECK(unit->cards[3] == Card_Dash);
	CHECK(ARRAY_AT(unit->cards, UNIT_CARDS_MAX - 1) == Card_None);

	// A thug: no cards in its file, all empty.
	level_actor_desc_t thug = {};
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)"../data/actors/enemy_thug.asset", &thug, error));
	for(u32 idx = 0;
		idx < thug.component_count;
		++idx)
	{
		if(thug.components[idx].type == GameType_Unit)
		{
			CHECK(((unit_component_t*)thug.components[idx].data)->cards[0] == Card_None);
		}
	}
}

TEST_SUITE_END();
