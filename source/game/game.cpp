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
/// Its types: what the engine copies when it loads the DLL (game_types.h)

static const health_component_t      k_health_component_default      = { 10 };
static const unit_component_t        k_unit_component_default        = { UnitTeam_Player, 4, 1, 3, Card_Strike, Card_Strike, Card_Dash, Card_None };
static const battle_grid_component_t k_battle_grid_component_default = { 10, 8 };
static const obstacle_component_t    k_obstacle_component_default    = { 1, 1 };
static const dialog_trigger_component_t k_dialog_trigger_component_default = { SOFT_ASSET_NONE, 1.5f };

static const game_component_type_desc_t k_game_component_types[] =
{
	{ GameComponentType_Health,     "Health",     MetaType_health_component_t,      sizeof(health_component_t),      (void*)&k_health_component_default      },
	{ GameComponentType_Unit,       "Unit",       MetaType_unit_component_t,        sizeof(unit_component_t),        (void*)&k_unit_component_default        },
	{ GameComponentType_BattleGrid, "BattleGrid", MetaType_battle_grid_component_t, sizeof(battle_grid_component_t), (void*)&k_battle_grid_component_default },
	{ GameComponentType_Obstacle,   "Obstacle",   MetaType_obstacle_component_t,    sizeof(obstacle_component_t),    (void*)&k_obstacle_component_default    },
	{ GameComponentType_DialogTrigger, "DialogTrigger", MetaType_dialog_trigger_component_t, sizeof(dialog_trigger_component_t),
	  (void*)&k_dialog_trigger_component_default },
};
static_assert((ArrayCount(k_game_component_types)) == GameComponentType_End - GAME_COMPONENT_TYPE_FIRST,
              "One row per game component, in enum order");

// Its modes, by number and name: what a level names (game_mode "Battle") and the editor lists.
static const game_mode_type_desc_t k_game_mode_types[] =
{
	{ GameModeType_Explore, "Explore" },
	{ GameModeType_Battle,  "Battle"  },
};
static_assert((ArrayCount(k_game_mode_types)) == GameModeType_Num - 1, "One row per game mode (but None)");

// Its classes of asset (asset_types.h, game_assets.h): their files' word, folder, struct and lists.
static const game_asset_list_desc_t k_dialog_lists[] =
{
	{ "speakers", "speaker", MetaType_dialog_speaker_t },
	{ "lines",    "line",    MetaType_dialog_line_t    },
};

static const game_asset_type_desc_t k_game_asset_types[] =
{
	{ GameAssetType_Dialog, "Dialog", "dialogs", MetaType_dialog_asset_t, (game_asset_list_desc_t*)k_dialog_lists, ArrayCount(k_dialog_lists) },
};
static_assert((ArrayCount(k_game_asset_types)) == GameAssetType_End - GAME_ASSET_TYPE_FIRST, "One row per game asset class, in enum order");

GAME_EXPORT GAME_TYPES(GameTypes)
{
	// k_ tables are the only const: the casts live here, at the border.
	types->components = (game_component_type_desc_t*)k_game_component_types;
	types->component_count = ArrayCount(k_game_component_types);
	types->reflection = (type_definition**)all_type_definitions;
	types->reflection_count = ArrayCount(all_type_definitions);
	types->game_modes = (game_mode_type_desc_t*)k_game_mode_types;
	types->game_mode_count = ArrayCount(k_game_mode_types);
	types->game_mode_default = GameModeType_Explore;
	types->asset_types = (game_asset_type_desc_t*)k_game_asset_types;
	types->asset_type_count = ArrayCount(k_game_asset_types);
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
};

/////////////
/// What each mode does (game_mode_types.h): the engine ticks the one in use

static const game_mode_callbacks_desc_t k_game_mode_callbacks[] =
{
	{ GameModeType_Explore, sizeof(explore_state_t), ExploreModeBegin, ExploreModeUpdate, 0             },
	{ GameModeType_Battle,  sizeof(battle_state_t),  BattleModeBegin,  BattleModeUpdate,  BattleModeEnd },
};
static_assert(sizeof(explore_state_t) <= GAME_MODE_STATE_MAX_SIZE, "explore_state_t does not fit in the game mode block");
static_assert(sizeof(battle_state_t) <= GAME_MODE_STATE_MAX_SIZE, "battle_state_t does not fit in the game mode block");

/////////////
/// The game

GAME_EXPORT GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	game_state_t *state = push_struct(&memory->permanent, game_state_t); // already zero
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
	DialogStop(shared_data, &GameState(memory)->dialog_player);
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	LOG(LogGame, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
