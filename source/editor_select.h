/* date = December 19th 2026 */

/* Select mode of the editor (editor_mode.h): a click selects the actor under the mouse, and the gizmo of the selected
 * actor moves, turns or scales it. Three gizmo modes, Space goes to the next: Move (arrows: along one axis), Rotate
 * (rings: around one axis) and Scale (arrows with a cube: along one axis; the cube in the middle: all three). X red,
 * Y green, Z blue. Its handles are drawn with their own pick ids, so the renderer's answer says which one is under the
 * mouse. Part of editor.h. */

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

// Pick ids of the gizmo handles in the ID buffer: handles of their own kind (HandleKind_EditorPick, actor.h), so they never
// name an actor. One range per mode.
#define EDITOR_PICK_ID_GIZMO_KIND        ((u32)HandleKind_EditorPick << ACTOR_HANDLE_KIND_SHIFT)
#define EDITOR_PICK_ID_GIZMO_MOVE_BASE   (EDITOR_PICK_ID_GIZMO_KIND | 0x00u)
#define EDITOR_PICK_ID_GIZMO_ROTATE_BASE (EDITOR_PICK_ID_GIZMO_KIND | 0x10u)
#define EDITOR_PICK_ID_GIZMO_SCALE_BASE  (EDITOR_PICK_ID_GIZMO_KIND | 0x20u)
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
#define EDITOR_GIZMO_RING_RADIUS      0.8f  // of the gizmo length
#define EDITOR_GIZMO_CUBE_PIXELS      10.0f // side of the scale handles' cubes (the middle one twice as big)
#define EDITOR_GIZMO_SCALE_PER_PIXEL  0.01f // the middle cube: mouse up 100 pixels = twice as big

struct editor_select_t
{
	u32 hot_axis;              // gizmo handle under the mouse (latest pick answer), enum_gizmo_axis
	u32 gizmo_mode;            // enum_gizmo_mode (Space: the next one)

	// Dragging a handle.
	u32 drag_axis;             // GizmoAxis_None when not dragging
	transform_t drag_start_transform; // the actor's transform when the drag started
	f32 drag_start_parameter;  // move / scale: where the mouse ray met the axis when the drag started
	vec3_t drag_last_vector;   // rotate: centre -> where the mouse ray met the ring's plane, last frame
	f32 drag_angle;            // rotate: radians turned since the drag started
	s32 drag_start_mouse_y;    // scale with the middle cube: the mouse when the drag started
};

global_f void
EditorSelectInit(editor_select_t *select);

/** "Move", "Rotate", "Scale": for the Inspector. */
global_f char*
EditorGizmoModeName(u32 mode);

/** Any handle of any gizmo mode (a pick answer that is not an actor). */
global_f b32
EditorIsGizmoPickId(u32 pick_id);

/** Select mode (k_editor_modes): the handle under the mouse lights up and is dragged; a click anywhere else selects.
 * Space: the next gizmo mode. */
global_f EDITOR_MODE_UPDATE(EditorUpdateSelect);

/** The gizmo of the selected actor. */
global_f EDITOR_MODE_DRAW(EditorDrawSelect);
