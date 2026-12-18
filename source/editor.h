/* date = December 17th 2026 */

/* Editor: only in the editor build (WITH_EDITOR 1, bin/editor.exe). It opens the --level file and
 *   - left click on something: selects its actor (orange outline); click on nothing: deselects. Tab / Shift+Tab: next /
 *     previous actor. Nothing is selected until then;
 *   - the gizmo of the selected actor, in 3 modes (Space goes to the next): Move (arrows: along one axis), Rotate
 *     (rings: around one axis) and Scale (arrows with a cube: along one axis; the cube in the middle: all three).
 *     X red, Y green, Z blue. With Ctrl held it snaps (EDITOR_SNAP, EDITOR_ROTATION_SNAP, EDITOR_SCALE_SNAP);
 *   - Ctrl+S: the engine saves the level to its file (EngineSaveLevel: refused if it did not load cleanly). Moving
 *     something marks unsaved changes: Esc then asks twice before quitting;
 *   - The Inspector panel edits the selected actor's reflected transform, shows component properties read-only, and
 *     has Play / Stop buttons. P does the same: Play runs the level with no gizmo or outline; Stop restores actor
 *     transforms and camera to how they were when Play was pressed, keeping the selection. The game starts from zero
 *     at every Play. New game code (hot reload) while playing is a Stop too;
 *   - B: the brush, that paints water, blood... on the selected actor (editor_brush.h);
 *   - camera: WASD / arrows pan, Q / E and the mouse wheel zoom.
 *
 * What is under the mouse comes from the renderer's ID buffer (picking, see renderer.md): the editor asks for the
 * pixel under the mouse every frame and the answer arrives a few frames later. A click waits for the answer to the
 * request made in its own frame, so it selects what was under the mouse when it was clicked.
 *
 * EditorUpdate is the logic, with everything it reads and decides in an editor_frame_t (the tests fill one by hand);
 * EditorRunFrame fills it from the engine and applies what it decided. */

#ifndef WITH_EDITOR
#error "WITH_EDITOR must be 0 or 1: build.bat defines it (editor build / game build)"
#endif

/* The API the engine calls, the same in both builds (Handmade style): each signature is written once, in a macro,
 * and gives the real function, the stub for the game build and the pointer type (for when the editor lives in a DLL).
 * The engine calls these without any #if: in the game build they are the empty stubs and the compiler drops them. */

// Reads the command line (--level) and starts the editor.
#define EDITOR_INIT(name) void name(engine_t *engine)
// One editor frame. True: the editor ran this frame (the engine does not run the game's update).
#define EDITOR_RUN_FRAME(name) b32 name(engine_t *engine, f32 dt)

// The level on screen is about to go (EngineUpdateLevelChange): none of its actors can be pointed to any more.
#define EDITOR_LEVEL_CHANGING(name) void name(engine_t *engine)

typedef EDITOR_INIT(editor_init_t);
typedef EDITOR_RUN_FRAME(editor_run_frame_t);
typedef EDITOR_LEVEL_CHANGING(editor_level_changing_t);

#if WITH_EDITOR

global_f EDITOR_INIT(EditorInit);
global_f EDITOR_RUN_FRAME(EditorRunFrame);
global_f EDITOR_LEVEL_CHANGING(EditorLevelChanging);

enum enum_gizmo_axis
{
	GizmoAxis_None,
	GizmoAxis_X,
	GizmoAxis_Y,
	GizmoAxis_Z,
	GizmoAxis_All, // the scale gizmo's cube in the middle: the three at once

	GizmoAxis_Num
};

enum enum_gizmo_mode
{
	GizmoMode_Move,
	GizmoMode_Rotate,
	GizmoMode_Scale,

	GizmoMode_Num
};

struct gizmo_mode_desc_t
{
	u32 mode;          // enum_gizmo_mode
	char *name;        // shown in the Inspector
	u32 pick_id_base;  // the pick id of a handle = base + its enum_gizmo_axis
	u32 last_axis;     // the handles it has: GizmoAxis_X .. last_axis
};

// Pick ids of the gizmo handles in the ID buffer: far above any entity id (actor id + 1). One range per mode.
#define EDITOR_PICK_ID_GIZMO_MOVE_BASE   0xFFFFFF00u
#define EDITOR_PICK_ID_GIZMO_ROTATE_BASE 0xFFFFFF10u
#define EDITOR_PICK_ID_GIZMO_SCALE_BASE  0xFFFFFF20u
#define EDITOR_PICK_ID_GIZMO_X           (EDITOR_PICK_ID_GIZMO_MOVE_BASE + GizmoAxis_X) // the move arrows
#define EDITOR_PICK_ID_GIZMO_Y           (EDITOR_PICK_ID_GIZMO_MOVE_BASE + GizmoAxis_Y)
#define EDITOR_PICK_ID_GIZMO_Z           (EDITOR_PICK_ID_GIZMO_MOVE_BASE + GizmoAxis_Z)

struct gizmo_axis_desc_t
{
	u32 axis;            // enum_gizmo_axis
	u32 pick_id;         // ENTITY_ID_NONE for GizmoAxis_None
	vec3_t direction;
	debug_color_t color;
	debug_color_t hot_color; // under the mouse or being dragged
};

#define EDITOR_GIZMO_LENGTH           0.12f // fraction of the screen height: the gizmo looks the same at every zoom
#define EDITOR_GIZMO_THICKNESS_PIXELS 4.0f
#define EDITOR_SNAP                   0.5f  // world units, with Ctrl while dragging
#define EDITOR_ROTATION_SNAP          15.0f // degrees, with Ctrl while dragging a rotation (inspector and gizmo)
#define EDITOR_SCALE_SNAP             0.1f  // with Ctrl while scaling with the gizmo
#define EDITOR_UNDO_MAX               64    // commands kept for undo (a ring: the oldest group goes)
#define EDITOR_GIZMO_RING_RADIUS      0.8f  // of the gizmo length
#define EDITOR_GIZMO_RING_SEGMENTS    48
#define EDITOR_GIZMO_CUBE_PIXELS      10.0f // side of the scale handles' cubes (the middle one twice as big)
#define EDITOR_GIZMO_SCALE_PER_PIXEL  0.01f // the middle cube: mouse up 100 pixels = twice as big
#define EDITOR_DEGREES_PER_PIXEL      0.5f  // dragging a rotation in the inspector
#define EDITOR_DEGREES_PER_RADIAN     57.29577951f
#define EDITOR_SCALE_MIN              0.01f // 0 cannot be inverted, negative turns the faces inside out (culling)
#define EDITOR_LIGHT_MARKER_PIXELS    11.0f // centre to corner of the diamond that shows where a light is
#define EDITOR_LIGHT_RING_PIXELS      1.5f  // thickness of the selected light's radius
#define EDITOR_UI_TOOLS_WIDTH         140.0f // the Tools list
#define EDITOR_UI_PANEL_WIDTH         320.0f
#define EDITOR_UI_LIST_MAX_SHARE 0.4f // the Actors panel: at most this much of the window's height (then it scrolls)
#define EDITOR_UI_LIST_WIDTH          240.0f // the Actors panel, on the left
#define EDITOR_UI_MARGIN              8.0f
#define EDITOR_UI_VALUE_PER_PIXEL     0.01f
#define EDITOR_LEVEL_NAME_MAX         64
#define EDITOR_LOG_ROWS               10    // lines the Log panel shows at once
#define EDITOR_LOG_MIN_WIDTH          200.0f // between the side panels; with less room it is not shown
#define EDITOR_LOG_LINES_PER_NOTCH    3
#define EDITOR_LOG_SELECTED_COLOR     UI_COLOR(55, 75, 115, 255)

#include "editor_brush.h"

/* One editor frame: what it reads (in) and what it decides (out). */
struct editor_frame_t
{
	// In.
	actor_manager_t *actors;
	camera_t *camera;
	lighting_t *lighting;  // the ambient light of the level, edited with nothing selected
	u32 window_width;      // drawing area in pixels; 0 x 0 when minimized (the mouse is then ignored)
	u32 window_height;
	u32 frame_number;      // frame_data_t::frame_number of the frame being built
	b32 b_pick_answer;     // the renderer has answered some request (RendererGetPickResult)
	u32 picked_id;         // the latest answer: what was under the requested pixel
	u32 picked_frame;      // ... in the request of this frame
	debug_draw_list_t *debug_draw;
	f32 dt;
	b32 b_ui_wants_mouse;  // the UI owns the pointer; no world picking or mouse camera control
	b32 b_play_stop_clicked; // the Inspector's Play / Stop button, this frame (EditorUpdate toggles, as with P)
	b32 b_save_type_clicked; // the Inspector's Save as type button, this frame
	b32 b_isolate_clicked;   // the Inspector's Isolate / Back button, this frame (as with I)
	b32 b_ui_wants_keyboard; // something of the UI is being typed into: no editor keys (P, Tab, Ctrl+S, camera)
	string_table_t *strings; // where typed strings (component properties) are interned; 0 = not editable
	actor_t *list_clicked;   // the Actors panel: this row was clicked (select it)
	b32 b_duplicate_clicked; // the Actors panel's Duplicate / Delete buttons (EditorUpdate applies them, as the keys)
	b32 b_delete_clicked;
	b32 b_new_clicked;           // the Actors panel's New: an empty actor
	u32 remove_component_plus_one; // the Inspector's x of the selected actor's component (index + 1), 0 = none
	u32 add_component_type;      // the Inspector's Add component (enum_game_components), ComponentType_None = none
	asset_registry_t *assets; // the project's assets (the Assets panel); 0 = no panel
	string_t *asset_clicked;  // the Assets panel: this asset's row was clicked (select it)
	string_t *asset_dragged;  // the Assets panel: this actor type's row is being dragged (place one in the level)
	b32 b_log_clicked;        // the Log button, as F1
	u32 open_tool;            // picked in the Tools list (enum_editor_tool), None = nothing
	string_t *edit_animation; // Edit with an animation selected: the animation tool opens it, 0 = no
	b32 b_game_reloaded;      // the game has new code (it is stopped): Play ends here, and the level goes back
	b32 b_game_building;      // game.dll is being built (EngineBuildGame): the Build button waits
	b32 b_build_game_clicked; // the Build game button, as F10
	char *log_copy;           // the Log panel: lines to put in the clipboard (EditorRunFrame does it), 0 = none
	u32 log_copy_length;
	u32 log_copy_lines;
	b32 b_edit_type_clicked;  // the Assets panel's Edit: open the selected actor type
	b32 b_save_edited_type_clicked;  // the Inspector's buttons while editing a type
	b32 b_leave_type_clicked;
	b32 b_ui_had_keyboard;    // something was being typed into (or a list open) when the frame began: its Esc is the UI's
	live_level_t *level;      // the level on screen, to show it and for Stop; 0 = unknown
	b32 b_level_changing;     // between two levels: the world is empty, the editor only builds its UI
	b32 b_open_level_clicked; // the Assets panel's Open, with a level selected
	b32 b_new_level_clicked;  // the Inspector's, with nothing selected
	b32 b_save_level_as_clicked;
	u32 mode_clicked_plus_one; // the Inspector's mode buttons (enum_editor_mode + 1), 0 = none
	b32 b_unique_shape_clicked; // the brush's Make unique
	b32 b_mouse_over_panels;  // the mouse is on a panel, whoever owns it (b_ui_wants_mouse is true for a whole drag)

	// Out.
	b32 b_refresh_assets;  // the Assets panel's Refresh: scan the assets again (the engine does it)
	b32 b_import_assets;   // the Assets panel's Import: an .asset for every file that has none (the engine does it)
	b32 b_save_type_request; // save the selected actor as a new actor asset (the engine does it), then EditorSetType
	b32 b_save_edited_type_request; // Ctrl+S while editing a type: write type_actor to type_path (the engine does it)
	b32 b_run_game;        // Play: the game's update runs this frame (the editor did nothing else)
	b32 b_build_game_request; // F10 or the Build game button: build game.dll (the engine does it, the reload follows)
	b32 b_save_request;    // Ctrl+S: save the level (the engine does it)
	b32 b_save_level_as_request; // ... to a new file called level_name
	string_t *open_level_request; // this level in place of the one on screen, 0 = no
	b32 b_new_level_request;
	b32 b_restore_level_request; // Stop, and the actors are not the ones Play started with: the engine makes the snapshot
	u32 new_shape_request; // enum_editor_new_shape: make that file (the engine does it), then EditorBrushShapeReady
	b32 b_pick_request;    // ask for the entity under (pick_x, pick_y) this frame
	s32 pick_x;
	s32 pick_y;
	u32 selected_entity_id; // to outline, ENTITY_ID_NONE if nothing
	u32 isolated_entity_id; // the isolated view: only this one drawn, ENTITY_ID_NONE = all
};

/* The editor's fonts, like RAD Debugger: a proportional one for the UI and a monospaced one for numbers. Both free
 * (SIL OFL, licenses next to them in data/editor/fonts/) and shipped with the editor, so it looks the same on every
 * machine and OS. The game picks its own fonts. */
enum enum_editor_font
{
	EditorFont_UI,
	EditorFont_Mono,

	EditorFont_Num
};

/** What the editor draws its UI with: its atlas (uploaded once at init) and its fonts in it. */
struct editor_ui_resources_t
{
	ui_atlas_t atlas;
	font_t fonts[EditorFont_Num];
};

/* Undo / redo: a record of commands. Each command has a type, and each type its own payload and its undo / redo
 * (k_editor_command_types). The commands of one group (EditorHistoryGroupBegin / End) are undone and redone together:
 * one action that touches several things is several simple commands in a group. */
enum enum_editor_command
{
	EditorCommand_ActorModify,  // an actor changed (gizmo, Inspector, name, assets, components): before and after
	EditorCommand_ActorCreate,  // New, Duplicate, placing a type
	EditorCommand_ActorDestroy, // Delete
	EditorCommand_Lighting,     // the ambient light of the level
	EditorCommand_AddonStroke,  // a stroke of the brush

	EditorCommand_Num
};

struct editor_t;
typedef void (*editor_command_fn_t)(editor_t *editor, void *payload);

struct editor_command_desc_t
{
	u32 type;
	char *name;                 // for the log
	u32 payload_size;
	editor_command_fn_t undo;
	editor_command_fn_t redo;
};

/** The actor is known by its place in the creation order: its id changes when undo makes it again, its place does
 * not (commands are undone strictly last first). */
struct editor_command_actor_modify_t
{
	u32 live_index;
	level_actor_desc_t before;
	level_actor_desc_t after;
};

struct editor_command_actor_t   // ActorCreate (actor = what was made) and ActorDestroy (actor = what was deleted)
{
	u32 live_index;
	level_actor_desc_t actor;
};

struct editor_command_lighting_t
{
	lighting_t before;
	lighting_t after;
};

#define EDITOR_COMMAND_PAYLOAD_MAX sizeof(editor_command_actor_modify_t) // the biggest payload

struct editor_command_t
{
	u32 type;                   // enum_editor_command
	u32 group;
	u8 payload[EDITOR_COMMAND_PAYLOAD_MAX];
};

/** A record of commands: `position` of them are applied, the ones after it can be redone. */
struct editor_history_t
{
	editor_command_t *entries; // EDITOR_UNDO_MAX, a ring from first
	u32 first;
	u32 count;
	u32 position;
	s32 saved;                 // position when saved, -1 = that state is not in the history any more
	u32 next_group;
	u32 group;                 // the open group, while group_depth > 0
	u32 group_depth;
};

/* Editing an actor type (Edit in the Assets panel): its asset becomes a temporary actor, alone in the isolated view,
 * and the Inspector, the gizmo and undo work on it as always. Ctrl+S writes its asset, not the level. The level waits
 * untouched, with its own history; leaving destroys the temporary actor, so it can never get into a .level. Until then
 * it is the only one that can be selected, and there is no Play, New, Delete, Duplicate nor placing. The actors
 * already placed do not change: they only know which type they came from. */

/* Placing: an actor type dragged from the Assets panel into the level. The actor is a real one from the moment the
 * mouse leaves the panels (it looks as it will), but it is not in the history until it is dropped: letting go on a
 * panel or Esc destroys it and nothing has happened. Meanwhile nothing else of the editor runs except the camera keys:
 * no Play, no saving and no undo with a half placed actor in the level. */
enum enum_editor_place
{
	EditorPlace_None,
	EditorPlace_Dragging,
	EditorPlace_Cancelled, // until the button goes up: the row is still being dragged and must not start it again

	EditorPlace_Num
};

/* A notice: what just happened (saved, undone, refused...), for a moment at the bottom of the window. One at a time, the
 * newest. It is drawn over everything but is not part of the UI: it never takes the mouse. */
#define EDITOR_NOTICE_MAX          192
#define EDITOR_NOTICE_FADE_SECONDS 0.4f
#define EDITOR_ANIMATIONS_SECONDS  0.25f // between looks at the files of the animations in use

struct editor_notice_t
{
	char text[EDITOR_NOTICE_MAX];
	u32 verbosity;             // enum_log_verbosity: its colour and how long it stays
	f32 seconds_left;          // 0 = nothing to show
	b32 b_discard_warning;     // it is the "again loses the changes" one (Open, New level)
	b32 b_quit_warning;        // it is the "Esc again quits" one (EditorUpdateQuitWarning)
};

struct editor_t
{
	b32 b_dirty;               // changes since the last save (the history is not where it was saved, or an edit is
	                           // in progress)
	b32 b_changed;             // the selected actor was edited and the command is not recorded yet (it is when
	                           // nothing is in progress: no gizmo drag, no value being dragged)
	actor_manager_t *actors;   // the frame's, for the commands
	lighting_t *lighting;      // the frame's, for the commands
	b32 b_lighting_changed;    // as b_changed, for the level's light: edited and not recorded yet
	lighting_t lighting_before; // ... how it was before that edit

	editor_history_t history;  // of what is being edited: the level, or the actor type
	level_actor_desc_t selected_before; // the selected actor as it was after its last command (the next one's before)
	ui_state_t ui;
	b32 b_ui_ready;

	// Play / Stop.
	b32 b_playing;
	level_desc_t *snapshot;    // the level when Play was pressed (LevelCapture), restored by Stop
	live_level_t play_level;   // ... and which one it was
	b32 b_level_changed_in_play; // the game went to another level: Stop has to bring this one back
	b32 b_level_restoring;     // that is what the next change of level is: the history is still good

	char level_name[EDITOR_LEVEL_NAME_MAX]; // typed for Save as

	actor_t *selected;         // 0 = nothing
	actor_t *isolated;         // the isolated view (I): only this actor, on the grid; 0 = the whole level
	camera_t isolate_camera;   // the camera before isolating, back when leaving
	string_t *selected_asset;  // the Assets panel's selection (its path: kept across a Refresh), 0 = nothing
	b32 asset_category_open[AssetType_Num]; // the Assets panel's categories that show their assets
	u32 mode;                  // enum_editor_mode (B)
	editor_brush_t brush;
	u32 hot_axis;              // gizmo arrow under the mouse (latest pick answer), enum_gizmo_axis
	u32 pending_click_frame;   // a left click waiting for the answer of its own frame's pick, 0 = none

	// Dragging a gizmo arrow.
	u32 drag_axis;             // GizmoAxis_None when not dragging
	u32 gizmo_mode;            // enum_gizmo_mode (Space: the next one)
	transform_t drag_start_transform; // the actor's transform when the drag started
	f32 drag_start_parameter;  // move / scale: where the mouse ray met the axis when the drag started
	vec3_t drag_last_vector;   // rotate: centre -> where the mouse ray met the ring's plane, last frame
	f32 drag_angle;            // rotate: radians turned since the drag started
	s32 drag_start_mouse_y;    // scale with the middle cube: the mouse when the drag started

	// The Log panel (F1): the engine's log (log.h), read only. Only the rows on screen are built: a box per line of the
	// log would use up the UI's.
	b32 b_log_open;
	b32 b_log_follow;          // showing the newest lines; false after scrolling up
	u32 log_last_line;         // without following: the number of the line at the bottom, it stays there
	u32 log_first_line;        // Clear: the ones before are not shown
	u32 log_category;          // only this one, LogCategory_EngineNum = all
	u32 log_verbosity;         // enum_log_verbosity: this one and the more serious ones
	// The selected lines, whole, by number: new lines do not move them. From where it started (click) to where it goes
	// (drag, Shift+click), in any order.
	b32 b_log_selected;
	u32 log_select_from;
	u32 log_select_to;

	editor_notice_t notice;
	u32 game_builds_seen;      // game_build_t::finished_count already told on screen
	u32 game_failed_seen;      // game_loader_t::failed_count, the same
	u32 trace_started_seen;    // engine_trace_t's counts, the same
	u32 trace_saved_seen;
	u32 trace_failed_seen;

	platform_process_t *tool_processes[EditorTool_Num]; // the windows of the tools this editor opened
	f32 animations_wait;       // seconds until the files of the animations are looked at again
	b32 b_quit_warned;         // the engine waits for the second Esc and the notice saying so was shown

	// Editing an actor type.
	string_t *type_path;       // its asset, 0 = editing the level
	actor_t *type_actor;       // the temporary actor
	actor_t *type_previous_selected; // the level's selection, back when leaving
	b32 b_type_discard_armed;  // leaving was asked with changes not saved: asked again, they are lost
	editor_history_t level_history; // the level's, waiting
	editor_command_t *type_commands; // the memory of the type's history

	// Placing an actor type.
	u32 place_state;           // enum_editor_place
	actor_t *place_actor;      // the one following the mouse, 0 = the mouse has not left the panels yet
	level_actor_desc_t place_desc; // what its asset says, read once when the drag starts
};

/** A fresh editor: nothing selected, nothing being dragged, not playing, no changes. snapshot: memory for the Play
 * copy. history, type_history: EDITOR_UNDO_MAX commands each, for the level and for the actor type being edited. */
global_f void
EditorStateInit(editor_t *editor, level_desc_t *snapshot, editor_command_t *history, editor_command_t *type_history);

/** What is being edited (the level or the type) was just saved as it is now. */
global_f void
EditorMarkSaved(editor_t *editor);

/** One frame of editor logic (input from g_input / g_input_mouse). Engine thread, while it owns the mailbox:
 * moving actors sends render commands. */
global_f void
EditorUpdate(editor_t *editor, editor_frame_t *frame);

/** The level goes (EditorLevelChanging): nothing selected, dragged nor isolated, and an empty history, except if it is the
 * game's doing (Play) or Stop bringing it back. */
global_f void
EditorForgetLevel(editor_t *editor);

/** A notice by itself, for the tools (editor_tool.h), that have no editor_t: to say something, and to draw it centred between
 * left and right (or in the window if it does not fit there), its bottom edge at bottom; after UIEndFrame, over everything. */
global_f void
EditorNoticeSet(editor_notice_t *notice, u32 verbosity, char *format, va_list args);

global_f void
EditorNoticeDraw(editor_notice_t *notice, ui_state_t *ui, f32 dt, ui_draw_list_t *draw, font_t *font, f32 left, f32 right,
                 f32 bottom);

/** Shows a notice, in place of the one there is. It does not write to the log: who does the thing already does. */
global_f void
EditorNotify(editor_t *editor, u32 verbosity, char *format, ...);

/** The selected actor is now of this type (the path of its actor asset): an edit like any other, undone with Ctrl+Z
 * (the asset's file stays). */
global_f void
EditorSetType(editor_t *editor, string_t *type);

/** Where the ray passes closest to the line origin + s * axis (axis unit length): returns s. False if the ray runs
 * parallel to the axis (an axis pointing at the camera cannot be dragged along). */
global_f b32
EditorAxisParameterUnderRay(ray_t ray, vec3_t origin, vec3_t axis, f32 *out_parameter);

/** Builds this frame's editor UI and writes what it decided into the frame (b_ui_wants_mouse, b_play_stop_clicked).
 * Before EditorUpdate, which applies it. */
global_f void
EditorBuildUI(editor_t *editor, editor_frame_t *frame, ui_draw_list_t *draw, font_t *font, font_t *mono_font);


#else

// Game build: no editor. The stubs do nothing and the game runs every frame.
global_f EDITOR_INIT(EditorInit)
{
}

global_f EDITOR_RUN_FRAME(EditorRunFrame)
{
	return false;
}

global_f EDITOR_LEVEL_CHANGING(EditorLevelChanging)
{
}

#endif // WITH_EDITOR
