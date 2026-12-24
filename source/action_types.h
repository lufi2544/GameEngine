/* date = December 20th 2026 */

/* Actions (action_manager.h): what the game does (jump, move_x), and the inputs that do it. Only types: game.dll binds to the
 * registered ones.
 *
 * The game's sets are assets (input_asset.h, ActionManagerRegisterSetAsset): what is below is what they become, and how a set is
 * made in code (the tests).
 *
 * An action is a number of the game's (its enum, never a string to compare); its name, only for the log and the debugger, comes from
 * a little table enum -> name. A set is a name, that table and its actions; an action, its number, how it is read and its bindings,
 * each one an (input type, key):
 *
 *     enum enum_game_action { GameAction_None, GameAction_Jump, GameAction_MoveX, GameAction_Num };
 *     static const action_name_desc_t k_game_action_names[] =
 *     {
 *         { GameAction_None, "none" }, { GameAction_Jump, "jump" }, { GameAction_MoveX, "move_x" },
 *     };
 *     static const action_set_desc_t k_character_set =
 *     {
 *         "character", (action_name_desc_t*)k_game_action_names, GameAction_Num,
 *         {
 *             { GameAction_Jump,  ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space },
 *                                                                             { InputDevice_Mouse,    MouseInput_Right } } },
 *             { GameAction_MoveX, ActionType_Axis,   ActionTrigger_Held,    { { InputDevice_Keyboard, InputKey_D,  1.0f },
 *                                                                             { InputDevice_Keyboard, InputKey_A, -1.0f } } },
 *         },
 *     };
 *
 * The lists end at the first empty one (action 0, a binding without a device): nothing to count. */

struct input_action_asset_t; // input_asset.h: the engine's

#define ACTION_MAX_BINDINGS    4  // per action
#define ACTION_SET_MAX_ACTIONS 16 // per set

MY_ENUM()
enum enum_action_type : u32
{
	ActionType_Button, // it happens (jump): when any of its bindings is in its trigger's phase, once per frame at most
	ActionType_Axis,   // a value (move_x): its bindings added every frame, a key down is its scale, an axis its value * scale

	ActionType_Num
};

/* When a button happens. An axis does not look at it. */
MY_ENUM()
enum enum_action_trigger : u32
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

/* An action's name, for the log and the debugger: a row of the game's table enum -> name. */
struct action_name_desc_t
{
	u32 action;   // the game's enum
	char *name;
};

struct action_desc_t
{
	u32 action;   // the game's enum; 0 ends the list
	u32 type;     // enum_action_type
	u32 trigger;  // enum_action_trigger
	action_binding_t bindings[ACTION_MAX_BINDINGS];
};

struct action_set_desc_t
{
	char *name;                       // for the log and the debugger
	action_name_desc_t *action_names; // the names of its actions (any order); copied when registered
	u32 action_name_count;
	action_desc_t actions[ACTION_SET_MAX_ACTIONS];
};

/* What the game does with an action: its callback, bound to the action's on_action (ActionSetBindActions). */
struct action_callback_desc_t
{
	u32 action;                 // the game's enum
	event_callback_t *callback; // gets the context given and an action_value_t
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
	u32 action;         // the game's enum
	name_t name;     // for the log
	u32 type;
	u32 trigger;
	action_binding_t bindings[ACTION_MAX_BINDINGS];
	u32 binding_count;
	input_action_asset_t *asset; // where it comes from: looked at every frame, it may be edited while the game runs; 0 = made in code
	u32 on_action;      // its event (event_manager.h): broadcast with an action_value_t
	// This frame's, while the input comes (the action manager's).
	b32 b_happened;
	b32 b_down;
	f32 axis;
	f32 last_axis;      // last frame's: an axis says 0 once, the frame it goes back to it
};

struct action_set_t
{
	name_t name;
	action_t actions[ACTION_SET_MAX_ACTIONS];
	u32 count;
};
