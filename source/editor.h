/* date = December 17th 2026 */

/* Editor: only in the editor build (WITH_EDITOR 1, bin/editor.exe). It opens the --level file and
 *   - left click on something: selects its actor (orange outline); click on nothing: deselects. Tab / Shift+Tab: next /
 *     previous actor. Nothing is selected until then;
 *   - the gizmo of the selected actor: 3 arrows (X red, Y green, Z blue). Dragging one moves the actor along that axis
 *     only; with Ctrl held the position snaps to EDITOR_SNAP;
 *   - Ctrl+S: the engine saves the level to its file (EngineSaveLevel: refused if it did not load cleanly). Moving
 *     something marks unsaved changes: Esc then asks twice before quitting;
 *   - The Inspector panel edits the selected actor's reflected transform, shows component properties read-only, and
 *     has Play / Stop buttons. P does the same: Play runs the level with no gizmo or outline; Stop restores actor
 *     transforms and camera to how they were when Play was pressed, keeping the selection;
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

typedef EDITOR_INIT(editor_init_t);
typedef EDITOR_RUN_FRAME(editor_run_frame_t);

#if WITH_EDITOR

global_f EDITOR_INIT(EditorInit);
global_f EDITOR_RUN_FRAME(EditorRunFrame);

enum enum_gizmo_axis
{
	GizmoAxis_None,
	GizmoAxis_X,
	GizmoAxis_Y,
	GizmoAxis_Z,

	GizmoAxis_Num
};

// Pick ids of the gizmo arrows in the ID buffer: far above any entity id (actor id + 1).
#define EDITOR_PICK_ID_GIZMO_X 0xFFFFFF01u
#define EDITOR_PICK_ID_GIZMO_Y 0xFFFFFF02u
#define EDITOR_PICK_ID_GIZMO_Z 0xFFFFFF03u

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
#define EDITOR_ROTATION_SNAP          15.0f // degrees, with Ctrl while dragging a rotation in the inspector
#define EDITOR_DEGREES_PER_PIXEL      0.5f  // dragging a rotation in the inspector
#define EDITOR_DEGREES_PER_RADIAN     57.29577951f
#define EDITOR_SCALE_MIN              0.01f // 0 cannot be inverted, negative turns the faces inside out (culling)
#define EDITOR_UI_PANEL_WIDTH         320.0f
#define EDITOR_UI_LIST_WIDTH          240.0f // the Actors panel, on the left
#define EDITOR_UI_MARGIN              8.0f
#define EDITOR_UI_VALUE_PER_PIXEL     0.01f

/* One editor frame: what it reads (in) and what it decides (out). */
struct editor_frame_t
{
	// In.
	actor_manager_t *actors;
	camera_t *camera;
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
	b32 b_ui_wants_keyboard; // something of the UI is being typed into: no editor keys (P, Tab, Ctrl+S, camera)
	string_table_t *strings; // where typed strings (component properties) are interned; 0 = not editable
	actor_t *list_clicked;   // the Actors panel: this row was clicked (select it)
	b32 b_duplicate_clicked; // the Actors panel's Duplicate / Delete buttons (EditorUpdate applies them, as the keys)
	b32 b_delete_clicked;
	asset_registry_t *assets; // the project's assets (the Assets panel); 0 = no panel
	string_t *asset_clicked;  // the Assets panel: this asset's row was clicked (select it)

	// Out.
	b32 b_refresh_assets;  // the Assets panel's Refresh: scan the assets again (the engine does it)
	b32 b_run_game;        // Play: the game's update runs this frame (the editor did nothing else)
	b32 b_save_request;    // Ctrl+S: save the level (the engine does it)
	b32 b_pick_request;    // ask for the entity under (pick_x, pick_y) this frame
	s32 pick_x;
	s32 pick_y;
	u32 selected_entity_id; // to outline, ENTITY_ID_NONE if nothing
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

struct editor_t
{
	b32 b_dirty;               // something moved since the last save
	ui_state_t ui;
	b32 b_ui_ready;

	// Play / Stop.
	b32 b_playing;
	level_desc_t *snapshot;    // the level when Play was pressed (LevelCapture), restored by Stop

	actor_t *selected;         // 0 = nothing
	string_t *selected_asset;  // the Assets panel's selection (its path: kept across a Refresh), 0 = nothing
	b32 asset_category_open[AssetType_Num]; // the Assets panel's categories that show their assets
	u32 hot_axis;              // gizmo arrow under the mouse (latest pick answer), enum_gizmo_axis
	u32 pending_click_frame;   // a left click waiting for the answer of its own frame's pick, 0 = none

	// Dragging a gizmo arrow.
	u32 drag_axis;             // GizmoAxis_None when not dragging
	vec3_t drag_start_position;
	f32 drag_start_parameter;  // where the mouse ray met the axis when the drag started
};

/** A fresh editor: nothing selected, nothing being dragged, not playing, no changes. snapshot: memory for the Play
 * copy. */
global_f void
EditorStateInit(editor_t *editor, level_desc_t *snapshot);

/** One frame of editor logic (input from g_input / g_input_mouse). Engine thread, while it owns the mailbox:
 * moving actors sends render commands. */
global_f void
EditorUpdate(editor_t *editor, editor_frame_t *frame);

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

#endif // WITH_EDITOR
