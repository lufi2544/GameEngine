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

// This frame's input was read: with --script (editor_script.h), it is the script's.
#define EDITOR_APPLY_SCRIPT(name) void name(engine_t *engine)

typedef EDITOR_INIT(editor_init_t);
typedef EDITOR_RUN_FRAME(editor_run_frame_t);
typedef EDITOR_LEVEL_CHANGING(editor_level_changing_t);

#if WITH_EDITOR

global_f EDITOR_INIT(EditorInit);
global_f EDITOR_RUN_FRAME(EditorRunFrame);
global_f EDITOR_LEVEL_CHANGING(EditorLevelChanging);
global_f EDITOR_APPLY_SCRIPT(EditorApplyScript);

#define EDITOR_SNAP                   0.5f  // world units, with Ctrl while dragging
#define EDITOR_ROTATION_SNAP          15.0f // degrees, with Ctrl while dragging a rotation (inspector and gizmo)
#define EDITOR_SCALE_SNAP             0.1f  // with Ctrl while scaling with the gizmo
#define EDITOR_UNDO_MAX               64    // commands kept for undo (a ring: the oldest group goes)
#define EDITOR_DEGREES_PER_PIXEL      0.5f  // dragging a rotation in the inspector
#define EDITOR_DEGREES_PER_RADIAN     57.29577951f
#define EDITOR_SCALE_MIN              0.01f // 0 cannot be inverted, negative turns the faces inside out (culling)
#define EDITOR_LIGHT_MARKER_PIXELS    11.0f // centre to corner of the diamond that shows where a light is
#define EDITOR_RING_SEGMENTS          48    // lines in a circle (gizmo rings, lights, brush)
#define EDITOR_LIGHT_RING_PIXELS      1.5f  // thickness of the selected light's radius
#define EDITOR_PLAYER_START_RADIUS    0.4f  // world units: the circle on the ground that marks a player start
#define EDITOR_PLAYER_START_HEIGHT    1.8f  // world units: its post, a character's height
#define EDITOR_PLAYER_START_ARROW     0.8f  // world units: the arrow on the ground, where the one born looks
#define EDITOR_CAMERA_ASPECT          (16.0f / 9.0f) // of the rectangle that marks what a camera sees
#define EDITOR_PLAYER_START_PIXELS    3.0f  // thickness of its lines
#define EDITOR_UI_PANEL_WIDTH         344.0f
#define EDITOR_BLUEPRINT_ERROR_WIDTH  460.0f // what went wrong in a blueprint, over the level
#define EDITOR_UI_LIST_WIDTH          240.0f // the Actors panel, on the left
#define EDITOR_UI_MARGIN              8.0f
#define EDITOR_UI_LABEL_WIDTH         102.0f // the column of labels: every field begins after it
#define EDITOR_UI_LABEL_WIDTH_WIDE    148.0f // the same, for longer names: the Settings
#define EDITOR_UI_VECTOR_LABEL_WIDTH  68.0f  // "position", with x, y and z after it in the same line
#define EDITOR_UI_VECTOR_WIDTH        56.0f  // each one of them
#define EDITOR_UI_VALUE_PER_PIXEL     0.01f
#define EDITOR_UI_INTEGER_PER_PIXEL   0.1f  // an integer property: 10 pixels of drag per unit
#define EDITOR_LEVEL_NAME_MAX         64
#define EDITOR_UI_DRAWER_TABS_WIDTH   220.0f // Content and Log, on top of what they open at the bottom
#define EDITOR_LOG_ROWS               10    // lines the Log panel shows at once
#define EDITOR_LOG_MIN_WIDTH          200.0f // between the side panels; with less room it is not shown
#define EDITOR_LOG_LINES_PER_NOTCH    3
#define EDITOR_LOG_SELECTED_COLOR     UI_COLOR(55, 75, 115, 255)

#include "editor_mode.h"
#include "editor_select.h"
#include "editor_brush.h"
#include "editor_browser.h"

/* One editor frame: what it reads (in) and what it decides (out). */
struct editor_frame_t
{
	// In.
	engine_shared_data_t *shared_data; // the subsystems (the addon shapes, the animations...): never from a global
	actor_manager_t *actor_manager;
	camera_t *camera;
	lighting_t *lighting;  // the ambient light of the level, edited with nothing selected
	name_t *game_mode;  // the level's game mode (none = the game's default), chosen with nothing selected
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
	b32 b_add_blueprint_clicked; // ... and its Add blueprint
	b32 b_isolate_clicked;   // the Inspector's Isolate / Back button, this frame (as with I)
	b32 b_ui_wants_keyboard; // something of the UI is being typed into: no editor keys (P, Tab, Ctrl+S, camera)
	string_table_t *string_table; // where typed strings (component properties) are interned; 0 = not editable
	actor_t *list_clicked;   // the Actors panel: this row was clicked (select it)
	b32 b_duplicate_clicked; // the Actors panel's Duplicate / Delete buttons (EditorUpdate applies them, as the keys)
	b32 b_delete_clicked;
	b32 b_new_clicked;           // the Actors panel's New: an empty actor
	b32 b_new_player_start_clicked; // the Actors panel's Player start: an actor with a PlayerStart
	b32 b_new_camera_clicked;       // ... and its Camera: one with a Camera
	u32 remove_component_plus_one; // the Inspector's x of the selected actor's component (index + 1), 0 = none
	u32 add_component_type;      // the Inspector's Add component (enum_component_type), ComponentType_None = none
	u32 put_back_component_plus_one; // ... Put back: the component of its type (inspected_type_desc, index + 1) that the actor does without
	asset_registry_t *asset_registry; // the project's assets (the browser, editor_browser.h); 0 = no browser
	name_t asset_clicked;  // the browser: this one was clicked (select it)
	name_t asset_dragged;  // the browser: this actor type is being dragged (place one in the level)
	name_t asset_opened;   // the browser: double click, or Open in its menu; the Inspector: Open next to an asset
	b32 b_open_in_window;  // ... in a window of its own (with Ctrl)
	actor_handle_t asset_opened_by; // ... the actor that uses it, none = asked from somewhere else
	u32 asset_opened_node;          // ... of a blueprint, the box to be shown, 0 = none
	u32 new_asset_type;    // the browser's New: make one of this class in the open folder, AssetType_None = no
	name_t references_asked; // the browser's menu: the references of this asset
	name_t asset_renamed;    // ... this one gets the name written in the browser (rename_name), none = no
	name_t asset_duplicated; // ... and a copy of this one
	name_t asset_deleted;    // ... and this one to the trash
	b32 b_put_back;          // the last one deleted (editor_browser_t), back
	name_t path_copied;    // the browser's menu: this path to the clipboard
	name_t path_shown;     // ... and this one shown in the system's file browser
	b32 b_browser_clicked; // the Content button, as Ctrl+B
	b32 b_log_clicked;     // the Log button, as F1
	b32 b_game_quit;          // the game asked to be over: Play ends here
	b32 b_game_reloaded;      // the game has new code (it is stopped): Play ends here, and the level goes back
	b32 b_game_building;      // game.dll is being built (EngineBuildGame): F10 waits
	b32 b_build_game_clicked; // the menu's Build game, as F10
	b32 b_cook_clicked;       // the menu's, or the one of Settings > Cook
	char *log_copy;           // the Log panel: lines to put in the clipboard (EditorRunFrame does it), 0 = none
	u32 log_copy_length;
	u32 log_copy_lines;
	b32 b_save_edited_type_clicked;  // the Inspector's Save while editing a type
	live_level_t *level;      // the level on screen, to show it and for Stop; 0 = unknown
	b32 b_level_changing;     // between two levels: the world is empty, the editor only builds its UI
	b32 b_open_level_clicked; // a level opened in the browser
	b32 b_new_level_clicked;  // the Inspector's, with nothing selected
	b32 b_save_level_as_clicked;
	u32 mode_clicked_plus_one; // the Inspector's mode buttons (enum_editor_mode + 1), 0 = none
	b32 b_unique_shape_clicked; // the brush's Make unique
	ui_input_t *ui_input;     // the UI's mouse and keys in its part of the window (the tabs are on top: editor_tab.h); 0 = the whole window
	b32 b_hidden;             // the level is behind another tab: its game waits, and only what cannot wait is looked at
	b32 b_mouse_over_panels;  // the mouse is on a panel, whoever owns it (b_ui_wants_mouse is true for a whole drag)

	// Out.
	b32 b_refresh_assets;  // the browser's Refresh: scan the assets again (the engine does it)
	b32 b_import_assets;   // the browser's Import: an .asset for every file that has none (the engine does it)
	b32 b_save_type_request; // save the selected actor as a new actor asset (the engine does it), then EditorSetType
	b32 b_add_blueprint_request; // make a blueprint for the selected actor, give it to it and open it (EditorAddBlueprint)
	b32 b_save_edited_type_request; // Ctrl+S while editing a type: write type_actor to type_path (the engine does it)
	b32 b_run_game;        // Play: the game's update runs this frame (the editor did nothing else)
	b32 b_build_game_request; // F10 or the menu: build game.dll (the engine does it, the reload follows)
	b32 b_save_request;    // Ctrl+S: save the level (the engine does it)
	b32 b_save_level_as_request; // ... to a new file called level_name
	name_t open_level_request; // this level in place of the one on screen, none = no
	b32 b_new_level_request;
	b32 b_play_cooked_clicked;
	b32 b_restore_level_request; // Stop, and the actors are not the ones Play started with: the engine makes the snapshot
	u32 new_shape_request; // enum_editor_new_shape: make that file (the engine does it), then EditorBrushShapeReady
	b32 b_pick_request;    // ask for the entity under (pick_x, pick_y) this frame
	s32 pick_x;
	s32 pick_y;
	u32 selected_entity_id; // to outline, ENTITY_ID_NONE if nothing
	u32 isolated_entity_id; // the isolated view: only this one drawn, ENTITY_ID_NONE = all
};

/* The editor's fonts, like RAD Debugger: a proportional one for the UI and a monospaced one for numbers. Both free
 * (SIL OFL, licenses next to them), shipped, so it looks the same on every machine and OS. The proportional one is the
 * editor's (data/editor/fonts/); the monospaced one is the engine's (EngineFont_Mono, engine_ui.h), in the same atlas. */
enum enum_editor_font
{
	EditorFont_UI,
	EditorFont_Mono,
	EditorFont_UI75, // the UI's, for what is seen from further away (the zoom of the blueprints): a letter is not shrunk, it is made that size
	EditorFont_UI50,

	EditorFont_Num
};

/** What the editor draws its UI with: its fonts, in the engine's atlas (engine_ui.h). */
struct editor_ui_resources_t
{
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
	EditorCommand_GameMode,     // the game mode of the level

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

struct editor_command_game_mode_t
{
	name_t before; // names, none = the game's default
	name_t after;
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

/* Editing an actor type (opened in the browser, in its tab: editor_tab.h): an editor_t of its own over a world of its own
 * (ActorManagerInitWorld), where its asset becomes the only actor, alone in the isolated view. The Inspector, the gizmo and
 * undo work on it as always; Ctrl+S writes its asset, and the actors of the level made from it follow it (EditorLevelFollowType). It is the only one that can be selected, and there is no Play, New,
 * Delete, Duplicate nor placing. */

/* Placing: an actor type dragged from the browser into the level. The actor is a real one from the moment the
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

#define EDITOR_NOTICES_BEFORE 2 // over the last one

struct editor_notice_line_t
{
	char text[EDITOR_NOTICE_MAX];
	u32 verbosity;
	f32 seconds_left;
};

struct editor_notice_t
{
	char text[EDITOR_NOTICE_MAX];
	u32 verbosity;             // enum_log_verbosity: its colour and how long it stays
	f32 seconds_left;          // 0 = nothing to show
	b32 b_discard_warning;     // it is the "again loses the changes" one (Open, New level)
	b32 b_quit_warning;        // it is the "Esc again quits" one (EditorUpdateQuitWarning)
	editor_notice_line_t before[EDITOR_NOTICES_BEFORE]; // the ones it took the place of, the newest first
};

// The tabs of Settings: the categories of the configuration, and the cook.
#define EDITOR_SETTINGS_COOK ConfigCategory_Num
#define EDITOR_SETTINGS_TABS (ConfigCategory_Num + 1)

/* Settings > Cook (cook_settings.h): what goes in the game that is given to people. */
struct editor_cook_t
{
	cook_settings_t settings;
	b32 b_loaded;          // read from its file, the first time it is needed
	name_t open_folder;    // the one whose assets are shown, none = all closed
	char search[64];
	u64 sizes[ASSETS_MAX]; // of each asset of the registry with the file it comes from, bytes
	u32 sizes_count;       // for how many assets they were looked at: another number, again
};

struct editor_t
{
	b32 b_dirty;               // changes since the last save (the history is not where it was saved, or an edit is
	                           // in progress)
	b32 b_changed;             // the selected actor was edited and the command is not recorded yet (it is when
	                           // nothing is in progress: no gizmo drag, no value being dragged)
	engine_shared_data_t *shared_data; // the frame's, for the commands
	actor_manager_t *actor_manager;   // the frame's, for the commands
	lighting_t *lighting;      // the frame's, for the commands
	b32 b_lighting_changed;    // as b_changed, for the level's light: edited and not recorded yet
	lighting_t lighting_before; // ... how it was before that edit
	name_t *game_mode;      // the frame's, for the commands
	b32 b_game_mode_changed;   // as b_changed, for the level's game mode
	name_t game_mode_before;

	editor_history_t history;  // of what is being edited: the level, or the actor type
	name_t inspected_type;      // what the type of the selected actor says (inspected_type_desc), read once; none = read again
	b32 b_inspected_type;       // ... it could be read
	level_actor_desc_t inspected_type_desc;
	level_actor_desc_t selected_before; // the selected actor as it was after its last command (the next one's before)
	ui_state_t ui;
	b32 b_ui_ready;

	// Play / Stop.
	b32 b_playing;
	level_desc_t *snapshot;    // the level when Play was pressed (LevelCapture), restored by Stop
	live_level_t play_level;   // ... and which one it was
	b32 b_playing_cooked;      // ... with only what is marked in the cook (Play cooked)
	b32 b_level_changed_in_play; // the game went to another level: Stop has to bring this one back
	b32 b_level_restoring;     // that is what the next change of level is: the history is still good
	b32 b_level_keeps_unsaved; // the next change of level is this level read again (the game's types changed): its history
	                           // goes, but what was not saved is still not saved

	char level_name[EDITOR_LEVEL_NAME_MAX]; // typed for Save as

	char actor_search[64];     // the Actors panel: only the ones it finds
	b32 b_transform_folded;    // the Inspector's Transform, closed
	actor_handle_t selected;   // ACTOR_HANDLE_NONE = nothing (EditorSelectedActor)
	actor_handle_t isolated;   // the isolated view (I): only this actor, on the grid; none = the whole level
	camera_t isolate_camera;   // the camera before isolating, back when leaving
	name_t selected_asset;     // the browser's selection (its path: kept across a Refresh), none = nothing
	name_t unreadable_blueprint; // of the selected actor, and it could not be read: not tried (and logged) each frame
	editor_browser_t browser;  // the assets, at the bottom (Ctrl+B): there it is this or the Log
	u32 mode;                  // enum_editor_mode (B)
	b32 b_mode_busy;           // the mode is in the middle of something (a stroke): the frames are its own
	editor_select_t select;    // Select mode: the gizmo
	editor_brush_t brush;      // Brush mode
	u32 pending_click_frame;   // a left click waiting for the answer of its own frame's pick, 0 = none

	// The Settings panel (the configuration, config.h): in the Inspector's place while it is open.
	b32 b_settings_before_play; // ... as they were when Play began: Stop leaves them so
	b32 b_settings_open;
	u32 file_action_asked;     // Save, Undo or Redo from the menu bar (enum_editor_file_action): the next update does it, as with their keys
	u32 settings_category;     // enum_config_category: the tab shown; EDITOR_SETTINGS_COOK = the cook's
	b32 b_settings_dirty[EDITOR_SETTINGS_TABS]; // each tab: edited and not saved (what is edited is the file copy)
	editor_cook_t cook;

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
	u32 game_failed_seen;      // game_module_t::failed_count, the same
	u32 trace_started_seen;    // engine_trace_t's counts, the same
	u32 trace_saved_seen;
	u32 trace_failed_seen;

	platform_process_t *tool_processes[EditorTool_Num]; // the windows of the tools this editor opened
	editor_text_import_t text_import; // the texts that Data Assets are made from
	f32 animations_wait;       // seconds until the files of the animations are looked at again
	u32 blueprint_errors_closed; // what went wrong in the blueprints up to this one (blueprint_error_t::first) is not shown over the level any more
	b32 b_quit_warned;         // the engine waits for the second Esc and the notice saying so was shown

	// Editing an actor type.
	name_t type_path;       // its asset, none = this one edits the level
	actor_handle_t type_actor; // the one it became

	// Placing an actor type.
	u32 place_state;           // enum_editor_place
	actor_handle_t place_actor; // the one following the mouse, none = the mouse has not left the panels yet
	level_actor_desc_t place_desc; // what its asset says, read once when the drag starts
};

/** A fresh editor: nothing selected, nothing being dragged, not playing, no changes. snapshot: memory for the Play
 * copy (0 for an actor type's: it is not played). history: EDITOR_UNDO_MAX commands. */
global_f void
EditorStateInit(editor_t *editor, level_desc_t *snapshot, editor_command_t *history);

/** This editor is of the actor type in path from now on (above). desc: what it is now, 0 = what its file says. False, with a notice,
 * if it cannot be read. */
global_f b32
EditorTypeBegin(editor_t *editor, editor_frame_t *frame, name_t path, level_actor_desc_t *desc);

/** Its actor goes, with what is drawn of it. */
global_f void
EditorTypeEnd(editor_t *editor);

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

struct editor_tabs_t;

/** The gameplay tag, and the ones under it, with another name, and every file that says them: the level and the tabs are read again. The new
 * one, none if it cannot be. Both say it in the editor's notice. */
global_f name_t
EditorRenameTag(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t tag, char *new_text);

/** The gameplay tag out of the project's list: only one that no file says. True if it is. */
global_f b32
EditorDeleteTag(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t tag);

/** Shows a notice, in place of the one there is. It does not write to the log: who does the thing already does. */
global_f void
EditorNotify(editor_t *editor, u32 verbosity, char *format, ...);

#define EDITOR_ASSET_LIST_WIDTH  360.0f // its list, wider: the names are read whole
#define EDITOR_ASSET_FIELD_WIDTH 144.0f // the dropdown of an asset: its buttons fit after it in the Inspector

/** Where the editable properties come from and what they can take: the component type (its asset properties,
 * ComponentAssetPropertyType) and the asset selected in the browser. */
struct editor_property_context_t
{
	string_table_t *string_table;     // 0: strings are not shown
	u32 component_type;               // ComponentType_None: no asset properties
	name_t selected_asset;            // none = none
	asset_registry_t *asset_registry; // 0 = none
	u32 soft_asset_type;              // the soft assets drawn can only be of this class (EditorSoftAssetClass); AssetType_None: of any
	editor_open_asset_t *open_asset;  // where Open leaves the asset it was clicked for; 0 = the assets have no Open
	engine_shared_data_t *shared_data; // a new asset can be made from the list of them; 0 = it cannot
	f32 text_width;                   // the texts are a UITextArea this wide; 0 = a UITextField
	u32 names_type;                   // the struct whose arrays give names to pick (EditorFindNames), and it; 0 = every name is typed
	void *names_data;
	void *type_data;                  // the same struct as the actor's type has it: what is different gets a button to go back; 0 = no type
	b32 b_skip_source;                // not the text it was made from (AssetFileMemberIsSource): it is not written by hand
	b32 b_skip_arrays;                // whoever draws edits the arrays elsewhere (the Data Asset Inspector, on its left)
};

/** An asset as the editor calls it: its file's name, without ".asset". */
global_f void
EditorAssetShownName(char *path, char *out, u32 capacity);

/** The "Open" next to an asset property: its asset is asked for in context->open_asset. Dimmed and inert if there is none, or its class is not
 * edited in a tab. Nothing if the context has no open_asset. */
global_f void
EditorDrawOpenAssetButton(ui_state_t *ui, char *member_name, editor_property_context_t *context, name_t path);

/** The reflected properties of a struct, editable in place (the inspector, Settings, the Data Asset Inspector): numbers, bools, names, enums
 * as dropdowns, soft assets as a dropdown of every asset, structs inside, arrays as lists (add by filling the empty one after the used
 * ones; Up, Down, Delete). True if something changed. */
global_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data, editor_property_context_t *context);

/** One value of a reflected type, editable in place: a member, or an element of an array. label: what it is called on screen (and its key);
 * property_name: the member it is (an element: its array's), for the asset properties of a component. True if it changed. */
global_f b32
EditorDrawEditableValue(ui_state_t *ui, char *label, char *property_name, u32 meta_type, void *value,
                        editor_property_context_t *context);

/** The only class of asset that a soft asset of this struct can be, AssetType_None if it can be of any. */
global_f u32
EditorSoftAssetClass(u32 meta_type, char *member);

/** Whether a member of a struct means something with the values the others have (the key of a binding, only if its device is the
 * keyboard): the others are not drawn. */
global_f b32
EditorMemberIsShown(type_definition *type, u32 meta_type, member_definition *member, void *data);

/** The name of an enum's value, without its prefix ("Keyboard"); "?" if it is none of them. */
global_f char*
EditorEnumValueName(type_definition *type, void *value);

/** The assets of a type as items of an open dropdown, by file name. Returns the one picked, NAME_NONE if none. out_count (optional): how
 * many there are. */
global_f name_t
EditorDrawAssetItems(ui_state_t *ui, asset_registry_t *asset_registry, u32 asset_type, name_t current, u32 *out_count);

/** The selected actor is now of this type (the path of its actor asset): an edit like any other, undone with Ctrl+Z
 * (the asset's file stays). */
global_f void
EditorSetType(editor_t *editor, name_t type);

/** The selected actor runs this blueprint: its component, a new one if it has none. An edit like any other (the asset's file stays). */
global_f void
EditorSetBlueprint(editor_t *editor, name_t blueprint);

/** A new blueprint in BlueprintsDir(), called like the selected actor (or its type; with a number if there is one already), with an OnBegin:
 * the actor's from now on, and asked to be opened (frame->asset_opened). */
global_f void
EditorAddBlueprint(editor_t *editor, editor_frame_t *frame, engine_t *engine);

/** Where the ray passes closest to the line origin + s * axis (axis unit length): returns s. False if the ray runs
 * parallel to the axis (an axis pointing at the camera cannot be dragged along). */
global_f b32
EditorAxisParameterUnderRay(ray_t ray, vec3_t origin, vec3_t axis, f32 *out_parameter);

/** The UI's input of this frame, from g_input, in a window of that size. */
global_f ui_input_t
EditorUIInput(u32 window_width, u32 window_height);

/** Builds this frame's editor UI and writes what it decided into the frame (b_ui_wants_mouse, b_play_stop_clicked).
 * Before EditorUpdate, which applies it. */
global_f void
EditorBuildUI(editor_t *editor, editor_frame_t *frame, ui_draw_list_t *draw, font_t *font);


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

global_f EDITOR_APPLY_SCRIPT(EditorApplyScript)
{
}

#endif // WITH_EDITOR
