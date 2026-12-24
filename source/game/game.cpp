/* date = December 18th 2026 */

#include "game/game_actions.h"

// The state is always at the start of the permanent memory: GameInit puts it there.
internal_f game_state_t*
GameState(game_memory_t *memory)
{
	return (game_state_t*)memory->permanent.data;
}

GAME_EXPORT GAME_API_INFO(GameApiInfo)
{
	*info = GameApiInfoOfThisBuild();
}

/////////////
/// Its types: what the engine copies when it loads the DLL (game_module_data.h)

// Every type it declares (k_game_types) is generated from its structs (MY_STRUCT(Component=...), MY_STRUCT(DataAsset=...)), at the end of
// its reflection.

// Its modes, by number and name: what a level names (game_mode "Battle") and the editor lists.
static const game_mode_type_desc_t k_game_mode_types[] =
{
	{ GameModeType_Explore, "Explore" },
	{ GameModeType_Battle,  "Battle"  },
};
static_assert((ArrayCount(k_game_mode_types)) == GameModeType_Num - 1, "One row per game mode (but None)");

GAME_EXPORT GAME_MODULE_DATA(GameModuleData)
{
	// k_ tables are the only const: the casts live here, at the border.
	types->types = (class_desc_t*)k_game_types;
	types->type_count = ArrayCount(k_game_types);
	types->reflection = (type_definition**)all_type_definitions;
	types->reflection_count = ArrayCount(all_type_definitions);
	types->game_modes = (game_mode_type_desc_t*)k_game_mode_types;
	types->game_mode_count = ArrayCount(k_game_mode_types);
	types->game_mode_default = GameModeType_Explore;
	types->functions = (blueprint_function_desc_t*)k_game_functions;
	types->function_count = ArrayCount(k_game_functions);
}

/////////////
/// Its performance budgets (game_perf_budgets.h): only data, asked when the DLL is loaded

GAME_EXPORT GAME_PERF_BUDGETS(GamePerfBudgets)
{
	budgets->budgets = (perf_budget_desc_t*)k_game_perf_budgets; // the k_ table's const: cast here, at the border
	budgets->count = ArrayCount(k_game_perf_budgets);
}

/////////////
/// Its configuration (game_config.h): which of its types, its defaults and its fields; asked when the game starts

GAME_EXPORT GAME_CONFIG(GameConfig)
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
/// What each mode does (game_mode_types.h): the engine ticks the one in use

static const game_mode_callbacks_desc_t k_game_mode_callbacks[] =
{
	{ GameModeType_Explore, sizeof(explore_state_t), ExploreModeBegin, ExploreModeUpdate, ExploreModeEnd },
	{ GameModeType_Battle,  sizeof(battle_state_t),  BattleModeBegin,  BattleModeUpdate,  BattleModeEnd  },
};
static_assert(sizeof(explore_state_t) <= GAME_MODE_STATE_MAX_SIZE, "explore_state_t does not fit in the game mode block");
static_assert(sizeof(battle_state_t) <= GAME_MODE_STATE_MAX_SIZE, "battle_state_t does not fit in the game mode block");

/////////////
/// The game

GAME_EXPORT GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	game_state_t *state = push_struct(&memory->permanent, game_state_t); // already zero
	ProgressStart(&state->progress);
	QuestManagerInit(&state->quest_manager, shared_data, &memory->transient);
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	action_manager_t *action_manager = SUBSYSTEM(shared_data, ActionManager);
	action_set_t *character = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_character_set);
	PlayerControllerSetActionSet(SUBSYSTEM(shared_data, PlayerController), action_manager, event_manager,
	                             SUBSYSTEM(shared_data, InputManager), character);
	ActionSetBindActions(character, event_manager, (action_callback_desc_t*)k_player_actions, ArrayCount(k_player_actions), state,
	                     EventOwner_Game);

	// The modes' states share one block, from the permanent memory: the manager zeroes it for each one. Their temporary memory: the
	// game's.
	void *mode_memory = push_size(&memory->permanent, GAME_MODE_STATE_MAX_SIZE);
	GameModeManagerRegister(SUBSYSTEM(shared_data, GameModeManager), (game_mode_callbacks_desc_t*)k_game_mode_callbacks,
	                        ArrayCount(k_game_mode_callbacks), mode_memory, GAME_MODE_STATE_MAX_SIZE, &memory->transient, state);

	// The code of what its blueprints call (what they are was declared in GameModuleData): each one gets the game's state as context.
	BlueprintManagerRegister(SUBSYSTEM(shared_data, BlueprintManager), (blueprint_function_code_t*)k_game_function_code,
	                         ArrayCount(k_game_function_code), state);
	LOG(LogGame, Log, "Game started");
}

GAME_EXPORT GAME_UPDATE(GameUpdate)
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

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	// The actors of before are gone: the engine possesses the new player and begins the new level's mode right after this. What was
	// being said is not of the new level.
	game_state_t *state = GameState(memory);
	DialogStop(shared_data, &state->dialog_player);
	// Who is in it depends on what has happened.
	StoryApplyGates(shared_data, &memory->transient, &state->progress);
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	LOG(LogGame, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
