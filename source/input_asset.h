/* date = December 24th 2026 */

/* The game's input as Data Assets, edited in the Data Asset Inspector:
 *
 *     data/input/jump.asset        asset InputAction { type ActionType_Button trigger ActionTrigger_Pressed bindings { ... } }
 *     data/input/character.asset   asset ActionSet { actions { "../data/input/jump.asset" "../data/input/move_x.asset" } }
 *
 * An action is called as its file ("jump"): the game says which number that is (action_name_desc_t) when it registers the set
 * (ActionManagerRegisterSetAsset, action_manager.h), and from there on it only uses the number.
 *
 * A binding has a member for the codes of each device, and only its device's counts: the inspector shows only that one
 * (k_editor_member_conditions, editor.cpp). A new device = its member here, its case in InputBindingRead and its row there. */

MY_STRUCT()
struct input_binding_t
{
	MY_PROPERTY()
	enum_input_device device; // None: empty

	MY_PROPERTY()
	InputKey key;             // the Keyboard's

	MY_PROPERTY()
	enum_mouse_input mouse;   // the Mouse's

	MY_PROPERTY()
	f32 scale;                // an axis: what a key adds, or what the device's axis is multiplied by. 0 = 1
};

/* All zero is a button that happens when it is pressed, with nothing that presses it. */
MY_STRUCT()
struct input_action_asset_t
{
	MY_PROPERTY()
	enum_action_type type;

	MY_PROPERTY()
	enum_action_trigger trigger; // a button's

	MY_PROPERTY()
	input_binding_t bindings[ACTION_MAX_BINDINGS];
};

MY_STRUCT()
struct action_set_asset_t
{
	MY_PROPERTY()
	soft_asset_t actions[ACTION_SET_MAX_ACTIONS]; // InputAction assets
};
