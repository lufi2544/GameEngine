/* date = December 17th 2026 */

#define DEBUG_DRAW_ARROW_HEAD_LENGTH 5.0f // head length / thickness
#define DEBUG_DRAW_ARROW_HEAD_WIDTH  3.5f // head base width / thickness

global_f void
DebugDrawClear(debug_draw_list_t *list)
{
	list->vertex_count = 0;
	list->b_full = false;
}

global_f b32
DebugDrawTriangle(debug_draw_list_t *list, vec3_t a, vec3_t b, vec3_t c, debug_color_t color, u32 pick_id)
{
	if(list->vertex_count + 3 > DEBUG_DRAW_MAX_VERTICES)
	{
		if(!list->b_full)
		{
			LOG(LogRenderer, Warning, "DebugDraw: more than DEBUG_DRAW_MAX_VERTICES (%u) this frame, the rest is not drawn", DEBUG_DRAW_MAX_VERTICES);
			list->b_full = true;
		}
		return false;
	}

	vec3_t corners[3] = { a, b, c };
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		debug_vertex_t *vertex = &list->vertices[list->vertex_count++];
		vertex->x = corners[idx].x;
		vertex->y = corners[idx].y;
		vertex->z = corners[idx].z;
		vertex->color = color;
		vertex->pick_id = pick_id;
	}
	return true;
}

/** Unit vector perpendicular to both the segment direction and the view direction: the direction the quad of a line
 * along `direction` is widened in, so its full thickness is seen. False if the line points at the camera. */
internal_f b32
DebugDrawSideVector(camera_t *camera, vec3_t direction, vec3_t *out)
{
	vec3_t side = Vec3Cross(direction, CameraViewDirection(camera));
	f32 length_squared = Vec3Dot(side, side);
	if(length_squared < 1e-12f)
	{
		return false;
	}

	*out = Vec3Normalize(side);
	return true;
}

/** Quad a0 a1 b1 b0 as two triangles. */
internal_f void
DebugDrawQuad(debug_draw_list_t *list, vec3_t a0, vec3_t a1, vec3_t b1, vec3_t b0, debug_color_t color, u32 pick_id)
{
	DebugDrawTriangle(list, a0, a1, b1, color, pick_id);
	DebugDrawTriangle(list, a0, b1, b0, color, pick_id);
}

global_f void
DebugDrawLine(debug_draw_list_t *list, camera_t *camera, vec3_t a, vec3_t b, f32 thickness, debug_color_t color, u32 pick_id)
{
	vec3_t side;
	if(!DebugDrawSideVector(camera, Vec3Sub(b, a), &side))
	{
		return;
	}
	Vec3MultiplyF32(&side, thickness * 0.5f);

	vec3_t a0 = Vec3Sub(a, side);
	vec3_t b0 = Vec3Sub(b, side);
	vec3_t a1;
	vec3_t b1;
	Vec3Add(a, side, &a1);
	Vec3Add(b, side, &b1);

	DebugDrawQuad(list, a0, a1, b1, b0, color, pick_id);
}

global_f void
DebugDrawArrow(debug_draw_list_t *list, camera_t *camera, vec3_t origin, vec3_t direction, f32 length, f32 thickness, debug_color_t color, u32 pick_id)
{
	if(Vec3Dot(direction, direction) < 1e-12f)
	{
		return;
	}
	vec3_t unit = Vec3Normalize(direction);

	vec3_t side;
	if(!DebugDrawSideVector(camera, unit, &side))
	{
		return;
	}

	// The head keeps its size relative to the thickness, but never takes more than half the arrow.
	f32 head_length = thickness * DEBUG_DRAW_ARROW_HEAD_LENGTH;
	if(head_length > length * 0.5f)
	{
		head_length = length * 0.5f;
	}

	vec3_t head_base = unit;
	Vec3MultiplyF32(&head_base, length - head_length);
	Vec3Add(origin, head_base, &head_base);

	vec3_t tip = unit;
	Vec3MultiplyF32(&tip, length);
	Vec3Add(origin, tip, &tip);

	DebugDrawLine(list, camera, origin, head_base, thickness, color, pick_id);

	vec3_t half_base = side;
	Vec3MultiplyF32(&half_base, thickness * DEBUG_DRAW_ARROW_HEAD_WIDTH * 0.5f);
	vec3_t base_left = Vec3Sub(head_base, half_base);
	vec3_t base_right;
	Vec3Add(head_base, half_base, &base_right);
	DebugDrawTriangle(list, base_left, base_right, tip, color, pick_id);
}

global_f void
DebugDrawBox(debug_draw_list_t *list, camera_t *camera, vec3_t min, vec3_t max, f32 thickness, debug_color_t color, u32 pick_id)
{
	// Corner i takes x from max if bit 0 is set, y if bit 1, z if bit 2.
	vec3_t corners[8];
	for(u32 idx = 0;
		idx < 8;
		++idx)
	{
		corners[idx].x = (idx & 1) ? max.x : min.x;
		corners[idx].y = (idx & 2) ? max.y : min.y;
		corners[idx].z = (idx & 4) ? max.z : min.z;
	}

	// An edge joins two corners that differ in exactly one bit.
	for(u32 from = 0;
		from < 8;
		++from)
	{
		for(u32 bit = 1;
			bit < 8;
			bit <<= 1)
		{
			u32 to = from | bit;
			if(to != from)
			{
				DebugDrawLine(list, camera, corners[from], corners[to], thickness, color, pick_id);
			}
		}
	}
}
