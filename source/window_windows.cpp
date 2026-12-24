/* window.h for Windows (user32). */

/** The window of ours that is this one of the system's, 0 if it is none (or it is still being made). */
internal_f window_t*
WindowWindowsFind(HWND handle)
{
	u32 found = g_engine ? WindowManagerFind(&g_engine->window_manager, (void*)handle) : WINDOW_NONE;
	return (found != WINDOW_NONE) ? WindowManagerGet(&g_engine->window_manager, found) : 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{	
	switch (msg)
    {		
		case WM_CLOSE:
		{		
			window_t *window = WindowWindowsFind(hwnd);
			if(window && window->b_asks_to_close)
			{
				window->b_close_asked = true;
				return 0;
			}
			DestroyWindow(hwnd); // triggers WM_DESTROY
			return 0;
		};
		
		case WM_DESTROY:
		{
			// The main one takes the program with it; a child is closed by the window manager.
			if(g_engine && (hwnd == g_engine->main_window.handle))
			{
				PostQuitMessage(0);
			}
		}break;
		
		case WM_KILLFOCUS:
		{
			// The key up messages now go to another window: let go of everything so nothing stays held.
			if(g_engine)
			{
				WindowManagerFocusLost(&g_engine->window_manager, WindowWindowsFind((HWND)wparam) != 0);
			}
		}break;

		case WM_SETFOCUS:
		{
			if(WindowWindowsFind(hwnd))
			{
				g_engine->window_manager.focus_window = WindowManagerFind(&g_engine->window_manager, (void*)hwnd);
			}
		}break;
		
		case WM_SIZE:
		{
			// Minimized reports 0x0, we keep the last size so the renderer does not resize to nothing.
			window_t *window = WindowWindowsFind(hwnd);
			if(wparam != SIZE_MINIMIZED && window)
			{
				WindowSetClientSize(window, LOWORD(lparam), HIWORD(lparam));
			}
		}break;
		
		case WM_PAINT:
		{
			
			PAINTSTRUCT ps;
			HDC hdc = BeginPaint(hwnd, &ps);
			
			// Fils the update region with the COLOR_WINDOW 
			FillRect(hdc, &ps.rcPaint, (HBRUSH)(COLOR_WINDOW));
			EndPaint(hwnd, &ps);
			
			
			/*
    PAINTSTRUCT ps;
    BeginPaint(hwnd, &ps);
    EndPaint(hwnd, &ps);
    return 0;
*/
			
		}break;
	}
	
	return DefWindowProc(hwnd, msg, wparam, lparam);
}


global_f void
WindowSizeForClientSize(u32 client_width, u32 client_height, u32 *out_width, u32 *out_height)
{
	RECT rect = { 0, 0, (LONG)client_width, (LONG)client_height };
	AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
	*out_width = (u32)(rect.right - rect.left);
	*out_height = (u32)(rect.bottom - rect.top);
}

#define WINDOW_ICON_FILE "engine.ico" // in EngineContentDir()

/** The icon of the title bar, the taskbar and Alt+Tab. The file has it in several sizes: Windows takes the best for each.
 * Without the file the window has the system's icon. */
internal_f void
WindowLoadIcon(HWND window)
{
	char file[PLATFORM_MAX_PATH];
	PathsJoin(file, sizeof(file), EngineContentDir(), (char*)WINDOW_ICON_FILE);
	char *path = file;
	HINSTANCE module = 0;
	u32 flags = LR_LOADFROMFILE;
	if(ContentIsCooked())
	{
		// In the .exe itself (build.bat cooked): there are no files.
		path = MAKEINTRESOURCEA(1);
		module = GetModuleHandleA(0);
		flags = 0;
	}
	HANDLE big_icon = LoadImageA(module, path, IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), flags);
	HANDLE small_icon = LoadImageA(module, path, IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), flags);
	if(!big_icon || !small_icon)
	{
		LOG(LogWindow, Warning, "The window has no icon: " WINDOW_ICON_FILE " (or the one in the .exe, cooked) could not be loaded");
		return;
	}
	SendMessageA(window, WM_SETICON, ICON_BIG, (LPARAM)big_icon);
	SendMessageA(window, WM_SETICON, ICON_SMALL, (LPARAM)small_icon);
}

window_t CreateAWindow(u32 x, u32 y, u32 h, u32 w)
{
	window_t result = {};
	result.x = x;
	result.y = y;
	
	// Window class registration.
	HINSTANCE Instance = GetModuleHandle(0);
	char CLASS_NAME[] = "engine window";
	
	
	WNDCLASS WindowClass = {};
	WindowClass.lpfnWndProc = WindowProc;
	WindowClass.hInstance = Instance;
	WindowClass.lpszClassName = CLASS_NAME;
	// Without one Windows leaves whatever cursor there was when the mouse came in (the busy one, a resize arrow...).
	WindowClass.hCursor = LoadCursor(0, IDC_ARROW);
	
	RegisterClass(&WindowClass);
	
	
	// Window creation
	
	char WINDOW_NAME[] = "engine";	
	HWND window_handle = CreateWindowEx(
										0,
										(LPCSTR)CLASS_NAME,
										(LPCSTR)WINDOW_NAME,
										WS_OVERLAPPEDWINDOW,
										x, y, 
										w, h,
										0,
										0, 
										Instance,
										0
										);	
	
	
	result.handle = window_handle;	
	result.height = h;
	result.width = w;
	if(window_handle == 0)
	{
		LOG(LogWindow, Error, "The window handle is null");
		return result;
	}
	
	
	WindowLoadIcon(window_handle);

	STARTUPINFOW startup_info = {};
	startup_info.cb = sizeof(startup_info);
	
	GetStartupInfoW(&startup_info);
	
	int nCmdShow = (startup_info.dwFlags & STARTF_USESHOWWINDOW)
		? startup_info.wShowWindow
		: SW_SHOWDEFAULT;
	// --window minimized (the tests): minimized and without taking the focus, whoever launched it.
	if(cstr_compare(CommandLineGet((char*)"window"), (char*)"minimized"))
	{
		nCmdShow = SW_SHOWMINNOACTIVE;
	}
	
	ShowWindow(window_handle, nCmdShow);
	UpdateWindow(window_handle);
	
	// WM_SIZE already fired during creation, when nobody knew this window yet (WindowWindowsFind): its client size is read here.
	RECT client_rect;
	GetClientRect(window_handle, &client_rect);
	u32 client_width = (u32)(client_rect.right - client_rect.left);
	u32 client_height = (u32)(client_rect.bottom - client_rect.top);
	
	// Started minimized (whoever launched us asked for it): the client area is 0x0 until the window is restored, and
	// the renderer cannot create 0x0 buffers. Use the size it will have once restored: the restored window rectangle
	// minus the borders and title bar of this window style.
	if(client_width == 0 || client_height == 0)
	{
		WINDOWPLACEMENT placement = {};
		placement.length = sizeof(placement);
		GetWindowPlacement(window_handle, &placement);
		
		RECT borders = {};
		AdjustWindowRectEx(&borders, WS_OVERLAPPEDWINDOW, FALSE, 0);
		
		RECT restored = placement.rcNormalPosition;
		client_width = (u32)((restored.right - restored.left) - (borders.right - borders.left));
		client_height = (u32)((restored.bottom - restored.top) - (borders.bottom - borders.top));
	}
	WindowSetClientSize(&result, client_width, client_height);
	
	return result;
}

global_f void
WindowSetTitle(window_t *window, char *title)
{
	SetWindowTextA(window->handle, title);
}

global_f void
WindowHide(window_t *window)
{
	ShowWindow(window->handle, SW_HIDE);
}

global_f void
WindowDestroy(window_t *window)
{
	DestroyWindow(window->handle);
	window->handle = 0;
}

global_f void
WindowBringToFront(window_t *window)
{
	if(!IsIconic(window->handle))
	{
		SetForegroundWindow(window->handle);
		SetFocus(window->handle);
	}
}

global_f void
WindowClientToScreen(window_t *window, s32 x, s32 y, s32 *out_x, s32 *out_y)
{
	POINT point = { x, y };
	if(IsIconic(window->handle))
	{
		// Minimized, Windows has it far out of the screen: where it goes back to, plus its left border and its title bar.
		WINDOWPLACEMENT placement = {};
		placement.length = sizeof(placement);
		GetWindowPlacement(window->handle, &placement);
		RECT borders = {};
		AdjustWindowRectEx(&borders, WS_OVERLAPPEDWINDOW, FALSE, 0);
		point.x += placement.rcNormalPosition.left - borders.left;
		point.y += placement.rcNormalPosition.top - borders.top;
	}
	else
	{
		ClientToScreen(window->handle, &point);
	}
	*out_x = point.x;
	*out_y = point.y;
}
