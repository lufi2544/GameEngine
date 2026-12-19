/* date = December 19th 2026 */

/* window.h for macOS (Cocoa). The window holds a view whose layer is a CAMetalLayer: the renderer draws into it
 * (renderer_macos.mm). One pixel per point (decided): on a Retina screen the image is made at the size of the window in
 * points and the screen doubles it, so the UI and the window look as on Windows at 100 %. */

#define WINDOW_ICON_FILE "engine.ico" // in EngineContentDir()

#define WINDOW_STYLE (NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | \
                      NSWindowStyleMaskResizable)

/** The window's X, or a SIGTERM: with b_asks_to_close it only says so (whoever runs the window decides, something is not
 * saved); otherwise the program ends. */
global_f void
WindowMacOSCloseAsked(window_t *window)
{
	if(window->b_asks_to_close)
	{
		window->b_close_asked = true;
		return;
	}
	g_engine->is_running = false;
}

@interface MacOSWindowDelegate : NSObject <NSWindowDelegate>
@end

@implementation MacOSWindowDelegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
	if(g_engine && g_engine->main_window.b_asks_to_close)
	{
		g_engine->main_window.b_close_asked = true;
		return NO;
	}
	return YES;
}

- (void)windowWillClose:(NSNotification*)notification
{
	if(g_engine)
	{
		g_engine->is_running = false;
	}
}

- (void)windowDidResize:(NSNotification*)notification
{
	if(g_engine)
	{
		NSWindow *window = (NSWindow*)[notification object];
		NSRect content = [[window contentView] frame];
		WindowSetClientSize(&g_engine->main_window, (u32)content.size.width, (u32)content.size.height);
	}
}

- (void)windowDidResignKey:(NSNotification*)notification
{
	// The key / button ups now go to another window: let go of everything so nothing stays held.
	InputReleaseAll();
}

@end

/** What the title bar and the borders add, in whole points: the same both ways, so a client size asked with --width /
 * --height comes back exact (Cocoa's title bar is not always a whole number of points). */
internal_f void
WindowMacOSBorders(u32 *out_width, u32 *out_height)
{
	NSRect content = NSMakeRect(0, 0, 1000, 1000);
	NSRect frame = [NSWindow frameRectForContentRect:content styleMask:WINDOW_STYLE];
	*out_width = (u32)F32Floor((f32)(frame.size.width - content.size.width) + 0.5f);
	*out_height = (u32)F32Floor((f32)(frame.size.height - content.size.height) + 0.5f);
}

global_f void
WindowSizeForClientSize(u32 client_width, u32 client_height, u32 *out_width, u32 *out_height)
{
	u32 border_width = 0;
	u32 border_height = 0;
	WindowMacOSBorders(&border_width, &border_height);
	*out_width = client_width + border_width;
	*out_height = client_height + border_height;
}

/** Cocoa, once: the program becomes an application with its own icon in the Dock and receives events. */
internal_f void
WindowMacOSInitApplication()
{
	if(g_app)
	{
		return;
	}
	g_app = [NSApplication sharedApplication];
	[g_app setActivationPolicy:NSApplicationActivationPolicyRegular];
	[g_app finishLaunching];

	// The Dock's icon. Without the file the program has the system's.
	char path[PLATFORM_MAX_PATH];
	PathsJoin(path, sizeof(path), EngineContentDir(), (char*)WINDOW_ICON_FILE);
	NSString *icon_path = [NSString stringWithUTF8String:path];
	NSImage *icon = [[NSImage alloc] initWithContentsOfFile:icon_path];
	if(icon)
	{
		[g_app setApplicationIconImage:icon];
		[icon release];
	}
}

/** x, y: from the top left of the screen; w, h: the whole window, title bar included (as on Windows). */
global_f window_t
CreateAWindow(u32 x, u32 y, u32 h, u32 w)
{
	window_t result = {};
	result.x = x;
	result.y = y;

	@autoreleasepool
	{
		WindowMacOSInitApplication();

		// A window bigger than the screen would have its title bar out of reach: it is made to fit. Sizes asked with
		// --width / --height (the render tests, 1280x720) fit any Mac screen and stay exact.
		NSRect screen = [[NSScreen mainScreen] visibleFrame];
		NSRect frame = NSMakeRect(0, 0, (CGFloat)w, (CGFloat)h);
		if((frame.size.width > screen.size.width) || (frame.size.height > screen.size.height))
		{
			LOG(LogWindow, Log, "The window (%ux%u) does not fit in the screen: it is made smaller", w, h);
			frame.size.width = (frame.size.width > screen.size.width) ? screen.size.width : frame.size.width;
			frame.size.height = (frame.size.height > screen.size.height) ? screen.size.height : frame.size.height;
		}
		frame.origin.x = screen.origin.x + (CGFloat)x;
		frame.origin.y = screen.origin.y + screen.size.height - (CGFloat)y - frame.size.height; // Cocoa's y goes up
		if((frame.origin.x + frame.size.width > screen.origin.x + screen.size.width) || (frame.origin.y < screen.origin.y))
		{
			frame.origin.x = screen.origin.x + (screen.size.width - frame.size.width) * 0.5;
			frame.origin.y = screen.origin.y + (screen.size.height - frame.size.height) * 0.5;
		}
		u32 border_width = 0;
		u32 border_height = 0;
		WindowMacOSBorders(&border_width, &border_height);
		NSRect content = NSMakeRect(frame.origin.x, frame.origin.y, frame.size.width - (CGFloat)border_width,
		                            frame.size.height - (CGFloat)border_height);

		NSWindow *window = [[NSWindow alloc] initWithContentRect:content
		                                               styleMask:WINDOW_STYLE
		                                                 backing:NSBackingStoreBuffered
		                                                   defer:NO];
		if(!window)
		{
			LOG(LogWindow, Error, "The window could not be made");
			return result;
		}
		[window setContentSize:content.size]; // exact: made from the frame, Cocoa may round its title bar to the screen
		[window setTitle:@"engine"];
		[window setReleasedWhenClosed:NO]; // ours: it stays valid after its X until the program ends
		[window setAcceptsMouseMovedEvents:YES];
		[window setDelegate:[[MacOSWindowDelegate alloc] init]];

		// The view hosts a CAMetalLayer: what the renderer presents is what the window shows. One pixel per point.
		CAMetalLayer *layer = [CAMetalLayer layer];
		layer.contentsScale = 1.0;
		layer.pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB;
		layer.framebufferOnly = YES;
		NSView *view = [window contentView];
		[view setLayer:layer];
		[view setWantsLayer:YES];

		// --window minimized (the tests): minimized, and without taking the focus from whoever works.
		b32 b_minimized = cstr_compare(CommandLineGet((char*)"window"), (char*)"minimized");
		if(b_minimized)
		{
			[window orderBack:nil];
			[window miniaturize:nil];
		}
		else
		{
			[window makeKeyAndOrderFront:nil];
			[g_app activate];
		}
		result.b_presentable = b_minimized ? 0 : 1;

		NSRect client = [view frame];
		result.handle = (void*)window;
		result.layer = (void*)layer;
		result.width = (u32)frame.size.width;
		result.height = (u32)frame.size.height;
		WindowSetClientSize(&result, (u32)client.size.width, (u32)client.size.height);
	}

	return result;
}

global_f void
WindowSetTitle(window_t *window, char *title)
{
	@autoreleasepool
	{
		NSString *text = [NSString stringWithUTF8String:title];
		if(window->handle && text)
		{
			[(NSWindow*)window->handle setTitle:text];
		}
	}
}
