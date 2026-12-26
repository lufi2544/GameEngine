/* date = December 20th 2026 */

/* The widget tool: a widget asset (widget_asset.h) edited with the mouse. It is what a widget opens with, in a tab of the editor
 * (editor_tab.h).
 *
 *   - top: which widget; save, undo;
 *   - left: its elements as a tree (each one under its parent): pick, add, duplicate, delete, up and down;
 *   - middle: the widget drawn by the same code as the game (WidgetAssetBuild), at a whole scale. A click picks the element under the
 *     mouse; dragging moves it; the squares at its corners resize it (Ctrl: in steps of WIDGET_TOOL_SNAP design pixels). The
 *     arrows move it a design pixel (Shift: WIDGET_TOOL_SNAP);
 *   - under it: its timelines (widget_timeline_panel.h), and the drawing as it is at the second that is seen there;
 *   - right: the widget's size and its blueprint (Add blueprint makes one, that begins when the widget appears), and the element's values. A preset of anchors, or another parent, keeps it where it is on screen.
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

/* A picture the elements use, taken once (let go of when its tab closes). */
#define WIDGET_TOOL_RENAMES_MAX 32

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

	widget_asset_t widget;  // what is being edited
	name_t file;         // its asset, none = none open
	b32 b_unknown_keys;     // the file has things that saving would lose: it is not saved over
	u32 selected;           // the element picked, WIDGET_ELEMENTS_MAX = none
	char error[SERIALIZER_ERROR_MAX]; // what is wrong (WidgetAssetCheck), empty = it can be saved

	editor_copies_t history; // how it was after each change (WIDGET_TOOL_UNDO_MAX)

	widget_tool_texture_t textures[WIDGET_TOOL_TEXTURES_MAX];
	u32 texture_count;
	widget_insides_t insides; // the widgets it has inside, as their files are, to draw them (WidgetToolReadInsides)

	// The canvas: the widget's area at a whole scale, and where its elements are on screen (last frame's layout).
	ui_rect_t canvas_rect;
	ui_rect_t area_rect;
	f32 scale;
	ui_rect_t element_rects[WIDGET_ELEMENTS_MAX];
	u32 drag;               // enum_widget_tool_drag
	widget_offsets_t drag_start; // the offsets of the element when it was pressed
	f32 drag_mouse_x;
	f32 drag_mouse_y;

	editor_notice_t notice;
	editor_open_asset_t open_asset; // asked for this frame: the tab opens it

	// The elements that have another name since the last save, in order: with it, its blueprint is told (BlueprintEditorRenameElements).
	editor_rename_t renames[WIDGET_TOOL_RENAMES_MAX];
	u32 rename_count;

	widget_timeline_panel_t timelines;
};

/** memory: WIDGET_TOOL_MEMORY bytes. Nothing open. */
global_f void
WidgetToolInit(widget_tool_t *tool, arena_t *memory, engine_shared_data_t *shared_data);

/** Writes a new one to this file, with a panel to begin with (the browser makes them too). */
global_f b32
WidgetToolWriteNew(string_table_t *string_table, char *path);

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

/** A new blueprint for it, by its side ("<widget>_blueprint", with a number if there is one already), that begins with OnWidgetAppear; it asks to be
 * opened. The widget is saved with it if it had nothing else to save, so the blueprint knows its elements at once. False, with a notice, if it could not
 * be written. */
global_f b32
WidgetToolAddBlueprint(widget_tool_t *tool);

/** The blueprint of the widget (a new one if it has none), at the event of this button: the one it has, or a new one. */
global_f b32
WidgetToolOpenButtonEvent(widget_tool_t *tool, u32 element);

/** A new element of this type, in the one picked (or on the widget's area), at the end of what is in it; it is picked. Its name is
 * free ("label", "label_2"...). WIDGET_ELEMENTS_MAX, with a notice, if there is no room. */
global_f u32
WidgetToolAddElement(widget_tool_t *tool, u32 type);

/** The picture of an Image or a Button. The first one that it has: its size and its own colours, unless somebody chose others. */
global_f void
WidgetToolSetTexture(widget_tool_t *tool, u32 element, name_t texture);

/** The widget that an element of type Widget has inside. The first one: its size, or the whole area if it is as big as the screen. False, with a notice, for one that this
 * one is in, or itself. */
global_f b32
WidgetToolSetInside(widget_tool_t *tool, u32 element, name_t widget);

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

/** Lets go of the pictures it took: its tab is closed. */
global_f void
WidgetToolClose(widget_tool_t *tool);

/** A frame: builds the whole UI and does what it asks. While it owns the mailbox (it loads the pictures). */
global_f void
WidgetToolUpdate(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, font_t *mono_font, f32 dt);

#endif // WITH_EDITOR
