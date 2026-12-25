/* date = December 24th 2026 */

/* The blueprint editor: the boxes of a blueprint (blueprint.h) and their wires. It is what one opens with, in a tab of the editor
 * (editor_tab.h).
 *
 *   - top: which blueprint; save, undo; the first thing that is wrong in it;
 *   - middle: the boxes. They are moved around; a wire is pulled from the square of a way out to another box, and let go of on nothing it opens
 *     the menu with only what it fits in: the one picked is made there, with the wire. The right button on nothing has every function there is,
 *     to search and add; on a box, what can be done with it; on a square, its wire is cut;
 *   - right: the box picked: what its function does and what it is given, edited with the reflection of its parameters.
 *
 * The names are shown for people (SpriteSetMirrored is "Sprite Set Mirrored"): only when they are drawn, the files have the ones of the code.
 *
 * It knows no function: what it shows comes from their table (BlueprintFunctionAt), the engine's and the game's alike. While the game plays,
 * the boxes that are being done light up, from what the blueprint manager writes down.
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
#define BLUEPRINT_EDITOR_MENU_WIDTH  300.0f
#define BLUEPRINT_EDITOR_PROPERTY_ROW 26.0f // a line of the panel of the properties, under the one of the box
#define BLUEPRINT_EDITOR_LACKING_MAX 4      // actors that are named of the ones that lack a component
#define BLUEPRINT_EDITOR_NODE_WIDTH  220.0f
#define BLUEPRINT_EDITOR_NODE_ROW    22.0f  // its title, and each line under it
#define BLUEPRINT_EDITOR_HANDLE      14.0f  // the square a wire is pulled from
#define BLUEPRINT_EDITOR_VALUE_HANDLE 12.0f // the square of a value
#define BLUEPRINT_EDITOR_LIGHT_SECONDS 0.8f // a box that was done stays lit this long, less and less

struct blueprint_editor_t
{
	asset_registry_t *asset_registry;
	engine_shared_data_t *shared_data;
	string_table_t *string_table;

	blueprint_asset_t *working; // what is being edited: its boxes one after the other, the empty ones at the end
	blueprint_asset_t *loading; // where a file is read before it is copied in
	name_t file;                // its asset, none = none open
	b32 b_unknown_keys;         // the file has things that saving would lose: it is not saved over
	u32 selected;               // the id of the box picked, 0 = none
	u32 property_selected;      // with no box picked, the property that is: its index + 1, 0 = none
	editor_copies_t history;

	// Where the boxes are seen from, and the mouse.
	ui_rect_t graph_rect;
	f32 graph_x;
	f32 graph_y;
	f32 mouse_x;
	f32 mouse_y;
	f32 drag_x;                 // what is dragged, where it was
	f32 drag_y;
	u32 wire_from;              // a wire is being pulled from this box, 0 = no
	u32 wire_output;            // ... from this way out
	b32 b_wire_value;           // it brings a value, not a turn: what the box gives called wire_value (blueprint_value_t::output)
	name_t wire_value;
	b32 b_wire_taken;           // it was taken off a parameter: on nothing, it is only cut
	b32 b_wire_menu;            // it was let go of on nothing: it waits at (menu_x, menu_y) while the menu is open

	// The menu of the right button.
	u32 menu_node;              // the box it is of; 0 = of nothing: the functions there are
	f32 menu_x;                 // where the new box goes
	f32 menu_y;
	b32 b_menu_others;          // with the functions of the components that the actor has not
	b32 b_menu_opened;          // this frame: what is typed goes to its search
	char search[BLUEPRINT_EDITOR_TEXT_MAX];
	blueprint_function_desc_t *menu_function; // the one under the mouse: its help is shown
	name_t menu_property;       // ... of this property, none = of none

	char problem[SERIALIZER_ERROR_MAX]; // the first one, with its box; "" = nothing is wrong
	u32 problem_node;                   // ... that box
	editor_notice_t notice;
	editor_open_asset_t open_asset; // asked for this frame: the tab opens it
	actor_handle_t ask_select;      // ... an actor of the level to pick: the tab does it
	actor_t *actor;                 // the one it was opened from, 0 = none: its components' functions go first in the menu. The tab sets it each frame
};

/** memory: BLUEPRINT_EDITOR_MEMORY bytes. Nothing open. */
global_f void
BlueprintEditorInit(blueprint_editor_t *blueprint_editor, arena_t *memory, engine_shared_data_t *shared_data);

/** Opens this asset. False, with a notice, if it cannot be read: the one there was stays. */
global_f b32
BlueprintEditorOpen(blueprint_editor_t *blueprint_editor, name_t file);

/** Writes a new one to this file, with an OnBegin to begin with (the browser makes them too). */
global_f b32
BlueprintEditorWriteNew(string_table_t *string_table, char *path);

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

/** A new property, a number called "value" (or "value_2"...), picked. 0, with a notice, if there is no room for more. */
global_f blueprint_property_t*
BlueprintEditorAddProperty(blueprint_editor_t *blueprint_editor);

/** Another name, in its boxes too. False, with a notice, if it is empty or another one has it. */
global_f b32
BlueprintEditorRenameProperty(blueprint_editor_t *blueprint_editor, u32 idx, char *name);

/** Another type: it begins as nothing, and its boxes get the functions of that type (what is wired to them may not fit any more: they say so). */
global_f void
BlueprintEditorSetPropertyType(blueprint_editor_t *blueprint_editor, u32 idx, u32 type);

/** The property goes. Its boxes stay, with what is wrong. */
global_f void
BlueprintEditorDeleteProperty(blueprint_editor_t *blueprint_editor, u32 idx);

/** A box of this function at (x, y) of the graph, picked. 0, with a notice, if there is no room for more. */
global_f blueprint_node_t*
BlueprintEditorAddNode(blueprint_editor_t *blueprint_editor, char *function, f32 x, f32 y);

/** Another one like it, without its wires, picked. */
global_f void
BlueprintEditorDuplicateNode(blueprint_editor_t *blueprint_editor, u32 id);

/** A name of the code as it is shown, into text: SpriteSetMirrored, "Sprite Set Mirrored"; b_mirrored, "mirrored"; dialog_name, "dialog name".
 * Returns text. */
global_f char*
BlueprintEditorShownName(char *name, char *text, u32 text_size);

/** This box, picked and in the middle of what is seen. */
global_f void
BlueprintEditorShowNode(blueprint_editor_t *blueprint_editor, u32 id);

/** The box goes, and the wires that came to it. */
global_f void
BlueprintEditorDeleteNode(blueprint_editor_t *blueprint_editor, u32 id);

/** The way out `output` of a box goes on to another one; to = 0 cuts it. False, with a notice, if it cannot be: to itself, or to an event. */
global_f b32
BlueprintEditorConnect(blueprint_editor_t *blueprint_editor, u32 from, u32 output, u32 to);

/** The parameter of a box takes its value from another one: its result (output = NAME_NONE), or the part of what it gives called `output`.
 * from = 0 lets go of it: its text counts again. False, with a notice, if it cannot be: another type, or they would go round. */
global_f b32
BlueprintEditorConnectValue(blueprint_editor_t *blueprint_editor, u32 from, name_t output, u32 to, name_t parameter);

/** Where a box is in the window. */
global_f ui_rect_t
BlueprintEditorNodeRect(blueprint_editor_t *blueprint_editor, blueprint_node_t *node);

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
BlueprintEditorUpdate(blueprint_editor_t *blueprint_editor, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                      font_t *mono_font, f32 dt);

#endif // WITH_EDITOR
