/* date = December 20th 2026 */

#include "game/battle/battle_board.cpp"
#include "game/battle/battle_units.cpp"
#include "game/battle/battle_turns.cpp"
#include "game/battle/battle_cards.cpp"
#include "game/battle/battle_hand.cpp"
#include "game/battle/battle_selection.cpp"
#include "game/battle/battle_actions.cpp"
#include "game/battle/battle_ai.cpp"
#include "game/battle/battle_hud.cpp"
#include "game/battle/battle_hand_widgets.cpp"

internal_f void
BattleModeBegin(void *context, game_mode_frame_t *frame)
{
	battle_state_t *battle = GAME_MODE_STATE(frame, battle_state_t);
	if(!battle)
	{
		return;
	}
	SCRATCH_ARENA(frame->scratch);
	battle->b_ready = BattleUnitsReadLevel(&battle->units, &battle->board, frame->shared_data, temp_arena);
	if(!battle->b_ready)
	{
		return;
	}
	BattleTurnsBegin(&battle->turns, &battle->units);
	game_config_t *game_config = GameConfig(frame->shared_data);
	BattleHandBegin(&battle->hand, &battle->units, game_config->battle.hand_seed, game_config->battle.plays_per_turn);
	BattleHandBeginTurn(&battle->hand, &battle->units);
	BattleSelectionClear(&battle->selection);
	BattleHudBegin(&battle->hud, frame->shared_data, &battle->units);
	BattleHandWidgetsBegin(&battle->hand_widgets, frame->shared_data);
	LOG(LogGame, Log, "The battle begins");
}

/* The other side's turn. */
internal_f void
BattleModeEndTurn(battle_state_t *battle)
{
	BattleSelectionClear(&battle->selection);
	BattleTurnsEnd(&battle->turns, &battle->units);
	if(battle->turns.phase == BattlePhase_PlayerTurn)
	{
		BattleHandBeginTurn(&battle->hand, &battle->units);
	}
	else if(battle->turns.phase == BattlePhase_EnemyTurn)
	{
		BattleAiBegin(&battle->ai);
	}
}

/* The player's turn: the tile under the mouse, a card picked, its clicks become orders, End turn. */
internal_f void
BattleModePlayerTurn(battle_state_t *battle, game_controls_t *controls, game_mode_frame_t *frame)
{
	battle_selection_t *selection = &battle->selection;
	vec3_t ground = {};
	selection->b_hover = !frame->b_ui_has_mouse &&
	                     PlayerControllerCursorGround(SUBSYSTEM(frame->shared_data, PlayerController), &ground) &&
	                     BattleBoardTileAt(&battle->board, ground, &selection->hover);
	if(battle->action.b_running)
	{
		return; // one thing at a time
	}
	if(controls->b_cancel)
	{
		BattleSelectionClear(selection);
	}
	u32 card_clicked = BattleHandWidgetsTakeClick(&battle->hand_widgets);
	if(card_clicked != BATTLE_NO_CARD)
	{
		if(card_clicked == selection->card_slot)
		{
			BattleSelectionClear(selection); // the same one again: let go
		}
		else if(BattleHandCanPlay(&battle->hand, &battle->units, card_clicked))
		{
			BattleSelectionPickCard(selection, &battle->hand, card_clicked);
		}
	}
	if(controls->b_select && selection->b_hover)
	{
		battle_order_t order = BattleSelectionClick(selection, &battle->board, &battle->units, &battle->hand, selection->hover);
		if(order.type == BattleOrder_Card)
		{
			BattleHandPlay(&battle->hand, order.card_slot);
		}
		BattleActionStart(&battle->action, &battle->board, &battle->units, &order, frame->shared_data);
	}
	if(BattleHudTakeEndTurn(&battle->hud) || controls->b_end_turn)
	{
		BattleModeEndTurn(battle);
	}
}

/* What the HUD tells about: the unit picked, else the one under the mouse. */
internal_f u32
BattleModeInfoUnit(battle_state_t *battle)
{
	if(battle->selection.unit != BATTLE_NO_UNIT)
	{
		return battle->selection.unit;
	}
	return battle->selection.b_hover ? BattleUnitsAt(&battle->units, &battle->board, battle->selection.hover) : BATTLE_NO_UNIT;
}

/* What the battle does in a frame (its controls are let go of after it, BattleModeUpdate). */
internal_f void
BattleModeFrame(game_state_t *state, game_mode_frame_t *frame)
{
	battle_state_t *battle = GAME_MODE_STATE(frame, battle_state_t);
	if(!battle || !battle->b_ready)
	{
		return;
	}
	TRACE(BattleModeUpdate);
	battle->turns.seconds += frame->dt;
	b32 b_was_running = battle->action.b_running;
	BattleActionUpdate(&battle->action, &battle->board, &battle->units, frame->shared_data, frame->dt);
	b32 b_action_ended = b_was_running && !battle->action.b_running;
	if(b_action_ended)
	{
		// What it did may end the battle (after the action: the last hit is seen).
		BattleTurnsCheckEnd(&battle->turns, &battle->units);
	}

	if(battle->turns.phase == BattlePhase_PlayerTurn)
	{
		BattleModePlayerTurn(battle, &state->controls, frame);
	}
	else if(battle->turns.phase == BattlePhase_EnemyTurn)
	{
		battle->selection.b_hover = false;
		if(BattleAiUpdate(&battle->ai, &battle->board, &battle->units, &battle->action, frame->shared_data, frame->dt) &&
		   !battle->action.b_running)
		{
			BattleModeEndTurn(battle);
		}
	}
	if(b_action_ended && (battle->selection.unit != BATTLE_NO_UNIT) && (battle->selection.card_slot == BATTLE_NO_CARD) &&
	   battle->units.units[battle->selection.unit].b_alive)
	{
		// It walked or hit: where it can walk now.
		BattleSelectionPick(&battle->selection, &battle->board, &battle->units, battle->selection.unit);
	}

	b32 b_player_turn = (battle->turns.phase == BattlePhase_PlayerTurn);
	b32 b_player_acts = b_player_turn && !battle->action.b_running;
	BattleSelectionDraw(&battle->selection, &battle->board, &battle->units, &battle->hand, frame, b_player_acts);
	BattleHudUpdate(&battle->hud, frame->shared_data, &battle->units, &battle->turns, &battle->hand, BattleModeInfoUnit(battle),
	                b_player_acts);
	BattleHandWidgetsUpdate(&battle->hand_widgets, frame->shared_data, &battle->hand, &battle->units, battle->selection.card_slot,
	                        b_player_turn);
}

internal_f void
BattleModeUpdate(void *context, game_mode_frame_t *frame)
{
	game_state_t *state = (game_state_t*)context;
	BattleModeFrame(state, frame);
	GameControlsEndFrame(&state->controls);
}

internal_f void
BattleModeEnd(void *context, game_mode_frame_t *frame)
{
	battle_state_t *battle = GAME_MODE_STATE(frame, battle_state_t);
	if(!battle || !battle->b_ready)
	{
		return;
	}
	BattleHandWidgetsEnd(&battle->hand_widgets, frame->shared_data);
	BattleHudEnd(&battle->hud, frame->shared_data);
	LOG(LogGame, Log, "The battle ends on turn %u", battle->turns.turn);
}
