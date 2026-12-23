/* date = December 23rd 2026 */

/* The windows of the program: the main one (engine_t::main_window) and a few children, which the editor opens for its tabs. Each one
 * has its number: WINDOW_MAIN, or 1 to WINDOW_CHILDREN_MAX.
 *
 * What comes from the system names its window by the system's handle: here it is found, so nobody takes for granted that there is only
 * one. The input (input.h) is one for the whole program; here is where it happened: the window of the last mouse event (the mouse's
 * position is in its pixels) and the one with the keyboard.
 *
 * A window is drawn by the render thread from its own frame_data_t (EngineWindowFrame). So one that is closed is hidden at once, and
 * given back to the system some frames later, when the render thread has let go of it. Engine thread only. */

#define WINDOW_MAIN                0
#define WINDOW_CHILDREN_MAX        (WITH_EDITOR ? 3 : 1) // the game opens none (an array cannot be empty)
#define WINDOWS_MAX                (1 + WINDOW_CHILDREN_MAX)
#define WINDOW_NONE                0xFFFFFFFF
#define WINDOW_CLOSE_DELAY_FRAMES  4 // the render thread is one behind at most, and there it lets go of its images

enum enum_window_state
{
	WindowState_Free,
	WindowState_Open,
	WindowState_Closing, // hidden, waiting for the render thread

	WindowState_Num
};

struct window_child_t
{
	window_t window;
	u32 state;          // enum_window_state
	u32 closing_frames; // left to wait
};

struct window_manager_t
{
	window_t *main;
	window_child_t children[WINDOW_CHILDREN_MAX];
	u32 mouse_window; // the last one where the mouse did something
	u32 focus_window; // the one with the keyboard, WINDOW_NONE = another program's
};

global_f void
WindowManagerInit(window_manager_t *window_manager, window_t *main);

/** A new child with this title and drawing area, its top left corner at (x, y) of the screen. Its number, WINDOW_NONE (logged) if
 * there are as many as there can be or the system does not make it. */
global_f u32
WindowManagerOpen(window_manager_t *window_manager, char *title, s32 x, s32 y, u32 client_width, u32 client_height);

/** Closes a child: from now on it is not one of the windows. */
global_f void
WindowManagerClose(window_manager_t *window_manager, u32 window);

/** Every frame: the closed ones the render thread is done with go back to the system. */
global_f void
WindowManagerUpdate(window_manager_t *window_manager);

/** The window with this number, 0 if it is not open. */
global_f window_t*
WindowManagerGet(window_manager_t *window_manager, u32 window);

/** The number of the open window with this handle of the system's, WINDOW_NONE if it is not one of these. */
global_f u32
WindowManagerFind(window_manager_t *window_manager, void *handle);

/** The keyboard left a window: every key goes up (its up goes to another window). The mouse's buttons too, except going to another of
 * these: the click that did it is still held. */
global_f void
WindowManagerFocusLost(window_manager_t *window_manager, b32 b_to_ours);
