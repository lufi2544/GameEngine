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

	string_t *stroke_shape;      // where the stroke is made (while editor->b_mode_busy: the button is down)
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

/** In Brush mode, its section of the Inspector. */
global_f void
EditorBuildBrushUI(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, font_t *mono_font);

/** Brush mode (k_editor_modes): Ctrl + wheel = radius; a click on the selected actor starts a stroke (the frame is the
 * mode's), anywhere else it selects like in Select; then each frame of the stroke, while editor->b_mode_busy. */
global_f EDITOR_MODE_UPDATE(EditorUpdateBrush);

/** The circle under the mouse. */
global_f EDITOR_MODE_DRAW(EditorDrawBrush);

/** What the new file is called after ("floor_water"), and the shape it is a copy of (0 = empty). */
global_f addon_shape_t*
EditorBrushNewShape(editor_t *editor, u32 request, char *name, u32 capacity);

/** The file asked for is there, and is an asset already: the actor gets it, and the stroke starts. */
global_f void
EditorBrushShapeReady(editor_t *editor, u32 request, string_t *file);
