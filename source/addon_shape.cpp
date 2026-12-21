/* date = December 18th 2026 */

internal_f f32
AddonClamp(f32 value, f32 min, f32 max)
{
	if(!(value > min)) // also what is not a number
	{
		return min;
	}
	return (value < max) ? value : max;
}

global_f void
AddonBrushClamp(addon_brush_t *brush)
{
	brush->radius = AddonClamp(brush->radius, ADDON_BRUSH_RADIUS_MIN, ADDON_BRUSH_RADIUS_MAX);
	brush->hardness = AddonClamp(brush->hardness, 0.0f, 1.0f);
	brush->strength = AddonClamp(brush->strength, 0.0f, 1.0f);
}

/////////////////////////////
/// THE MASK

/** The square around the actor that holds every stroke. In steps: while painting it grows a few times, not at each point
 * (then everything is drawn again). */
internal_f f32
AddonShapeHalfSize(addon_shape_t *shape)
{
	f32 reach = 0.0f;
	for(u32 stroke_idx = 0;
		stroke_idx < shape->stroke_count;
		++stroke_idx)
	{
		addon_stroke_t *stroke = &shape->strokes[stroke_idx];
		for(u32 idx = 0;
			idx < stroke->point_count;
			++idx)
		{
			addon_point_t *point = &shape->points[stroke->first_point + idx];
			f32 x = F32Abs(point->x) + stroke->brush.radius;
			f32 z = F32Abs(point->z) + stroke->brush.radius;
			reach = (x > reach) ? x : reach;
			reach = (z > reach) ? z : reach;
		}
	}

	f32 half_size = 0.5f;
	while(half_size < reach)
	{
		if(half_size * 1.5f >= reach)
		{
			return half_size * 1.5f;
		}
		half_size *= 2.0f;
	}
	return half_size;
}

/** Paints from a to b (the same point: a dot). Never adds up: painting takes a point up to what the brush leaves, erasing
 * down to what it lets stay. So passing twice is passing once, and a stroke can be drawn piece by piece. */
internal_f void
AddonShapeDrawSegment(addon_shape_t *shape, addon_brush_t *brush, addon_point_t a, addon_point_t b)
{
	// In texels: texel i is at i + 0.5.
	f32 scale = (f32)ADDON_MASK_SIZE / (2.0f * shape->half_size);
	f32 ax = (a.x + shape->half_size) * scale;
	f32 az = (a.z + shape->half_size) * scale;
	f32 dx = (b.x - a.x) * scale;
	f32 dz = (b.z - a.z) * scale;
	f32 radius = brush->radius * scale;
	f32 fade = radius * (1.0f - brush->hardness);
	fade = (fade > 1.0f) ? fade : 1.0f; // not even the hardest edge is a staircase
	f32 length_squared = dx * dx + dz * dz;

	f32 last = (f32)(ADDON_MASK_SIZE - 1);
	s32 x0 = (s32)AddonClamp(((dx < 0.0f) ? ax + dx : ax) - radius, 0.0f, last);
	s32 x1 = (s32)AddonClamp(((dx < 0.0f) ? ax : ax + dx) + radius, 0.0f, last);
	s32 z0 = (s32)AddonClamp(((dz < 0.0f) ? az + dz : az) - radius, 0.0f, last);
	s32 z1 = (s32)AddonClamp(((dz < 0.0f) ? az : az + dz) + radius, 0.0f, last);
	for(s32 z = z0;
		z <= z1;
		++z)
	{
		u8 *row = shape->mask + z * ADDON_MASK_SIZE;
		for(s32 x = x0;
			x <= x1;
			++x)
		{
			f32 px = (f32)x + 0.5f - ax;
			f32 pz = (f32)z + 0.5f - az;
			f32 along = (length_squared > 0.0f) ? AddonClamp((px * dx + pz * dz) / length_squared, 0.0f, 1.0f) : 0.0f;
			px -= dx * along;
			pz -= dz * along;
			f32 distance_squared = px * px + pz * pz;
			if(distance_squared >= radius * radius)
			{
				continue;
			}
			f32 inside = AddonClamp((radius - F32Sqrt(distance_squared)) / fade, 0.0f, 1.0f);
			f32 amount = inside * inside * (3.0f - 2.0f * inside) * brush->strength;
			if(brush->b_erase)
			{
				u8 stays = (u8)((1.0f - amount) * 255.0f + 0.5f);
				row[x] = (row[x] < stays) ? row[x] : stays;
			}
			else
			{
				u8 leaves = (u8)(amount * 255.0f + 0.5f);
				row[x] = (row[x] > leaves) ? row[x] : leaves;
			}
		}
	}
	shape->b_upload = true;
}

/** Every stroke again, from nothing. */
internal_f void
AddonShapeDrawAll(addon_shape_t *shape)
{
	TRACE(AddonShapeDrawAll);
	shape->half_size = AddonShapeHalfSize(shape);
	bytes_set(shape->mask, 0, ADDON_MASK_BYTES);
	shape->b_upload = true;
	for(u32 stroke_idx = 0;
		stroke_idx < shape->stroke_count;
		++stroke_idx)
	{
		addon_stroke_t *stroke = &shape->strokes[stroke_idx];
		addon_point_t *points = &shape->points[stroke->first_point];
		AddonShapeDrawSegment(shape, &stroke->brush, points[0], points[0]);
		for(u32 idx = 1;
			idx < stroke->point_count;
			++idx)
		{
			AddonShapeDrawSegment(shape, &stroke->brush, points[idx - 1], points[idx]);
		}
	}
}

/** After a point was added: only its piece is drawn, unless the mask has to grow. */
internal_f void
AddonShapeDrawLastPoint(addon_shape_t *shape)
{
	if(AddonShapeHalfSize(shape) != shape->half_size)
	{
		AddonShapeDrawAll(shape);
		return;
	}
	addon_stroke_t *stroke = &shape->strokes[shape->stroke_count - 1];
	addon_point_t *point = &shape->points[stroke->first_point + stroke->point_count - 1];
	AddonShapeDrawSegment(shape, &stroke->brush, (stroke->point_count > 1) ? point[-1] : *point, *point);
}

global_f f32
AddonShapeSample(addon_shape_t *shape, f32 x, f32 z)
{
	// Between the 4 texels around it, as the GPU does.
	f32 scale = (f32)ADDON_MASK_SIZE / (2.0f * shape->half_size);
	f32 at_x = (x + shape->half_size) * scale - 0.5f;
	f32 at_z = (z + shape->half_size) * scale - 0.5f;
	f32 limit = (f32)(ADDON_MASK_SIZE - 1);
	if(!(at_x >= 0.0f) || !(at_z >= 0.0f) || !(at_x < limit) || !(at_z < limit))
	{
		return 0.0f;
	}
	u32 ix = (u32)at_x;
	u32 iz = (u32)at_z;
	f32 fx = at_x - (f32)ix;
	f32 fz = at_z - (f32)iz;
	u8 *row = shape->mask + iz * ADDON_MASK_SIZE + ix;
	u8 *next = row + ADDON_MASK_SIZE;
	f32 top = (f32)row[0] * (1.0f - fx) + (f32)row[1] * fx;
	f32 bottom = (f32)next[0] * (1.0f - fx) + (f32)next[1] * fx;
	return (top * (1.0f - fz) + bottom * fz) / 255.0f;
}

/////////////////////////////
/// STROKES

internal_f u32
AddonShapePointCount(addon_shape_t *shape)
{
	if(shape->stroke_count == 0)
	{
		return 0;
	}
	addon_stroke_t *last = &shape->strokes[shape->stroke_count - 1];
	return last->first_point + last->point_count;
}

internal_f addon_point_t
AddonPointRound(addon_point_t point)
{
	addon_point_t result;
	result.x = F32Floor(point.x * ADDON_POINT_STEP + 0.5f) / ADDON_POINT_STEP;
	result.z = F32Floor(point.z * ADDON_POINT_STEP + 0.5f) / ADDON_POINT_STEP;
	return result;
}

/** The last stroke has one more point, as it is. */
internal_f void
AddonShapeAddPoint(addon_shape_t *shape, addon_point_t point)
{
	addon_stroke_t *stroke = &shape->strokes[shape->stroke_count - 1];
	shape->points[stroke->first_point + stroke->point_count] = point;
	++stroke->point_count;
}

global_f b32
AddonShapeStrokeBegin(addon_shape_t *shape, addon_brush_t *brush, addon_point_t point)
{
	u32 first_point = AddonShapePointCount(shape);
	if((shape->stroke_count >= ADDON_SHAPE_MAX_STROKES) || (first_point >= ADDON_SHAPE_MAX_POINTS))
	{
		return false;
	}
	addon_stroke_t *stroke = &shape->strokes[shape->stroke_count++];
	stroke->brush = *brush;
	AddonBrushClamp(&stroke->brush);
	stroke->first_point = first_point;
	stroke->point_count = 0;
	AddonShapeAddPoint(shape, AddonPointRound(point));
	shape->b_changed = true;
	shape->b_edited = true;
	AddonShapeDrawLastPoint(shape);
	return true;
}

global_f b32
AddonShapeStrokePoint(addon_shape_t *shape, addon_point_t point)
{
	if(shape->stroke_count == 0)
	{
		return false;
	}
	addon_stroke_t *stroke = &shape->strokes[shape->stroke_count - 1];
	addon_point_t *last = &shape->points[stroke->first_point + stroke->point_count - 1];
	f32 dx = point.x - last->x;
	f32 dz = point.z - last->z;
	f32 step = stroke->brush.radius * 0.25f;
	if(dx * dx + dz * dz < step * step)
	{
		return true;
	}
	if(AddonShapePointCount(shape) >= ADDON_SHAPE_MAX_POINTS)
	{
		return false;
	}
	AddonShapeAddPoint(shape, AddonPointRound(point));
	shape->b_changed = true;
	shape->b_edited = true;
	AddonShapeDrawLastPoint(shape);
	return true;
}

global_f void
AddonShapeSetStrokeCount(addon_shape_t *shape, u32 count)
{
	count = (count < ADDON_SHAPE_MAX_STROKES) ? count : ADDON_SHAPE_MAX_STROKES;
	if(count == shape->stroke_count)
	{
		return;
	}
	shape->stroke_count = count;
	shape->b_changed = true;
	shape->b_edited = true;
	AddonShapeDrawAll(shape);
}

/////////////////////////////
/// ITS FILE

internal_f void
AddonShapeWarnUnknownKey(serializer_reader_t *reader, serializer_token_t key)
{
	LOG(LogAddon, Warning, "Line %u: unknown '%.*s' in an addon shape, skipped", key.line, (int)key.length, key.text);
	++reader->warning_count;
	SerializerSkipValue(reader);
}

/** stroke { brush { ... } point { x 0 z 0 } point ... } */
internal_f b32
AddonShapeReadStroke(serializer_reader_t *reader, addon_shape_t *shape, u32 stroke_idx, u32 *point_count)
{
	addon_stroke_t stroke = {};
	stroke.brush.radius = 0.5f;
	stroke.brush.hardness = 0.5f;
	stroke.brush.strength = 1.0f;
	stroke.first_point = *point_count;

	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "brush"))
		{
			if(!SerializerReadValue(reader, MetaType_addon_brush_t, &stroke.brush))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "point"))
		{
			addon_point_t point = {};
			if(!SerializerReadValue(reader, MetaType_addon_point_t, &point))
			{
				return false;
			}
			if(*point_count >= ADDON_SHAPE_MAX_POINTS)
			{
				SerializerReaderFail(reader, "too many points in this shape (ADDON_SHAPE_MAX_POINTS)", key);
				return false;
			}
			if(shape)
			{
				shape->points[*point_count] = point;
			}
			++*point_count;
			++stroke.point_count;
		}
		else
		{
			AddonShapeWarnUnknownKey(reader, key);
		}
	}
	if(!SerializerReadBlockEnd(reader))
	{
		return false;
	}
	if(stroke.point_count == 0)
	{
		SerializerReaderFail(reader, "a stroke without points", key);
		return false;
	}
	AddonBrushClamp(&stroke.brush);
	if(shape)
	{
		shape->strokes[stroke_idx] = stroke;
	}
	return true;
}

global_f b32
AddonShapeRead(serializer_reader_t *reader, addon_shape_t *shape)
{
	u32 stroke_count = 0;
	u32 point_count = 0;
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(!SerializerTokenEquals(key, "stroke"))
		{
			AddonShapeWarnUnknownKey(reader, key);
			continue;
		}
		if(stroke_count >= ADDON_SHAPE_MAX_STROKES)
		{
			SerializerReaderFail(reader, "too many strokes in this shape (ADDON_SHAPE_MAX_STROKES)", key);
			return false;
		}
		if(!AddonShapeReadStroke(reader, shape, stroke_count, &point_count))
		{
			return false;
		}
		++stroke_count;
	}
	if(shape)
	{
		shape->stroke_count = stroke_count;
	}
	return SerializerReadBlockEnd(reader);
}

global_f void
AddonShapeWriteMembers(serializer_writer_t *writer, addon_shape_t *shape)
{
	for(u32 stroke_idx = 0;
		stroke_idx < shape->stroke_count;
		++stroke_idx)
	{
		addon_stroke_t *stroke = &shape->strokes[stroke_idx];
		SerializerWriteBlockBegin(writer, "stroke", 0);
		SerializerWriteValue(writer, "brush", MetaType_addon_brush_t, &stroke->brush);
		for(u32 idx = 0;
			idx < stroke->point_count;
			++idx)
		{
			SerializerWriteValue(writer, "point", MetaType_addon_point_t, &shape->points[stroke->first_point + idx]);
		}
		SerializerWriteBlockEnd(writer);
	}
}

/////////////////////////////
/// ALL OF THEM

global_f b32
AddonShapesInit(addon_shapes_t *addon_shapes, arena_t *memory, engine_shared_data_t *shared_data)
{
	*addon_shapes = {};
	addon_shapes->scratch = &g_memory.transient;
	addon_shapes->string_table = SUBSYSTEM(shared_data, StringTable);
	u64 needed = (u64)sizeof(addon_shape_t) * (ADDON_SHAPES_MAX + 1) +
		(u64)ADDON_MASK_BYTES * (ADDON_SHAPES_MAX + ADDON_UPLOADS_MAX);
	if(memory->used + needed > memory->size)
	{
		LOG(LogAddon, Error, "No memory for the addons: %llu bytes needed", needed);
		return false;
	}

	addon_shapes->shapes = push_array_zeroed(memory, ADDON_SHAPES_MAX + 1, addon_shape_t);
	for(u32 handle = 1;
		handle <= ADDON_SHAPES_MAX;
		++handle)
	{
		addon_shapes->shapes[handle].mask = push_array(memory, ADDON_MASK_BYTES, u8);
	}
	for(u32 idx = 0;
		idx < ADDON_UPLOADS_MAX;
		++idx)
	{
		addon_shapes->uploads[idx].pixels = push_array(memory, ADDON_MASK_BYTES, u8);
	}
	return true;
}

global_f addon_shape_t*
AddonShapesShapeOf(addon_shapes_t *addon_shapes, u32 handle)
{
	if(!addon_shapes || !addon_shapes->shapes || (handle == 0) || (handle > ADDON_SHAPES_MAX) || NameIsNone(addon_shapes->shapes[handle].file))
	{
		return 0;
	}
	return &addon_shapes->shapes[handle];
}

global_f u32
AddonShapesFind(addon_shapes_t *addon_shapes, name_t file)
{
	for(u32 handle = 1;
		addon_shapes && addon_shapes->shapes && !NameIsNone(file) && (handle <= ADDON_SHAPES_MAX);
		++handle)
	{
		if(NameEquals(addon_shapes->shapes[handle].file, file))
		{
			return handle;
		}
	}
	return 0;
}

global_f u32
AddonShapesGet(addon_shapes_t *addon_shapes, name_t file)
{
	if(!addon_shapes || !addon_shapes->shapes || NameIsNone(file))
	{
		return 0;
	}
	u32 handle = 0;
	for(u32 idx = ADDON_SHAPES_MAX;
		idx > 0;
		--idx)
	{
		if(NameEquals(addon_shapes->shapes[idx].file, file))
		{
			++addon_shapes->shapes[idx].ref_count;
			return idx;
		}
		if(NameIsNone(addon_shapes->shapes[idx].file))
		{
			handle = idx; // the first free one, at the end
		}
	}
	if(handle == 0)
	{
		LOG(LogAddon, Error, "No room for another addon shape (%u at most), %s is not shown", ADDON_SHAPES_MAX, NameText(file));
		return 0;
	}

	addon_shape_t *shape = &addon_shapes->shapes[handle];
	char error[SERIALIZER_ERROR_MAX];
	if(!AddonShapeAssetLoad(addon_shapes->scratch, NameText(file), addon_shapes->string_table, shape, error))
	{
		LOG(LogAddon, Error, "%s could not be read: %s", NameText(file), error);
		return 0;
	}
	shape->file = file;
	shape->b_changed = false;
	shape->b_edited = false;
	shape->ref_count = 1;
	AddonShapeDrawAll(shape);
	return handle;
}

global_f name_t
AddonShapesNew(addon_shapes_t *addon_shapes, char *folder, char *name, addon_shape_t *copy_from, char **reason)
{
	char *unused_reason;
	reason = reason ? reason : &unused_reason;
	char path[PLATFORM_MAX_PATH];
	if(!AssetFileNewPath(path, folder, name, reason))
	{
		return NAME_NONE;
	}
	if(!AddonShapeAssetSave(addon_shapes->scratch, path, copy_from))
	{
		*reason = "the file could not be written";
		LOG(LogAddon, Error, "Could NOT write %s", path);
		return NAME_NONE;
	}
	LOG(LogAddon, Log, "New addon shape %s", path);
	return NameFromText(addon_shapes->string_table, path);
}

global_f b32
AddonShapesSave(addon_shapes_t *addon_shapes)
{
	b32 b_ok = true;
	for(u32 handle = 1;
		addon_shapes->shapes && (handle <= ADDON_SHAPES_MAX);
		++handle)
	{
		addon_shape_t *shape = &addon_shapes->shapes[handle];
		if(NameIsNone(shape->file) || !shape->b_changed)
		{
			continue;
		}
		if(!AddonShapeAssetSave(addon_shapes->scratch, NameText(shape->file), shape))
		{
			LOG(LogAddon, Error, "Could NOT save %s", NameText(shape->file));
			b_ok = false;
			continue;
		}
		shape->b_changed = false;
		LOG(LogAddon, Log, "Saved %s", NameText(shape->file));
	}
	return b_ok;
}

global_f void
AddonShapesForgetChanges(addon_shapes_t *addon_shapes)
{
	for(u32 handle = 1;
		addon_shapes->shapes && (handle <= ADDON_SHAPES_MAX);
		++handle)
	{
		addon_shape_t *shape = &addon_shapes->shapes[handle];
		if(shape->b_changed)
		{
			shape->file = NAME_NONE;
			shape->b_changed = false;
		}
		shape->b_edited = false;
	}
}

global_f u32
AddonShapesUnload(addon_shapes_t *addon_shapes, b32 *used)
{
	u32 unloaded = 0;
	for(u32 handle = 1;
		addon_shapes->shapes && (handle <= ADDON_SHAPES_MAX);
		++handle)
	{
		addon_shape_t *shape = &addon_shapes->shapes[handle];
		if(!NameIsNone(shape->file) && !used[handle] && !shape->b_changed && !shape->b_edited)
		{
			shape->file = NAME_NONE;
			++unloaded;
		}
	}
	return unloaded;
}

global_f void
AddonShapeAssetRelease(engine_shared_data_t *shared_data, u32 handle)
{
	addon_shapes_t *addon_shapes = SUBSYSTEM(shared_data, AddonShapes);
	addon_shape_t *shape = AddonShapesShapeOf(addon_shapes, handle);
	if(!shape)
	{
		return;
	}
	if(shape->ref_count == 0)
	{
		LOG(LogAddon, Warning, "Let go of %s more times than it was taken", NameText(shape->file));
		return;
	}
	--shape->ref_count;
}

global_f u32
AddonShapeAssetUnloadUnused(engine_shared_data_t *shared_data)
{
	addon_shapes_t *addon_shapes = SUBSYSTEM(shared_data, AddonShapes);
	if(!addon_shapes || !addon_shapes->shapes)
	{
		return 0;
	}
	b32 used[ADDON_SHAPES_MAX + 1] = {};
	for(u32 handle = 1;
		handle <= ADDON_SHAPES_MAX;
		++handle)
	{
		used[handle] = (addon_shapes->shapes[handle].ref_count > 0);
	}
	return AddonShapesUnload(addon_shapes, used);
}

global_f void
AddonShapesUpload(addon_shapes_t *addon_shapes)
{
	u32 slot = 0;
	for(u32 handle = 1;
		addon_shapes->shapes && (handle <= ADDON_SHAPES_MAX);
		++handle)
	{
		addon_shape_t *shape = &addon_shapes->shapes[handle];
		if(NameIsNone(shape->file) || !shape->b_upload)
		{
			continue;
		}
		while((slot < ADDON_UPLOADS_MAX) && PlatformAtomicLoad(&addon_shapes->uploads[slot].b_in_flight))
		{
			++slot;
		}
		if(slot == ADDON_UPLOADS_MAX)
		{
			return; // the rest, when the render thread has read some
		}
		// A copy: the render thread reads it while the brush goes on painting in the mask.
		addon_upload_t *upload = &addon_shapes->uploads[slot++];
		bytes_copy(upload->pixels, shape->mask, ADDON_MASK_BYTES);
		PlatformAtomicExchange(&upload->b_in_flight, 1);
		if(!RendererSetAddonMask(handle, upload->pixels, shape->half_size, &upload->b_in_flight))
		{
			PlatformAtomicExchange(&upload->b_in_flight, 0);
			return; // in the next frame
		}
		shape->b_upload = false;
	}
}
