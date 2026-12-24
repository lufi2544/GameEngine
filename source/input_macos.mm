/* date = December 19th 2026 */

/////////////////////
//// MACOS INPUT HANDLING
/* Keys and mouse of the engine's windows, from the events PlatformUpdate reads (platform_macos.mm). The same calls the Windows
 * layer makes (SetKeyState, SetMouseButtonState...). */

#define MACOS_SCROLL_POINTS_PER_NOTCH 10.0f // trackpad: points scrolled that count as one notch of a wheel

/* Cocoa's key codes (the physical key, whatever the layout; Carbon's kVK_* values) to ours. */
struct macos_key_desc_t
{
	u16 key_code;
	u8 input_key;
};

static const macos_key_desc_t k_macos_keys[] =
{
	{ 0x00, InputKey_A }, { 0x0B, InputKey_B }, { 0x08, InputKey_C }, { 0x02, InputKey_D }, { 0x0E, InputKey_E },
	{ 0x03, InputKey_F }, { 0x05, InputKey_G }, { 0x04, InputKey_H }, { 0x22, InputKey_I }, { 0x26, InputKey_J },
	{ 0x28, InputKey_K }, { 0x25, InputKey_L }, { 0x2E, InputKey_M }, { 0x2D, InputKey_N }, { 0x1F, InputKey_O },
	{ 0x23, InputKey_P }, { 0x0C, InputKey_Q }, { 0x0F, InputKey_R }, { 0x01, InputKey_S }, { 0x11, InputKey_T },
	{ 0x20, InputKey_U }, { 0x09, InputKey_V }, { 0x0D, InputKey_W }, { 0x07, InputKey_X }, { 0x10, InputKey_Y },
	{ 0x06, InputKey_Z },

	{ 0x1D, InputKey_Num0 }, { 0x12, InputKey_Num1 }, { 0x13, InputKey_Num2 }, { 0x14, InputKey_Num3 },
	{ 0x15, InputKey_Num4 }, { 0x17, InputKey_Num5 }, { 0x16, InputKey_Num6 }, { 0x1A, InputKey_Num7 },
	{ 0x1C, InputKey_Num8 }, { 0x19, InputKey_Num9 },

	{ 0x7E, InputKey_Up }, { 0x7D, InputKey_Down }, { 0x7B, InputKey_Left }, { 0x7C, InputKey_Right },

	{ 0x7A, InputKey_F1 }, { 0x78, InputKey_F2 }, { 0x63, InputKey_F3 }, { 0x76, InputKey_F4 }, { 0x60, InputKey_F5 },
	{ 0x61, InputKey_F6 }, { 0x62, InputKey_F7 }, { 0x64, InputKey_F8 }, { 0x65, InputKey_F9 }, { 0x6D, InputKey_F10 },
	{ 0x67, InputKey_F11 }, { 0x6F, InputKey_F12 },

	{ 0x35, InputKey_Escape },
	{ 0x24, InputKey_Enter }, { 0x4C, InputKey_Enter }, // Return, and Enter of the number pad
	{ 0x31, InputKey_Space },
	{ 0x30, InputKey_Tab },
	{ 0x33, InputKey_Backspace }, // the key Mac keyboards call "delete": it deletes backwards
	{ 0x75, InputKey_Delete },    // fn + delete: forwards
};

internal_f u8
MacOSTranslateKey(u16 key_code)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_macos_keys);
		++idx)
	{
		if(k_macos_keys[idx].key_code == key_code)
		{
			return k_macos_keys[idx].input_key;
		}
	}
	return InputKey_None;
}

/* The modifiers come as flags, not as keys. Cmd is our Ctrl (decided: Cmd+S, Cmd+Z, Cmd + drag, as in every Mac program);
 * the Ctrl key itself is nothing for the engine. */
struct macos_modifier_desc_t
{
	NSEventModifierFlags flag;
	u8 input_key;
};

static const macos_modifier_desc_t k_macos_modifiers[] =
{
	{ NSEventModifierFlagShift,   InputKey_Shift },
	{ NSEventModifierFlagCommand, InputKey_Ctrl  },
	{ NSEventModifierFlagOption,  InputKey_Alt   },
};

internal_f void
MacOSProcessModifiers(NSEventModifierFlags flags)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_macos_modifiers);
		++idx)
	{
		SetKeyState(k_macos_modifiers[idx].input_key, (flags & k_macos_modifiers[idx].flag) != 0);
	}
}

/** The text a key down typed (with the layout, Shift and the repeats), as WM_CHAR does on Windows. Not with Cmd held: that is
 * a shortcut, as Ctrl + letter is on Windows. Cocoa's backspace is 127 (DEL): ours is INPUT_TEXT_BACKSPACE. */
internal_f void
MacOSProcessText(NSEvent *event)
{
	if(([event modifierFlags] & NSEventModifierFlagCommand) != 0)
	{
		return;
	}
	NSString *characters = [event characters];
	NSUInteger count = [characters length];
	for(NSUInteger idx = 0;
		idx < count;
		++idx)
	{
		u32 character = (u32)[characters characterAtIndex:idx];
		if(character == 127)
		{
			character = INPUT_TEXT_BACKSPACE;
		}
		InputAddTextChar(character); // it ignores what is not printable ASCII (arrows, Enter, Esc...)
	}
}

/** Key events of the engine's windows. True if it was one: it is not passed on to Cocoa. */
internal_f b32
MacOSProcessKeyEvent(NSEvent *event)
{
	switch([event type])
	{
		case NSEventTypeKeyDown:
		{
			// Repeats while held come too: SetKeyState only counts real changes, the text takes them.
			SetKeyState(MacOSTranslateKey([event keyCode]), true);
			MacOSProcessText(event);
			return true;
		}

		case NSEventTypeKeyUp:
		{
			SetKeyState(MacOSTranslateKey([event keyCode]), false);
			return true;
		}

		case NSEventTypeFlagsChanged:
		{
			MacOSProcessModifiers([event modifierFlags]);
			return true;
		}

		default:
		{
			return false;
		}
	}
}

/** The mouse in pixels of the drawing area, origin top left: Cocoa's is bottom left, in points (one point is one pixel here,
 * window_macos.mm). Outside the window while a button is held, Cocoa keeps sending it, like Windows' capture. */
internal_f void
MacOSSetMousePosition(NSEvent *event)
{
	NSWindow *window = [event window];
	u32 found = WindowManagerFind(&g_engine->window_manager, (void*)window);
	if(found == WINDOW_NONE)
	{
		return;
	}
	g_engine->window_manager.mouse_window = found; // the position is in its pixels
	NSPoint point = [event locationInWindow];
	NSRect content = [[window contentView] frame];
	SetMousePosition((s32)F32Floor((f32)point.x), (s32)F32Floor((f32)(content.size.height - point.y)));
}

/** Mouse events of the engine's windows. They still go to Cocoa afterwards (moving the window by its title bar...). */
internal_f void
MacOSProcessMouseEvent(NSEvent *event)
{
	if(!g_engine || (WindowManagerFind(&g_engine->window_manager, (void*)[event window]) == WINDOW_NONE))
	{
		return;
	}

	switch([event type])
	{
		case NSEventTypeMouseMoved:
		case NSEventTypeLeftMouseDragged:
		case NSEventTypeRightMouseDragged:
		case NSEventTypeOtherMouseDragged:
		{
			MacOSSetMousePosition(event);
		}break;

		case NSEventTypeLeftMouseDown:
		case NSEventTypeLeftMouseUp:
		case NSEventTypeRightMouseDown:
		case NSEventTypeRightMouseUp:
		case NSEventTypeOtherMouseDown:
		case NSEventTypeOtherMouseUp:
		{
			NSEventType type = [event type];
			u8 button = MouseButton_Left;
			if((type == NSEventTypeRightMouseDown) || (type == NSEventTypeRightMouseUp))
			{
				button = MouseButton_Right;
			}
			else if((type == NSEventTypeOtherMouseDown) || (type == NSEventTypeOtherMouseUp))
			{
				button = MouseButton_Middle;
			}
			b32 b_is_pressed = (type == NSEventTypeLeftMouseDown) || (type == NSEventTypeRightMouseDown) ||
				(type == NSEventTypeOtherMouseDown);

			MacOSSetMousePosition(event);
			SetMouseButtonState(button, b_is_pressed);
		}break;

		case NSEventTypeScrollWheel:
		{
			// A wheel gives about 1 per notch; a trackpad gives points scrolled, MACOS_SCROLL_POINTS_PER_NOTCH make a notch.
			// > 0 = away from the user, like Windows (Cocoa's "natural" scrolling already turns it round if the user
			// chose it).
			f32 notches = (f32)[event scrollingDeltaY];
			if([event hasPreciseScrollingDeltas])
			{
				notches /= MACOS_SCROLL_POINTS_PER_NOTCH;
			}
			AddMouseWheel(notches);
		}break;

		default:
		{
		}break;
	}
}
