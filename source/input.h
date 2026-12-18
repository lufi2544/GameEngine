

////////////////////////////////////
/// Main Input file for the engine 
///////////////////////////////////

#define INPUT_DEBUG 1

#include "input_keys.h"


/* The input state (input_t, input_keys.h), written by the engine thread only (the platform layer runs in
 * PlatformUpdate, on the engine thread). InputBeginFrame clears the per frame flags before the platform messages are
 * read. The engine's code reads it with the functions below; game.dll gets &g_input in GameUpdate.
 *
 * The tests write this state through SetKeyState / SetMouseButtonState, the same calls the platform layer uses. */
global input_t g_input;

/** Engine thread, at the start of every frame before the platform messages: forgets the per frame events. */
global_f void
InputBeginFrame()
{
	for(u32 idx = 0;
		idx < InputKey_Num;
		++idx)
	{
		g_input.keys_pressed_this_frame[idx] = false;
		g_input.keys_released_this_frame[idx] = false;
	}

	for(u32 idx = 0;
		idx < MouseButton_Num;
		++idx)
	{
		g_input.mouse.buttons_pressed_this_frame[idx] = false;
		g_input.mouse.buttons_released_this_frame[idx] = false;
	}

	g_input.mouse.wheel = 0.0f;
	g_input.text.count = 0;
}

global_f bool
IsKeyPressed(u8 key)
{
	return InputIsKeyPressed(&g_input, key);
}

/** The key went down this frame (true once per press, not every frame it is held). */
global_f bool
IsKeyJustPressed(u8 key)
{
	return InputIsKeyJustPressed(&g_input, key);
}

/** The key went up this frame. */
global_f bool
IsKeyJustReleased(u8 key)
{
	return InputIsKeyJustReleased(&g_input, key);
}

global_f void
SetKeyState(u8 key, bool b_is_pressed)
{
	MAYORANA_ASSERT(key < InputKey_Num);

	// Windows repeats key down while a key is held: only real changes count as a press.
	if(g_input.keys[key] == b_is_pressed)
	{
		return;
	}

	g_input.keys[key] = b_is_pressed;
	if(b_is_pressed)
	{
		g_input.keys_pressed_this_frame[key] = true;
	}
	else
	{
		g_input.keys_released_this_frame[key] = true;
	}

#if INPUT_DEBUG
	if(b_is_pressed)
	{
		LOG(LogInput, Verbose, "Input %u presses", key);
	}
	else
	{
		LOG(LogInput, Verbose, "Input %u release", key);
	}
#endif // INPUT_DEBUG

}

global_f bool
IsMouseButtonPressed(u8 button)
{
	return InputIsMouseButtonPressed(&g_input, button);
}

/** The button went down this frame (a click shorter than a frame counts too). */
global_f bool
IsMouseButtonJustPressed(u8 button)
{
	return InputIsMouseButtonJustPressed(&g_input, button);
}

/** The button went up this frame. */
global_f bool
IsMouseButtonJustReleased(u8 button)
{
	return InputIsMouseButtonJustReleased(&g_input, button);
}

global_f void
SetMouseButtonState(u8 button, bool b_is_pressed)
{
	MAYORANA_ASSERT(button < MouseButton_Num);

	if(g_input.mouse.buttons[button] == b_is_pressed)
	{
		return;
	}

	g_input.mouse.buttons[button] = b_is_pressed;
	if(b_is_pressed)
	{
		g_input.mouse.buttons_pressed_this_frame[button] = true;
	}
	else
	{
		g_input.mouse.buttons_released_this_frame[button] = true;
	}
}

global_f void
SetMousePosition(s32 x, s32 y)
{
	g_input.mouse.x = x;
	g_input.mouse.y = y;
}

/** notches > 0 away from the user. Several wheel events in one frame add up. */
global_f void
AddMouseWheel(f32 notches)
{
	g_input.mouse.wheel += notches;
}

/** Mouse position in pixels of the drawing area, origin at the top left. */
global_f void
InputMousePosition(s32 *x, s32 *y)
{
	*x = g_input.mouse.x;
	*y = g_input.mouse.y;
}

/** Wheel notches turned this frame, > 0 away from the user. */
global_f f32
InputMouseWheel()
{
	return g_input.mouse.wheel;
}

/** A character the OS typed (platform layer, tests). Anything that is not printable ASCII or a backspace is ignored:
 * control characters (Ctrl+S gives 19), Enter, Esc, Tab, and letters the fonts do not have. */
global_f void
InputAddTextChar(u32 c)
{
	b32 b_printable = (c >= 32) && (c <= 126);
	if(!b_printable && (c != INPUT_TEXT_BACKSPACE))
	{
		return;
	}
	if(g_input.text.count >= INPUT_TEXT_MAX)
	{
		return;
	}
	g_input.text.chars[g_input.text.count++] = (u8)c;
}

/** This frame's text, in order (see input_text_t). */
global_f u8*
InputText(u32 *count)
{
	*count = g_input.text.count;
	return g_input.text.chars;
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
