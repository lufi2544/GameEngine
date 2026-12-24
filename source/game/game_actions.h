/* date = December 20th 2026 */

/* The game's actions and its sets (action_types.h): registered with the action manager when the game starts. An action is a
 * number of this enum; its name, only for the log and the debugger, comes from k_game_action_names. Here in a header for now;
 * one day in a file, read through the same ActionManagerRegisterSet. */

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

// Only for the log and the debugger: nothing looks for these texts.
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

static const action_set_desc_t k_character_set =
{
	"character", (action_name_desc_t*)k_game_action_names, GameAction_Num, // k_ tables are the only const
	{
		{ GameAction_MoveX, ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_D,  1.0f },
		                                                                { InputDevice_Keyboard, InputKey_A, -1.0f } } },
		{ GameAction_MoveY, ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_W,  1.0f },
		                                                                { InputDevice_Keyboard, InputKey_S, -1.0f } } },
		{ GameAction_Jump,  ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space } } },
		{ GameAction_Shoot, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Mouse,    MouseInput_Left } } },
		{ GameAction_Select, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Mouse,   MouseInput_Left } } },
		{ GameAction_Cancel, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Mouse,   MouseInput_Right },
		                                                                 { InputDevice_Keyboard, InputKey_Escape } } },
		{ GameAction_EndTurn, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Enter } } },
		{ GameAction_Advance, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space },
		                                                                  { InputDevice_Keyboard, InputKey_Enter },
		                                                                  { InputDevice_Mouse,    MouseInput_Left } } },
		{ GameAction_Interact, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_E } } },
		{ GameAction_Deck, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Tab } } },
	},
};
