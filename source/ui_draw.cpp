/* date = December 17th 2026 */

internal_f b32
UIRectEquals(ui_rect_t a, ui_rect_t b)
{
	return (a.x0 == b.x0) && (a.y0 == b.y0) && (a.x1 == b.x1) && (a.y1 == b.y1);
}

internal_f void
UIDrawMarkFull(ui_draw_list_t *list, char *what)
{
	if(!list->b_full)
	{
		list->b_full = true;
		LOG(LogUI, Warning, "UIDraw: out of %s this frame, the rest of the UI is not drawn", what);
	}
}

global_f void
UIDrawClear(ui_draw_list_t *list)
{
	list->vertex_count = 0;
	list->batch_count = 1;
	list->batches[0].clip = UI_RECT_NO_CLIP;
	list->batches[0].texture = 0;
	list->batches[0].first_vertex = 0;
	list->batches[0].vertex_count = 0;
	list->b_full = false;
}

global_f void
UIDrawMoveDown(ui_draw_list_t *list, f32 dy)
{
	for(u32 idx = 0;
		idx < list->vertex_count;
		++idx)
	{
		list->vertices[idx].y += dy;
	}
	for(u32 idx = 0;
		idx < list->batch_count;
		++idx)
	{
		list->batches[idx].clip.y0 += dy;
		list->batches[idx].clip.y1 += dy;
	}
}

/** What is drawn from now on has this clip and this texture. False if there are no batches left. */
internal_f b32
UIDrawSetBatch(ui_draw_list_t *list, ui_rect_t clip, u32 texture)
{
	ui_draw_batch_t *batch = &list->batches[list->batch_count - 1];
	if(UIRectEquals(batch->clip, clip) && (batch->texture == texture))
	{
		return true;
	}

	// Nothing drawn with the current ones yet: just change them, no empty draw call.
	if(batch->vertex_count == 0)
	{
		batch->clip = clip;
		batch->texture = texture;
		return true;
	}

	if(list->batch_count >= UI_DRAW_MAX_BATCHES)
	{
		UIDrawMarkFull(list, "batches");
		return false;
	}

	ui_draw_batch_t *next = &list->batches[list->batch_count++];
	next->clip = clip;
	next->texture = texture;
	next->first_vertex = list->vertex_count;
	next->vertex_count = 0;
	return true;
}

global_f void
UIDrawSetClip(ui_draw_list_t *list, ui_rect_t clip)
{
	UIDrawSetBatch(list, clip, list->batches[list->batch_count - 1].texture);
}

global_f void
UIDrawQuad(ui_draw_list_t *list, ui_rect_t rect, ui_rect_t uv, ui_color_t color)
{
	UIDrawImage(list, rect, uv, color, 0);
}

/** Adds a quad: top left, top right, bottom left, bottom right. */
internal_f void
UIDrawPushQuad(ui_draw_list_t *list, ui_vertex_t *corners, ui_rect_t clip, u32 texture)
{
	if((list->vertex_count + 6) > UI_DRAW_MAX_VERTICES)
	{
		UIDrawMarkFull(list, "vertices");
		return;
	}
	if(!UIDrawSetBatch(list, clip, texture))
	{
		return;
	}

	// Two triangles: top left, top right, bottom left / bottom left, top right, bottom right.
	u32 order[6] = { 0, 1, 2, 2, 1, 3 };
	ui_vertex_t *out = &list->vertices[list->vertex_count];
	for(u32 idx = 0;
		idx < 6;
		++idx)
	{
		out[idx] = corners[order[idx]];
	}
	list->vertex_count += 6;
	list->batches[list->batch_count - 1].vertex_count += 6;
}

global_f void
UIDrawImage(ui_draw_list_t *list, ui_rect_t rect, ui_rect_t uv, ui_color_t color, u32 texture)
{
	if(list->b_full)
	{
		return;
	}

	// Nothing to see: empty, or completely outside the clip (the scissor would throw it all away anyway).
	ui_rect_t clip = list->batches[list->batch_count - 1].clip;
	b32 b_empty = (rect.x1 <= rect.x0) || (rect.y1 <= rect.y0);
	b32 b_outside = (rect.x1 <= clip.x0) || (rect.x0 >= clip.x1) || (rect.y1 <= clip.y0) || (rect.y0 >= clip.y1);
	if(b_empty || b_outside)
	{
		return;
	}

	ui_vertex_t corners[4] =
	{
		{ rect.x0, rect.y0, uv.x0, uv.y0, color },
		{ rect.x1, rect.y0, uv.x1, uv.y0, color },
		{ rect.x0, rect.y1, uv.x0, uv.y1, color },
		{ rect.x1, rect.y1, uv.x1, uv.y1, color },
	};
	UIDrawPushQuad(list, corners, clip, texture);
}

global_f void
UIDrawRect(ui_draw_list_t *list, ui_rect_t rect, ui_color_t color)
{
	// The centre of the white block: with point sampling every pixel of the rectangle reads a white texel.
	f32 u = ((f32)UI_ATLAS_WHITE_SIZE * 0.5f) / (f32)UI_ATLAS_WIDTH;
	f32 v = ((f32)UI_ATLAS_WHITE_SIZE * 0.5f) / (f32)UI_ATLAS_HEIGHT;
	ui_rect_t white = { u, v, u, v };
	UIDrawQuad(list, rect, white, color);
}

/** The direction from one point to another, 1 long; across if they are the same. */
internal_f ui_point_t
UIDrawDirection(ui_point_t from, ui_point_t to)
{
	f32 x = to.x - from.x;
	f32 y = to.y - from.y;
	f32 length = F32Sqrt(x * x + y * y);
	return (length > 0.0f) ? ui_point_t{ x / length, y / length } : ui_point_t{ 1.0f, 0.0f };
}

global_f void
UIDrawLine(ui_draw_list_t *list, ui_point_t *points, u32 point_count, f32 thickness, ui_color_t color)
{
	// Across it, from one side to the other: nothing, all of the colour, all of it, nothing. The edge is one pixel, half of it on each side.
	f32 half = thickness * 0.5f;
	f32 inside = (half > 0.75f) ? (half - 0.5f) : 0.0f; // a thin one is only its edges: it looks the same, with a third less to draw
	f32 across[4] = { -(half + 0.5f), -inside, inside, half + 0.5f };
	ui_color_t colors[4] = { color & 0x00FFFFFF, color, color, color & 0x00FFFFFF };
	f32 u = ((f32)UI_ATLAS_WHITE_SIZE * 0.5f) / (f32)UI_ATLAS_WIDTH;
	f32 v = ((f32)UI_ATLAS_WHITE_SIZE * 0.5f) / (f32)UI_ATLAS_HEIGHT;
	ui_rect_t clip = list->batches[list->batch_count - 1].clip;
	f32 out = across[3] * 2.0f; // the farthest a corner goes

	// The side of each point: between the ones of the two stretches that meet there, longer in a sharp corner so that the line stays as wide.
	ui_point_t side = {};
	for(u32 idx = 0;
		(idx < point_count) && !list->b_full;
		++idx)
	{
		ui_point_t before = UIDrawDirection(points[(idx > 0) ? (idx - 1) : 0], points[(idx > 0) ? idx : 1]);
		ui_point_t after = (idx + 1 < point_count) ? UIDrawDirection(points[idx], points[idx + 1]) : before;
		ui_point_t middle = UIDrawDirection({ 0.0f, 0.0f }, { before.x + after.x, before.y + after.y });
		f32 turned = F32Clamp(middle.x * after.x + middle.y * after.y, 0.5f, 1.0f);
		ui_point_t last_side = side;
		side = { -middle.y / turned, middle.x / turned };
		if(idx == 0)
		{
			continue;
		}

		// The stretch that ends here, if it can be seen.
		ui_point_t from = points[idx - 1];
		ui_point_t to = points[idx];
		f32 left = ((from.x < to.x) ? from.x : to.x) - out;
		f32 right = ((from.x > to.x) ? from.x : to.x) + out;
		f32 top = ((from.y < to.y) ? from.y : to.y) - out;
		f32 bottom = ((from.y > to.y) ? from.y : to.y) + out;
		if((right <= clip.x0) || (left >= clip.x1) || (bottom <= clip.y0) || (top >= clip.y1))
		{
			continue;
		}
		for(u32 strip = 0;
			strip < 3;
			++strip)
		{
			if(across[strip] == across[strip + 1])
			{
				continue; // so thin that it is all edge
			}
			ui_vertex_t corners[4] =
			{
				{ from.x + last_side.x * across[strip],     from.y + last_side.y * across[strip],     u, v, colors[strip] },
				{ to.x + side.x * across[strip],            to.y + side.y * across[strip],            u, v, colors[strip] },
				{ from.x + last_side.x * across[strip + 1], from.y + last_side.y * across[strip + 1], u, v, colors[strip + 1] },
				{ to.x + side.x * across[strip + 1],        to.y + side.y * across[strip + 1],        u, v, colors[strip + 1] },
			};
			UIDrawPushQuad(list, corners, clip, 0);
		}
	}
}

global_f void
UIDrawFrame(ui_draw_list_t *list, ui_rect_t rect, f32 thickness, ui_color_t color)
{
	UIDrawRect(list, { rect.x0, rect.y0, rect.x1, rect.y0 + thickness }, color);
	UIDrawRect(list, { rect.x0, rect.y1 - thickness, rect.x1, rect.y1 }, color);
	UIDrawRect(list, { rect.x0, rect.y0 + thickness, rect.x0 + thickness, rect.y1 - thickness }, color);
	UIDrawRect(list, { rect.x1 - thickness, rect.y0 + thickness, rect.x1, rect.y1 - thickness }, color);
}

global_f b32
UIAtlasInit(ui_atlas_t *atlas, arena_t *arena)
{
	*atlas = {};
	u64 size = sizeof(u32) * UI_ATLAS_WIDTH * UI_ATLAS_HEIGHT;
	if((arena->used + size) > arena->size)
	{
		LOG(LogUI, Error, "UIAtlasInit: the atlas (%llu bytes) does not fit in the arena", size);
		return false;
	}
	atlas->pixels = (u32*)push_size(arena, size);

	for(u32 idx = 0;
		idx < (UI_ATLAS_WIDTH * UI_ATLAS_HEIGHT);
		++idx)
	{
		atlas->pixels[idx] = 0; // transparent
	}

	// The white block is the first rectangle of the first row: always at 0, 0.
	u32 x = 0;
	u32 y = 0;
	UIAtlasAllocate(atlas, UI_ATLAS_WHITE_SIZE, UI_ATLAS_WHITE_SIZE, &x, &y);
	for(u32 row = 0;
		row < UI_ATLAS_WHITE_SIZE;
		++row)
	{
		for(u32 column = 0;
			column < UI_ATLAS_WHITE_SIZE;
			++column)
		{
			atlas->pixels[row * UI_ATLAS_WIDTH + column] = UI_COLOR(255, 255, 255, 255);
		}
	}
	return true;
}

global_f b32
UIAtlasAllocate(ui_atlas_t *atlas, u32 width, u32 height, u32 *x, u32 *y)
{
	if(atlas->b_uploaded || !atlas->pixels)
	{
		LOG(LogUI, Error, "UIAtlasAllocate: the atlas is %s", atlas->pixels ? "already uploaded (frozen)" : "not initialised");
		return false;
	}

	// Does not fit in what is left of this row: next row, under the tallest rectangle of this one.
	if((atlas->shelf_x + width) > UI_ATLAS_WIDTH)
	{
		atlas->shelf_x = 0;
		atlas->shelf_y += atlas->shelf_height + UI_ATLAS_GAP;
		atlas->shelf_height = 0;
	}
	if(((atlas->shelf_x + width) > UI_ATLAS_WIDTH) || ((atlas->shelf_y + height) > UI_ATLAS_HEIGHT))
	{
		LOG(LogUI, Warning, "UIAtlasAllocate: the atlas is full (%u x %u texels asked)", width, height);
		return false;
	}

	*x = atlas->shelf_x;
	*y = atlas->shelf_y;
	atlas->shelf_x += width + UI_ATLAS_GAP;
	if(height > atlas->shelf_height)
	{
		atlas->shelf_height = height;
	}
	return true;
}

global_f void
UIAtlasUpload(ui_atlas_t *atlas)
{
	if(!atlas->pixels || atlas->b_uploaded)
	{
		return;
	}
	atlas->b_uploaded = true;
	RendererSetUIAtlas(atlas->pixels);
}
