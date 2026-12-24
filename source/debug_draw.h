/* date = December 17th 2026 */

/* Debug drawing: coloured shapes in the 3D world drawn ON TOP of the scene (no depth test), for editor gizmos and
 * debugging (where is this actor, which way does this point...). The same lists, drawn with the depth of the scene, are the
 * world overlay (frame_data_t::world_overlay): what the game paints on its board, behind what stands on it.
 *
 * The engine thread fills a list of triangles every frame; the list travels inside frame_data_t like the camera, so
 * the render thread draws its own copy while the engine already writes the next frame's.
 *
 * Lines are not D3D lines (those are always 1 pixel wide, too thin to see or grab with the mouse): every line is a
 * thin quad (2 triangles) turned to face the camera, as thick as asked.
 *
 * pick_id: what the ID buffer (editor picking) stores for these pixels. ENTITY_ID_NONE = not pickable. */

#include "debug_draw_types.h"

global_f debug_color_t
DebugColor(u8 r, u8 g, u8 b, u8 a)
{
	return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}

/** Empties the list: the engine does it at the start of every frame. */
global_f void
DebugDrawClear(debug_draw_list_t *list);

/** One triangle. False (and nothing added) if the list is full. */
MY_GAME_API()
global_f b32
DebugDrawTriangle(debug_draw_list_t *list, vec3_t a, vec3_t b, vec3_t c, debug_color_t color, u32 pick_id);

/** Line from a to b, thickness in world units, facing the camera. A line pointing straight at the camera is a single
 * point on screen: nothing is drawn. */
MY_GAME_API()
global_f void
DebugDrawLine(debug_draw_list_t *list, camera_t *camera, vec3_t a, vec3_t b, f32 thickness, debug_color_t color, u32 pick_id);

/** Arrow from origin along direction (any length, it is normalized), length world units long, with a flat triangular
 * head facing the camera. */
global_f void
DebugDrawArrow(debug_draw_list_t *list, camera_t *camera, vec3_t origin, vec3_t direction, f32 length, f32 thickness, debug_color_t color, u32 pick_id);

/** The 12 edges of the axis aligned box min..max. */
global_f void
DebugDrawBox(debug_draw_list_t *list, camera_t *camera, vec3_t min, vec3_t max, f32 thickness, debug_color_t color, u32 pick_id);
