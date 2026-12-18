/* date = December 18th 2026 */

/* The editor's brush: what is painted on the level (addon.h). It is a mode of the editor (B), not a window: in Brush
 * mode the left button paints the chosen effect on the selected actor, in place of moving it with the gizmo.
 *
 * It paints on the actor's addon component of that effect; if it has none, the first stroke makes it, with a new shape
 * file in data/addons/. It only paints on the plane of the top of the actor's meshes (a floor, a crate).
 *
 * A stroke, from press to release, is one command for undo. Meanwhile nothing else of the editor runs but the camera, as
 * when placing an actor. The shapes are written when the level is saved. Part of editor.h. */

#define EDITOR_BRUSH_WHEEL       0.1f  // Ctrl + wheel: how much of the radius per notch
#define EDITOR_BRUSH_RING_PIXELS 2.0f

struct editor_t;
struct editor_frame_t;

enum enum_editor_mode
{
	EditorMode_Select, // clicks select, the gizmo moves
	EditorMode_Brush,

	EditorMode_Num
};

struct editor_mode_desc_t
{
	u32 mode;
	char *button; // in the Inspector
};

/** A new shape file the editor needs: the engine makes it (EditorRunFrame), then EditorBrushShapeReady. */
enum enum_editor_new_shape
{
	EditorNewShape_None,
	EditorNewShape_ForStroke, // an empty one, for the stroke that was just started
	EditorNewShape_Unique     // a copy of the one the actor has, for itself
};

struct editor_brush_t
{
	addon_brush_t brush;
	u32 effect;                  // enum_addon_effect

	b32 b_painting;              // a stroke is being made: the button is down
	string_t *stroke_shape;      // where
	u32 stroke_before;           // the strokes it had before
	addon_point_t pending_point; // where the stroke that waits for its shape starts
};

struct editor_command_addon_stroke_t
{
	string_t *shape; // by its file: it is the same one whatever happens to the actor
	u32 before;      // strokes
	u32 after;
};

callback_f void
EditorCommandAddonStrokeUndo(editor_t *editor, void *payload);

callback_f void
EditorCommandAddonStrokeRedo(editor_t *editor, void *payload);

global_f void
EditorBrushInit(editor_brush_t *brush);

/** In Brush mode, and where there is something to paint on: not in Play nor editing an actor type. */
global_f b32
EditorBrushIsOn(editor_t *editor);

/** The mode buttons and, in Brush mode, its section. Part of the Inspector. */
global_f void
EditorBuildBrushUI(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, font_t *mono_font);

/** The left button went down, outside of the UI. False: not on the selected actor, it is a click like any other. True: a
 * stroke started, or cannot (a notice says why), or waits for its shape (frame->new_shape_request). */
global_f b32
EditorBrushPress(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray);

/** One frame of a stroke. False if there is none: the frame is the rest of the editor's. */
global_f b32
EditorUpdateBrush(editor_t *editor, editor_frame_t *frame);

/** The circle under the mouse. */
global_f void
EditorDrawBrush(editor_t *editor, editor_frame_t *frame);

/** What the new file is called after ("floor_water"), and the shape it is a copy of (0 = empty). */
global_f addon_shape_t*
EditorBrushNewShape(editor_t *editor, u32 request, char *name, u32 capacity);

/** The file asked for is there, and is an asset already: the actor gets it, and the stroke starts. */
global_f void
EditorBrushShapeReady(editor_t *editor, u32 request, string_t *file);
