/* date = December 20th 2026 */
#pragma once

/* The Battle game mode: the fight by turns on a board of tiles, with cards (plans/battle_cards.md). Everything of a fight lives in
 * its state, split by what each part does; battle_mode.cpp only connects them:
 *   battle_board        tiles, what blocks them, who stands where, how far a unit walks
 *   battle_units        the units: tile, health left, what they did this turn (read from the level: Unit, Health, BattleGrid, Obstacle)
 *   battle_turns        whose turn it is, victory and defeat
 *   battle_cards        what each card does (k_cards) and the one resolver of their effects
 *   battle_hand         the deck and hand of the fight, its draw, the plays of a turn
 *   battle_selection    what the player picked (a hero, a card) and what the board shows; a click becomes an order
 *   battle_actions      an order carried out over a few frames (walking, attacking, a card)
 *   battle_ai           the enemies' turn
 *   battle_hud          its widgets: turn, unit, End turn, result, health bars
 *   battle_hand_widgets the hand on the screen: a widget per card
 *   battle_function_library  what a fight lends the blueprints, its units' and its mode's: boxes and events
 *   battle_result       won or lost, in a level with a BattleReward: what was won, and on to the next level
 * The cards are the player's (progress_t::deck), or the heroes' of the level if they bring any (a battle opened alone). */

#include "game/battle/battle_board.h"
#include "game/battle/battle_units.h"
#include "game/battle/battle_turns.h"
#include "game/battle/battle_cards.h"
#include "game/battle/battle_hand.h"
#include "game/battle/battle_selection.h"
#include "game/battle/battle_actions.h"
#include "game/battle/battle_ai.h"
#include "game/battle/battle_hud.h"
#include "game/battle/battle_hand_widgets.h"
#include "game/battle/battle_result.h"

/* Its state (the game mode block, zero at its begin). */
MY_STRUCT(GameMode=Battle, Callbacks=(Begin, Update, End))
struct battle_state_t
{
	b32 b_ready;    // the level has a board: there is a battle
	b32 b_end_said; // the blueprint of the mode was told that it is over
	battle_board_t board;
	battle_units_t units;
	battle_turns_t turns;
	battle_hand_t hand;
	battle_selection_t selection;
	battle_action_t action;
	battle_ai_t ai;
	battle_hud_t hud;
	battle_hand_widgets_t hand_widgets;
	battle_result_t result;
};

/** A fight begins the next frame, in this level: with the GameMode asset of the configuration (battle.game_mode). */
internal_f void
BattleRequest(engine_shared_data_t *shared_data);
