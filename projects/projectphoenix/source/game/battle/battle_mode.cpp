/* date = December 20th 2026 */

#include "game/battle/battle_board.cpp"
#include "game/battle/battle_board_level.cpp"
#include "game/battle/battle_units.cpp"
#include "game/battle/battle_turns.cpp"
#include "game/battle/battle_cards.cpp"
#include "game/battle/battle_hand.cpp"
#include "game/battle/battle_selection.cpp"
#include "game/battle/battle_actions.cpp"
#include "game/battle/battle_ai.cpp"
#include "game/battle/battle_hud.cpp"
#include "game/battle/battle_hand_widgets.cpp"
#include "game/battle/battle_result.cpp"
#include "game/battle/battle_function_library.cpp"

internal_f void
BattleRequest(engine_shared_data_t *shared_data)
{
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(shared_data, GameModeManager);
	name_t configured = GameConfig(shared_data)->battle.game_mode;
	soft_asset_t asset = SOFT_ASSET_NONE;
	if(!NameIsNone(configured))
	{
		asset.path = NameFromText(SUBSYSTEM(shared_data, StringTable), NameText(configured)); // the configuration's texts are of another table
	}
	if(NameIsNone(asset.path) || !GameModeManagerRequestAsset(game_mode_manager, asset))
	{
		GameModeManagerRequest(game_mode_manager, GameModeType_Battle);
	}
}

/* The turn that begins: to the blueprint of the mode, and to every unit of the side whose turn it is. */
internal_f void
BattleModeSayTurn(battle_state_t *battle, engine_shared_data_t *shared_data)
{
	if(BattleTurnsIsOver(&battle->turns))
	{
		return;
	}
	u32 team = (battle->turns.phase == BattlePhase_PlayerTurn) ? UnitTeam_Player : UnitTeam_Enemy;
	s32 turn = (s32)BattleTurnsRound(&battle->turns);
	if(team == UnitTeam_Player)
	{
		OnBattlePlayerTurn(shared_data, battle, turn);
	}
	else
	{
		OnBattleEnemyTurn(shared_data, battle, turn);
	}
	for(u32 idx = 0;
		idx < battle->units.count;
		++idx)
	{
		battle_unit_t *unit = &battle->units.units[idx];
		if(unit->b_alive && (unit->team == team))
		{
			OnTurnStart(shared_data, ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), unit->actor), turn);
		}
	}
}

internal_f void
BattleModeOnBegin(game_mode_frame_t *frame, battle_state_t *battle)
{
	SCRATCH_ARENA(&frame->memory->transient);
	battle->b_ready = BattleUnitsReadLevel(&battle->units, &battle->board, frame->shared_data, temp_arena);
	if(!battle->b_ready)
	{
		return;
	}
	// Whoever was walking is a unit now: moved by its orders, and the camera is free.
	PlayerControllerUnpossess(SUBSYSTEM(frame->shared_data, PlayerController));
	BattleTurnsBegin(&battle->turns, &battle->units);
	for(u32 idx = 0;
		idx < battle->units.count;
		++idx)
	{
		BattleActionFaceNearestFoe(&battle->board, &battle->units, idx, frame->shared_data);
	}

	// The cards: the ones the heroes bring, else the player's own.
	u32 cards[BATTLE_DECK_MAX];
	u32 card_count = BattleHandUnitCards(&battle->units, cards);
	if(card_count == 0)
	{
		card_count = DeckActiveCards(&GameState(frame->memory)->progress.deck, cards);
	}
	game_config_t *game_config = GameConfig(frame->shared_data);
	BattleHandBegin(&battle->hand, cards, card_count, game_config->battle.hand_seed, game_config->battle.plays_per_turn);
	BattleHandBeginTurn(&battle->hand);
	BattleResultBegin(&battle->result, frame->shared_data, &frame->memory->transient);
	BattleSelectionClear(&battle->selection);
	BattleHudBegin(&battle->hud, frame->shared_data, &battle->units);
	BattleHandWidgetsBegin(&battle->hand_widgets, frame->shared_data);
	OnBattleStart(frame->shared_data, battle);
	BattleModeSayTurn(battle, frame->shared_data);
	LOG(LogGame, Log, "The battle begins");
}

/* The other side's turn. */
internal_f void
BattleModeEndTurn(battle_state_t *battle, engine_shared_data_t *shared_data)
{
	BattleSelectionClear(&battle->selection);
	BattleTurnsEnd(&battle->turns, &battle->units);
	if(battle->turns.phase == BattlePhase_PlayerTurn)
	{
		BattleHandBeginTurn(&battle->hand);
	}
	else if(battle->turns.phase == BattlePhase_EnemyTurn)
	{
		BattleAiBegin(&battle->ai);
	}
	BattleModeSayTurn(battle, shared_data);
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
		else if(BattleHandCanPlay(&battle->hand, card_clicked))
		{
			BattleSelectionPickCard(selection, &battle->units, &battle->hand, card_clicked);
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
		if(battle->action.b_running)
		{
			BattleHudTakeEndTurn(&battle->hud); // asked in the same frame: what was ordered is done first, the turn goes on
			return;
		}
	}
	if(BattleHudTakeEndTurn(&battle->hud) || controls->b_end_turn)
	{
		BattleModeEndTurn(battle, frame->shared_data);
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

/* Won: each enemy that fell is something that has happened. Not while it is fought: lost, it is fought again from the start. */
internal_f void
BattleModeSayDefeated(game_state_t *state, battle_state_t *battle, engine_shared_data_t *shared_data)
{
	for(u32 idx = 0;
		idx < battle->units.count;
		++idx)
	{
		battle_unit_t *unit = &battle->units.units[idx];
		if((unit->team == UnitTeam_Enemy) && !unit->b_alive)
		{
			QuestManagerHappened(&state->quest_manager, shared_data, Happened_Defeated, unit->name, unit->actor);
		}
	}
}

/* It is over: the blueprint of the mode is told, once. Not while somebody talks: what the last one to fall says is heard first. */
internal_f void
BattleModeSayEnd(battle_state_t *battle, engine_shared_data_t *shared_data, b32 b_talking)
{
	if(battle->b_end_said || b_talking || !BattleTurnsIsOver(&battle->turns))
	{
		return;
	}
	battle->b_end_said = true;
	if(battle->turns.phase == BattlePhase_Victory)
	{
		OnBattleWon(shared_data, battle);
	}
	else
	{
		OnBattleLost(shared_data, battle);
	}
}

/* What the battle does in a frame (its controls are let go of after it, BattleModeUpdate). */
internal_f void
BattleModeFrame(game_state_t *state, game_mode_frame_t *frame, battle_state_t *battle)
{
	if(!battle->b_ready)
	{
		return;
	}
	TRACE(BattleModeUpdate);
	b32 b_was_running = battle->action.b_running;
	BattleActionUpdate(&battle->action, &battle->board, &battle->units, frame->shared_data, frame->dt);
	b32 b_action_ended = b_was_running && !battle->action.b_running;
	BattleActionRemoveLeaving(&battle->units, frame->shared_data, false);
	if(!battle->action.b_running)
	{
		// What an action did, or a blueprint, may end the battle (after the action: the last hit is seen).
		b32 b_was_over = BattleTurnsIsOver(&battle->turns);
		BattleTurnsCheckEnd(&battle->turns, &battle->units);
		if(!b_was_over && (battle->turns.phase == BattlePhase_Victory))
		{
			BattleModeSayDefeated(state, battle, frame->shared_data);
		}
	}

	if((battle->selection.unit != BATTLE_NO_UNIT) && !battle->units.units[battle->selection.unit].b_alive)
	{
		BattleSelectionClear(&battle->selection); // the one picked fell
	}

	// While somebody talks, the fight waits: what was being done ends, and nobody does anything else.
	b32 b_talking = DialogIsActive(&state->dialog_player);
	if(b_talking)
	{
		battle->selection.b_hover = false;
	}
	else if(battle->turns.phase == BattlePhase_PlayerTurn)
	{
		BattleModePlayerTurn(battle, &state->controls, frame);
	}
	else if(battle->turns.phase == BattlePhase_EnemyTurn)
	{
		battle->selection.b_hover = false;
		if(BattleAiUpdate(&battle->ai, &battle->board, &battle->units, &battle->action, frame->shared_data, frame->dt) &&
		   !battle->action.b_running)
		{
			BattleModeEndTurn(battle, frame->shared_data);
		}
	}
	if(b_action_ended && (battle->selection.unit != BATTLE_NO_UNIT) && (battle->selection.card_slot == BATTLE_NO_CARD) &&
	   battle->units.units[battle->selection.unit].b_alive)
	{
		// It walked or hit: where it can walk now.
		BattleSelectionPick(&battle->selection, &battle->board, &battle->units, battle->selection.unit);
	}

	// Its end: told first. The blueprint begins after this update, so the screen waits for the next one: what it says goes before.
	b32 b_end_was_said = battle->b_end_said;
	BattleModeSayEnd(battle, frame->shared_data, b_talking);
	if(b_end_was_said && !b_talking)
	{
		BattleResultUpdate(&battle->result, frame->shared_data, &state->progress, battle->turns.phase == BattlePhase_Victory,
		                   state->controls.b_end_turn);
	}

	b32 b_player_turn = (battle->turns.phase == BattlePhase_PlayerTurn) && !b_talking;
	b32 b_player_acts = b_player_turn && !battle->action.b_running;
	BattleSelectionDraw(&battle->selection, &battle->board, &battle->units, &battle->hand, frame, b_player_acts);
	// It tells about the card under the mouse, else the one picked, else a unit.
	u32 info_slot = (battle->hand_widgets.hovered < battle->hand.count) ? battle->hand_widgets.hovered : battle->selection.card_slot;
	u32 info_card = (b_player_turn && (info_slot < battle->hand.count)) ? battle->hand.cards[info_slot] : (u32)Card_None;
	BattleHudUpdate(&battle->hud, frame->shared_data, &battle->units, &battle->turns, &battle->hand, BattleModeInfoUnit(battle), info_card,
	                b_player_acts, !battle->result.b_reward);
	BattleHandWidgetsUpdate(&battle->hand_widgets, frame->shared_data, &battle->hand, battle->selection.card_slot, b_player_turn);
}

internal_f void
BattleModeOnUpdate(game_mode_frame_t *frame, battle_state_t *battle)
{
	game_state_t *state = GameState(frame->memory);
	BattleModeFrame(state, frame, battle);
	GameControlsEndFrame(&state->controls);
}

internal_f void
BattleModeOnEnd(game_mode_frame_t *frame, battle_state_t *battle)
{
	if(!battle->b_ready)
	{
		return;
	}
	BattleActionRemoveLeaving(&battle->units, frame->shared_data, true);
	BattleResultEnd(&battle->result, frame->shared_data);
	BattleHandWidgetsEnd(&battle->hand_widgets, frame->shared_data);
	BattleHudEnd(&battle->hud, frame->shared_data);
	LOG(LogGame, Log, "The battle ends on turn %u", battle->turns.turn);
}
