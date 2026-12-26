/* date = December 23rd 2026 */

/* The tabs of the editor: the level and the assets that are open, each one with the editor of its class. They are on top of every window
 * (window_manager.h): the main one has the level's, which is always there; the children, only assets.
 *
 *   - double click in the browser opens an asset in a tab of the main window; Ctrl + double click, in a window of its own;
 *   - an asset is open only once: opening it again brings its tab to the front;
 *   - a tab dragged out of the tabs goes to a window of its own, and dropped on another window's tabs, to that window;
 *   - Ctrl+S saves the one in front, Ctrl+W (or its x) closes it; with something not saved the first time only warns.
 *
 * A new class of asset with an editor = its enum + a row in k_editor_tab_kinds (editor_tab.cpp) with its functions. What a tab has goes in
 * its own piece of memory (EDITOR_TAB_MEMORY), which starts from zero each time one is opened there.
 *
 * What is in a tab is built as if it were the whole window, and moved down under the tabs afterwards (UIDrawMoveDown): the editors know
 * nothing of tabs. What is seen in the world (the level, an actor type) does take the whole window, and the tabs go over it. */

#if WITH_EDITOR

#define EDITOR_TABS_MAX            8  // assets open at the same time, the level apart (one kind of handle each: HandleKind_PreviewFirst)
#define EDITOR_TAB_LEVEL           0  // its place in the array
#define EDITOR_TABS_HEIGHT         30.0f
#define EDITOR_TABS_PLAY_WIDTH     60.0f // the Stop of Play, at the right
#define EDITOR_TAB_WIDTH_MAX       220.0f
#define EDITOR_TAB_MENU_WIDTH      200.0f
#define EDITOR_TAB_WORLD_ACTORS    2  // the world of an actor type or a mesh: the one that is seen, and room for it to be made again
#define EDITOR_TAB_ACTOR_VIEW_HEIGHT 5.0f // world units seen from top to bottom, for an actor type without a mesh
#define EDITOR_TAB_CLOSE_FRAMES    4  // its memory waits this long: the render thread may still be drawing from it
#define EDITOR_TAB_WINDOW_WIDTH    1280 // of a new window
#define EDITOR_TAB_WINDOW_HEIGHT   760
#define EDITOR_TAB_MEMORY          (Megabyte(3) + Kilobyte(256)) // the UI's boxes, 1.6 MB, and the editor's state and history
#define EDITOR_TAB_WINDOW_MEMORY   (Megabyte(1) + Kilobyte(768)) // the UI of a window's tabs
#define EDITOR_TABS_MEMORY         (EDITOR_TABS_MAX * EDITOR_TAB_MEMORY + WINDOWS_MAX * EDITOR_TAB_WINDOW_MEMORY + Kilobyte(64))
static_assert(EDITOR_TABS_MAX <= HandleKind_PreviewLast - HandleKind_PreviewFirst + 1, "Every tab needs a kind of handle for its world");

enum enum_editor_tab_kind
{
	EditorTab_None,
	EditorTab_Level,
	EditorTab_Actor,
	EditorTab_Animation,
	EditorTab_Widget,
	EditorTab_DataAsset,
	EditorTab_Mesh,
	EditorTab_Texture,
	EditorTab_Blueprint,
	EditorTab_References, // of no asset: EDITOR_REFERENCES_TAB is its name
	EditorTab_Tags,       // of no asset either: EDITOR_TAGS_TAB

	EditorTab_Num
};

struct editor_tab_t
{
	u32 kind;               // enum_editor_tab_kind, None = free
	name_t asset;           // none = the level's
	u32 asset_type;
	u32 window;             // the one it is in (window_manager.h)
	u32 order;              // from left to right: the ones opened later have a bigger one
	u32 closing_frames;     // > 0: closed, and its memory waits
	arena_t memory;
	u64 ui_memory_used;     // of it, what the UI took: what comes after it can be made again
	ui_state_t *ui;
	void *state;            // what its kind keeps
	editor_notice_t *notice; // where its editor says things
	actor_manager_t *world;  // of its own, 0 = it has none
	u32 handle_kind;         // enum_handle_kind of its actors
	actor_handle_t opened_from; // the actor it was opened from, of the level or of another tab; none = nobody
};

/* What a tab has in a frame. */
struct editor_tab_frame_t
{
	engine_t *engine;
	u32 window;
	u32 window_width;      // the whole window's
	u32 window_height;
	ui_input_t *ui_input;  // of what is under the tabs
	ui_draw_list_t *draw;
	debug_draw_list_t *debug_draw;
	font_t *font;
	font_t *mono_font;
	f32 dt;
};

/** Its asset is opened, with everything it needs in tab->memory. False (said in the log) if it cannot be: the tab is closed. */
typedef b32 editor_tab_open_t(editor_tab_t *tab, engine_t *engine);

/** A frame, when it is the one in front of its window: builds its UI and does what it asks. */
typedef void editor_tab_update_t(editor_tab_t *tab, editor_tab_frame_t *frame);

/** If there is something that is not saved. */
typedef b32 editor_tab_is_dirty_t(editor_tab_t *tab);

/** Lets go of what it took (textures, actors). */
typedef void editor_tab_close_t(editor_tab_t *tab);

/** What it has open as text (AssetFileWriteText), and back: the game's types are about to change, and it has bytes of the old ones. */
typedef b32 editor_tab_write_text_t(editor_tab_t *tab, arena_t *arena, buffer_t *text);
typedef b32 editor_tab_read_text_t(editor_tab_t *tab, engine_t *engine, buffer_t text);

/** Its file says something else now (an asset it names was renamed) and there was nothing to save: it is read again, in the same tab. */
typedef b32 editor_tab_read_file_t(editor_tab_t *tab, engine_t *engine);

/** Save, Undo or Redo (enum_editor_file_action), as with its keys: from the menu bar. */
typedef void editor_tab_file_action_t(editor_tab_t *tab, u32 action);

struct editor_tab_kind_desc_t
{
	u32 kind;
	b32 b_scene;                         // it is seen in the world; if not, it is all UI
	editor_tab_open_t *open;
	editor_tab_update_t *update;
	editor_tab_is_dirty_t *is_dirty;     // 0 = there is nothing to save
	editor_tab_close_t *close;           // 0 = it took nothing
	editor_tab_write_text_t *write_text; // 0 = it has nothing of the game's types
	editor_tab_read_text_t *read_text;
	editor_tab_read_file_t *read_file;   // 0 = it shows nothing its file names
	editor_tab_file_action_t *file_action; // 0 = there is nothing to save nor undo
};

enum enum_editor_tab_request
{
	EditorTabRequest_None,
	EditorTabRequest_Show,
	EditorTabRequest_Close,
	EditorTabRequest_Move, // to the window at (x, y) of the screen, or a new one there

	EditorTabRequest_Num
};

/* What was asked in the tabs this frame: done when every window is built. */
struct editor_tab_request_t
{
	u32 request; // enum_editor_tab_request
	u32 tab;
	s32 x;
	s32 y;
};

struct editor_tab_window_t
{
	ui_state_t ui;   // of the tabs on top; what is under them has its own
	u32 active;      // the tab in front
	u32 menu_tab;    // the one the menu of the right button is of
	name_t titled;   // whose name the window (a child) has
};

struct editor_tabs_t
{
	editor_tab_t tabs[1 + EDITOR_TABS_MAX]; // EDITOR_TAB_LEVEL is the level's
	editor_tab_window_t windows[WINDOWS_MAX];
	u32 opened_count;
	editor_tab_request_t request;
	name_t ask_open;     // an asset to open, none = no
	b32 b_ask_window;    // ... in a window of its own
	actor_handle_t ask_actor; // ... from this actor
	u32 ask_node;             // ... of a blueprint, to show this box, 0 = none
	name_t ask_button;        // ... of a widget's, the event of this button, none = no
	name_t ask_references; // the references of this asset, none = no
	b32 b_ask_tags;        // the tab of the gameplay tags
	b32 b_start_done;    // the one of --asset was looked at
	editor_menu_state_t menu_state;
	editor_menu_asked_t menu_asked; // picked in the menu bar: done at the start of the next frame (EditorTabsApplyMenu)
	b32 b_play_stop_clicked;   // ... and what of it is for the level's editor, this frame
	b32 b_play_cooked_clicked;
	b32 b_build_clicked;
	b32 b_cook_clicked;
};

/** Nothing open but the level. memory: EDITOR_TABS_MEMORY. False (logged) if it does not fit. */
global_f b32
EditorTabsInit(editor_tabs_t *editor_tabs, arena_t *memory);

/** Opens this asset at the end of the frame (or brings it to the front, if it is open). actor: the one it is opened from, none = nobody. */
global_f void
EditorTabsAskOpen(editor_tabs_t *editor_tabs, name_t asset, b32 b_window, actor_handle_t actor, u32 node = 0, name_t button = NAME_NONE);

/** The references of this asset (editor_references.h) in their tab, at the end of the frame. */
global_f void
EditorTabsAskReferences(editor_tabs_t *editor_tabs, name_t asset);

/** The one that has this asset, 0 if it is not open. */
global_f editor_tab_t*
EditorTabsFind(editor_tabs_t *editor_tabs, name_t asset);

/** The kind of tab a class of asset opens in; None = it is not edited in one. */
global_f u32
EditorTabKindOfAsset(u32 asset_type);

/** The asset in a new tab of the main window, in front. False, with the reason in the log and in reason, if it cannot be opened. */
global_f b32
EditorTabsOpen(editor_tabs_t *editor_tabs, engine_t *engine, asset_t *asset, char **reason);

/** It goes, whatever it has: who asks has looked at whether it is saved. */
global_f void
EditorTabsClose(editor_tabs_t *editor_tabs, u32 tab);

/** If some asset that is open is not saved. */
global_f b32
EditorTabsAnyDirty(editor_tabs_t *editor_tabs);

/** This asset has another name (asset_files.h) and these files were changed with it: the tabs of all of them go on, as their files are now. */
global_f void
EditorTabsAssetRenamed(editor_tabs_t *editor_tabs, engine_t *engine, name_t from, asset_files_renamed_t *renamed);

/** The names of the assets that are open and not saved, in text ("a.asset, b.asset"), without the level: it is played as it is. How many. */
global_f u32
EditorTabsWriteUnsaved(editor_tabs_t *editor_tabs, char *text, u32 text_size);

/** Where what is under the tabs of a window starts: in the main one the menu bar is over them. */
global_f f32
EditorTabsBottom(u32 window);

/** The tabs of a window from left to right (their places in tabs), in the arena. */
global_f u32*
EditorTabsOfWindow(arena_t *arena, editor_tabs_t *editor_tabs, u32 window, u32 *out_count);

/** Builds the tabs of a window and leaves in request what was asked in them. They are drawn with UIEndFrame, by whoever calls: after what goes
 * under them. */
global_f void
EditorTabsBuild(editor_tabs_t *editor_tabs, u32 window, ui_input_t *input, ui_draw_list_t *draw, font_t *font, name_t level_path);

/** The game's types are about to change: what the tabs have open as text, one per tab, in the arena; and back with the new types. */
global_f buffer_t*
EditorTabsWriteTexts(arena_t *arena, editor_tabs_t *editor_tabs);

global_f void
EditorTabsReadTexts(editor_tabs_t *editor_tabs, engine_t *engine, buffer_t *texts);

/** The UI of an editor_t (the level's, an actor type's) in its part of the window. */
global_f void
EditorTabBuildEditorUI(editor_tab_frame_t *tab_frame, editor_t *editor, editor_frame_t *frame);

/** What the window shows of the world: marked, alone, and asked for under the mouse, from what the editor decided. camera: where it is
 * seen from, 0 = the game's. */
global_f void
EditorTabShowEntities(editor_tab_frame_t *tab_frame, editor_frame_t *frame, camera_t *camera);

/** A frame of the level's editor (editor.cpp). b_hidden: another tab is in front of it. */
global_f void
EditorRunLevel(engine_t *engine, editor_tabs_t *editor_tabs, editor_tab_frame_t *tab_frame, b32 b_hidden);

#else

#define EDITOR_TABS_MEMORY 0 // the game has none

#endif // WITH_EDITOR
