/* date = December 20th 2026 */

/* The game's configuration (config.h, category Game): what can change without building again, read from data/game.config when the
 * game starts (GameConfig, game.cpp) and reached with CONFIG(shared_data, Game). A section per struct; its fields' ranges in
 * k_game_config_fields (only what the reflection does not know: where each one is and its type come from it). */

MY_STRUCT()
struct game_config_battle_t
{
	MY_PROPERTY()
	u32 hand_seed;      // the shared deck's shuffle: the same seed, the same draws
	MY_PROPERTY()
	u32 plays_per_turn; // cards the heroes may play in a turn
	MY_PROPERTY()
	name_t game_mode;   // the GameMode asset of a fight that begins without another level (BattleRequest); none = the rules alone
};

MY_STRUCT()
struct game_config_dialog_t
{
	MY_PROPERTY()
	name_t widget; // where a dialog that has no widget of its own is said; none = DIALOG_WIDGET_DEFAULT
};

MY_STRUCT()
struct game_config_t
{
	MY_PROPERTY()
	game_config_battle_t battle;

	MY_PROPERTY()
	game_config_dialog_t dialog;
};

typedef game_config_t config_Game_t; // CONFIG(shared_data, Game)

static const game_config_t k_game_config_default = { { 0x9E3779B9u, 3, {} }, {} };

static const config_field_desc_t k_game_config_fields[] =
{
	//  path                   when              min  max
	{ "battle.hand_seed",      ConfigApply_Live, 1,   4294967295.0f },
	{ "battle.plays_per_turn", ConfigApply_Live, 1,   10            },
	{ "battle.game_mode",      ConfigApply_Live, 0,   0             },
	{ "dialog.widget",         ConfigApply_Live, 0,   0             },
};

/** The game's configuration in use; its defaults if the engine has none for it (a test that runs the game's code alone). */
internal_f game_config_t*
GameConfig(engine_shared_data_t *shared_data)
{
	game_config_t *config = CONFIG(shared_data, Game);
	return config ? config : (game_config_t*)&k_game_config_default; // the k_ table's const: cast here
}
