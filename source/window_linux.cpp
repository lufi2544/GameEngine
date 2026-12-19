/* window.h for Linux (X11). In a Wayland desktop it goes through XWayland. */

struct x11_atom_desc_t
{
	enum_x11_atom atom;
	char *name;
};

static const x11_atom_desc_t k_x11_atoms[] =
{
	{ X11Atom_Protocols,    "WM_PROTOCOLS"             },
	{ X11Atom_DeleteWindow, "WM_DELETE_WINDOW"         },
	{ X11Atom_Icon,         "_NET_WM_ICON"             },
	{ X11Atom_Clipboard,    "CLIPBOARD"                },
	{ X11Atom_Targets,      "TARGETS"                  },
	{ X11Atom_Timestamp,    "TIMESTAMP"                },
	{ X11Atom_UTF8,         "UTF8_STRING"              },
	{ X11Atom_TextUTF8,     "text/plain;charset=utf-8" },
	{ X11Atom_TextPlain,    "text/plain"               },
};
static_assert((ArrayCount(k_x11_atoms)) == X11Atom_Num, "Every atom needs an entry in k_x11_atoms, in enum order");

/** Any thread. Without this Xlib ends the program at the first error, and some are nobody's fault: the program that asked for
 * the clipboard closed before the answer. */
internal_f int
WindowX11Error(Display *display, XErrorEvent *error)
{
	LOG(LogWindow, Warning, "X11 error %u (request %u.%u)", (u32)error->error_code, (u32)error->request_code, (u32)error->minor_code);
	return 0;
}

internal_f void
WindowProcessEvent(XEvent *event)
{
	switch(event->type)
	{
		case ConfigureNotify:
		{
			// Minimized there is no event: the last size stays, like on Windows.
			if(g_engine && (event->xconfigure.width > 0) && (event->xconfigure.height > 0))
			{
				WindowSetClientSize(&g_engine->main_window, (u32)event->xconfigure.width, (u32)event->xconfigure.height);
			}
		}break;

		case FocusOut:
		{
			// The key / button up messages now go to another window: let go of everything so nothing stays held.
			ReleaseLinuxInput();
		}break;

		case ClientMessage:
		{
			// The window manager does not close the window: it only says that its X was pressed.
			if(g_engine && (event->xclient.message_type == g_x11.atoms[X11Atom_Protocols]) &&
			   ((Atom)event->xclient.data.l[0] == g_x11.atoms[X11Atom_DeleteWindow]))
			{
				if(g_engine->main_window.b_asks_to_close)
				{
					g_engine->main_window.b_close_asked = true;
				}
				else
				{
					// The window goes away with the process: until then the render thread may be drawing in it.
					g_engine->is_running = false;
				}
			}
		}break;

		default:
		{
		}break;
	}
}

/** X11 sizes are always those of the drawing area: title bar and borders are the window manager's and go outside. */
global_f void
WindowSizeForClientSize(u32 client_width, u32 client_height, u32 *out_width, u32 *out_height)
{
	*out_width = client_width;
	*out_height = client_height;
}

#define WINDOW_ICON_PATH "../data/engine.ico" // relative to bin/, like all the data

// The .ico file: this header, an entry per size, and the images.
struct window_ico_header_t
{
	u16 reserved;
	u16 type; // 1: icon
	u16 count;
};

struct window_ico_entry_t
{
	u8 width;  // 0: 256
	u8 height;
	u8 colors;
	u8 reserved;
	u16 planes;
	u16 bits;
	u32 size;
	u32 offset;
};
static_assert((sizeof(window_ico_header_t) == 6) && (sizeof(window_ico_entry_t) == 16), "As they are in the file");

#define WINDOW_ICO_BITMAP_HEADER 40 // BITMAPINFOHEADER: after it the pixels, from the bottom row up

/** One image of the .ico in X11's format: width, height and the pixels as 0xAARRGGBB from the top, each number in a long. 0 if it
 * is broken or in a format this does not read (32 bit bitmaps and PNG: what our icon has). */
internal_f unsigned long*
WindowReadIconImage(arena_t *arena, buffer_t *file, window_ico_entry_t *entry, u32 *out_count)
{
	u32 width = entry->width ? entry->width : 256;
	u32 height = entry->height ? entry->height : 256;
	if(((u64)entry->offset + entry->size > file->size) || (entry->size < WINDOW_ICO_BITMAP_HEADER))
	{
		return 0;
	}
	u8 *data = (u8*)file->data + entry->offset;

	u32 count = 2 + width * height;
	unsigned long *result = (unsigned long*)push_size(arena, sizeof(unsigned long) * count);
	result[0] = width;
	result[1] = height;
	unsigned long *pixels = result + 2;

	if(data[0] == WINDOW_ICO_BITMAP_HEADER)
	{
		if((entry->bits != 32) || (entry->size < (WINDOW_ICO_BITMAP_HEADER + width * height * 4)))
		{
			return 0;
		}
		for(u32 y = 0;
			y < height;
			++y)
		{
			u8 *row = data + WINDOW_ICO_BITMAP_HEADER + (height - 1 - y) * width * 4;
			for(u32 x = 0;
				x < width;
				++x)
			{
				u8 *bgra = row + x * 4;
				pixels[y * width + x] = ((u32)bgra[3] << 24) | ((u32)bgra[2] << 16) | ((u32)bgra[1] << 8) | (u32)bgra[0];
			}
		}
	}
	else
	{
		image_t image = {};
		if(ImageDecodePNG(arena, data, entry->size, &image) || (image.width != width) || (image.height != height))
		{
			return 0;
		}
		for(u32 idx = 0;
			idx < (width * height);
			++idx)
		{
			u8 *rgba = image.pixels + idx * 4;
			pixels[idx] = ((u32)rgba[3] << 24) | ((u32)rgba[0] << 16) | ((u32)rgba[1] << 8) | (u32)rgba[2];
		}
	}

	*out_count = count;
	return result;
}

/** The icon of the title bar, the taskbar and Alt+Tab. The file has it in several sizes: all of them go to the window manager,
 * which takes the best for each. Without the file the window has the system's icon. */
internal_f void
WindowLoadIcon()
{
	SCRATCH_ARENA(&g_memory.transient);

	u32 loaded = 0;
	buffer_t file = {};
	if(PlatformReadFile(temp_arena, WINDOW_ICON_PATH, &file) && (file.size >= sizeof(window_ico_header_t)))
	{
		window_ico_header_t *header = (window_ico_header_t*)file.data;
		window_ico_entry_t *entries = (window_ico_entry_t*)(header + 1);
		b32 b_valid = (header->type == 1) && (file.size >= (sizeof(*header) + sizeof(*entries) * header->count));
		for(u32 idx = 0;
			b_valid && (idx < header->count);
			++idx)
		{
			u32 count = 0;
			unsigned long *image = WindowReadIconImage(temp_arena, &file, &entries[idx], &count);
			if(!image)
			{
				continue;
			}
			XChangeProperty(g_x11.display, g_x11.window, g_x11.atoms[X11Atom_Icon], XA_CARDINAL, 32,
			                (loaded == 0) ? PropModeReplace : PropModeAppend, (unsigned char*)image, (int)count);
			++loaded;
		}
	}

	if(loaded == 0)
	{
		LOG(LogWindow, Warning, "The window has no icon: %s could not be loaded", WINDOW_ICON_PATH);
	}
}

window_t CreateAWindow(u32 x, u32 y, u32 h, u32 w)
{
	window_t result = {};
	result.x = x;
	result.y = y;
	result.width = w;
	result.height = h;

	// The engine thread reads the events and the render thread draws, on the same connection. Before any other call.
	XInitThreads();
	XSetErrorHandler(WindowX11Error);

	Display *display = XOpenDisplay(0);
	if(!display)
	{
		LOG(LogWindow, Error, "The window could not be created: no X11 screen (is DISPLAY set?)");
		return result;
	}
	g_x11.display = display;
	for(u32 idx = 0;
		idx < ArrayCount(k_x11_atoms);
		++idx)
	{
		g_x11.atoms[k_x11_atoms[idx].atom] = XInternAtom(display, k_x11_atoms[idx].name, False);
	}

	XSetWindowAttributes attributes = {};
	attributes.background_pixel = BlackPixel(display, DefaultScreen(display));
	attributes.bit_gravity = NorthWestGravity; // while it is resized what is drawn stays, instead of going black
	attributes.cursor = XCreateFontCursor(display, XC_left_ptr);
	attributes.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
		FocusChangeMask | StructureNotifyMask;
	g_x11.window = XCreateWindow(display, DefaultRootWindow(display), (int)x, (int)y, w, h, 0, CopyFromParent, InputOutput,
	                             CopyFromParent, CWBackPixel | CWBitGravity | CWCursor | CWEventMask, &attributes);

	// Held, a key repeats its press only. By default each repeat is a release and a press: every repeat would be a new press.
	Bool b_repeat = False;
	XkbSetDetectableAutoRepeat(display, True, &b_repeat);
	if(!b_repeat)
	{
		LOG(LogWindow, Warning, "The X11 server cannot tell a held key from one pressed many times");
	}

	XSetWMProtocols(display, g_x11.window, &g_x11.atoms[X11Atom_DeleteWindow], 1);

	// "Chosen by the user": else many window managers put it wherever they want.
	XSizeHints size = {};
	size.flags = USPosition | USSize;
	size.x = (int)x;
	size.y = (int)y;
	size.width = (int)w;
	size.height = (int)h;
	XSetWMNormalHints(display, g_x11.window, &size);

	XWMHints hints = {};
	hints.flags = InputHint | StateHint;
	hints.input = True; // it wants the keyboard
	hints.initial_state = NormalState;
	XSetWMHints(display, g_x11.window, &hints);

	XClassHint class_hint = {};
	class_hint.res_name = "engine";
	class_hint.res_class = "engine";
	XSetClassHint(display, g_x11.window, &class_hint);

	XStoreName(display, g_x11.window, "engine");
	WindowLoadIcon();

	XMapWindow(display, g_x11.window);
	XSync(display, False); // the server has it all: the renderer can use the window

	result.handle = (void*)(ptr_t)g_x11.window;
	// If the window manager gives it another size, it comes as an event (WindowProcessEvent).
	WindowSetClientSize(&result, w, h);
	return result;
}

global_f void
WindowSetTitle(window_t *window, char *title)
{
	if(g_x11.display)
	{
		XStoreName(g_x11.display, (Window)(ptr_t)window->handle, title);
		XFlush(g_x11.display);
	}
}
