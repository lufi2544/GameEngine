/* date = December 19th 2026 */

struct editor_t;
struct editor_frame_t;

/* The editor's modes (B or the Inspector's buttons): what the clicks and the keys do. Each one has its row in
 * k_editor_modes with two functions:
 *   - update: in the middle of the frame, after the panels and the pick answer. True = the frame is the mode's (a stroke
 *     started): the rest of the editor does nothing this frame. While the mode is in the middle of something it sets
 *     editor->b_mode_busy, and then EditorUpdate only runs the camera and the mode, before everything else.
 *   - draw: at the end of the frame, after the lights: where the actor is after Tab, undo...
 * A new mode = its enum + its row (editor_mode.cpp) + its two functions, in its own editor_<mode>.h/.cpp. Editing an
 * actor type there is only Select. Part of editor.h. */
enum enum_editor_mode
{
	EditorMode_Select, // clicks select, the gizmo moves (editor_select.h)
	EditorMode_Brush,  // the left button paints on the selected actor (editor_brush.h)

	EditorMode_Num
};

#define EDITOR_MODE_UPDATE(name) b32 name(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray)
#define EDITOR_MODE_DRAW(name) void name(editor_t *editor, editor_frame_t *frame)
typedef EDITOR_MODE_UPDATE(editor_mode_update_t);
typedef EDITOR_MODE_DRAW(editor_mode_draw_t);

struct editor_mode_desc_t
{
	u32 mode;                     // enum_editor_mode
	char *button;                 // in the Inspector
	editor_mode_update_t *update;
	editor_mode_draw_t *draw;
};

/** The mode that runs (editor->mode, or Select while editing an actor type). */
global_f editor_mode_desc_t*
EditorActiveMode(editor_t *editor);

/** The mouse's ray into the world, through the camera. */
global_f ray_t
EditorMouseRay(editor_frame_t *frame);

/** A click that selects: what was under the mouse, when the answer to this frame's pick arrives (EditorUpdate). */
global_f void
EditorClickSelect(editor_t *editor, editor_frame_t *frame);

/** The mode buttons, at the top of the Inspector. */
global_f void
EditorBuildModeUI(editor_t *editor, editor_frame_t *frame, ui_state_t *ui);
