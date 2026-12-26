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
	EditorTool_Projects, // what the editor is when it is opened without a project (project_selector.h)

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

struct editor_tool_desc_t
{
	u32 tool;     // enum_editor_tool
	char *name;   // of --tool, and of its log
	char *title;  // of its window, and in the Tools list
	editor_tool_init_t *init;
	editor_tool_update_t *update;
	memory_sandbox_desc_t *sandboxes;   // what it takes of the editor sandbox (it runs in a process of its own: all it is)
	u32 sandbox_count;
	b32 b_hidden; // not in the Tools list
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

/* An asset that was asked to be opened from where it is used (the Open next to an asset property): whoever has the tabs does it. */
struct editor_open_asset_t
{
	name_t path;  // none = no
	b32 b_window; // in a window of its own (Ctrl + click)
	actor_handle_t actor; // the one that uses it, none = it is not an actor's
	u32 node;     // of a blueprint, the box to be shown; 0 = none
	name_t button; // of a widget's blueprint, the event of this button to be shown, made if there is none; none = no
};

/* Something that is called another way since the last save: who says the old name is told then. */
struct editor_rename_t
{
	name_t from;
	name_t to;
	b32 b_timeline; // of a widget: a timeline, not an element
};

/** A notice in place of the one there is (EditorNoticeSet). */
global_f void
EditorNoticeSay(editor_notice_t *notice, u32 verbosity, char *format, ...);

/** The same for closing the tool. */
global_f b32
EditorNoticeMayClose(editor_notice_t *notice, b32 b_dirty);

/** A button that can be off: it looks like it, and does nothing. True if it was clicked. */
global_f b32
EditorToolButton(ui_state_t *ui, char *text, b32 b_enabled);

/** The whole window painted: nothing of the (empty) level behind. */
global_f void
EditorToolBackground(ui_state_t *ui, ui_input_t *input);

/** A box at this place of the window, that draws itself and takes the mouse. */
global_f ui_box_t*
EditorToolCanvas(ui_state_t *ui, char *key, ui_rect_t rect, ui_box_draw_t custom_draw);

/** From the right of a box to the left of another, in straight stretches (the UI draws rectangles). If it has to go back,
 * it goes round below (y = lane). */
global_f void
EditorToolDrawArrow(ui_draw_list_t *draw, f32 x0, f32 y0, f32 x1, f32 y1, f32 lane, ui_color_t color);

/* A corner of a wire. */
typedef ui_point_t editor_tool_point_t;

/** A name of the code as it is shown, into text: SpriteSetMirrored, "Sprite Set Mirrored"; b_mirrored, "mirrored"; dialog_name, "dialog name".
 * Returns text. */
global_f char*
EditorToolShownName(char *name, char *text, u32 text_size);

/** Room for a button with this text in a row of them, x pixels long so far: in another row if it does not fit in this one. */
global_f void
EditorToolButtonRoom(ui_state_t *ui, char *text, f32 width, f32 *x, u32 *row_count);

/** The box's text: with "..." at its end if it does not fit in width. */
global_f void
EditorToolSetTextCut(ui_state_t *ui, ui_box_t *box, char *text, f32 width);

/** A text in as many lines as it needs to be this wide. */
global_f void
EditorToolBuildText(ui_state_t *ui, font_t *font, char *text, f32 width, ui_color_t color);

/** A wire by these corners, each one in line with the one before, with the head of an arrow after the last one, `head` pixels long (it comes to it from
 * the left). */
global_f void
EditorToolDrawRoute(ui_draw_list_t *draw, editor_tool_point_t *points, u32 point_count, ui_color_t color, u32 head = 8);

/** A wire that goes in any direction, by points as near one another as its curves need: the ones it would leave by less than off (pixels) are left out.
 * The same head. */
global_f void
EditorToolDrawCurve(ui_draw_list_t *draw, editor_tool_point_t *points, u32 point_count, f32 thickness, ui_color_t color, u32 head = 8, f32 off = 0.2f);

#define EDITOR_TOOL_RED UI_COLOR_ERROR // what is wrong

enum enum_editor_file_action
{
	EditorFileAction_None,
	EditorFileAction_Save,
	EditorFileAction_Undo,
	EditorFileAction_Redo,
	EditorFileAction_Error, // what is wrong was clicked: go to it
	EditorFileAction_OpenText, // the text it was made from

	EditorFileAction_Num
};

/* The panel at the top of a tool: which asset, save, undo. */
struct editor_file_panel_t
{
	char *title;
	f32 margin;
	f32 width;           // of the window
	name_t file;         // the one open
	b32 b_dirty;
	editor_copies_t *history;
	char *error;         // what is wrong in the asset; "" = nothing
	ui_color_t error_color;
	b32 b_error_button;  // it can be clicked
	char *text_name;     // the text it was made from, where it is changed; 0 = it is changed here
};

/** Builds it, and what was asked in it: whoever has the asset does it. */
global_f u32
EditorFilePanelBuild(ui_state_t *ui, editor_file_panel_t *panel);

/** The row of a tool (not None). */
global_f editor_tool_desc_t*
EditorToolDesc(u32 tool);

/** Runs the tool with this name (--tool's) until its window closes (or Esc). Returns the exit code. */
global_f u32
EditorAsToolRun(engine_t *engine, char *name);

#endif // WITH_EDITOR
