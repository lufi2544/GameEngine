/* date = December 24th 2026 */

/* The blueprint editor: the boxes of a blueprint (blueprint.h) and their wires. It is what one opens with, in a tab of the editor
 * (editor_tab.h).
 *
 *   - top: which blueprint; save, undo; the first thing that is wrong in it;
 *   - middle: the boxes. They are moved around; a wire is pulled from the square of a way out to another box, and let go of on nothing it opens
 *     the menu with only what it fits in: the one picked is made there, with the wire. The right button on nothing has every function there is,
 *     to search and add; on a box, what can be done with it; on a square, its wire is cut;
 *     The wheel looks from further away (k_blueprint_editor_zooms). Shift and dragging picks several, that are moved, copied (between blueprints
 *     too) and deleted together. A comment is a rectangle behind the boxes, that takes the ones in it with it;
 *   - right: the box picked: what its function does and what it is given, edited with the reflection of its parameters. While the game plays, what
 *     is going on: every blueprint that waits, whose it is, in which box and for how long.
 *
 * The names are shown for people (SpriteSetMirrored is "Sprite Set Mirrored"): only when they are drawn, the files have the ones of the code.
 *
 * It knows no function: what it shows comes from their table (BlueprintFunctionAt), the engine's and the game's alike. While the game plays,
 * the boxes that are being done light up, from what the blueprint manager writes down.
 *
 * A wire goes round the boxes by itself, or where one wants it to: a double click on it makes a bridge (blueprint_reroute_t), that is dragged.
 *
 * Undo keeps whole copies of the blueprint, like the animation tool. */

#if WITH_EDITOR

#define BLUEPRINT_EDITOR_UNDO_MAX    32
#define BLUEPRINT_EDITOR_MEMORY      ((u64)sizeof(blueprint_asset_t) * (BLUEPRINT_EDITOR_UNDO_MAX + 2)) // history, working, loading
#define BLUEPRINT_EDITOR_TEXT_MAX    128

// Places in the window, in pixels.
#define BLUEPRINT_EDITOR_MARGIN      8.0f
#define BLUEPRINT_EDITOR_TOP         72.0f  // under the panel of the file
#define BLUEPRINT_EDITOR_RIGHT_WIDTH 360.0f // the box picked
#define BLUEPRINT_EDITOR_MENU_WIDTH  380.0f
#define BLUEPRINT_EDITOR_CATEGORIES_MAX 32
#define BLUEPRINT_EDITOR_PROPERTY_ROW 26.0f // a line of the panel of the properties, under the one of the box
#define BLUEPRINT_EDITOR_LACKING_MAX 4      // actors that are named of the ones that lack a component
#define BLUEPRINT_EDITOR_NODE_WIDTH  260.0f
#define BLUEPRINT_EDITOR_NODE_ROW    22.0f  // its title, and each line under it
#define BLUEPRINT_EDITOR_HANDLE      14.0f  // the square a wire is pulled from
#define BLUEPRINT_EDITOR_VALUE_HANDLE 12.0f // the square of a value
#define BLUEPRINT_EDITOR_LIGHT_SECONDS 0.8f // a box that was done stays lit this long, less and less

#define BLUEPRINT_EDITOR_SEE_LEFT    24.0f   // where the corner of everything goes when it is all seen
#define BLUEPRINT_EDITOR_SEE_TOP     48.0f   // ... under the help
#define BLUEPRINT_EDITOR_SEE_STEP    0.8f    // of the window, for a click on what is out of sight
#define BLUEPRINT_EDITOR_RUNNING_MAX 5       // lines of the panel of what is going on
#define BLUEPRINT_EDITOR_REROUTE     12.0f   // the side of a bridge
#define BLUEPRINT_EDITOR_WIRE_NEAR   6.0f    // of the window: closer to a wire than this, the mouse is on it
#define BLUEPRINT_EDITOR_WIRE_TURN   3.0f    // how wide a wire is: of what comes after
#define BLUEPRINT_EDITOR_WIRE_VALUE  1.5f    // ... of a value
#define BLUEPRINT_EDITOR_WIRE_WIDER  1.5f    // how much wider the ones of what the mouse is on are
#define BLUEPRINT_EDITOR_WIRE_DIM    0.7f    // with something picked, how much of the colour of the other wires goes
#define BLUEPRINT_EDITOR_COMMENT_MIN 80.0f   // the smallest side of a comment
#define BLUEPRINT_EDITOR_COMMENT_AROUND 20.0f // from a comment to the boxes it is made round

/* How far the boxes are seen from: its own letters each, as they are drawn dot by dot and shrunk they could not be read. */
/* What the mouse is on that has wires. */
enum enum_blueprint_editor_hover
{
	BlueprintEditorHover_None,
	BlueprintEditorHover_Wire,    // node, slot: where BlueprintEditorFindWire finds it
	BlueprintEditorHover_Output,  // the square of a way out: node, slot = which one
	BlueprintEditorHover_Stop,    // the square of a loop where the wires that stop it go: node
	BlueprintEditorHover_Value,   // the square of a parameter: node, value
	BlueprintEditorHover_Gives,   // ... of what a box gives: node, value
	BlueprintEditorHover_Reroute, // node = the id of the bridge
};

struct blueprint_editor_hover_t
{
	u32 kind; // enum_blueprint_editor_hover
	u32 node;
	u32 slot;
	name_t value;
};

enum enum_blueprint_editor_zoom
{
	BlueprintEditorZoom_100,
	BlueprintEditorZoom_75,
	BlueprintEditorZoom_50,
	BlueprintEditorZoom_25, // without words: only the colours

	BlueprintEditorZoom_Num
};

/* A box, or a bridge, that is picked with others or that a comment takes with it: where it was when the drag began. */
struct blueprint_editor_picked_t
{
	u32 id;
	b32 b_reroute; // the id is of a bridge
	f32 x;
	f32 y;
};

/* The menu, searched: first what is called as what was written, in the menu or in C++; then what has it in its name; then in its help. */
enum enum_blueprint_menu_turn
{
	BlueprintMenuTurn_Called,
	BlueprintMenuTurn_InName,
	BlueprintMenuTurn_InHelp,

	BlueprintMenuTurn_Num
};

/* Something of the widgets that have the blueprint, that the boxes about "this widget" pick by its name: an element, or a timeline (they may be called
 * the same). */
enum enum_blueprint_editor_part
{
	BlueprintEditorPart_Element,
	BlueprintEditorPart_Button,   // an element too
	BlueprintEditorPart_Timeline,
};

struct blueprint_editor_element_t
{
	name_t name;
	u32 part; // enum_blueprint_editor_part
};
#define BLUEPRINT_EDITOR_ELEMENTS_MAX    64
#define BLUEPRINT_EDITOR_WIDGETS_SECONDS 1.0f // how often it is looked at whether a widget, or the blueprint itself, was saved

struct blueprint_editor_t
{
	asset_registry_t *asset_registry;
	engine_shared_data_t *shared_data;
	string_table_t *string_table;

	blueprint_asset_t *working; // what is being edited: its boxes one after the other, the empty ones at the end
	blueprint_asset_t *loading; // where a file is read before it is copied in
	name_t file;                // its asset, none = none open
	b32 b_unknown_keys;         // the file has things that saving would lose: it is not saved over
	u32 selected;               // the id of the box picked, 0 = none (or several)
	blueprint_editor_picked_t picked[BLUEPRINT_NODES_MAX + BLUEPRINT_REROUTES_MAX]; // several: two or more, or none
	u32 picked_count;
	u32 comment_selected;       // the comment that is: its index + 1, 0 = none
	u32 reroute_selected;       // the id of the bridge that is, 0 = none
	b32 b_comment_new;          // it was just made: its text is asked for
	u32 property_selected;      // with no box picked, the property that is: its index + 1, 0 = none
	editor_copies_t history;

	// Where the boxes are seen from, and the mouse.
	ui_rect_t graph_rect;
	f32 graph_x;                // pixels of the window: where the (0, 0) of the boxes is
	f32 graph_y;
	u32 zoom;                   // enum_blueprint_editor_zoom
	f32 zoom_wheel;             // what the wheel has turned and is not a whole notch yet (a trackpad gives it in bits)
	font_t *zoom_fonts[BlueprintEditorZoom_Num]; // the tab sets them; 0 = the UI's
	f32 mouse_x;
	f32 mouse_y;
	blueprint_editor_hover_t hover;        // what the mouse is on: its wires are seen, and the others less
	blueprint_editor_hover_t hover_square; // the square it is on, said while they are made: for the next frame
	b32 b_hover_nodes[BLUEPRINT_NODES_MAX]; // the boxes that those wires join, by their place
	f32 drag_x;                 // what is dragged, where it was
	f32 drag_y;
	blueprint_editor_picked_t carried[BLUEPRINT_NODES_MAX + BLUEPRINT_REROUTES_MAX]; // the boxes and the bridges in the comment that is dragged
	u32 carried_count;
	b32 b_picking;              // a rectangle that picks is being dragged, from (pick_x, pick_y) of the window
	f32 pick_x;
	f32 pick_y;
	u32 wire_from;              // a wire is being pulled from this box, 0 = no
	u32 wire_output;            // ... from this way out
	b32 b_wire_value;           // it brings a value, not a turn: what the box gives called wire_value (blueprint_value_t::output)
	name_t wire_value;
	b32 b_wire_taken;           // it was taken off a parameter: on nothing, it is only cut
	u32 wire_through;           // ... with the bridges it had: they are for where it is left. Not taken: the bridge it is pulled from
	b32 b_wire_menu;            // it was let go of on nothing: it waits at (menu_x, menu_y) while the menu is open
	u32 wire_to;                // a wire is being pulled the other way round, from a parameter of this box: who gives it is looked for. 0 = no
	name_t wire_parameter;      // ... which one

	// The menu of the right button.
	u32 menu_node;              // the box it is of; 0 = of nothing: the functions there are
	f32 menu_x;                 // where the new box goes
	f32 menu_y;
	name_t menu_category;       // only the functions of this group (BlueprintFunctionCategory), none = of all of them
	b32 b_menu_others;          // with the functions of the components that the actor has not
	b32 b_menu_opened;          // this frame: what is typed goes to its search
	b32 b_menu_enter;           // this frame: Enter picks the first one of what was searched
	u32 menu_count;             // the ones it has this frame
	u32 menu_turn;              // enum_blueprint_menu_turn: which ones it is putting
	char search[BLUEPRINT_EDITOR_TEXT_MAX];
	blueprint_function_desc_t *menu_function; // the one under the mouse: its help is shown
	name_t menu_property;       // ... of this property, none = of none

	char problem[SERIALIZER_ERROR_MAX]; // the first one, with its box; "" = nothing is wrong
	u32 problem_node;                   // ... that box

	// Its file, read again if somebody else writes it and there is nothing here to save.
	u64 file_write_time;
	f32 file_seconds;           // until it is looked at again

	// Of a blueprint that begins with something of a widget: the widgets that have it, as their files are, and their elements, each name once.
	b32 b_of_widget;
	blueprint_editor_element_t elements[BLUEPRINT_EDITOR_ELEMENTS_MAX];
	u32 element_count;
	u32 widget_count;
	u64 widgets_seen;           // what their files were like when they were read (BlueprintEditorReadWidgets)
	f32 widgets_seconds;        // until they are looked at again

	editor_notice_t notice;
	editor_open_asset_t open_asset; // asked for this frame: the tab opens it
	actor_handle_t ask_select;      // ... an actor of the level to pick: the tab does it
	actor_t *actor;                 // the one it was opened from, 0 = none: its components' functions go first in the menu. The tab sets it each frame
	b32 b_playing;                  // the game plays. The tab sets it too
	name_t ask_button;              // the event of this button, the same way, made if there is none; none = no
	u32 ask_show;                   // this box, picked and in the middle, in the next update (whoever opened it asks for it), 0 = none
};

/** memory: BLUEPRINT_EDITOR_MEMORY bytes. Nothing open. */
global_f void
BlueprintEditorInit(blueprint_editor_t *blueprint_editor, arena_t *memory, engine_shared_data_t *shared_data);

/** Opens this asset. False, with a notice, if it cannot be read: the one there was stays. */
global_f b32
BlueprintEditorOpen(blueprint_editor_t *blueprint_editor, name_t file);

/** Writes a new one to this file, with this event to begin with, 0 = OnBegin (the browser makes them too). */
global_f b32
BlueprintEditorWriteNew(string_table_t *string_table, char *path, char *event = 0);

/** Writes it, also with something wrong in it (it may be half done: the notice says so). False, with a notice, if the file had unknown keys or
 * could not be written. */
global_f b32
BlueprintEditorSave(blueprint_editor_t *blueprint_editor);

global_f b32
BlueprintEditorIsDirty(blueprint_editor_t *blueprint_editor);

global_f void
BlueprintEditorUndo(blueprint_editor_t *blueprint_editor);

global_f void
BlueprintEditorRedo(blueprint_editor_t *blueprint_editor);

/** A new property, a number with this name (or "name_2"..., if there is one), picked. 0, with a notice, if there is no room for more. */
global_f blueprint_property_t*
BlueprintEditorAddProperty(blueprint_editor_t *blueprint_editor, char *called);

/** Another name, in its boxes too. False, with a notice, if it is empty or another one has it. */
global_f b32
BlueprintEditorRenameProperty(blueprint_editor_t *blueprint_editor, u32 idx, char *name);

/** Another type: it begins as nothing, and its boxes get the functions of that type (what is wired to them may not fit any more: they say so). */
global_f void
BlueprintEditorSetPropertyType(blueprint_editor_t *blueprint_editor, u32 idx, u32 type);

/** The property goes. Its boxes stay, with what is wrong. */
global_f void
BlueprintEditorDeleteProperty(blueprint_editor_t *blueprint_editor, u32 idx);

/** The event of this button of the widget, picked and in the middle: the one there is, or a new one under the rest. */
global_f void
BlueprintEditorShowButton(blueprint_editor_t *blueprint_editor, name_t button);

/** The widget (its file, as it is saved now) has elements with another name: its blueprint's file says the new ones. Not the ones that another widget with
 * the same blueprint still has. How many boxes changed, 0 also if it cannot be read or written (logged). */
global_f u32
BlueprintEditorRenameElements(engine_shared_data_t *shared_data, asset_registry_t *asset_registry, name_t widget_file, widget_asset_t *widget,
                              editor_rename_t *renames, u32 rename_count);

/** A box of this function at (x, y) of the graph, picked. 0, with a notice, if there is no room for more. */
global_f blueprint_node_t*
BlueprintEditorAddNode(blueprint_editor_t *blueprint_editor, char *function, f32 x, f32 y);

/** Another one like it, without its wires, picked. */
global_f void
BlueprintEditorDuplicateNode(blueprint_editor_t *blueprint_editor, u32 id);

/** Picks the boxes that this rectangle of the window touches, and no others. */
global_f void
BlueprintEditorPickRect(blueprint_editor_t *blueprint_editor, ui_rect_t rect);

/** If this box is picked, by itself or with others. */
global_f b32
BlueprintEditorIsPicked(blueprint_editor_t *blueprint_editor, u32 id);

/** The boxes picked, kept to be pasted, here or in another blueprint, with the wires between them, their bridges, and the properties they use. */
global_f void
BlueprintEditorCopy(blueprint_editor_t *blueprint_editor);

/** The boxes that were copied, the top left one at (x, y) of the graph, picked. False, with a notice, if there is no room for all. */
global_f b32
BlueprintEditorPaste(blueprint_editor_t *blueprint_editor, f32 x, f32 y);

/** A comment, picked: round the boxes that are or, with none, at (x, y) of the graph. 0, with a notice, if there is no room for more. */
global_f blueprint_comment_t*
BlueprintEditorAddComment(blueprint_editor_t *blueprint_editor, f32 x, f32 y);

global_f void
BlueprintEditorDeleteComment(blueprint_editor_t *blueprint_editor, u32 idx);

/** Every box and comment in sight, from as near as it can be, but never from so far that it cannot be read: false = it does not fit, and what is seen
 * is where it begins. */
global_f b32
BlueprintEditorSeeAll(blueprint_editor_t *blueprint_editor);

/** This box, picked and in the middle of what is seen. */
global_f void
BlueprintEditorShowNode(blueprint_editor_t *blueprint_editor, u32 id);

/** The box goes, and the wires that came to it. */
global_f void
BlueprintEditorDeleteNode(blueprint_editor_t *blueprint_editor, u32 id);

/** The way out `output` of a box goes on to another one; to = 0 cuts it. False, with a notice, if it cannot be: to itself, or to an event. */
global_f b32
BlueprintEditorConnect(blueprint_editor_t *blueprint_editor, u32 from, u32 output, u32 to, b32 b_stops = false);

/** The parameter of a box takes its value from another one: its result (output = NAME_NONE), or the part of what it gives called `output`.
 * from = 0 lets go of it: its text counts again. False, with a notice, if it cannot be: another type, or they would go round. */
global_f b32
BlueprintEditorConnectValue(blueprint_editor_t *blueprint_editor, u32 from, name_t output, u32 to, name_t parameter);

/** Where a box is in the window. */
global_f ui_rect_t
BlueprintEditorNodeRect(blueprint_editor_t *blueprint_editor, blueprint_node_t *node);

/** A bridge in the wire that is at (x, y) of the window, picked: from then on it goes through there. 0 if there is no wire, or (with a notice) no
 * room for more. */
global_f blueprint_reroute_t*
BlueprintEditorAddReroute(blueprint_editor_t *blueprint_editor, f32 x, f32 y);

/** The bridge goes, and its wires go straight from the one before it to what came after it. */
global_f void
BlueprintEditorDeleteReroute(blueprint_editor_t *blueprint_editor, u32 id);

/** A wire of a box: slot = its parameters, in their order, and then its ways out. */
struct blueprint_editor_wire_t
{
	blueprint_node_t *from;
	blueprint_node_t *to;
	blueprint_value_t *value; // what it brings; 0 = a turn, that goes out by `output`
	u32 output;
	u32 *through;             // its last bridge, where the wire says it
};
#define BLUEPRINT_EDITOR_WIRE_SLOTS (BLUEPRINT_NODE_VALUES_MAX + 2)

/** False if there is no wire in that slot, or the box it comes from or goes to is not there. */
global_f b32
BlueprintEditorFindWire(blueprint_asset_t *blueprint, blueprint_node_t *node, u32 slot, blueprint_editor_wire_t *wire);

/** The bridges of a wire (BLUEPRINT_REROUTES_MAX at most), from the box it comes out of. 0 = it has none, or they make no sense. */
global_f u32
BlueprintEditorWireReroutes(blueprint_asset_t *blueprint, u32 through, blueprint_reroute_t **reroutes);

#define BLUEPRINT_EDITOR_ROUTE_MAX 6 // corners of a wire that has no bridges
#define BLUEPRINT_EDITOR_CURVE_POINTS 24 // of a curve, after the first one; of a wire with bridges, of each stretch from one to the next
#define BLUEPRINT_EDITOR_WIRE_POINTS_MAX ((BLUEPRINT_REROUTES_MAX + 1) * BLUEPRINT_EDITOR_CURVE_POINTS + 1) // of any

/** The points of a wire in the graph, as it is drawn, whatever it has: a curve if there is no box in its way, round them if there is (its corners,
 * round), and with bridges from one to the next, BLUEPRINT_EDITOR_CURVE_POINTS each, over what is there. rects: BlueprintEditorNodeRects. How many. */
global_f u32
BlueprintEditorWirePoints(blueprint_editor_t *blueprint_editor, ui_rect_t *rects, u32 rect_count, blueprint_editor_wire_t *wire, editor_tool_point_t *points);

/** Where every box is in the graph (the pixels of zoom 100, from its (0, 0)), in their order: once for all the wires, as each one has to be asked to the reflection. */
global_f ui_rect_t*
BlueprintEditorNodeRects(arena_t *arena, blueprint_editor_t *blueprint_editor, u32 *count);

/** The corners of a wire that comes out of the box from (its place in rects) at (x0, y0) and goes into the box to at (x1, y1): straight if there is
 * nothing between them; if there is a box, or it has to go back, round it. apart: pixels, so that the ones that go the same way are seen apart.
 * How many corners. */
global_f u32
BlueprintEditorRouteWire(ui_rect_t *rects, u32 rect_count, u32 from, u32 to, f32 x0, f32 y0, f32 x1, f32 y1, f32 apart, editor_tool_point_t *points);

/** Where the square of a parameter is, in the window: on the left, where its wire ends. With b_gives, the one of what the box gives called like
 * that, on the right, where a wire starts (NAME_NONE = its result, by the title); all the ones of an event are of these. */
global_f void
BlueprintEditorValuePoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, name_t parameter, f32 *x, f32 *y, b32 b_gives = false);

/** Where the wire of a way out starts, in the window: the middle of its square. */
global_f void
BlueprintEditorOutputPoint(blueprint_editor_t *blueprint_editor, blueprint_node_t *node, u32 output, f32 *x, f32 *y);

/** How lit a box is (0..1): 1 while it is being done, less and less after. output: 0, or the way out that has to have been taken, + 1. */
global_f f32
BlueprintEditorNodeLight(blueprint_editor_t *blueprint_editor, u32 id, u32 output);

/** A frame: builds the whole UI and does what it asks. */
global_f void
BlueprintEditorUpdate(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt);

#endif // WITH_EDITOR
