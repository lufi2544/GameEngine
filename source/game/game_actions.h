/* date = December 20th 2026 */

/* The game's actions: a number of this enum each. What presses them is not here but in their assets (data/input/, input_asset.h): the
 * file of an action is called as its name in k_game_action_names ("jump.asset"), and a set says which ones there are.
 *
 * A new one: its number, its name, its callback (k_player_actions, game.cpp), and in the editor its InputAction, added to the set. */

enum enum_game_action
{
	GameAction_None,  // 0: ends a list
	GameAction_MoveX,
	GameAction_MoveY,
	GameAction_Jump,
	GameAction_Shoot,
	GameAction_Select,  // pick what is under the mouse (a battle's unit, a tile)
	GameAction_Cancel,  // let it go
	GameAction_EndTurn,
	GameAction_Advance, // a dialog: the rest of the line, or the next one
	GameAction_Interact, // talk to whoever is near (a DialogTrigger), or go through a Door
	GameAction_Deck,     // the player's cards, open and closed

	GameAction_Num
};

// The file of each one, without its extension; and what the log says.
static const action_name_desc_t k_game_action_names[] =
{
	{ GameAction_None,  "none"   },
	{ GameAction_MoveX, "move_x" },
	{ GameAction_MoveY, "move_y" },
	{ GameAction_Jump,  "jump"   },
	{ GameAction_Shoot, "shoot"  },
	{ GameAction_Select, "select" },
	{ GameAction_Cancel, "cancel" },
	{ GameAction_EndTurn, "end_turn" },
	{ GameAction_Advance, "advance" },
	{ GameAction_Interact, "interact" },
	{ GameAction_Deck, "deck" },
};
static_assert((ArrayCount(k_game_action_names)) == GameAction_Num, "Every game action needs its name, in enum order");

// Its actions and what presses each one: edited in the editor (input_asset.h).
#define GAME_CHARACTER_SET "../data/input/character.asset"
