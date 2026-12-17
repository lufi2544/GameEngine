/* date = December 17th 2026 */

/* Debug drawing: coloured shapes in the 3D world drawn ON TOP of the scene (no depth test), for editor gizmos and
 * debugging (where is this actor, which way does this point...).
 *
 * The engine thread fills a list of triangles every frame; the list travels inside frame_data_t like the camera, so
 * the render thread draws its own copy while the engine already writes the next frame's.
 *
 * Lines are not D3D lines (those are always 1 pixel wide, too thin to see or grab with the mouse): every line is a
 * thin quad (2 triangles) turned to face the camera, as thick as asked.
 *
 * pick_id: what the ID buffer (editor picking) stores for these pixels. ENTITY_ID_NONE = not pickable. */

#define DEBUG_DRAW_MAX_VERTICES 6144 // per frame: 1024 lines (6 vertices each)

/* Colour as the bytes R, G, B, A in memory (the vertex format is R8G8B8A8). The values are the ones you see in a
 * screenshot / colour picker (sRGB): the shader converts them to the linear values the scene image expects. */
typedef u32 debug_color_t;

// The same as DebugColor, usable in k_ tables (a constant, no code runs to build it).
#define DEBUG_COLOR(r, g, b, a) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | ((u32)(a) << 24))

global_f debug_color_t
DebugColor(u8 r, u8 g, u8 b, u8 a)
{
	return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}

struct debug_vertex_t
{
	f32 x;
	f32 y;
	f32 z;
	debug_color_t color;
	u32 pick_id;
};
static_assert(sizeof(debug_vertex_t) == 20, "debug_vertex_t has to match the input layout in renderer_windows.cpp");

struct debug_draw_list_t
{
	debug_vertex_t vertices[DEBUG_DRAW_MAX_VERTICES]; // triangle list, 3 per triangle
	u32 vertex_count;
	b32 b_full; // something did not fit this frame (logged once per frame)
};

/** Empties the list: the engine does it at the start of every frame. */
global_f void
DebugDrawClear(debug_draw_list_t *list);

/** One triangle. False (and nothing added) if the list is full. */
global_f b32
DebugDrawTriangle(debug_draw_list_t *list, vec3_t a, vec3_t b, vec3_t c, debug_color_t color, u32 pick_id);

/** Line from a to b, thickness in world units, facing the camera. A line pointing straight at the camera is a single
 * point on screen: nothing is drawn. */
global_f void
DebugDrawLine(debug_draw_list_t *list, camera_t *camera, vec3_t a, vec3_t b, f32 thickness, debug_color_t color, u32 pick_id);

/** Arrow from origin along direction (any length, it is normalized), length world units long, with a flat triangular
 * head facing the camera. */
global_f void
DebugDrawArrow(debug_draw_list_t *list, camera_t *camera, vec3_t origin, vec3_t direction, f32 length, f32 thickness, debug_color_t color, u32 pick_id);

/** The 12 edges of the axis aligned box min..max. */
global_f void
DebugDrawBox(debug_draw_list_t *list, camera_t *camera, vec3_t min, vec3_t max, f32 thickness, debug_color_t color, u32 pick_id);
