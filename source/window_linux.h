/* date = December 19th 2026 */

/* What the Linux files share of X11: the connection, the window and what the events need (input_linux.cpp,
 * platform_linux.cpp, window_linux.cpp). Only those include it. CreateAWindow opens the connection; without it (the tests, a
 * machine without a screen) display is 0 and nothing here does anything.
 * The events belong to the engine thread. The connection can be used from any thread (XInitThreads). */

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>

// Names the programs of the screen agree on. The server gives a number for each (k_x11_atoms, window_linux.cpp).
enum enum_x11_atom : u8
{
	X11Atom_Protocols,     // messages of the window manager to a window
	X11Atom_DeleteWindow,  // "the user pressed your X"
	X11Atom_Icon,
	X11Atom_Clipboard,
	X11Atom_Targets,       // "in which formats can you give it?"
	X11Atom_Timestamp,     // "since when do you have it?"
	X11Atom_UTF8,
	X11Atom_TextUTF8,
	X11Atom_TextPlain,

	X11Atom_Num
};

struct x11_t
{
	Display *display;
	Window window;
	Atom atoms[X11Atom_Num];
	Time last_event_time; // of the last key or button. The server wants it to decide who took the clipboard last
};

global x11_t g_x11;

/** window_linux.cpp: size, focus and close events. */
internal_f void
WindowProcessEvent(XEvent *event);
