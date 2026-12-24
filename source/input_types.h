/* date = December 20th 2026 */

/* What the input manager says happened (input_manager.h): only types, so game.dll includes it too. A device (keyboard, mouse;
 * one day a gamepad) has its codes: the keyboard's are InputKey (input_keys.h), the mouse's enum_mouse_input. An action's
 * bindings name a device and a code (action_types.h). */

MY_ENUM()
enum enum_input_device : u32
{
	InputDevice_None,     // 0: an empty binding, the end of a list
	InputDevice_Keyboard, // codes: InputKey
	InputDevice_Mouse,    // codes: enum_mouse_input

	InputDevice_Num
};

/* The mouse's codes: its buttons (bool) in enum_mouse_button's order, then its axes (float). */
MY_ENUM()
enum enum_mouse_input : u32
{
	MouseInput_Left,
	MouseInput_Right,
	MouseInput_Middle,
	MouseInput_MoveX, // pixels it moved this frame, to the right
	MouseInput_MoveY, // pixels it moved this frame, down (the window's y)
	MouseInput_Wheel, // notches this frame, away from the user

	MouseInput_Num
};

enum enum_input_value_type
{
	InputValue_Bool,  // keys and buttons
	InputValue_Float, // axes

	InputValue_Num
};

enum enum_input_phase
{
	InputPhase_Pressed,  // went down this frame
	InputPhase_Held,     // still down, every frame after the one it went down in
	InputPhase_Released, // went up this frame
	InputPhase_Axis,     // an axis moved this frame: f_value says how much

	InputPhase_Num
};

/* The payload of a device's event: one of these for each thing that happened this frame. */
struct input_event_t
{
	u32 device;  // enum_input_device
	u32 code;    // InputKey, enum_mouse_input...
	u32 type;    // enum_input_value_type
	u32 phase;   // enum_input_phase
	b32 b_value; // a key or a button: down
	f32 f_value; // an axis: how much
};
