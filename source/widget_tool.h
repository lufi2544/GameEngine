/* date = December 20th 2026 */

/* The widget tool: a widget asset (widget_asset.h) edited with the mouse. It is editor.exe in another process (--tool widget,
 * optionally --asset <the .asset>), with its own window. The editor opens it: Tools > Widget, or Edit in the Assets panel.
 *
 *   - top: which widget; make a new one, save, undo;
 *   - left: its elements as a tree (each one under its parent): pick, add, duplicate, delete, up and down;
 *   - middle: the widget drawn by the same code as the game (WidgetAssetBuild), at a whole scale. A click picks the element under the
 *     mouse; dragging moves it; the squares at its corners resize it (Ctrl: in steps of WIDGET_TOOL_SNAP design pixels). The
 *     arrows move it a design pixel (Shift: WIDGET_TOOL_SNAP);
 *   - right: the widget's size and the element's values. A preset of anchors, or another parent, keeps it where it is on screen.
 *
 * Its elements are kept in the order of the tree (WidgetAssetSortTree): what is in an element is one block of the list. Undo keeps
 * whole copies of the widget, as the animation tool. */

#if WITH_EDITOR

#define WIDGET_TOOL_UNDO_MAX         64
#define WIDGET_TOOL_NAME_MAX         48
#define WIDGET_TOOL_TEXTURES_MAX     64
#define WIDGET_TOOL_MEMORY           (sizeof(widget_asset_t) * WIDGET_TOOL_UNDO_MAX)
#define WIDGET_TOOL_SNAP             4.0f   // design pixels, with Ctrl or Shift
#define WIDGET_TOOL_HANDLE           8.0f   // pixels of the squares at the corners of the element picked

// Places in the window, in pixels.
#define WIDGET_TOOL_MARGIN           8.0f
#define WIDGET_TOOL_TOP              72.0f  // under the panel of the file
#define WIDGET_TOOL_TREE_WIDTH       280.0f
#define WIDGET_TOOL_PROPERTIES_WIDTH 340.0f

enum enum_widget_tool_drag
{
	WidgetToolDrag_None,
	WidgetToolDrag_Move,
	WidgetToolDrag_TopLeft,     // a corner: those two sides follow the mouse
	WidgetToolDrag_TopRight,
	WidgetToolDrag_BottomLeft,
	WidgetToolDrag_BottomRight,
};

/* Where an element is pinned in its parent, named: what the Anchors list offers. */
enum enum_widget_tool_anchor_preset
{
	WidgetToolAnchors_TopLeft,
	WidgetToolAnchors_Top,
	WidgetToolAnchors_TopRight,
	WidgetToolAnchors_Left,
	WidgetToolAnchors_Center,
	WidgetToolAnchors_Right,
	WidgetToolAnchors_BottomLeft,
	WidgetToolAnchors_Bottom,
	WidgetToolAnchors_BottomRight,
	WidgetToolAnchors_StretchTop,
	WidgetToolAnchors_StretchBottom,
	WidgetToolAnchors_Stretch,

	WidgetToolAnchors_Num
};

/* A picture the elements use, taken once (the tool's process holds it until it closes). */
struct widget_tool_texture_t
{
	name_t texture; // the asset
	u32 handle;        // of the asset manager, 0 = it can not be read (logged)
};

struct widget_tool_t
{
	asset_registry_t *asset_registry;
	asset_manager_t *asset_manager;
	engine_shared_data_t *shared_data; // the subsystems it reads its files with
	string_table_t *string_table;
	arena_t *scratch;          // the temporary memory (g_memory.transient)

	widget_asset_t widget;  // what is being edited
	name_t file;         // its asset, none = none open
	b32 b_unknown_keys;     // the file has things that saving would lose: it is not saved over
	u32 selected;           // the element picked, WIDGET_ELEMENTS_MAX = none
	char error[SERIALIZER_ERROR_MAX]; // what is wrong (WidgetAssetCheck), empty = it can be saved

	// history[(history_first + n) % WIDGET_TOOL_UNDO_MAX]: how it was after each change. The current one is at position.
	widget_asset_t *history;
	u32 history_first;
	u32 history_count;
	u32 history_position;
	s32 history_saved;      // the one in the file, -1 = no longer in the list

	widget_tool_texture_t textures[WIDGET_TOOL_TEXTURES_MAX];
	u32 texture_count;

	// The canvas: the widget's area at a whole scale, and where its elements are on screen (last frame's layout).
	ui_rect_t canvas_rect;
	ui_rect_t area_rect;
	f32 scale;
	ui_rect_t element_rects[WIDGET_ELEMENTS_MAX];
	u32 drag;               // enum_widget_tool_drag
	widget_offsets_t drag_start; // the offsets of the element when it was pressed
	f32 drag_mouse_x;
	f32 drag_mouse_y;

	char new_name[WIDGET_TOOL_NAME_MAX];
	editor_notice_t notice;
	font_t *font;
};

/** memory: WIDGET_TOOL_MEMORY bytes. Nothing open. */
global_f void
WidgetToolInit(widget_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, asset_manager_t *asset_manager,
               engine_shared_data_t *shared_data);

/** Opens this asset, its elements put in the order of the tree. False, with a notice, if it can not be read: the one there was stays.
 * What was not saved is lost: who asks looks at WidgetToolIsDirty. */
global_f b32
WidgetToolOpen(widget_tool_t *tool, name_t file);

/** Writes it. False, with a notice, if something is wrong in it, or it could not be written. */
global_f b32
WidgetToolSave(widget_tool_t *tool);

global_f b32
WidgetToolIsDirty(widget_tool_t *tool);

global_f void
WidgetToolUndo(widget_tool_t *tool);

global_f void
WidgetToolRedo(widget_tool_t *tool);

/** A new element of this type, in the one picked (or on the widget's area), at the end of what is in it; it is picked. Its name is
 * free ("label", "label_2"...). WIDGET_ELEMENTS_MAX, with a notice, if there is no room. */
global_f u32
WidgetToolAddElement(widget_tool_t *tool, u32 type);

/** A copy of the element (not of what is in it), called "<name>_copy", right after it and what is in it; it is picked. */
global_f u32
WidgetToolDuplicateElement(widget_tool_t *tool, u32 element);

/** The element and all that is in it go. */
global_f void
WidgetToolDeleteElement(widget_tool_t *tool, u32 element);

/** Before its brother above (b_up) or after the one below, with all that is in it: drawn under or over it. False if there is none. */
global_f b32
WidgetToolMoveElement(widget_tool_t *tool, u32 element, b32 b_up);

/** Into another parent (WIDGET_ELEMENTS_MAX = the widget's area), at the end of what is in it, staying where it is on screen. False
 * (with a notice) if that parent is the element or something in it. */
global_f b32
WidgetToolSetParent(widget_tool_t *tool, u32 element, u32 parent);

/** Pinned another way, staying where it is on screen (its offsets solved for the new anchors). */
global_f void
WidgetToolSetAnchors(widget_tool_t *tool, u32 element, widget_anchors_t anchors);

/** Another name, if it is free and not empty; what is in it follows (their parent says the new one). False, with a notice, if not. */
global_f b32
WidgetToolRename(widget_tool_t *tool, u32 element, char *name, u32 length);

/** A frame: builds the whole UI and does what it asks. While it owns the mailbox (it loads the pictures). */
global_f void
WidgetToolUpdate(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font, f32 dt);

/** Nothing to lose, or it is the second time it is asked, with the warning on screen. */
global_f b32
WidgetToolMayClose(widget_tool_t *tool);

// As a tool: its row in k_editor_tools (editor_tool.h), what it takes of the editor sandbox and its functions.
enum enum_widget_tool_sandbox
{
	WidgetToolSandbox_History, // WidgetToolInit's memory

	WidgetToolSandbox_Num
};

static const memory_sandbox_desc_t k_widget_tool_sandboxes[] =
{
	{ WidgetToolSandbox_History, WIDGET_TOOL_MEMORY + Kilobyte(1) },
};
static_assert((ArrayCount(k_widget_tool_sandboxes)) == WidgetToolSandbox_Num, "One row per sandbox of the widget tool, in enum order");

global_f void
WidgetToolStart(engine_t *engine, memory_manager_t *memory);

global_f void
WidgetToolRun(editor_tool_frame_t *frame);

global_f b32
WidgetToolCanClose();

#endif // WITH_EDITOR
