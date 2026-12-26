/* date = December 23rd 2026 */

/* editor_script.h. Included after editor_tab.cpp: it looks at the tabs and at the editor of the level. */

#if WITH_EDITOR

global editor_script_t g_editor_script;

/** Why it cannot go on, for the log if it stays so. */
internal_f void
EditorScriptReason(editor_script_t *script, char *format, ...)
{
	va_list args;
	va_start(args, format);
	text_format_args(script->reason, sizeof(script->reason), format, args);
	va_end(args);
}

/////////////////////
//// What is on screen

/** The UI under the tabs of a window: the one of the tab in front. */
internal_f ui_state_t*
EditorScriptContentUI(u32 window)
{
	return g_editor_tabs.tabs[g_editor_tabs.windows[window].active].ui;
}

/** The tab of an asset, or "level". 0 if it is not open. */
internal_f editor_tab_t*
EditorScriptTab(engine_t *engine, char *asset)
{
	if(cstr_compare(asset, (char*)"level"))
	{
		return &g_editor_tabs.tabs[EDITOR_TAB_LEVEL];
	}
	return EditorTabsFind(&g_editor_tabs, NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), asset));
}

/** The box with this text in the script's window, in the tabs or under them, and how far down its UI starts. count: how many there are.
 * "###browser_new_name" is the box with that key: for what has no text, or one that changes. */
internal_f ui_box_t*
EditorScriptFindText(editor_script_t *script, char *text, b32 b_clickable, u32 *count, f32 *top)
{
	if((cstr_size(text) > 3) && bytes_compare(text, (char*)"###", 3))
	{
		ui_box_t *box = UIFindBoxByKey(EditorScriptContentUI(script->window), text);
		*top = box ? EditorTabsBottom(script->window) : 0.0f;
		if(!box)
		{
			box = UIFindBoxByKey(&g_editor_tabs.windows[script->window].ui, text); // the menu bar's
		}
		*count = box ? 1 : 0;
		return box;
	}
	u32 content_count = 0;
	u32 tabs_count = 0;
	ui_box_t *content = UIFindBoxByText(EditorScriptContentUI(script->window), text, b_clickable, &content_count);
	ui_box_t *tabs = UIFindBoxByText(&g_editor_tabs.windows[script->window].ui, text, b_clickable, &tabs_count);
	*count = content_count + tabs_count;
	*top = content ? EditorTabsBottom(script->window) : 0.0f;
	return content ? content : tabs;
}

/////////////////////
//// The mouse

/** clicks of a button on a box, a frame for each thing: there, down, up, down, up, and one more to see what it did. box: only looked at in
 * the first one, 0 = it is not there (its reason is set). */
internal_f u32
EditorScriptClickBox(editor_script_t *script, ui_box_t *box, f32 top, u32 button, u32 clicks)
{
	if(script->step == 0)
	{
		if(!box)
		{
			return EditorScriptResult_Waiting;
		}
		ui_rect_t rect = box->visible_rect;
		SetMousePosition((s32)((rect.x0 + rect.x1) * 0.5f), (s32)(top + (rect.y0 + rect.y1) * 0.5f));
	}
	else if(script->step <= 2 * clicks)
	{
		SetMouseButtonState((u8)button, (script->step % 2) == 1);
	}
	else
	{
		script->step = 0;
		return EditorScriptResult_Done;
	}
	++script->step;
	return EditorScriptResult_Working;
}

/** The same, on the only box with this text that can be pressed. */
internal_f u32
EditorScriptClickText(editor_script_t *script, char *text, u32 button, u32 clicks)
{
	ui_box_t *box = 0;
	f32 top = 0.0f;
	if(script->step == 0)
	{
		u32 count = 0;
		box = EditorScriptFindText(script, text, true, &count, &top);
		if(count != 1)
		{
			EditorScriptReason(script, count ? (char*)"%u boxes on screen say it, which one?" : (char*)"nothing on screen that can be pressed says it", count);
			box = 0;
		}
	}
	return EditorScriptClickBox(script, box, top, button, clicks);
}

internal_f u32
EditorScriptClick(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptClickText(script, command->arguments[0], MouseButton_Left, 1);
}

internal_f u32
EditorScriptDoubleClick(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptClickText(script, command->arguments[0], MouseButton_Left, 2);
}

internal_f u32
EditorScriptRightClick(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptClickText(script, command->arguments[0], MouseButton_Right, 1);
}

/** A button of a widget of the game, by its text or, one that is an image, by its key (###widget_<slot>_<element>): its places are of the window already. */
internal_f u32
EditorScriptClickGameText(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	ui_box_t *box = 0;
	if(script->step == 0)
	{
		u32 count = 0;
		char *text = command->arguments[0];
		if((cstr_size(text) > 3) && bytes_compare(text, (char*)"###", 3))
		{
			box = UIFindBoxByKey(&engine->ui.game, text);
			count = box ? 1 : 0;
		}
		else
		{
			box = UIFindBoxByText(&engine->ui.game, text, true, &count);
		}
		if(count != 1)
		{
			EditorScriptReason(script, count ? (char*)"%u boxes of the game say it, which one?" : (char*)"nothing of the game that can be pressed says it", count);
			box = 0;
		}
	}
	return EditorScriptClickBox(script, box, 0.0f, MouseButton_Left, 1);
}

/** A click on the tab of an asset, in the window it is in. */
internal_f u32
EditorScriptClickTab(editor_script_t *script, engine_t *engine, char *asset)
{
	ui_box_t *box = 0;
	if(script->step == 0)
	{
		editor_tab_t *tab = EditorScriptTab(engine, asset);
		EditorScriptReason(script, tab ? (char*)"its tab is not on screen" : (char*)"it is not open");
		if(tab)
		{
			script->window = tab->window;
			char key[32];
			text_format(key, sizeof(key), "###tab_%u", (u32)(tab - g_editor_tabs.tabs));
			box = UIFindBoxByKey(&g_editor_tabs.windows[tab->window].ui, key);
		}
	}
	return EditorScriptClickBox(script, box, 0.0f, MouseButton_Left, 1);
}

internal_f u32
EditorScriptShow(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptClickTab(script, engine, command->arguments[0]);
}

/** A double click on the card of the asset, with the browser open where it is; with Ctrl, in a window of its own. */
internal_f u32
EditorScriptOpenIn(editor_script_t *script, engine_t *engine, editor_script_command_t *command, b32 b_window)
{
	editor_browser_t *browser = &g_editor.browser;
	if(script->stage == 0)
	{
		// The browser is in the level's tab: that one to the front.
		if((script->step == 0) && (g_editor_tabs.windows[WINDOW_MAIN].active == EDITOR_TAB_LEVEL))
		{
			script->window = WINDOW_MAIN;
			script->stage = 1;
		}
		else if(EditorScriptClickTab(script, engine, (char*)"level") == EditorScriptResult_Waiting)
		{
			return EditorScriptResult_Waiting;
		}
		else if(script->step == 0)
		{
			script->stage = 1;
		}
		return EditorScriptResult_Working;
	}

	char *path = command->arguments[0];
	if(script->stage == 1)
	{
		// Looking for its name in its folder: its card is on screen however many there are.
		asset_t *asset = AssetRegistryFind(SUBSYSTEM(&engine->shared_data, AssetRegistry), NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), path));
		if(!asset)
		{
			EditorScriptReason(script, "there is no such asset");
			return EditorScriptResult_Failed;
		}
		char folder[PLATFORM_MAX_PATH];
		text_format(folder, sizeof(folder), "%s", path);
		folder[EditorBrowserParentLength(path, cstr_size(path))] = 0;
		EditorBrowserClearFilters(browser);
		browser->folder = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), folder);
		text_format(browser->search, sizeof(browser->search), "%s", asset->name);
		browser->b_open = true;
		script->stage = 2;
		return EditorScriptResult_Working;
	}

	if(script->stage == 2)
	{
		char key[PLATFORM_MAX_PATH + 16];
		text_format(key, sizeof(key), "###asset_%s", path);
		EditorScriptReason(script, "its card is not in the browser");
		SetKeyState(InputKey_Ctrl, b_window);
		u32 result = EditorScriptClickBox(script, UIFindBoxByKey(&g_editor.ui, key), EditorTabsBottom(WINDOW_MAIN), MouseButton_Left, 2);
		if(result != EditorScriptResult_Done)
		{
			return result;
		}
		SetKeyState(InputKey_Ctrl, false);
		EditorBrowserClearFilters(browser);
		script->stage = 3;
		return EditorScriptResult_Working;
	}

	// A window of its own: the script goes on in it, as the keyboard does. (In a tab it may not open, on purpose: an expect says it.)
	editor_tab_t *tab = b_window ? EditorScriptTab(engine, path) : 0;
	if(b_window && (!tab || (tab->window == WINDOW_MAIN)))
	{
		EditorScriptReason(script, "it has no window of its own");
		return EditorScriptResult_Waiting;
	}
	script->window = tab ? tab->window : WINDOW_MAIN;
	return EditorScriptResult_Done;
}

internal_f u32
EditorScriptOpen(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptOpenIn(script, engine, command, false);
}

internal_f u32
EditorScriptOpenWindow(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptOpenIn(script, engine, command, true);
}

/////////////////////
//// Windows

/** From now on the mouse and the keyboard are in this window. */
internal_f u32
EditorScriptWindow(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	u32 window = (u32)command->numbers[0];
	if(!WindowManagerGet(&engine->window_manager, window))
	{
		EditorScriptReason(script, "it is not open");
		return EditorScriptResult_Waiting;
	}
	script->window = window;
	return EditorScriptResult_Done;
}

/** What the X of a child does (WM_CLOSE, windowShouldClose). The main one's closes the program, and the script with it. */
internal_f u32
EditorScriptCloseWindow(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	u32 window_idx = (u32)command->numbers[0];
	window_t *window = WindowManagerGet(&engine->window_manager, window_idx);
	if(script->step == 1)
	{
		return EditorScriptResult_Done; // a frame, to see what it did
	}
	if((window_idx == WINDOW_MAIN) || !window)
	{
		EditorScriptReason(script, "there is no such child window");
		return (window_idx == WINDOW_MAIN) ? EditorScriptResult_Failed : EditorScriptResult_Waiting;
	}
	window->b_close_asked = true;
	++script->step;
	return EditorScriptResult_Working;
}

/** The tab of an asset taken with the mouse and let go at (x, y), in pixels of the window it is in: outside it they can be negative, or
 * more than its size. The script goes on in the window where it ends. */
internal_f u32
EditorScriptDragTabTo(editor_script_t *script, engine_t *engine, char *asset, s32 x, s32 y)
{
	editor_tab_t *tab = EditorScriptTab(engine, asset);
	switch(script->step)
	{
		case 0:
		{
			// By the left of the tab: its x is on the right.
			ui_box_t *box = 0;
			if(tab)
			{
				char key[32];
				text_format(key, sizeof(key), "###tab_%u", (u32)(tab - g_editor_tabs.tabs));
				box = UIFindBoxByKey(&g_editor_tabs.windows[tab->window].ui, key);
			}
			if(!box)
			{
				EditorScriptReason(script, tab ? (char*)"its tab is not on screen" : (char*)"it is not open");
				return EditorScriptResult_Waiting;
			}
			script->window = tab->window;
			SetMousePosition((s32)box->visible_rect.x0 + 12, (s32)((box->visible_rect.y0 + box->visible_rect.y1) * 0.5f));
		}break;

		case 1:
		{
			SetMouseButtonState(MouseButton_Left, true);
		}break;

		case 2:
		{
			// Half way: a real mouse does not jump.
			s32 from_x = 0;
			s32 from_y = 0;
			InputMousePosition(&from_x, &from_y);
			SetMousePosition((from_x + x) / 2, (from_y + y) / 2);
		}break;

		case 3:
		{
			SetMousePosition(x, y);
		}break;

		case 4:
		{
			SetMouseButtonState(MouseButton_Left, false);
		}break;

		default:
		{
			script->window = tab ? tab->window : WINDOW_MAIN;
			return EditorScriptResult_Done;
		}
	}
	++script->step;
	return EditorScriptResult_Working;
}

internal_f u32
EditorScriptDragTab(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptDragTabTo(script, engine, command->arguments[0], command->numbers[1], command->numbers[2]);
}

/** Let go over the tabs of another window. */
internal_f u32
EditorScriptDragTabToWindow(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	window_manager_t *window_manager = &engine->window_manager;
	editor_tab_t *tab = EditorScriptTab(engine, command->arguments[0]);
	window_t *from = tab ? WindowManagerGet(window_manager, tab->window) : 0;
	window_t *to = WindowManagerGet(window_manager, (u32)command->numbers[1]);
	if(!from || !to)
	{
		EditorScriptReason(script, from ? (char*)"that window is not open" : (char*)"it is not open");
		return EditorScriptResult_Waiting;
	}

	// Where those tabs are, seen from the window it is in.
	s32 from_x = 0;
	s32 from_y = 0;
	s32 to_x = 0;
	s32 to_y = 0;
	WindowClientToScreen(from, 0, 0, &from_x, &from_y);
	WindowClientToScreen(to, 40, (s32)(EditorTabsBottom((u32)command->numbers[1]) - EDITOR_TABS_HEIGHT * 0.5f), &to_x, &to_y);
	s32 x = to_x - from_x;
	s32 y = to_y - from_y;
	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(from, &width, &height);
	if((script->step == 0) && (x >= 0) && (x < (s32)width) && (y > -(s32)EDITOR_TABS_HEIGHT) && (y < 2 * (s32)EDITOR_TABS_HEIGHT))
	{
		EditorScriptReason(script, "the tabs of the two windows are one over the other: the mouse cannot leave its own (try other sizes)");
		return EditorScriptResult_Failed;
	}
	return EditorScriptDragTabTo(script, engine, command->arguments[0], x, y);
}

/** From a point to another one, in pixels of its window: a wire. */
internal_f u32
EditorScriptDrag(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	s32 *points = command->numbers;
	switch(script->step)
	{
		case 0:
		{
			SetMousePosition(points[0], points[1]);
		}break;

		case 1:
		{
			SetMouseButtonState(MouseButton_Left, true);
		}break;

		case 2:
		{
			// Half way: a real mouse does not jump.
			SetMousePosition((points[0] + points[2]) / 2, (points[1] + points[3]) / 2);
		}break;

		case 3:
		{
			SetMousePosition(points[2], points[3]);
		}break;

		case 4:
		{
			SetMouseButtonState(MouseButton_Left, false);
		}break;

		default:
		{
			return EditorScriptResult_Done;
		}
	}
	++script->step;
	return EditorScriptResult_Working;
}

/////////////////////
//// The keyboard

/** The key called so in InputKey ("S", "Enter", "F1"). None if there is not one. */
internal_f u8
EditorScriptKeyByName(char *name, u32 length)
{
	type_definition *keys = ReflectionFindType(MetaType_InputKey);
	u32 prefix = cstr_size((char*)"InputKey_");
	for(u32 idx = 0;
		idx < keys->member_count;
		++idx)
	{
		char *key = keys->members[idx].name + prefix;
		if((cstr_size(key) == length) && bytes_compare(key, name, length))
		{
			u32 value = keys->members[idx].offset; // an enum's value (serializer.cpp)
			return (value < InputKey_Num) ? (u8)value : (u8)InputKey_None;
		}
	}
	return InputKey_None;
}

/** "Ctrl+Shift+Z": all of them down or up, the last one the last. False if one is not a key. */
internal_f b32
EditorScriptSetKeys(char *keys, b32 b_down, b32 b_only_look)
{
	char *at = keys;
	while(*at)
	{
		u32 length = 0;
		while(at[length] && (at[length] != '+'))
		{
			++length;
		}
		u8 key = EditorScriptKeyByName(at, length);
		if(key == InputKey_None)
		{
			return false;
		}
		if(!b_only_look)
		{
			SetKeyState(key, b_down);
			if(b_down && (key == InputKey_Backspace))
			{
				InputAddTextChar(INPUT_TEXT_BACKSPACE); // the system types it too
			}
		}
		at += length + (at[length] ? 1 : 0);
	}
	return true;
}

internal_f u32
EditorScriptKey(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	if(script->step < 2)
	{
		EditorScriptSetKeys(command->arguments[0], script->step == 0, false);
		++script->step;
		return EditorScriptResult_Working;
	}
	return EditorScriptResult_Done;
}

/** A letter per frame. */
internal_f u32
EditorScriptType(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	char letter = command->arguments[0][script->step];
	if(!letter)
	{
		return EditorScriptResult_Done;
	}
	InputAddTextChar((u8)letter);
	++script->step;
	return EditorScriptResult_Working;
}

internal_f u32
EditorScriptWait(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return ((s32)script->step++ < command->numbers[0]) ? EditorScriptResult_Working : EditorScriptResult_Done;
}

/////////////////////
//// What there has to be

internal_f u32
EditorScriptExpect(b32 b_is)
{
	return b_is ? EditorScriptResult_Done : EditorScriptResult_Waiting;
}

internal_f u32
EditorScriptExpectWindows(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	s32 count = 0;
	for(u32 idx = 0;
		idx < WINDOWS_MAX;
		++idx)
	{
		count += WindowManagerGet(&engine->window_manager, idx) ? 1 : 0;
	}
	EditorScriptReason(script, "there are %d", count);
	return EditorScriptExpect(count == command->numbers[0]);
}

internal_f u32
EditorScriptExpectTab(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	editor_tab_t *tab = EditorScriptTab(engine, command->arguments[0]);
	EditorScriptReason(script, tab ? (char*)"it is in window %u" : (char*)"it is not open", tab ? tab->window : 0);
	return EditorScriptExpect(tab && ((s32)tab->window == command->numbers[2]));
}

internal_f u32
EditorScriptExpectNoTab(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	EditorScriptReason(script, "it is open");
	return EditorScriptExpect(!EditorScriptTab(engine, command->arguments[0]));
}

/** The tab in front of its window. */
internal_f u32
EditorScriptExpectFront(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	editor_tab_t *tab = EditorScriptTab(engine, command->arguments[0]);
	EditorScriptReason(script, tab ? (char*)"another one is in front of it" : (char*)"it is not open");
	return EditorScriptExpect(tab && (&g_editor_tabs.tabs[g_editor_tabs.windows[tab->window].active] == tab));
}

/** If the tab is open and has something that is not saved, or not. */
internal_f u32
EditorScriptExpectDirtyIs(editor_script_t *script, engine_t *engine, editor_script_command_t *command, b32 b_dirty)
{
	editor_tab_t *tab = EditorScriptTab(engine, command->arguments[0]);
	if(!tab)
	{
		EditorScriptReason(script, "it is not open");
		return EditorScriptResult_Waiting;
	}
	editor_tab_is_dirty_t *is_dirty = EditorTabKind(tab)->is_dirty;
	b32 b_is = is_dirty && is_dirty(tab);
	EditorScriptReason(script, b_is ? (char*)"it has changes" : (char*)"it has no changes");
	return EditorScriptExpect((b_is != 0) == (b_dirty != 0));
}

internal_f u32
EditorScriptExpectDirty(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptExpectDirtyIs(script, engine, command, true);
}

internal_f u32
EditorScriptExpectSaved(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	return EditorScriptExpectDirtyIs(script, engine, command, false);
}

internal_f u32
EditorScriptExpectBox(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	u32 count = 0;
	f32 top = 0.0f;
	EditorScriptFindText(script, command->arguments[0], false, &count, &top);
	EditorScriptReason(script, "nothing on screen says it");
	return EditorScriptExpect(count > 0);
}

/** A text of the game's widgets, whole. */
internal_f u32
EditorScriptExpectGameText(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	u32 count = 0;
	UIFindBoxByText(&engine->ui.game, command->arguments[0], false, &count);
	EditorScriptReason(script, "the game does not say it");
	return EditorScriptExpect(count > 0);
}

internal_f u32
EditorScriptExpectNoBox(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	u32 count = 0;
	f32 top = 0.0f;
	EditorScriptFindText(script, command->arguments[0], false, &count, &top);
	EditorScriptReason(script, "%u on screen say it", count);
	return EditorScriptExpect(count == 0);
}

/** The notice of the tab in front, or the level's, has this in it. */
internal_f u32
EditorScriptExpectNotice(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	editor_notice_t *notices[] = { g_editor_tabs.tabs[g_editor_tabs.windows[script->window].active].notice, &g_editor.notice };
	u32 length = cstr_size(command->arguments[0]);
	EditorScriptReason(script, "there is no notice");
	for(u32 notice_idx = 0;
		notice_idx < ArrayCount(notices);
		++notice_idx)
	{
		editor_notice_t *notice = notices[notice_idx];
		if(!notice || (notice->seconds_left <= 0.0f))
		{
			continue;
		}
		EditorScriptReason(script, "the notice is \"%s\"", notice->text);
		for(char *at = notice->text;
			cstr_size(at) >= length;
			++at)
		{
			if(bytes_compare(at, command->arguments[0], length))
			{
				return EditorScriptResult_Done;
			}
		}
	}
	return EditorScriptResult_Waiting;
}

/** If something of this UI is not in its place: a box to press that is cut, or (b_panels) two panels one over the other. Its reason is set. */
internal_f b32
EditorScriptLayoutIsWrong(editor_script_t *script, ui_state_t *ui, b32 b_panels)
{
	ui_box_t *box = ui->root;
	while(box)
	{
		// What a canvas has inside is wherever it was dragged to: it is not looked at.
		b32 b_floating = (box->flags & (UIBoxFlag_FloatingX | UIBoxFlag_FloatingY)) != 0;
		b32 b_in_canvas = b_floating && box->parent && (box->parent != ui->root) && (box->parent->flags & UIBoxFlag_Clip) &&
		                  !(box->parent->flags & UIBoxFlag_ScrollY);
		if(b_in_canvas)
		{
			ui_box_t *last = box;
			while(last->last)
			{
				last = last->last;
			}
			box = UIBoxAfter(last, ui->root);
			continue;
		}

		// To press: seen from side to side, and from top to bottom but in what scrolls.
		b32 b_scrolls = false;
		for(ui_box_t *parent = box->parent;
			parent;
			parent = parent->parent)
		{
			b_scrolls = b_scrolls || (parent->flags & UIBoxFlag_ScrollY);
		}
		b32 b_seen = UIBoxIsSeen(box);
		b32 b_cut_x = (box->visible_rect.x0 > box->rect.x0 + 1.0f) || (box->visible_rect.x1 < box->rect.x1 - 1.0f);
		b32 b_cut_y = (box->visible_rect.y0 > box->rect.y0 + 1.0f) || (box->visible_rect.y1 < box->rect.y1 - 1.0f);
		if((box->flags & UIBoxFlag_Clickable) && ((b_seen && b_cut_x) || (!b_scrolls && (!b_seen || b_cut_y))))
		{
			EditorScriptReason(script, "\"%.*s\" is cut: it is at %d %d - %d %d and only %d %d - %d %d is seen", (s32)box->text_length, box->text,
			                   (s32)box->rect.x0, (s32)box->rect.y0, (s32)box->rect.x1, (s32)box->rect.y1, (s32)box->visible_rect.x0,
			                   (s32)box->visible_rect.y0, (s32)box->visible_rect.x1, (s32)box->visible_rect.y1);
			return true;
		}

		// A panel: against the ones after it. One as big as the window is what is behind the others.
		b32 b_behind = (box->rect.x1 - box->rect.x0 >= ui->root->rect.x1 - ui->root->rect.x0) &&
		               (box->rect.y1 - box->rect.y0 >= ui->root->rect.y1 - ui->root->rect.y0);
		for(ui_box_t *other = (b_panels && !b_behind && (box->parent == ui->root)) ? box->next : 0;
			other;
			other = other->next)
		{
			b32 b_are_panels = (box->flags & other->flags & UIBoxFlag_DrawBackground) && !((box->flags | other->flags) & UIBoxFlag_NoMouse);
			ui_rect_t both = UIRectIntersect(box->visible_rect, other->visible_rect);
			if(b_are_panels && (both.x1 > both.x0 + 1.0f) && (both.y1 > both.y0 + 1.0f))
			{
				EditorScriptReason(script, "two panels are one over the other: %d %d - %d %d and %d %d - %d %d", (s32)box->rect.x0, (s32)box->rect.y0,
				                   (s32)box->rect.x1, (s32)box->rect.y1, (s32)other->rect.x0, (s32)other->rect.y0, (s32)other->rect.x1, (s32)other->rect.y1);
				return true;
			}
		}
		box = UIBoxAfter(box, ui->root);
	}
	return false;
}

/** Everything of the script's window is in its place. */
internal_f u32
EditorScriptExpectLayout(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	// A tab just opened is not drawn yet: a frame for it.
	if(script->step++ < 2)
	{
		return EditorScriptResult_Working;
	}
	return EditorScriptExpect(!EditorScriptLayoutIsWrong(script, &g_editor_tabs.windows[script->window].ui, false) && // its tabs are over a bar
	                          !EditorScriptLayoutIsWrong(script, EditorScriptContentUI(script->window), true));
}

/** A file over another one, as a build does with the game's library. */
internal_f u32
EditorScriptCopyFile(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	EditorScriptReason(script, "it could not be copied (error %u)", PlatformLastError());
	return PlatformCopyFile(command->arguments[0], command->arguments[1]) ? EditorScriptResult_Done : EditorScriptResult_Waiting;
}

/** The script's window as a PNG, once every mesh is in. Done when the file is written. */
internal_f u32
EditorScriptScreenshot(editor_script_t *script, engine_t *engine, editor_script_command_t *command)
{
	if(script->step == 0)
	{
		EditorScriptReason(script, "there are meshes still loading, or another screenshot being written");
		if((PlatformAtomicLoad(&engine->shared_data.mesh_import_data.pending_importing_meshes) != 0) ||
		   !EngineRequestScreenshot(engine, command->arguments[0], script->window))
		{
			return EditorScriptResult_Waiting;
		}
		++script->step;
		return EditorScriptResult_Working;
	}
	EditorScriptReason(script, "it was not written");
	return EditorScriptExpect(PlatformAtomicLoad(&engine->screenshot.b_in_flight) == 0);
}

/////////////////////
//// The commands

/** A frame of a command. */
typedef u32 editor_script_run_t(editor_script_t *script, engine_t *engine, editor_script_command_t *command);

struct editor_script_command_desc_t
{
	char *name;
	char *arguments; // a letter each: t a text, k keys, n a number, w the word "window"
	editor_script_run_t *run;
};

static const editor_script_command_desc_t k_editor_script_commands[] =
{
	{ "open",           "t",   EditorScriptOpen           }, // an asset, from the browser
	{ "open_window",    "t",   EditorScriptOpenWindow     }, // the same, in a window of its own (Ctrl)
	{ "show",           "t",   EditorScriptShow           }, // its tab to the front ("level": the level's)
	{ "click",          "t",   EditorScriptClick          },
	{ "click_game",     "t",   EditorScriptClickGameText  }, // in what the game draws while it plays
	{ "double_click",   "t",   EditorScriptDoubleClick    },
	{ "right_click",    "t",   EditorScriptRightClick     },
	{ "key",            "k",   EditorScriptKey            }, // Ctrl+S
	{ "type",           "t",   EditorScriptType           },
	{ "wait",           "n",   EditorScriptWait           }, // frames
	{ "window",         "n",   EditorScriptWindow         }, // what comes next is in this one
	{ "drag",           "nnnn", EditorScriptDrag          }, // from a point to another one, in pixels of its window
	{ "drag_tab",       "tnn", EditorScriptDragTab        }, // to a point, in pixels of its window
	{ "drag_tab_to_window", "tn", EditorScriptDragTabToWindow }, // to its tabs
	{ "close_window",   "n",   EditorScriptCloseWindow    }, // its X
	{ "copy_file",      "tt",  EditorScriptCopyFile       }, // over another one
	{ "screenshot",     "t",   EditorScriptScreenshot     }, // of the window it is in
	{ "expect windows", "n",   EditorScriptExpectWindows  },
	{ "expect tab",     "twn", EditorScriptExpectTab      },
	{ "expect no_tab",  "t",   EditorScriptExpectNoTab    },
	{ "expect front",   "t",   EditorScriptExpectFront    },
	{ "expect dirty",   "t",   EditorScriptExpectDirty    },
	{ "expect saved",   "t",   EditorScriptExpectSaved    },
	{ "expect box",     "t",   EditorScriptExpectBox      },
	{ "expect no_box",  "t",   EditorScriptExpectNoBox    },
	{ "expect game_text", "t", EditorScriptExpectGameText }, // in what the game draws while it plays (its widgets)
	{ "expect notice",  "t",   EditorScriptExpectNotice   },
	{ "expect layout",  "",    EditorScriptExpectLayout   }, // nothing cut, no panel over another
};

/** The next word of a line, or what is between quotes, with a 0 after it; at goes past it. 0 = the line ended (or a # starts a comment).
 * b_open_quote: its quotes do not close. */
internal_f char*
EditorScriptNextWord(char **at, b32 *b_open_quote)
{
	char *start = *at;
	while((*start == ' ') || (*start == '\t'))
	{
		++start;
	}
	*at = start;
	if(!*start || (*start == '#'))
	{
		return 0;
	}
	b32 b_quoted = (*start == '"');
	start += b_quoted ? 1 : 0;
	char *end = start;
	while(*end && (b_quoted ? (*end != '"') : ((*end != ' ') && (*end != '\t'))))
	{
		++end;
	}
	*b_open_quote = b_quoted && !*end;
	*at = *end ? (end + 1) : end;
	*end = 0;
	return start;
}

/** The arguments of a command, checked against its row. False, with why in the script's reason. */
internal_f b32
EditorScriptReadArguments(editor_script_t *script, editor_script_command_t *command, char *at)
{
	editor_script_command_desc_t *desc = (editor_script_command_desc_t*)&k_editor_script_commands[command->command];
	u32 wanted = cstr_size(desc->arguments);
	b32 b_open_quote = false;
	for(u32 idx = 0;
		idx < wanted;
		++idx)
	{
		char *word = EditorScriptNextWord(&at, &b_open_quote);
		if(!word || b_open_quote)
		{
			EditorScriptReason(script, "line %u: %s: %s", command->line, desc->name, word ? (char*)"its quotes do not close" : (char*)"something is missing");
			return false;
		}
		command->arguments[idx] = word;
		char kind = desc->arguments[idx];
		b32 b_ok = (kind != 'n') || TextParseS32(word, cstr_size(word), &command->numbers[idx]);
		b_ok = b_ok && ((kind != 'w') || cstr_compare(word, (char*)"window"));
		b_ok = b_ok && ((kind != 'k') || EditorScriptSetKeys(word, false, true));
		if(!b_ok)
		{
			EditorScriptReason(script, "line %u: %s: \"%s\" is not %s", command->line, desc->name, word,
			                   (kind == 'n') ? (char*)"a number" : ((kind == 'k') ? (char*)"a key" : (char*)"the word window"));
			return false;
		}
	}
	if(EditorScriptNextWord(&at, &b_open_quote))
	{
		EditorScriptReason(script, "line %u: %s: there is something more after it", command->line, desc->name);
		return false;
	}
	return true;
}

global_f b32
EditorScriptRead(editor_script_t *script, char *text)
{
	script->command_count = 0;
	script->reason[0] = 0;
	char *next = text;
	for(u32 line = 1;
		next;
		++line)
	{
		// The line by itself, without its end (\n, \r\n).
		char *at = next;
		char *end = at;
		while(*end && (*end != '\n'))
		{
			++end;
		}
		next = *end ? (end + 1) : 0;
		*end = 0;
		if((end > at) && (end[-1] == '\r'))
		{
			end[-1] = 0;
		}

		b32 b_open_quote = false;
		char *name = EditorScriptNextWord(&at, &b_open_quote);
		if(!name)
		{
			continue;
		}
		// What is expected is part of the command's name.
		char full_name[64];
		if(cstr_compare(name, (char*)"expect"))
		{
			char *what = EditorScriptNextWord(&at, &b_open_quote);
			text_format(full_name, sizeof(full_name), "expect %s", what ? what : (char*)"");
			name = full_name;
		}

		if(script->command_count == EDITOR_SCRIPT_COMMANDS_MAX)
		{
			EditorScriptReason(script, "line %u: more than %u commands", line, EDITOR_SCRIPT_COMMANDS_MAX);
			return false;
		}
		editor_script_command_t *command = &script->commands[script->command_count];
		*command = {};
		command->line = line;
		command->command = ArrayCount(k_editor_script_commands);
		for(u32 idx = 0;
			idx < ArrayCount(k_editor_script_commands);
			++idx)
		{
			if(cstr_compare(k_editor_script_commands[idx].name, name))
			{
				command->command = idx;
				break;
			}
		}
		if(command->command == ArrayCount(k_editor_script_commands))
		{
			EditorScriptReason(script, "line %u: there is no command \"%s\"", line, name);
			return false;
		}
		if(!EditorScriptReadArguments(script, command, at))
		{
			return false;
		}
		++script->command_count;
	}
	if(script->command_count == 0)
	{
		EditorScriptReason(script, "it has no commands");
	}
	return script->command_count > 0;
}

/** The editor quits. The exit code stays as it was (it failed) but if every command was done. */
internal_f void
EditorScriptEnd(editor_script_t *script, engine_t *engine, b32 b_done)
{
	script->b_running = false;
	engine->is_running = false;
	if(b_done && (engine->exit_code == EngineExitCode_ScriptFailed))
	{
		engine->exit_code = EngineExitCode_Ok;
	}
}

global_f void
EditorScriptStart(engine_t *engine)
{
	editor_script_t *script = &g_editor_script;
	script->file = CommandLineGet((char*)"script");
	if(!script->file)
	{
		return;
	}
	engine->exit_code = EngineExitCode_ScriptFailed;

	// The file, in the script's own memory: its commands point to it.
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t file = {};
	if(!PlatformReadFile(temp_arena, script->file, &file) || (file.size >= sizeof(script->text)))
	{
		LOG(LogEditor, Error, "--script: %s could not be read (%u bytes at most)", script->file, (u32)sizeof(script->text) - 1);
		EditorScriptEnd(script, engine, false);
		return;
	}
	bytes_copy(script->text, file.data, (u32)file.size);
	script->text[file.size] = 0;
	if(!EditorScriptRead(script, script->text))
	{
		LOG(LogEditor, Error, "--script: %s, %s", script->file, script->reason);
		EditorScriptEnd(script, engine, false);
		return;
	}
	script->b_running = true;
	script->window = WINDOW_MAIN;
	LOG(LogEditor, Log, "--script: %s, %u commands", script->file, script->command_count);
}

global_f EDITOR_APPLY_SCRIPT(EditorApplyScript)
{
	editor_script_t *script = &g_editor_script;
	if(!script->b_running || !g_editor_tabs.b_start_done || !NameIsNone(g_editor_tabs.ask_open))
	{
		return; // what the command line opens (--asset) goes first, and what a command opened is there for the next one
	}

	// The mouse and the keyboard are the script's: as it left them, with nothing pressed in this frame yet.
	g_input = script->input;
	InputBeginFrame();

	// Its window was closed: the keyboard went to the main one.
	if(!WindowManagerGet(&engine->window_manager, script->window))
	{
		script->window = WINDOW_MAIN;
	}

	editor_script_command_t *command = &script->commands[script->current];
	editor_script_command_desc_t *desc = (editor_script_command_desc_t*)&k_editor_script_commands[command->command];
	u32 result = desc->run(script, engine, command);

	engine->window_manager.mouse_window = script->window;
	engine->window_manager.focus_window = script->window;
	script->input = g_input;

	if(result == EditorScriptResult_Waiting)
	{
		++script->waited;
	}
	if((result == EditorScriptResult_Failed) || (script->waited > EDITOR_SCRIPT_WAIT_FRAMES))
	{
		LOG(LogEditor, Error, "%s:%u: %s %s: %s", script->file, command->line, desc->name, command->arguments[0] ? command->arguments[0] : (char*)"", script->reason);
		EditorScriptEnd(script, engine, false);
	}
	else if(result == EditorScriptResult_Done)
	{
		++script->current;
		script->stage = 0;
		script->step = 0;
		script->waited = 0;
		if(script->current == script->command_count)
		{
			LOG(LogEditor, Log, "--script: %s, all done", script->file);
			EditorScriptEnd(script, engine, true);
		}
	}
}

#endif // WITH_EDITOR
