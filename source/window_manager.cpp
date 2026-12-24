/* date = December 23rd 2026 */

/* window_manager.h. */

global_f void
WindowManagerInit(window_manager_t *window_manager, window_t *main)
{
	*window_manager = {};
	window_manager->main = main;
	window_manager->mouse_window = WINDOW_MAIN;
	window_manager->focus_window = WINDOW_MAIN;
}

global_f u32
WindowManagerOpen(window_manager_t *window_manager, char *title, s32 x, s32 y, u32 client_width, u32 client_height)
{
	for(u32 idx = 0;
		idx < WINDOW_CHILDREN_MAX;
		++idx)
	{
		window_child_t *child = &window_manager->children[idx];
		if(child->state != WindowState_Free)
		{
			continue;
		}
		u32 width = 0;
		u32 height = 0;
		WindowSizeForClientSize(client_width, client_height, &width, &height);
		*child = {};
		child->window = CreateAWindow((u32)((x > 0) ? x : 0), (u32)((y > 0) ? y : 0), height, width);
		if(!child->window.handle)
		{
			return WINDOW_NONE; // it says why
		}
		child->state = WindowState_Open;
		child->window.b_asks_to_close = true; // whoever has something in it decides (it may not be saved)
		WindowSetTitle(&child->window, title);
		window_manager->focus_window = idx + 1;
		return idx + 1;
	}
	LOG(LogWindow, Warning, "No room for another window (%u at most)", WINDOW_CHILDREN_MAX);
	return WINDOW_NONE;
}

global_f window_t*
WindowManagerGet(window_manager_t *window_manager, u32 window)
{
	if(window == WINDOW_MAIN)
	{
		return window_manager->main;
	}
	b32 b_open = (window < WINDOWS_MAX) && (window_manager->children[window - 1].state == WindowState_Open);
	return b_open ? &window_manager->children[window - 1].window : 0;
}

global_f u32
WindowManagerFind(window_manager_t *window_manager, void *handle)
{
	for(u32 window = 0;
		handle && (window < WINDOWS_MAX);
		++window)
	{
		window_t *candidate = WindowManagerGet(window_manager, window);
		if(candidate && ((void*)candidate->handle == handle))
		{
			return window;
		}
	}
	return WINDOW_NONE;
}

global_f void
WindowManagerClose(window_manager_t *window_manager, u32 window)
{
	window_t *closed = WindowManagerGet(window_manager, window);
	if(!closed || (window == WINDOW_MAIN))
	{
		return;
	}
	WindowHide(closed);
	window_manager->children[window - 1].state = WindowState_Closing;
	window_manager->children[window - 1].closing_frames = WINDOW_CLOSE_DELAY_FRAMES;

	// What it had goes to the main one.
	if(window_manager->mouse_window == window)
	{
		window_manager->mouse_window = WINDOW_MAIN;
	}
	if(window_manager->focus_window == window)
	{
		WindowBringToFront(window_manager->main);
		window_manager->focus_window = WINDOW_MAIN;
	}
}

global_f void
WindowManagerUpdate(window_manager_t *window_manager)
{
	for(u32 idx = 0;
		idx < WINDOW_CHILDREN_MAX;
		++idx)
	{
		window_child_t *child = &window_manager->children[idx];
		if((child->state == WindowState_Closing) && (--child->closing_frames == 0))
		{
			WindowDestroy(&child->window);
			*child = {};
		}
	}
}

global_f void
WindowManagerFocusLost(window_manager_t *window_manager, b32 b_to_ours)
{
	if(!b_to_ours)
	{
		window_manager->focus_window = WINDOW_NONE;
		InputReleaseAll();
		return;
	}
	for(u32 key = 0;
		key < InputKey_Num;
		++key)
	{
		SetKeyState((u8)key, false);
	}
}
