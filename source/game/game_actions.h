/* date = December 20th 2026 */

/* The game's action sets (action_types.h): registered with the action manager when the game starts. Here in a header for now;
 * one day in a file, read through the same ActionManagerRegisterSet. */

static const action_set_desc_t k_character_set =
{
	"character",
	{
		{ "move_x", ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_D,  1.0f },
		                                                        { InputDevice_Keyboard, InputKey_A, -1.0f } } },
		{ "move_y", ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_W,  1.0f },
		                                                        { InputDevice_Keyboard, InputKey_S, -1.0f } } },
		{ "jump",   ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space } } },
		{ "shoot",  ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Mouse,    MouseInput_Left } } },
	},
};
