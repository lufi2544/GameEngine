/* date = December 20th 2026 */

/* The data of a debug draw list (debug_draw.h): only types, game.dll includes it too (it draws its board with them, through the
 * engine_api: DebugDrawTriangle, DebugDrawLine). */

#define DEBUG_DRAW_MAX_VERTICES 6144 // per frame: 1024 lines (6 vertices each)

/* Colour as the bytes R, G, B, A in memory (the vertex format is R8G8B8A8). The values are the ones you see in a
 * screenshot / colour picker (sRGB): the shader converts them to the linear values the scene image expects. */
typedef u32 debug_color_t;

// The same as DebugColor, usable in k_ tables (a constant, no code runs to build it).
#define DEBUG_COLOR(r, g, b, a) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | ((u32)(a) << 24))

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
