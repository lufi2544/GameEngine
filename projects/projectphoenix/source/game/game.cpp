/* date = December 18th 2026 */

#include "game/game_actions.h"

// What it says to the engine when it is loaded (its types, its game modes, its functions) is generated: generated/game_module_generated.cpp.

/////////////
/// Its performance budgets (game_perf_budgets.h): only data, asked when the DLL is loaded

PROJECTPHOENIX_API GAME_PERF_BUDGETS(GamePerfBudgets)
{
	budgets->budgets = (perf_budget_desc_t*)k_game_perf_budgets; // the k_ table's const: cast here, at the border
	budgets->count = ArrayCount(k_game_perf_budgets);
}

/////////////
/// Its configuration (game_config.h): which of its types, its defaults and its fields; asked when the game starts

PROJECTPHOENIX_API GAME_CONFIG(GameConfig)
{
	// The k_ tables' const: cast here, at the border.
	config->type_name = (char*)"game_config_t";
	config->size = sizeof(game_config_t);
	config->defaults = (void*)&k_game_config_default;
	config->fields = (config_field_desc_t*)k_game_config_fields;
	config->field_count = ArrayCount(k_game_config_fields);
}

/////////////
/// What each action does: the callbacks only write what it said in the controls (context: the game's state); the mode in use does it

internal_f void
PlayerOnMoveX(void *context, void *payload)
{
	((game_state_t*)context)->controls.move_x = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnMoveY(void *context, void *payload)
{
	((game_state_t*)context)->controls.move_y = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnJump(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_jump = true;
}

internal_f void
PlayerOnShoot(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_shoot = true;
}

internal_f void
PlayerOnSelect(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_select = true;
}

internal_f void
PlayerOnCancel(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_cancel = true;
}

internal_f void
PlayerOnEndTurn(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_end_turn = true;
}

internal_f void
PlayerOnAdvance(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_advance = true;
}

internal_f void
PlayerOnInteract(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_interact = true;
}

internal_f void
PlayerOnDeck(void *context, void *payload)
{
	((game_state_t*)context)->controls.b_deck = true;
}

static const action_callback_desc_t k_player_actions[] =
{
	{ GameAction_MoveX, PlayerOnMoveX },
	{ GameAction_MoveY, PlayerOnMoveY },
	{ GameAction_Jump,  PlayerOnJump  },
	{ GameAction_Shoot, PlayerOnShoot },
	{ GameAction_Select, PlayerOnSelect },
	{ GameAction_Cancel, PlayerOnCancel },
	{ GameAction_EndTurn, PlayerOnEndTurn },
	{ GameAction_Advance, PlayerOnAdvance },
	{ GameAction_Interact, PlayerOnInteract },
	{ GameAction_Deck, PlayerOnDeck },
};

/////////////
/// The game

PROJECTPHOENIX_API GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	game_state_t *state = push_struct(&memory->permanent, game_state_t); // already zero
	ProgressStart(&state->progress);
	QuestManagerInit(&state->quest_manager, shared_data, &memory->transient);
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	action_manager_t *action_manager = SUBSYSTEM(shared_data, ActionManager);
	action_set_t *character = ActionManagerRegisterSetAsset(action_manager, event_manager, (char*)GAME_CHARACTER_SET,
	                                                         (action_name_desc_t*)k_game_action_names, ArrayCount(k_game_action_names));
	PlayerControllerSetActionSet(SUBSYSTEM(shared_data, PlayerController), action_manager, event_manager,
	                             SUBSYSTEM(shared_data, InputManager), character);
	ActionSetBindActions(character, event_manager, (action_callback_desc_t*)k_player_actions, ArrayCount(k_player_actions), state,
	                     EventOwner_Game);

	// Its game modes, its components' callbacks and what its blueprints call: each function gets the game's state.
	GameModuleRegister(memory, shared_data, state);
	LOG(LogGame, Log, "Game started");
}

PROJECTPHOENIX_API GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	TRACE(UpdateGameState);
	game_state_t *state = GameState(memory);
	state->seconds_played += dt;
	// A dialog first, whatever the mode: the presses it takes are not the mode's (it ticks right after this, with what is left).
	if(DialogIsActive(&state->dialog_player))
	{
		DialogUpdate(shared_data, &state->dialog_player, state->controls.b_advance, dt);
		GameControlsEndFrame(&state->controls);
	}
	// What the level is played with is in its mode, which the engine ticks right after this.
}

PROJECTPHOENIX_API GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	// The actors of before are gone: the engine possesses the new player and begins the new level's mode right after this. What was
	// being said is not of the new level.
	game_state_t *state = GameState(memory);
	DialogStop(shared_data, &state->dialog_player);
}

PROJECTPHOENIX_API GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	LOG(LogGame, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
