#ifdef _WINDOWS
LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{	
	switch (msg)
    {		
		case WM_CLOSE:
		{		
			DestroyWindow(hwnd); // triggers WM_DESTROY
			return 0;
		};
		
		case WM_DESTROY:
		{
			PostQuitMessage(0);
			
		}break;
		
		case WM_KILLFOCUS:
		{
			// The key / button up messages now go to another window: let go of everything so nothing stays held.
			InputReleaseAll();
		}break;
		
		case WM_SIZE:
		{
			// Minimized reports 0x0, we keep the last size so the renderer does not resize to nothing.
			if(wparam != SIZE_MINIMIZED && g_engine)
			{
				WindowSetClientSize(&g_engine->main_window, LOWORD(lparam), HIWORD(lparam));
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
	
	
	STARTUPINFOW startup_info = {};
	startup_info.cb = sizeof(startup_info);
	
	GetStartupInfoW(&startup_info);
	
	int nCmdShow = (startup_info.dwFlags & STARTF_USESHOWWINDOW)
		? startup_info.wShowWindow
		: SW_SHOWDEFAULT;
	
	ShowWindow(window_handle, nCmdShow);
	UpdateWindow(window_handle);
	
	// WM_SIZE already fired during creation, but it wrote into g_engine->main_window, which is about
	// to be overwritten with this result. So we read the client size here too.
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

#endif //_WINDOW


#ifdef _APPLE
#include "window_macos.mm"
#endif // _APPLE

#ifdef _LINUX
#include <X11/Xlib.h>

window_t CreateAWindow(u32 x, u32 y, u32 h, u32 w)
{
    window_t result = {};
    result.x = x;
    result.y = y;
    result.width  = w;
    result.height = h;

    g_x11_display = XOpenDisplay(NULL);
    if (!g_x11_display)
    {
        LOG(LogWindow, Error, "Failed to open X11 display");
        return result;
    }

    int screen = DefaultScreen(g_x11_display);
    g_x11_window = XCreateSimpleWindow(
        g_x11_display,
        RootWindow(g_x11_display, screen),
        x, y, w, h,
        1,
        BlackPixel(g_x11_display, screen),
        WhitePixel(g_x11_display, screen)
    );

    Atom wm_delete = XInternAtom(g_x11_display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_x11_display, g_x11_window, &wm_delete, 1);

    XStoreName(g_x11_display, g_x11_window, "engine");
    XMapWindow(g_x11_display, g_x11_window);
    XFlush(g_x11_display);

    result.handle = (void*)(uintptr_t)g_x11_window;
    return result;
}
#endif // _LINUX
