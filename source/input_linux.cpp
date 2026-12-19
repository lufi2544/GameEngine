/* date = December 19th 2026 */

#include "window_linux.h"

/////////////////////
//// LINUX INPUT HANDLING (X11)

/* X11 gives a keycode (which key of the keyboard) and, through the layout, its symbols (what is written on it). Windows gives
 * the key by what it says in the layout, without Shift: the same is done here, so a shortcut is on the same letter. */

struct linux_key_desc_t
{
	KeySym symbol;
	u8 key;
};

static const linux_key_desc_t k_linux_keys[] =
{
	{ XK_Up,        InputKey_Up        },
	{ XK_Down,      InputKey_Down      },
	{ XK_Left,      InputKey_Left      },
	{ XK_Right,     InputKey_Right     },
	{ XK_Escape,    InputKey_Escape    },
	{ XK_Return,    InputKey_Enter     },
	{ XK_space,     InputKey_Space     },
	{ XK_Tab,       InputKey_Tab       },
	{ XK_BackSpace, InputKey_Backspace },
	{ XK_Shift_L,   InputKey_Shift     },
	{ XK_Shift_R,   InputKey_Shift     },
	{ XK_Control_L, InputKey_Ctrl      },
	{ XK_Control_R, InputKey_Ctrl      },
	{ XK_Alt_L,     InputKey_Alt       },
	{ XK_Alt_R,     InputKey_Alt       },
	{ XK_Delete,    InputKey_Delete    },

	// The keypad without Num Lock, as on Windows. With it, its symbols are others (XK_KP_8...) and it is no key of ours.
	{ XK_KP_Up,     InputKey_Up        },
	{ XK_KP_Down,   InputKey_Down      },
	{ XK_KP_Left,   InputKey_Left      },
	{ XK_KP_Right,  InputKey_Right     },
	{ XK_KP_Delete, InputKey_Delete    },
	{ XK_KP_Enter,  InputKey_Enter     },
};

#define LINUX_KEYCODES_NUM 256 // X11 keycodes are 8..255

// Which key each keycode pressed. A release looks here and not at the layout: if Num Lock or the layout changed while it was
// held, the layout would give another key and this one would stay down forever. Engine thread.
global u8 g_linux_keys_down[LINUX_KEYCODES_NUM];

internal_f u8
TranslateLinuxSymbol(KeySym symbol)
{
	// The contiguous ranges, like in InputKey.
	if((symbol >= XK_a) && (symbol <= XK_z))
	{
		return (u8)(InputKey_A + (symbol - XK_a));
	}
	if((symbol >= XK_A) && (symbol <= XK_Z))
	{
		return (u8)(InputKey_A + (symbol - XK_A));
	}
	if((symbol >= XK_0) && (symbol <= XK_9))
	{
		return (u8)(InputKey_Num0 + (symbol - XK_0));
	}
	if((symbol >= XK_F1) && (symbol <= XK_F12))
	{
		return (u8)(InputKey_F1 + (symbol - XK_F1));
	}

	for(u32 idx = 0;
		idx < ArrayCount(k_linux_keys);
		++idx)
	{
		if(k_linux_keys[idx].symbol == symbol)
		{
			return k_linux_keys[idx].key;
		}
	}
	return InputKey_None;
}

/** A layout (group) of the keyboard: what the key says without Shift, or with it (the digits of a French keyboard). */
internal_f u8
TranslateLinuxKeyInGroup(u32 keycode, u32 group)
{
	u8 key = TranslateLinuxSymbol(XkbKeycodeToKeysym(g_x11.display, (KeyCode)keycode, (int)group, 0));
	if(key == InputKey_None)
	{
		key = TranslateLinuxSymbol(XkbKeycodeToKeysym(g_x11.display, (KeyCode)keycode, (int)group, 1));
	}
	return key;
}

internal_f u8
TranslateLinuxInputKey(XKeyEvent *event)
{
	KeySym typed = NoSymbol;
	unsigned int used_modifiers = 0;
	XkbLookupKeySym(g_x11.display, (KeyCode)event->keycode, event->state, &used_modifiers, &typed);
	u8 key = TranslateLinuxSymbol(typed);
	if((key != InputKey_None) || IsKeypadKey(typed))
	{
		return key;
	}

	u32 group = XkbGroupForCoreState(event->state);
	key = TranslateLinuxKeyInGroup(event->keycode, group);
	if(key != InputKey_None)
	{
		return key;
	}

	// A layout without Latin letters (Russian, Greek...): the key says what it says in the user's other layout. Only then: with a
	// Latin one, its ';' could be a letter of the other.
	KeySym symbol = XkbKeycodeToKeysym(g_x11.display, (KeyCode)event->keycode, (int)group, 0);
	b32 b_other_alphabet = ((symbol >= 0x400) && (symbol < 0xFE00)) || (symbol >= 0x1000400);
	for(u32 other = 0;
		b_other_alphabet && (other < XkbNumKbdGroups) && (key == InputKey_None);
		++other)
	{
		key = TranslateLinuxKeyInGroup(event->keycode, other);
	}
	return key;
}

/** KeyPress also comes while the key is held, as on Windows: SetKeyState filters it, and the text repeats. */
internal_f void
ProcessLinuxInputKey(XKeyEvent *event, b32 b_is_pressed)
{
	u32 keycode = event->keycode % LINUX_KEYCODES_NUM;
	if(!b_is_pressed)
	{
		SetKeyState(g_linux_keys_down[keycode], false);
		g_linux_keys_down[keycode] = InputKey_None;
		return;
	}

	// With Alt held the keys are the system's (Alt+Tab...), and F10 is ours: what Windows does.
	b32 b_alt = (event->state & Mod1Mask) != 0;
	u8 key = TranslateLinuxInputKey(event);
	if((key != InputKey_None) && (!b_alt || (key == InputKey_F10)))
	{
		g_linux_keys_down[keycode] = key;
		SetKeyState(key, true);
	}

	// The text: what the layout makes of the key with Shift, AltGr... With Ctrl or Alt it is a shortcut. An accent key gives
	// nothing and the letter after it comes without accent: the fonts are ASCII only.
	if(!b_alt && !(event->state & ControlMask))
	{
		char text[8];
		s32 count = XLookupString(event, text, sizeof(text), 0, 0);
		for(s32 idx = 0;
			idx < count;
			++idx)
		{
			InputAddTextChar((u8)text[idx]);
		}
	}
}

/** Pixels of the window, signed. While a button is held the server keeps sending the mouse to the window where it went down, also
 * outside it: the SetCapture of Windows comes for free. */
internal_f void
ProcessLinuxMouseButton(XButtonEvent *event, b32 b_is_pressed)
{
	SetMousePosition(event->x, event->y);
	switch(event->button)
	{
		case Button1:
		{
			SetMouseButtonState(MouseButton_Left, b_is_pressed);
		}break;

		case Button2:
		{
			SetMouseButtonState(MouseButton_Middle, b_is_pressed);
		}break;

		case Button3:
		{
			SetMouseButtonState(MouseButton_Right, b_is_pressed);
		}break;

		// The wheel: in X11 each notch is a click of button 4 (away from the user) or 5.
		case Button4:
		{
			if(b_is_pressed)
			{
				AddMouseWheel(1.0f);
			}
		}break;

		case Button5:
		{
			if(b_is_pressed)
			{
				AddMouseWheel(-1.0f);
			}
		}break;

		default:
		{
		}break; // the side buttons and the horizontal wheel: nobody uses them
	}
}

/** The window loses the focus: the releases go to another one. */
internal_f void
ReleaseLinuxInput()
{
	InputReleaseAll();
	bytes_set(g_linux_keys_down, InputKey_None, sizeof(g_linux_keys_down));
}
