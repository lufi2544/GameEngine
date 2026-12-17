

////////////////////////////////////
/// Main Input file for the engine 
///////////////////////////////////

#define INPUT_DEBUG 1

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
		
		
	InputKey_Num
};


/* Input state, written by the engine thread only (the platform layer runs in PlatformUpdate, on the engine thread).
 *
 * Besides "is it down now", every key and button remembers whether it went down / up during this frame.
 * Comparing with the previous frame's state would lose a fast click: pressed and released between two frames
 * looks like "up" in both. InputBeginFrame clears those per frame flags before the platform messages are read.
 *
 * The tests write this state through SetKeyState / SetMouseButtonState, the same calls the platform layer uses. */

// One entry per key, indexed by InputKey (InputKey_None included, so InputKey_Num entries).
global bool g_input[InputKey_Num];
global bool g_input_pressed_this_frame[InputKey_Num];
global bool g_input_released_this_frame[InputKey_Num];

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

global input_mouse_t g_input_mouse;

/** Engine thread, at the start of every frame before the platform messages: forgets the per frame events. */
global_f void
InputBeginFrame()
{
	for(u32 idx = 0;
		idx < InputKey_Num;
		++idx)
	{
		g_input_pressed_this_frame[idx] = false;
		g_input_released_this_frame[idx] = false;
	}

	for(u32 idx = 0;
		idx < MouseButton_Num;
		++idx)
	{
		g_input_mouse.buttons_pressed_this_frame[idx] = false;
		g_input_mouse.buttons_released_this_frame[idx] = false;
	}

	g_input_mouse.wheel = 0.0f;
}

global_f bool
IsKeyPressed(u8 key)
{
	assert(key < ArrayCount(g_input));

	return g_input[key];
}

/** The key went down this frame (true once per press, not every frame it is held). */
global_f bool
IsKeyJustPressed(u8 key)
{
	assert(key < ArrayCount(g_input));

	return g_input_pressed_this_frame[key];
}

/** The key went up this frame. */
global_f bool
IsKeyJustReleased(u8 key)
{
	assert(key < ArrayCount(g_input));

	return g_input_released_this_frame[key];
}

global_f void
SetKeyState(u8 key, bool b_is_pressed)
{
	assert(key < ArrayCount(g_input));

	// Windows repeats key down while a key is held: only real changes count as a press.
	if(g_input[key] == b_is_pressed)
	{
		return;
	}

	g_input[key] = b_is_pressed;
	if(b_is_pressed)
	{
		g_input_pressed_this_frame[key] = true;
	}
	else
	{
		g_input_released_this_frame[key] = true;
	}

#if INPUT_DEBUG
	if(b_is_pressed)
	{
		MAYORANA_LOG("Input %u presses", key);
	}
	else
	{
		MAYORANA_LOG("Input %u release", key);
	}
#endif // INPUT_DEBUG

}

global_f bool
IsMouseButtonPressed(u8 button)
{
	assert(button < MouseButton_Num);

	return g_input_mouse.buttons[button];
}

/** The button went down this frame (a click shorter than a frame counts too). */
global_f bool
IsMouseButtonJustPressed(u8 button)
{
	assert(button < MouseButton_Num);

	return g_input_mouse.buttons_pressed_this_frame[button];
}

/** The button went up this frame. */
global_f bool
IsMouseButtonJustReleased(u8 button)
{
	assert(button < MouseButton_Num);

	return g_input_mouse.buttons_released_this_frame[button];
}

global_f void
SetMouseButtonState(u8 button, bool b_is_pressed)
{
	assert(button < MouseButton_Num);

	if(g_input_mouse.buttons[button] == b_is_pressed)
	{
		return;
	}

	g_input_mouse.buttons[button] = b_is_pressed;
	if(b_is_pressed)
	{
		g_input_mouse.buttons_pressed_this_frame[button] = true;
	}
	else
	{
		g_input_mouse.buttons_released_this_frame[button] = true;
	}
}

global_f void
SetMousePosition(s32 x, s32 y)
{
	g_input_mouse.x = x;
	g_input_mouse.y = y;
}

/** notches > 0 away from the user. Several wheel events in one frame add up. */
global_f void
AddMouseWheel(f32 notches)
{
	g_input_mouse.wheel += notches;
}

/** Mouse position in pixels of the drawing area, origin at the top left. */
global_f void
InputMousePosition(s32 *x, s32 *y)
{
	*x = g_input_mouse.x;
	*y = g_input_mouse.y;
}

/** Wheel notches turned this frame, > 0 away from the user. */
global_f f32
InputMouseWheel()
{
	return g_input_mouse.wheel;
}

/** Everything up, as if the user let go of every key and button. For when the window loses the focus: the key up
 * messages go to another window then, and without this a key held while alt-tabbing would stay down forever. */
global_f void
InputReleaseAll()
{
	for(u32 idx = 0;
		idx < InputKey_Num;
		++idx)
	{
		SetKeyState((u8)idx, false);
	}

	for(u32 idx = 0;
		idx < MouseButton_Num;
		++idx)
	{
		SetMouseButtonState((u8)idx, false);
	}
}

internal_f void
HandleInput()
{
	if(IsKeyPressed(InputKey_Escape))
	{
		g_engine->is_running = false;
	}

	if(IsKeyJustPressed(InputKey_F12))
	{
		EngineRequestScreenshotNextName(g_engine);
	}

	// F2: next render view (normal -> ids -> normal).
	if(IsKeyJustPressed(InputKey_F2))
	{
		g_engine->view = (g_engine->view + 1) % RenderView_Num;
	}
	
	// G: debug grid overlay on / off.
	if(IsKeyJustPressed(InputKey_G))
	{
		g_engine->b_debug_grid = !g_engine->b_debug_grid;
	}
}