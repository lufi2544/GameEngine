/* date = December 18th 2026 */

/* editor.exe as a tool (--tool <name>): a window with only that tool's UI. It is a run of its own, next to EngineRun: main
 * picks one of the two, once, and neither knows about the other. From the engine it uses the window, the renderer, the
 * input and the frames; there is no level, no game and no editor_t. The assets, only if the tool asks for them.
 *
 * A new tool = its enum + a row in k_editor_tools (editor_tool.cpp) with its functions and its table of sandboxes. The window, the frames and
 * the UI are the same for all, and the Tools list of the editor comes out of the table. */

#if WITH_EDITOR

enum enum_editor_tool
{
	EditorTool_None,
	EditorTool_Telemetry,
	EditorTool_Animation,
	EditorTool_Widget,
	EditorTool_DataAsset, // the Data Asset Inspector: a class of Data Asset (--type), one entry per class in the Tools list

	EditorTool_Num
};

/* What a tool has in a frame to build its UI. */
struct editor_tool_frame_t
{
	ui_state_t *ui;
	ui_input_t *input;
	ui_draw_list_t *draw;
	font_t *font;
	font_t *mono_font;
	f32 dt; // seconds the last frame lasted
};

/** Once, before the first frame. engine: the subsystems a tool has (b_tools), never from a global. memory: the editor
 * sandbox divided with the tool's table (its sandboxes in the row). */
typedef void editor_tool_init_t(engine_t *engine, memory_manager_t *memory);

/** A frame of the tool: builds its UI and does what it asks. */
typedef void editor_tool_update_t(editor_tool_frame_t *frame);

/** Esc or the X of the window: true if it can close now. False: it has something to say first (not saved). */
typedef b32 editor_tool_can_close_t();

struct editor_tool_desc_t
{
	u32 tool;     // enum_editor_tool
	char *name;   // of --tool, and of its log
	char *title;  // of its window, and in the Tools list
	editor_tool_init_t *init;
	editor_tool_update_t *update;
	editor_tool_can_close_t *can_close; // 0 = always
	memory_sandbox_desc_t *sandboxes;   // what it takes of the editor sandbox (it runs in a process of its own: all it is)
	u32 sandbox_count;
};

/////////////////////
//// What the tools that edit an asset have in common

/* Undo by whole copies of what is edited: they are small, and nothing can be forgotten. A ring: copy n is at (first + n) % max. What a
 * copy is and when two are equal, the tool knows. */
struct editor_copies_t
{
	u8 *copies;
	u32 copy_size;
	u32 max;
	u32 first;
	u32 count;
	u32 position; // the current one
	s32 saved;    // the one in the file, -1 = no longer in the list
};

/** Memory for max copies of copy_size bytes. */
global_f void
EditorCopiesInit(editor_copies_t *history, arena_t *memory, u32 copy_size, u32 max);

/** Starts again with what is open now, as it is in its file. */
global_f void
EditorCopiesStart(editor_copies_t *history, void *now);

/** The copy at position. */
global_f void*
EditorCopiesCurrent(editor_copies_t *history);

/** What there is now, as a change after the current one: what was undone cannot be done again. Full, the oldest goes. */
global_f void
EditorCopiesPush(editor_copies_t *history, void *now);

/** If there is one to undo (step -1) or to redo (1). */
global_f b32
EditorCopiesCanStep(editor_copies_t *history, s32 step);

struct editor_notice_t;

/** A notice in place of the one there is (EditorNoticeSet). */
global_f void
EditorNoticeSay(editor_notice_t *notice, u32 verbosity, char *format, ...);

/** True if what is open can go (nothing unsaved in it). False: there are changes, and it has just been said; asked again, they are lost. */
global_f b32
EditorNoticeMayDiscard(editor_notice_t *notice, b32 b_dirty);

/** The same for closing the tool. */
global_f b32
EditorNoticeMayClose(editor_notice_t *notice, b32 b_dirty);

/** A button that can be off: it looks like it, and does nothing. True if it was clicked. */
global_f b32
EditorToolButton(ui_state_t *ui, char *text, b32 b_enabled);

/** The whole window painted: nothing of the (empty) level behind. */
global_f void
EditorToolBackground(ui_state_t *ui, ui_input_t *input);

/** The asset a tool starts with: the one of --asset, or the first of its class; NAME_NONE if there is none. */
global_f name_t
EditorToolStartAsset(engine_shared_data_t *shared_data, u32 asset_type);

#define EDITOR_TOOL_RED UI_COLOR(235, 80, 70, 255) // what is wrong

enum enum_editor_file_action
{
	EditorFileAction_None,
	EditorFileAction_Save,
	EditorFileAction_Undo,
	EditorFileAction_Redo,
	EditorFileAction_New,  // called new_name
	EditorFileAction_Open, // the asset in out_open

	EditorFileAction_Num
};

/* The panel at the top of a tool: which asset, save, undo, a new one. */
struct editor_file_panel_t
{
	char *title;
	f32 margin;
	f32 width;           // of the window
	f32 button_spacing;  // after each button
	asset_registry_t *asset_registry;
	u32 asset_type;
	name_t file;         // the one open
	b32 b_dirty;
	editor_copies_t *history;
	char *new_label;     // of the field of the new one's name
	char *new_name;      // ... what it holds: written here when it is typed
	u32 new_name_capacity;
	char *error;         // what is wrong in the asset; "" = nothing
	ui_color_t error_color;
};

/** Builds it, and what was asked in it: whoever has the asset does it. */
global_f u32
EditorFilePanelBuild(ui_state_t *ui, editor_file_panel_t *panel, name_t *out_open);

/** The row of a tool (not None). */
global_f editor_tool_desc_t*
EditorToolDesc(u32 tool);

/** Runs the tool of --tool until its window closes (or Esc). Returns the exit code. */
global_f u32
EditorAsToolRun(engine_t *engine);

#endif // WITH_EDITOR
