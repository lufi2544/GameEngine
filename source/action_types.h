/* date = December 20th 2026 */

/* Actions (action_manager.h): what the game does ("jump", "move_x"), and the inputs that do it. Only types: game.dll declares
 * its sets with them and reads the registered ones.
 *
 * A set is a name and its actions; an action, a name, how it is read and its bindings, each one an (input type, key):
 *
 *     static const action_set_desc_t k_character_set =
 *     {
 *         "character",
 *         {
 *             { "jump",   ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space },
 *                                                                     { InputDevice_Mouse,    MouseInput_Right } } },
 *             { "move_x", ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_D,  1.0f },
 *                                                                     { InputDevice_Keyboard, InputKey_A, -1.0f } } },
 *         },
 *     };
 *
 * The lists end at the first empty one (an action without a name, a binding without a device): nothing to count. One day the
 * sets come from a file, through the same RegisterSet. */

#define ACTION_MAX_BINDINGS    4  // per action
#define ACTION_SET_MAX_ACTIONS 16 // per set

enum enum_action_type
{
	ActionType_Button, // it happens (jump): when any of its bindings is in its trigger's phase, once per frame at most
	ActionType_Axis,   // a value (move_x): its bindings added every frame, a key down is its scale, an axis its value * scale

	ActionType_Num
};

/* When a button happens. An axis does not look at it. */
enum enum_action_trigger
{
	ActionTrigger_Pressed,  // the frame it goes down
	ActionTrigger_Released, // the frame it goes up
	ActionTrigger_Held,     // every frame it is down, the first one too

	ActionTrigger_Num
};

/* An (input type, key) that does the action. */
struct action_binding_t
{
	u32 device; // enum_input_device; InputDevice_None ends the list
	u32 code;   // InputKey, enum_mouse_input...
	f32 scale;  // an axis: what this binding adds (a key: this; an axis: its value times this). 0 = 1
};

struct action_desc_t
{
	char *name;   // 0 ends the list
	u32 type;     // enum_action_type
	u32 trigger;  // enum_action_trigger
	action_binding_t bindings[ACTION_MAX_BINDINGS];
};

struct action_set_desc_t
{
	char *name;
	action_desc_t actions[ACTION_SET_MAX_ACTIONS];
};

/* The payload of an action's on_action. */
struct action_value_t
{
	b32 b_pressed; // a button: down (false when its trigger is Released); an axis: not 0
	f32 value;     // an axis: the sum of its bindings; a button: 1 or 0
};

/* A registered action: a copy of its desc, with its event. Bind to on_action to know when it happens. */
struct action_t
{
	string_t *name;
	u32 type;
	u32 trigger;
	action_binding_t bindings[ACTION_MAX_BINDINGS];
	u32 binding_count;
	u32 on_action;      // its event (event_manager.h): broadcast with an action_value_t
	// This frame's, while the input comes (the action manager's).
	b32 b_happened;
	b32 b_down;
	f32 axis;
	f32 last_axis;      // last frame's: an axis says 0 once, the frame it goes back to it
};

struct action_set_t
{
	string_t *name;
	action_t actions[ACTION_SET_MAX_ACTIONS];
	u32 count;
};
