

/////////////////////
//// WINDOWS INPUT HANDLING
internal_f u8 
TranslateWindowsInputKey(WPARAM windows_key)
{
	// 1. Handle contiguous Ranges (A-Z and 0-9)
    // This works perfectly as long as your InputKey enum is sequential
    if (windows_key >= 'A' && windows_key <= 'Z')
    {
        return (u8)(InputKey_A + (windows_key - 'A'));
    }
    
    if (windows_key >= '0' && windows_key <= '9')
    {
        return (u8)(InputKey_Num0 + (windows_key - '0'));
    }
    
    if (windows_key >= VK_F1 && windows_key <= VK_F12)
    {
        return (u8)(InputKey_F1 + (windows_key - VK_F1));
    }
	
    // 2. Handle non-contiguous Special Keys
    switch (windows_key)
    {
        case VK_UP:      return InputKey_Up;
        case VK_DOWN:    return InputKey_Down;
        case VK_LEFT:    return InputKey_Left;
        case VK_RIGHT:   return InputKey_Right;
        
        case VK_ESCAPE:  return InputKey_Escape;
        case VK_RETURN:  return InputKey_Enter;
        case VK_SPACE:   return InputKey_Space;
        case VK_TAB:     return InputKey_Tab;
        case VK_BACK:    return InputKey_Backspace;
        
        case VK_SHIFT:   return InputKey_Shift;
        case VK_CONTROL: return InputKey_Ctrl;
        case VK_MENU:    return InputKey_Alt; // 'Alt' key is VK_MENU in Win32
        case VK_DELETE:  return InputKey_Delete;
		
        default:         return InputKey_None;
    }
}

internal_f void
ProcessWindowsInputKey(WPARAM windows_key, bool b_is_pressed)
{
	// This is our engine key. Repeated key downs while held are filtered by SetKeyState.
	u8 input_key = TranslateWindowsInputKey(windows_key);
	SetKeyState(input_key, b_is_pressed);
}

/** The mouse in pixels of the drawing area of the message's window, and which one it is. */
internal_f void
InputWindowsSetMousePosition(MSG *msg)
{
	u32 found = g_engine ? WindowManagerFind(&g_engine->window_manager, (void*)msg->hwnd) : WINDOW_NONE;
	if(found == WINDOW_NONE)
	{
		return;
	}
	g_engine->window_manager.mouse_window = found;
	SetMousePosition((s16)LOWORD(msg->lParam), (s16)HIWORD(msg->lParam));
}

/** Mouse messages of the engine window. Returns false if msg is not a mouse message. */
internal_f bool
ProcessWindowsMouse(MSG *msg)
{
	switch(msg->message)
	{
		case WM_MOUSEMOVE:
		{
			// Client pixels, signed: with the mouse captured (button held) it can be left of / above the window.
			InputWindowsSetMousePosition(msg);
			return true;
		}
        
		case WM_LBUTTONDOWN:
		case WM_RBUTTONDOWN:
		case WM_MBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_RBUTTONUP:
		case WM_MBUTTONUP:
		{
			u8 button = MouseButton_Left;
			if(msg->message == WM_RBUTTONDOWN || msg->message == WM_RBUTTONUP)
			{
				button = MouseButton_Right;
			}
			else if(msg->message == WM_MBUTTONDOWN || msg->message == WM_MBUTTONUP)
			{
				button = MouseButton_Middle;
			}
            
			bool b_is_pressed = (msg->message == WM_LBUTTONDOWN) ||
				(msg->message == WM_RBUTTONDOWN) ||
				(msg->message == WM_MBUTTONDOWN);
            
			InputWindowsSetMousePosition(msg);
			SetMouseButtonState(button, b_is_pressed);
            
			/* Capture: while a button is held the window keeps getting the mouse even outside it, so a drag that
			 * leaves the window still ends with its button up and does not leave the button stuck down. */
			bool b_any_down = IsMouseButtonPressed(MouseButton_Left) ||
				IsMouseButtonPressed(MouseButton_Right) ||
				IsMouseButtonPressed(MouseButton_Middle);
			if(b_any_down)
			{
				SetCapture(msg->hwnd);
			}
			else
			{
				ReleaseCapture();
			}
			return true;
		}
        
		case WM_MOUSEWHEEL:
		{
			// One notch = WHEEL_DELTA (120); precise touchpads send fractions of it.
			s16 delta = (s16)HIWORD(msg->wParam);
			AddMouseWheel((f32)delta / (f32)WHEEL_DELTA);
			return true;
		}
        
		default:
		{
			return false;
		}
	}
}
