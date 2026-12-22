/* date = December 18th 2026 */

/* The animation tool: the states of a character (animation.h), put together over its sheets. It is editor.exe in another
 * process (--tool animation, optionally --asset <the .asset>), with its own window. The editor opens it: Tools > Animation,
 * or Edit in the Assets panel.
 *
 *   - top: which animation; make a new one, save, undo;
 *   - middle: the sheet of the state picked, with its cells. Dragging over the drawings gives them to the state;
 *   - under it: a node per state, with its first drawing. They are moved around, and the arrow that comes out of one says
 *     which state comes after it when it ends;
 *   - right: the values of the state, and how it looks moving.
 *
 * Undo keeps whole copies of the animation: they are small, and nothing can be forgotten. */

#if WITH_EDITOR

#define ANIMATION_TOOL_UNDO_MAX   64
#define ANIMATION_TOOL_MAX_SHEETS 64
#define ANIMATION_TOOL_NAME_MAX   48
#define ANIMATION_TOOL_MEMORY     (sizeof(animation_t) * ANIMATION_TOOL_UNDO_MAX)

// Places in the window, in pixels.
#define ANIMATION_TOOL_MARGIN       8.0f
#define ANIMATION_TOOL_TOP          72.0f  // under the panel of the file
#define ANIMATION_TOOL_RIGHT_WIDTH  330.0f // the state's values and the preview
#define ANIMATION_TOOL_PREVIEW      380.0f // height of the preview panel
#define ANIMATION_TOOL_CHECKER      8.0f   // side of the squares behind the preview
#define ANIMATION_TOOL_ONION_ALPHA  90     // of 255: how much of the drawing before shows under the one shown
#define ANIMATION_TOOL_FOLLOW_LAPS  2      // following the arrows, the times a state that repeats is seen before going back
#define ANIMATION_TOOL_HOLD_SECONDS 0.5f   // the last drawing of one that stays in it, before the preview starts again
#define ANIMATION_TOOL_GRAPH_SHARE  0.42f  // of the height, the nodes
#define ANIMATION_TOOL_NODE_WIDTH   132.0f
#define ANIMATION_TOOL_NODE_HEIGHT  112.0f
#define ANIMATION_TOOL_HANDLE       14.0f  // the square the arrow is pulled from

/* How big the preview draws: as big as it fits, or whole times the drawing's pixels (bigger than the panel, it is cut). */
enum enum_animation_tool_preview_scale
{
	AnimationToolPreviewScale_Fit,
	AnimationToolPreviewScale_1,
	AnimationToolPreviewScale_2,
	AnimationToolPreviewScale_4,
	AnimationToolPreviewScale_8,

	AnimationToolPreviewScale_Num
};

/* What is behind the preview: squares show what is transparent, a pixel left alone, a half transparent edge. */
enum enum_animation_tool_preview_background
{
	AnimationToolPreviewBackground_Dark,
	AnimationToolPreviewBackground_Checker,
	AnimationToolPreviewBackground_Light,

	AnimationToolPreviewBackground_Num
};

/* A picture the states use, measured once. */
struct animation_tool_sheet_t
{
	name_t texture; // the asset
	name_t source;  // its .png, none = it cannot be read (logged)
	u32 width;
	u32 height;
	u32 handle;        // of the asset manager
};

struct animation_tool_t
{
	asset_registry_t *asset_registry;
	asset_manager_t *asset_manager;
	engine_shared_data_t *shared_data; // the subsystems it reads its files with
	string_table_t *string_table;
	arena_t *scratch;          // the temporary memory (g_memory.transient)

	animation_t animation;  // what is being edited
	name_t file;         // its asset, none = none open
	b32 b_unknown_keys;     // the file has things that saving would lose: it is not saved over
	u32 selected;           // id of the state picked, 0 = none

	// history[(history_first + n) % ANIMATION_TOOL_UNDO_MAX]: how it was after each change. The current one is at position.
	animation_t *history;
	u32 history_first;
	u32 history_count;
	u32 history_position;
	s32 history_saved;      // the one in the file, -1 = no longer in the list

	animation_tool_sheet_t sheets[ANIMATION_TOOL_MAX_SHEETS];
	u32 sheet_count;
	b32 bad_states[ANIMATION_MAX_STATES]; // what is wrong in them would not let it play
	char error[SERIALIZER_ERROR_MAX];     // the first thing that is wrong, empty = it can be saved

	// The sheet: where its top left corner is in its canvas, and how many pixels of the screen one of its takes.
	name_t sheet_shown;
	f32 sheet_x;
	f32 sheet_y;
	f32 sheet_zoom;
	b32 b_assigning;
	u32 assign_from;        // the cell the drag began in
	char sheet_hover[96];   // what the cell under the mouse is ("cell 14 - walk (3 of 6)"), empty = none

	// The nodes.
	f32 graph_x;
	f32 graph_y;
	f32 drag_x;             // of what is being dragged (a node, or the whole graph), when it was pressed
	f32 drag_y;
	u32 arrow_from;         // the state an arrow is being pulled from, 0 = none

	// Moved with the other mouse buttons.
	b32 b_panning;
	b32 b_panning_graph;
	f32 pan_mouse_x;
	f32 pan_mouse_y;

	f32 preview_at;         // in drawings
	u32 preview_state;      // the one it shows: the one picked, or one the arrows took it to
	u32 preview_picked;     // the one picked when it started: another one picked starts it again there
	u32 preview_laps;       // times the state it shows has gone round, when the arrows took it there
	b32 b_paused;
	// How it is looked at, not part of the animation: forgotten when the tool closes.
	u32 preview_scale;      // enum_animation_tool_preview_scale
	u32 preview_background; // enum_animation_tool_preview_background
	b32 b_onion_skin;       // the drawing before, faint, under the one shown
	b32 b_follow_arrows;    // at its end, the preview goes on to the next state, like the game

	char new_name[ANIMATION_TOOL_NAME_MAX];
	editor_notice_t notice;

	// For what is drawn at the end of the UI frame.
	font_t *font;
	ui_rect_t sheet_rect;
	ui_rect_t graph_rect;
	f32 mouse_x;
	f32 mouse_y;
};

/** memory: ANIMATION_TOOL_MEMORY bytes. Nothing open. */
global_f void
AnimationToolInit(animation_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, asset_manager_t *asset_manager,
                  engine_shared_data_t *shared_data);

/** Opens this asset. False, with a notice, if it cannot be read: the one there was stays. What was not saved is lost: who
 * asks has to look at AnimationToolIsDirty. */
global_f b32
AnimationToolOpen(animation_tool_t *tool, name_t file);

/** Writes it. False, with a notice, if it could not be played (what is wrong) or written. */
global_f b32
AnimationToolSave(animation_tool_t *tool);

global_f b32
AnimationToolIsDirty(animation_tool_t *tool);

global_f void
AnimationToolUndo(animation_tool_t *tool);

global_f void
AnimationToolRedo(animation_tool_t *tool);

/** A state with the sheet and cells of the one picked, and is picked. 0, with a notice, if there is no room. */
global_f animation_state_t*
AnimationToolAddState(animation_tool_t *tool);

/** A copy of the state (sheet, drawings, speed, what happens at its end) with a free id, called "<name>_copy", and is picked. 0,
 * with a notice, if there is no room. */
global_f animation_state_t*
AnimationToolDuplicateState(animation_tool_t *tool, u32 id);

/** Takes the state away, and the arrows to it. */
global_f void
AnimationToolDeleteState(animation_tool_t *tool, u32 id);

/** Another number, also for the arrows to it. False, with a notice, if it is taken. */
global_f b32
AnimationToolSetId(animation_tool_t *tool, u32 id, u32 new_id);

/** A frame: builds the whole UI and does what it asks. While it owns the mailbox (it loads the sheets). */
global_f void
AnimationToolUpdate(animation_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt);

/** Nothing to lose, or it is the second time it is asked, with the warning on screen. */
global_f b32
AnimationToolMayClose(animation_tool_t *tool);

// As a tool: its row in k_editor_tools (editor_tool.h), what it takes of the editor sandbox and its functions.
enum enum_animation_tool_sandbox
{
	AnimationToolSandbox_History, // AnimationToolInit's memory

	AnimationToolSandbox_Num
};

static const memory_sandbox_desc_t k_animation_tool_sandboxes[] =
{
	{ AnimationToolSandbox_History, ANIMATION_TOOL_MEMORY + Kilobyte(1) },
};
static_assert((ArrayCount(k_animation_tool_sandboxes)) == AnimationToolSandbox_Num, "One row per sandbox of the animation tool, in enum order");

global_f void
AnimationToolStart(engine_t *engine, memory_manager_t *memory);

global_f void
AnimationToolRun(editor_tool_frame_t *frame);

global_f b32
AnimationToolCanClose();

#endif // WITH_EDITOR
