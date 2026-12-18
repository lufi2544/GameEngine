/* date = December 18th 2026 */

/* The input of a frame as data: the names of the keys and mouse buttons, input_t and the functions that read it. Nothing
 * here touches a global, so game.dll includes it too and reads the input_t the engine passes to GameUpdate (game_api.h).
 * Changing input_t = GAME_API_VERSION + 1: the DLL reads its bytes as they are.
 * Writing it (platform layer, tests) is the engine's: input.h. */

MY_ENUM()
enum InputKey : u8
{
    InputKey_None = 0,
	
    // Letters
    InputKey_A,
    InputKey_B,
    InputKey_C,
    InputKey_D,
    InputKey_E,
    InputKey_F,
    InputKey_G,
    InputKey_H,
    InputKey_I,
    InputKey_J,
    InputKey_K,
    InputKey_L,
    InputKey_M,
    InputKey_N,
    InputKey_O,
    InputKey_P,
    InputKey_Q,
    InputKey_R,
    InputKey_S,
    InputKey_T,
    InputKey_U,
    InputKey_V,
    InputKey_W,
    InputKey_X,
    InputKey_Y,
    InputKey_Z,
	
    // Numbers
    InputKey_Num0,
    InputKey_Num1,
    InputKey_Num2,
    InputKey_Num3,
    InputKey_Num4,
    InputKey_Num5,
    InputKey_Num6,
    InputKey_Num7,
    InputKey_Num8,
    InputKey_Num9,
	
    // Arrow Keys
    InputKey_Up,
    InputKey_Down,
    InputKey_Left,
    InputKey_Right,
	
    // Function keys, contiguous: the platform layer maps them as a range
    InputKey_F1,
    InputKey_F2,
    InputKey_F3,
    InputKey_F4,
    InputKey_F5,
    InputKey_F6,
    InputKey_F7,
    InputKey_F8,
    InputKey_F9,
    InputKey_F10,
    InputKey_F11,
    InputKey_F12,

    // Special Keys
    InputKey_Escape,
    InputKey_Enter,
    InputKey_Space,
    InputKey_Tab,
    InputKey_Backspace,
    InputKey_Shift,
    InputKey_Ctrl,
    InputKey_Alt,
    InputKey_Delete,
		
		
	InputKey_Num
};

enum enum_mouse_button : u8
{
	MouseButton_Left,
	MouseButton_Right,
	MouseButton_Middle,

	MouseButton_Num
};

struct input_mouse_t
{
	// Pixels of the window's drawing area (client area), origin at the top left corner, y going down.
	// Outside the window (while a button is held, the window keeps receiving the mouse) they can be negative
	// or bigger than the window.
	s32 x;
	s32 y;

	bool buttons[MouseButton_Num];
	bool buttons_pressed_this_frame[MouseButton_Num];
	bool buttons_released_this_frame[MouseButton_Num];

	f32 wheel; // notches turned this frame: > 0 away from the user, < 0 towards the user
};

/* Text typed this frame, in order: what the OS makes of the keys (layout, Shift, repeats while a key is held), not the
 * keys themselves. Printable ASCII (32..126, what the fonts have) and INPUT_TEXT_BACKSPACE, which repeats too and must
 * stay in order with the letters ("ab<-c" is "ac"). Enter, Esc and Tab are not text: use the just pressed keys. */
#define INPUT_TEXT_MAX       32 // per frame; more is dropped (nobody types 32 characters in 1/60 s)
#define INPUT_TEXT_BACKSPACE 8

struct input_text_t
{
	u8 chars[INPUT_TEXT_MAX];
	u32 count;
};

/* Besides "is it down now", every key and button remembers whether it went down / up during this frame. Comparing with
 * the previous frame's state would lose a fast click: pressed and released between two frames looks like "up" in both. */
struct input_t
{
	// One entry per key, indexed by InputKey (InputKey_None included, so InputKey_Num entries).
	bool keys[InputKey_Num];
	bool keys_pressed_this_frame[InputKey_Num];
	bool keys_released_this_frame[InputKey_Num];

	input_mouse_t mouse;
	input_text_t text;
};

global_f bool
InputIsKeyPressed(input_t *input, u8 key)
{
	MAYORANA_ASSERT(key < InputKey_Num);

	return input->keys[key];
}

/** The key went down this frame (true once per press, not every frame it is held). */
global_f bool
InputIsKeyJustPressed(input_t *input, u8 key)
{
	MAYORANA_ASSERT(key < InputKey_Num);

	return input->keys_pressed_this_frame[key];
}

/** The key went up this frame. */
global_f bool
InputIsKeyJustReleased(input_t *input, u8 key)
{
	MAYORANA_ASSERT(key < InputKey_Num);

	return input->keys_released_this_frame[key];
}

global_f bool
InputIsMouseButtonPressed(input_t *input, u8 button)
{
	MAYORANA_ASSERT(button < MouseButton_Num);

	return input->mouse.buttons[button];
}

/** The button went down this frame (a click shorter than a frame counts too). */
global_f bool
InputIsMouseButtonJustPressed(input_t *input, u8 button)
{
	MAYORANA_ASSERT(button < MouseButton_Num);

	return input->mouse.buttons_pressed_this_frame[button];
}

/** The button went up this frame. */
global_f bool
InputIsMouseButtonJustReleased(input_t *input, u8 button)
{
	MAYORANA_ASSERT(button < MouseButton_Num);

	return input->mouse.buttons_released_this_frame[button];
}
