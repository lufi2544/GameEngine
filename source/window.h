/* date = January 21st 2026 3:55 pm */
// Create a window and display it.

struct window_t
{
    
#ifdef _WINDOWS
	HWND handle;
#endif // _WINDOWS
	
    
#ifdef _APPLE
    void* handle; // NSWindow*
    void* layer;  // CAMetalLayer* the renderer draws into (window_macos.mm)
    volatile s32 b_presentable; // it can be seen: the renderer asks it for an image (written by PlatformUpdate)
#endif // _APPLE

#ifdef _LINUX
    void* handle;
#endif // _LINUX
	u32 x;
	u32 y;
	u32 width;  // whole window, borders included
	u32 height;	
	
	// Drawable area (window minus title bar and borders), packed as (width << 16) | height in ONE atomic
	// so a reader never sees a new width with an old height. Written by the window events (engine thread),
	// read by the renderer (render thread). Use the Window*ClientSize functions.
	volatile s32 client_size_packed;

	// Its X: by default it closes the window, and with it the program. With b_asks_to_close it only says so in
	// b_close_asked, and whoever runs the window decides (something not saved). Engine thread only.
	b32 b_asks_to_close;
	b32 b_close_asked;
};

global_f void
WindowSetClientSize(window_t *window, u32 width, u32 height)
{
	s32 packed = (s32)(((width & 0xFFFF) << 16) | (height & 0xFFFF));
	PlatformAtomicExchange(&window->client_size_packed, packed);
}

global_f void
WindowGetClientSize(window_t *window, u32 *out_width, u32 *out_height)
{
	u32 packed = (u32)PlatformAtomicLoad(&window->client_size_packed);
	*out_width = packed >> 16;
	*out_height = packed & 0xFFFF;
}


global_f window_t
CreateAWindow(u32 x, u32 y, u32 h, u32 w);

global_f void
WindowSetTitle(window_t *window, char *title);

/** Window size (borders and title bar included) whose client area is client_width x client_height. */
global_f void
WindowSizeForClientSize(u32 client_width, u32 client_height, u32 *out_width, u32 *out_height);

/** Out of sight, until it is destroyed. */
global_f void
WindowHide(window_t *window);

/** Given back to the system. Nobody draws into it any more. */
global_f void
WindowDestroy(window_t *window);

/** In front of the others and with the keyboard. */
global_f void
WindowBringToFront(window_t *window);

/** Where a point of its drawing area is on the screen, as CreateAWindow takes it. Minimized: where it is when it is not. */
global_f void
WindowClientToScreen(window_t *window, s32 x, s32 y, s32 *out_x, s32 *out_y);
