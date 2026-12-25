/* date = December 17th 2026 */

/* Fonts of the UI. Generic: whoever uses the UI picks its own fonts (the editor: k_editor_fonts in editor.cpp; the
 * game may pick others). A font file (TTF/OTF) is turned into antialiased glyph images by the OS
 * (PlatformRasterizeFont) and they go into a UI atlas (ui_draw.h), with the measures to place them.
 * Printable ASCII only (32 ' ' .. 126 '~'); other characters draw '?'. No kerning.
 * If the file does not load, the font falls back to a built in 8 x 8 pixel font (font8x8, public domain) so there is
 * always text on screen. */

#define FONT_FIRST_CHAR    32  // ' '
#define FONT_GLYPH_COUNT   95  // ' ' .. '~'
#define FONT_FALLBACK_SIZE 8   // pixels of the built in font at scale 1

struct font_glyph_t
{
	ui_rect_t uv;     // where it is in the atlas, 0..1
	f32 offset_x;     // from the pen to the left of the image, pixels
	f32 offset_y;     // from the baseline to the top of the image (negative: above)
	f32 width;        // 0: nothing to draw (space)
	f32 height;
	f32 advance;      // the pen moves this much after it
};

struct font_t
{
	font_glyph_t glyphs[FONT_GLYPH_COUNT];
	f32 ascent;       // from the top of a line to the baseline
	f32 line_height;  // from one line to the next
	b32 b_fallback;   // the file did not load: this is the built in 8 x 8 font
};

/** Loads the font file at path (family_name = the name inside the file, e.g. "Inter"), its em at pixel_size pixels,
 * into the atlas. If the file fails, falls back to the built in font at the closest whole scale (b_fallback).
 * scratch_arena: temporary memory for the OS images (given back). False only if the atlas has no room. */
global_f b32
FontLoad(font_t *font, ui_atlas_t *atlas, arena_t *scratch_arena, char *path, char *family_name, u32 pixel_size);

/** The built in 8 x 8 font at a whole scale (1 = 8 pixels), into the atlas. False if the atlas has no room. */
global_f b32
FontLoadFallback(font_t *font, ui_atlas_t *atlas, u32 scale);

global_f f32
FontLineHeight(font_t *font);

/** Width of length characters of text, pixels. */
global_f f32
FontTextWidth(font_t *font, char *text, u32 length);

/** How many of its characters go in a line this wide, cut between words, with the spaces after the last one (the next line does not begin with
 * them). At least a word: one that does not fit by itself is not cut here. 0 only for no text. */
global_f u32
FontFitWords(font_t *font, char *text, u32 length, f32 width);

/** Adds the text to the list, the top left of its line at x, y (pixels; rounded to whole pixels so the glyph texels
 * land exactly on screen pixels, sharp). One quad per visible character. */
global_f void
FontEmit(ui_draw_list_t *list, font_t *font, f32 x, f32 y, char *text, u32 length, ui_color_t color);

/** The same, every letter `scale` times its size (a whole number: each pixel of a letter is scale x scale pixels, sharp). */
global_f void
FontEmitScaled(ui_draw_list_t *list, font_t *font, f32 x, f32 y, char *text, u32 length, ui_color_t color, f32 scale);
