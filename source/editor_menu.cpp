/* date = December 25th 2026 */

/* editor_menu.h. */

#if WITH_EDITOR

struct editor_menu_desc_t
{
	u32 menu;
	char *text;
};

static const editor_menu_desc_t k_editor_menus[] =
{
	{ EditorMenu_File,     "File###menu_file" },
	{ EditorMenu_Edit,     "Edit###menu_edit" },
	{ EditorMenu_Actions,  "Actions###menu_actions" },
	{ EditorMenu_Tools,    "Tools###menu_tools" },
	{ EditorMenu_Settings, "Settings###menu_settings" },
};
static_assert((ArrayCount(k_editor_menus)) == EditorMenu_Num, "Every menu has its row");

struct editor_menu_item_desc_t
{
	u32 item;
	u32 menu;
	char *text;
	char *playing_text; // while the game plays, 0 = the same
};

static const editor_menu_item_desc_t k_editor_menu_items[] =
{
	{ EditorMenuItem_Save,           EditorMenu_File,     "Save (Ctrl+S)###menu_save", 0 },
	{ EditorMenuItem_Undo,           EditorMenu_Edit,     "Undo (Ctrl+Z)###menu_undo", 0 },
	{ EditorMenuItem_Redo,           EditorMenu_Edit,     "Redo (Ctrl+Y)###menu_redo", 0 },
	{ EditorMenuItem_Play,           EditorMenu_Actions,  "Play (P)###menu_play", "Stop (P)###menu_play" },
	{ EditorMenuItem_PlayCooked,     EditorMenu_Actions,  "Play cooked###menu_play_cooked", 0 },
	{ EditorMenuItem_BuildGame,      EditorMenu_Actions,  "Build game (F10)###menu_build", 0 },
	{ EditorMenuItem_Cook,           EditorMenu_Actions,  "Cook the game###menu_cook", 0 },
	{ EditorMenuItem_SettingsEngine, EditorMenu_Settings, "Engine###menu_settings_engine", 0 },
	{ EditorMenuItem_SettingsGame,   EditorMenu_Settings, "Game###menu_settings_game", 0 },
	{ EditorMenuItem_SettingsCook,   EditorMenu_Settings, "Cook###menu_settings_cook", 0 },
	{ EditorMenuItem_Tags,           EditorMenu_Tools,    "Tags###menu_tags", 0 },
};
static_assert((ArrayCount(k_editor_menu_items)) == EditorMenuItem_Num - 2, "Every item has its row (all but None and the tools)");

global_f b32
EditorMenuItemIsOn(u32 item, editor_menu_state_t *state)
{
	switch(item)
	{
		case EditorMenuItem_Save:
		case EditorMenuItem_Undo:
		case EditorMenuItem_Redo:
		{
			return state->b_file;
		}

		case EditorMenuItem_PlayCooked:
		{
			return !state->b_playing;
		}

		// One thing at a time: both compile the game.
		case EditorMenuItem_BuildGame:
		{
			return !state->b_building && !state->b_cooking;
		}

		case EditorMenuItem_Cook:
		{
			return !state->b_playing && !state->b_building && !state->b_cooking;
		}
	}
	return true;
}

/** A line of a list. Off, it is only its text. */
internal_f b32
EditorMenuBuildItem(ui_state_t *ui, char *text, b32 b_on)
{
	if(b_on)
	{
		return UIDropdownItem(ui, text, false);
	}
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, text);
	box->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	box->background_color = ui->theme.panel_background;
	box->text_color = ui->theme.text_weak;
	return false;
}

/** What is in the list of a menu. */
internal_f void
EditorMenuBuildList(ui_state_t *ui, u32 menu, editor_menu_state_t *state, editor_menu_asked_t *asked)
{
	for(u32 idx = 0;
		idx < (ArrayCount(k_editor_menu_items));
		++idx)
	{
		editor_menu_item_desc_t *desc = (editor_menu_item_desc_t*)&k_editor_menu_items[idx];
		if(desc->menu != menu)
		{
			continue;
		}
		char *text = (state->b_playing && desc->playing_text) ? desc->playing_text : desc->text;
		if(EditorMenuBuildItem(ui, text, EditorMenuItemIsOn(desc->item, state)))
		{
			asked->item = desc->item;
		}
	}
	if(menu != EditorMenu_Tools)
	{
		return;
	}
	for(u32 tool = EditorTool_None + 1;
		tool < EditorTool_Num;
		++tool)
	{
		if(!EditorToolDesc(tool)->b_hidden && EditorMenuBuildItem(ui, EditorToolDesc(tool)->title, true))
		{
			asked->item = EditorMenuItem_Tool;
			asked->tool = tool;
		}
	}
}

global_f editor_menu_asked_t
EditorMenuBuild(ui_state_t *ui, f32 window_width, editor_menu_state_t *state)
{
	editor_menu_asked_t asked = {};
	ui_box_t *bar = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "###menu_bar", { 0.0f, 0.0f, window_width, EDITOR_MENU_HEIGHT });
	bar->background_color = ui->theme.panel_background;
	bar->child_layout_axis = UIAxis_X;
	UIPushParent(ui, bar);
	UIPushTextPadding(ui, 10.0f);
	ui_box_t *titles[EditorMenu_Num] = {};
	b32 b_some_open = false;
	u32 hovered = EditorMenu_Num;
	for(u32 menu = 0;
		menu < EditorMenu_Num;
		++menu)
	{
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *title = UIBuildBox(ui, flags, k_editor_menus[menu].text);
		title->pref_size[UIAxis_Y] = UIPixels(EDITOR_MENU_HEIGHT, 1.0f); // as tall as the bar, whatever its padding
		ui_signal_t signal = UISignalFromBox(ui, title);
		titles[menu] = title;
		b_some_open = b_some_open || UIPopupIsOpen(ui, title->key);
		if(signal.b_hovering)
		{
			hovered = menu;
		}
		if(signal.b_pressed)
		{
			UIPopupOpen(ui, title->key);
			b_some_open = true;
		}
	}
	// With one open, the mouse on another title opens that one.
	if(b_some_open && (hovered != EditorMenu_Num) && !UIPopupIsOpen(ui, titles[hovered]->key))
	{
		UIPopupOpen(ui, titles[hovered]->key);
	}
	for(u32 menu = 0;
		menu < EditorMenu_Num;
		++menu)
	{
		b32 b_open = UIPopupIsOpen(ui, titles[menu]->key);
		titles[menu]->background_color = b_open ? ui->theme.button_background : ui->theme.panel_background;
	}
	UIPopTextPadding(ui);
	UIPopParent(ui);

	// What goes on behind, at the right.
	if(state->b_building || state->b_cooking)
	{
		ui_box_t *busy = UIBuildBoxAt(ui, UIBoxFlag_DrawText, state->b_cooking ? (char*)"Cooking...###menu_busy" : (char*)"Building...###menu_busy",
		                              { window_width - 100.0f, 0.0f, window_width, EDITOR_MENU_HEIGHT });
		busy->text_color = ui->theme.accent;
	}

	for(u32 menu = 0;
		menu < EditorMenu_Num;
		++menu)
	{
		ui_rect_t anchor = titles[menu]->rect;
		anchor.x1 = anchor.x0 + EDITOR_MENU_LIST_WIDTH;
		if(UIPopupBegin(ui, titles[menu]->key, anchor))
		{
			EditorMenuBuildList(ui, menu, state, &asked);
			UIDropdownEnd(ui);
		}
	}
	return asked;
}

#endif // WITH_EDITOR
