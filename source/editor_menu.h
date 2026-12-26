/* date = December 25th 2026 */

/* The menu bar of the editor: at the top of the main window, over the tabs, whatever is in front. Each item asks for what a key or a button
 * already does; the tabs do it (EditorTabsApplyMenu). */

#ifndef EDITOR_MENU_H
#define EDITOR_MENU_H

#if WITH_EDITOR

#define EDITOR_MENU_HEIGHT     24.0f // of the bar
#define EDITOR_MENU_LIST_WIDTH 190.0f

enum enum_editor_menu
{
	EditorMenu_File,
	EditorMenu_Edit,
	EditorMenu_Actions,
	EditorMenu_Tools, // its items are the tools (k_editor_tools)
	EditorMenu_Settings,

	EditorMenu_Num
};

enum enum_editor_menu_item
{
	EditorMenuItem_None,
	EditorMenuItem_Save,
	EditorMenuItem_Undo,
	EditorMenuItem_Redo,
	EditorMenuItem_Play, // or Stop, while it plays
	EditorMenuItem_PlayCooked,
	EditorMenuItem_BuildGame,
	EditorMenuItem_Cook,
	EditorMenuItem_SettingsEngine,
	EditorMenuItem_SettingsGame,
	EditorMenuItem_SettingsCook,
	EditorMenuItem_Tags, // the gameplay tags of the project, in their tab (editor_tags.h)
	EditorMenuItem_Tool, // which one: editor_menu_asked_t::tool

	EditorMenuItem_Num
};

/* What the bar has to know of the editor: what can be asked for now. */
struct editor_menu_state_t
{
	b32 b_file;     // the tab in front can be saved, and undone
	b32 b_playing;
	b32 b_building; // the game's code is being compiled
	b32 b_cooking;
};

struct editor_menu_asked_t
{
	u32 item; // enum_editor_menu_item, None = nothing
	u32 tool; // enum_editor_tool
};

/** Whether the item can be asked for now. */
global_f b32
EditorMenuItemIsOn(u32 item, editor_menu_state_t *state);

/** Builds the bar at the top of the window (inside UIBeginFrame / UIEndFrame) and returns what was picked in it. */
global_f editor_menu_asked_t
EditorMenuBuild(ui_state_t *ui, f32 window_width, editor_menu_state_t *state);

#endif // WITH_EDITOR

#endif // EDITOR_MENU_H
