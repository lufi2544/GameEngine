/* date = December 17th 2026 */

/* UI drawing: the 2D shapes of one frame, in screen pixels (origin top left, like the mouse), drawn by the render
 * thread on top of everything (after the 3D scene and its debug shapes). Common code: only data, no graphics API.
 *
 *     UIDrawClear(list);                     // start of the frame
 *     UIDrawSetClip(list, panel_rect);       // what follows is cut to this rectangle (scissor)
 *     UIDrawRect(list, rect, UI_COLOR(30, 30, 40, 230));
 *     UIDrawQuad(list, rect, uv, color);     // a piece of the atlas (a glyph), tinted by color
 *
 *     UIDrawImage(list, rect, uv, UI_COLOR(255, 255, 255, 255), texture); // a piece of a texture of its own (a sheet)
 *
 * Nearly every quad samples ONE texture, the UI atlas (ui_atlas_t: a white block + the glyphs of the fonts loaded into
 * it): a plain rectangle samples the white block, so rectangles and text go in the same draw call. Images are not in it:
 * they are textures of the asset manager. Quads are grouped in batches (one draw call each), one per clip rectangle and
 * texture.
 *
 * The list lives in frame_data_t: the engine thread writes it, the render thread draws it a frame later (like the
 * debug shapes). Full -> log once and the rest of the frame is dropped, never an overflow. */

#define UI_DRAW_MAX_VERTICES 49152 // 8192 quads (6 vertices each) per frame
#define UI_DRAW_MAX_BATCHES  1024  // clip rectangle and texture changes per frame

/* Colour as the bytes R, G, B, A in memory, sRGB values (what a screenshot or a colour picker shows): the shader
 * converts them to linear. Same layout as debug_color_t. */
typedef u32 ui_color_t;
#define UI_COLOR(r, g, b, a) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | ((u32)(a) << 24))

/* Pixels: x0, y0 is the top left corner, x1, y1 the bottom right one, NOT included (a 10 x 4 rectangle at the
 * origin is { 0, 0, 10, 4 }). Floats: layout can give fractions; whole numbers land exactly on pixels. */
struct ui_rect_t
{
	f32 x0;
	f32 y0;
	f32 x1;
	f32 y1;
};

struct ui_vertex_t
{
	f32 x;            // pixels
	f32 y;
	f32 u;            // atlas texture coordinates, 0..1
	f32 v;
	ui_color_t color;
};

struct ui_draw_batch_t
{
	ui_rect_t clip;
	u32 texture;      // handle of the asset manager (AssetManagerTexture), 0 = the atlas
	u32 first_vertex;
	u32 vertex_count;
};

struct ui_draw_list_t
{
	ui_vertex_t vertices[UI_DRAW_MAX_VERTICES];
	u32 vertex_count;
	ui_draw_batch_t batches[UI_DRAW_MAX_BATCHES];
	u32 batch_count;  // always >= 1 after UIDrawClear: the last batch is the one being filled
	b32 b_full;       // ran out of vertices or batches this frame: the rest is dropped
};

/* The UI atlas: one RGBA8 texture with everything the UI draws. Whoever uses the UI (today the editor) makes one,
 * loads its fonts into it (font.h) and uploads it once (UIAtlasUpload). The game build makes none: no texture, no
 * fonts read.
 * Packing: rectangles are placed left to right in rows ("shelves"); a rectangle that does not fit opens a new row
 * under the tallest one so far. 1 texel of gap between them, so a glyph never samples its neighbour. */
#define UI_ATLAS_WIDTH      512
#define UI_ATLAS_HEIGHT     512
#define UI_ATLAS_WHITE_SIZE 4   // white block in the top left corner, sampled by every plain rectangle
#define UI_ATLAS_GAP        1

struct ui_atlas_t
{
	u32 *pixels;       // UI_ATLAS_WIDTH * UI_ATLAS_HEIGHT, RGBA8 (UI_COLOR layout), rows top to bottom
	u32 shelf_x;       // next free texel of the current row
	u32 shelf_y;       // top of the current row
	u32 shelf_height;  // tallest rectangle of the current row
	b32 b_uploaded;    // sent to the renderer: frozen, the render thread may be reading the pixels
};

// No clip: bigger than any window (the renderer clamps the scissor to the image).
#define UI_RECT_NO_CLIP ui_rect_t{ 0.0f, 0.0f, 1.0e6f, 1.0e6f }

/** Empties the list: start of every frame. The clip goes back to "no clip". */
global_f void
UIDrawClear(ui_draw_list_t *list);

/** Everything in the list so far, dy pixels lower: what was built as if it were a whole window goes under what is on top of it. */
global_f void
UIDrawMoveDown(ui_draw_list_t *list, f32 dy);

/** What is drawn from now on is cut to clip (pixels). */
global_f void
UIDrawSetClip(ui_draw_list_t *list, ui_rect_t clip);

/** A rectangle of the atlas (uv, 0..1) stretched over rect, multiplied by color. Skipped if empty or completely
 * outside the clip. */
global_f void
UIDrawQuad(ui_draw_list_t *list, ui_rect_t rect, ui_rect_t uv, ui_color_t color);

/** The same with a piece of a texture: a handle of the asset manager. One that is not loaded is not drawn. Pixels are not
 * smoothed (pixel art). */
global_f void
UIDrawImage(ui_draw_list_t *list, ui_rect_t rect, ui_rect_t uv, ui_color_t color, u32 texture);

/** A plain rectangle (the atlas white block, tinted). */
global_f void
UIDrawRect(ui_draw_list_t *list, ui_rect_t rect, ui_color_t color);

/* A place on the screen, in pixels. */
struct ui_point_t
{
	f32 x;
	f32 y;
};

/** A line through these points, in any direction, thickness pixels wide around them, with soft edges. Two points in a row are not the same one.
 * 3 quads for each stretch, 2 up to a thickness of 1.5; the ones outside the clip are not drawn. */
global_f void
UIDrawLine(ui_draw_list_t *list, ui_point_t *points, u32 point_count, f32 thickness, ui_color_t color);

/** The outline of rect, thickness pixels wide, inside it. */
global_f void
UIDrawFrame(ui_draw_list_t *list, ui_rect_t rect, f32 thickness, ui_color_t color);

/** Pixels from the arena (fails, pushing nothing, if they do not fit), all transparent except the white block. */
global_f b32
UIAtlasInit(ui_atlas_t *atlas, arena_t *arena);

/** Finds room for width x height texels: x, y = its top left corner. False if the atlas is full or already uploaded. */
global_f b32
UIAtlasAllocate(ui_atlas_t *atlas, u32 width, u32 height, u32 *x, u32 *y);

/** Engine thread, while it owns the mailbox: the renderer makes the texture from the pixels (render command). After
 * this the atlas is frozen: the pixels must stay alive and unchanged (the render thread reads them later). */
global_f void
UIAtlasUpload(ui_atlas_t *atlas);
