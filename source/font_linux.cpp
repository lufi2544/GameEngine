/* date = December 19th 2026 */

/////////////////////
//// FONTS (the system's FreeType)

/* The only library that is neither the system nor the graphics API (approved exception): Linux has no font call of its own, and
 * every desktop has this one. Set up to give what GDI gives on Windows: same line height, and the hints of the font (its
 * instructions to fit the pixels) and not FreeType's own. Its edges are not identical to GDI's. */

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_TRUETYPE_TABLES_H

// FreeType asks for its memory through three functions: here they give pieces of an arena, thrown away whole at the end.
struct platform_font_memory_t
{
	arena_t arena;
	u8 *last; // the last piece given: the only one that can grow in place or be given back
};

#define PLATFORM_FONT_ALIGNMENT 16 // what malloc guarantees, and FreeType counts on

/** push_size asserts when the arena is full: fonts check first and fail softly. */
internal_f void*
PlatformFontPush(arena_t *arena, u64 size)
{
	u64 start = (arena->used + PLATFORM_FONT_ALIGNMENT - 1) & ~(u64)(PLATFORM_FONT_ALIGNMENT - 1);
	if((start + size) > arena->size)
	{
		return 0;
	}
	arena->used = start;
	return push_size(arena, size);
}

internal_f void*
PlatformFontAlloc(FT_Memory memory, long size)
{
	platform_font_memory_t *font_memory = (platform_font_memory_t*)memory->user;
	u8 *result = (u8*)PlatformFontPush(&font_memory->arena, (u64)size);
	if(result)
	{
		font_memory->last = result;
	}
	return result;
}

internal_f void
PlatformFontFree(FT_Memory memory, void *block)
{
	platform_font_memory_t *font_memory = (platform_font_memory_t*)memory->user;
	if(block && (block == font_memory->last))
	{
		font_memory->arena.used = (u64)(font_memory->last - font_memory->arena.data);
		font_memory->last = 0;
	}
}

internal_f void*
PlatformFontRealloc(FT_Memory memory, long old_size, long new_size, void *block)
{
	platform_font_memory_t *font_memory = (platform_font_memory_t*)memory->user;
	if(block && (block == font_memory->last))
	{
		u64 start = (u64)(font_memory->last - font_memory->arena.data);
		if((start + (u64)new_size) > font_memory->arena.size)
		{
			return 0;
		}
		font_memory->arena.used = start + (u64)new_size;
		return block;
	}

	void *result = PlatformFontAlloc(memory, new_size);
	if(result && block)
	{
		bytes_copy(result, block, (u32)((old_size < new_size) ? old_size : new_size));
	}
	return result;
}

/** Font units to whole pixels, to the nearest one. */
internal_f s32
PlatformFontPixels(FT_Face face, s32 units, u32 pixel_size)
{
	s64 twice = 2 * (s64)units * (s64)pixel_size + (s64)face->units_per_EM;
	return (s32)(twice / (2 * (s64)face->units_per_EM));
}

/** The measures of a line, from the same numbers of the font GDI uses: FreeType's line is one pixel off at some sizes. */
internal_f void
PlatformFontMeasureLine(FT_Face face, u32 pixel_size, platform_font_t *out)
{
	TT_OS2 *os2 = (TT_OS2*)FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
	TT_HoriHeader *header = (TT_HoriHeader*)FT_Get_Sfnt_Table(face, FT_SFNT_HHEA);
	if(!os2 || !header || ((os2->usWinAscent + os2->usWinDescent) == 0))
	{
		out->ascent = (f32)(face->size->metrics.ascender >> 6); // 26.6 fixed point
		out->line_height = (f32)(face->size->metrics.height >> 6);
		return;
	}

	s32 ascent = os2->usWinAscent;
	s32 descent = os2->usWinDescent;
	s32 gap = header->Line_Gap - ((ascent + descent) - (header->Ascender - header->Descender));
	if(gap < 0)
	{
		gap = 0;
	}
	s32 ascent_pixels = PlatformFontPixels(face, ascent, pixel_size);
	out->ascent = (f32)ascent_pixels;
	out->line_height = (f32)(ascent_pixels + PlatformFontPixels(face, descent, pixel_size) + PlatformFontPixels(face, gap, pixel_size));
}

/** The glyphs of an open font with its size set, into out. */
internal_f b32
PlatformFontRasterizeGlyphs(arena_t *arena, FT_Face face, u32 first_char, u32 char_count, platform_font_t *out)
{
	out->glyphs = (platform_glyph_t*)PlatformFontPush(arena, sizeof(platform_glyph_t) * char_count);
	if(!out->glyphs)
	{
		return false;
	}
	out->glyph_count = char_count;

	for(u32 idx = 0;
		idx < char_count;
		++idx)
	{
		platform_glyph_t *glyph = &out->glyphs[idx];
		*glyph = {};

		// RENDER: the image too, with 256 levels of grey.
		if(FT_Load_Char(face, first_char + idx, FT_LOAD_RENDER | FT_LOAD_NO_AUTOHINT | FT_LOAD_NO_BITMAP) != 0)
		{
			return false;
		}
		FT_GlyphSlot slot = face->glyph;
		FT_Bitmap *bitmap = &slot->bitmap;
		glyph->advance = (f32)((slot->advance.x + 32) >> 6); // 26.6 fixed point, to whole pixels like GDI
		if((bitmap->width == 0) || (bitmap->rows == 0))
		{
			continue; // nothing to draw (space)
		}
		if((bitmap->pixel_mode != FT_PIXEL_MODE_GRAY) || (bitmap->pitch < 0))
		{
			return false;
		}

		glyph->width = bitmap->width;
		glyph->height = bitmap->rows;
		glyph->offset_x = slot->bitmap_left;
		glyph->offset_y = -slot->bitmap_top; // FreeType: up from the baseline; ours: down
		glyph->coverage = (u8*)PlatformFontPush(arena, (u64)glyph->width * glyph->height);
		if(!glyph->coverage)
		{
			return false;
		}
		for(u32 y = 0;
			y < glyph->height;
			++y)
		{
			bytes_copy(glyph->coverage + y * glyph->width, bitmap->buffer + y * (u32)bitmap->pitch, glyph->width);
		}
	}
	return true;
}

/** Opens the font inside FreeType and draws it. Whatever happens, what it leaves open goes away with its arena. */
internal_f b32
PlatformFontOpenAndRasterize(arena_t *arena, FT_Library library, buffer_t *file, char *path, char *family_name, u32 pixel_size,
                             u32 first_char, u32 char_count, platform_font_t *out)
{
	FT_Face face = 0;
	if(FT_New_Memory_Face(library, (FT_Byte*)file->data, (FT_Long)file->size, 0, &face) != 0)
	{
		LOG(LogPlatform, Error, "PlatformRasterizeFont: could not load %s", path);
		return false;
	}
	if(!face->family_name || !cstr_compare(face->family_name, family_name))
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: %s is not the family \"%s\" (it is \"%s\")", path, family_name,
		    face->family_name ? face->family_name : "");
		return false;
	}
	if((FT_Set_Pixel_Sizes(face, 0, pixel_size) != 0) ||
	   !PlatformFontRasterizeGlyphs(arena, face, first_char, char_count, out))
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: could not draw the glyphs of %s (or the arena is full)", path);
		return false;
	}
	PlatformFontMeasureLine(face, pixel_size, out);
	return true;
}

global_f b32
PlatformRasterizeFont(arena_t *arena, char *path, char *family_name, u32 pixel_size, u32 first_char, u32 char_count,
                      platform_font_t *out)
{
	*out = {};

	// What is free in the arena, in two halves: the first for the result, the second for the file and FreeType, forgotten at
	// the end. This way only the result stays.
	u64 half = (arena->size - arena->used) / 2;
	arena_t result_arena = {};
	result_arena.data = arena->data;
	result_arena.used = arena->used;
	result_arena.size = arena->used + half;

	platform_font_memory_t font_memory = {};
	ptr_t work_start = ((ptr_t)arena->data + result_arena.size + PLATFORM_FONT_ALIGNMENT - 1) & ~(ptr_t)(PLATFORM_FONT_ALIGNMENT - 1);
	ptr_t work_end = (ptr_t)arena->data + arena->size;
	font_memory.arena.data = (u8*)work_start;
	font_memory.arena.size = (work_end > work_start) ? (work_end - work_start) : 0;

	buffer_t file = {};
	if(!PlatformReadFile(&font_memory.arena, path, &file))
	{
		LOG(LogPlatform, Error, "PlatformRasterizeFont: could not load %s", path);
		return false;
	}

	FT_MemoryRec_ memory = {};
	memory.user = &font_memory;
	memory.alloc = PlatformFontAlloc;
	memory.free = PlatformFontFree;
	memory.realloc = PlatformFontRealloc;

	FT_Library library = 0;
	if(FT_New_Library(&memory, &library) != 0)
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: not enough memory to open %s", path);
		return false;
	}
	FT_Add_Default_Modules(library);

	// 35: the hints as they are. The default (40) ignores the horizontal ones, for ClearType screens.
	FT_UInt hinting = 35;
	FT_Property_Set(library, "truetype", "interpreter-version", &hinting);

	// No FT_Done_*: all its memory is in font_memory and the file is already closed.
	if(!PlatformFontOpenAndRasterize(&result_arena, library, &file, path, family_name, pixel_size, first_char, char_count, out))
	{
		*out = {};
		return false;
	}
	arena->used = result_arena.used;
	return true;
}
