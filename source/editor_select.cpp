/* date = December 19th 2026 */

/* editor_select.h. Included from editor.cpp. */

static const gizmo_axis_desc_t k_gizmo_axes[] =
{
	{ GizmoAxis_None, ENTITY_ID_NONE,         { 0.0f, 0.0f, 0.0f }, 0,                             0                               },
	{ GizmoAxis_X,    EDITOR_PICK_ID_GIZMO_X, { 1.0f, 0.0f, 0.0f }, DEBUG_COLOR(220, 50, 50, 255),  DEBUG_COLOR(255, 170, 160, 255) },
	{ GizmoAxis_Y,    EDITOR_PICK_ID_GIZMO_Y, { 0.0f, 1.0f, 0.0f }, DEBUG_COLOR(60, 200, 60, 255),  DEBUG_COLOR(170, 255, 170, 255) },
	{ GizmoAxis_Z,    EDITOR_PICK_ID_GIZMO_Z, { 0.0f, 0.0f, 1.0f }, DEBUG_COLOR(60, 110, 240, 255), DEBUG_COLOR(170, 200, 255, 255) },
	{ GizmoAxis_All,  ENTITY_ID_NONE,         { 0.0f, 0.0f, 0.0f }, DEBUG_COLOR(200, 200, 200, 255), DEBUG_COLOR(255, 255, 255, 255) },
};
static_assert((ArrayCount(k_gizmo_axes)) == GizmoAxis_Num, "One entry per gizmo axis, in enum order");

static const gizmo_mode_desc_t k_gizmo_modes[] =
{
	{ GizmoMode_Move,   "Move",   EDITOR_PICK_ID_GIZMO_MOVE_BASE,   GizmoAxis_Z   },
	{ GizmoMode_Rotate, "Rotate", EDITOR_PICK_ID_GIZMO_ROTATE_BASE, GizmoAxis_Z   },
	{ GizmoMode_Scale,  "Scale",  EDITOR_PICK_ID_GIZMO_SCALE_BASE,  GizmoAxis_All },
};
static_assert((ArrayCount(k_gizmo_modes)) == GizmoMode_Num, "One entry per gizmo mode, in enum order");

global_f void
EditorSelectInit(editor_select_t *select)
{
	*select = {};
	select->hot_axis = GizmoAxis_None;
	select->drag_axis = GizmoAxis_None;
	select->gizmo_mode = GizmoMode_Move;
	select->drag_start_transform = TransformIdentity();
}

global_f char*
EditorGizmoModeName(u32 mode)
{
	return k_gizmo_modes[mode].name;
}

/** The pick id of a handle of the gizmo in this mode. */
internal_f u32
EditorGizmoPickId(u32 mode, u32 axis)
{
	return k_gizmo_modes[mode].pick_id_base + axis;
}

/** The handle of the gizmo in this mode drawn with this pick id, GizmoAxis_None if it is not one of them. */
internal_f u32
EditorGizmoAxisFromPickId(u32 mode, u32 pick_id)
{
	u32 base = k_gizmo_modes[mode].pick_id_base;
	if((pick_id >= base + GizmoAxis_X) && (pick_id <= base + k_gizmo_modes[mode].last_axis))
	{
		return pick_id - base;
	}
	return GizmoAxis_None;
}

global_f b32
EditorIsGizmoPickId(u32 pick_id)
{
	for(u32 mode = 0;
		mode < GizmoMode_Num;
		++mode)
	{
		if(EditorGizmoAxisFromPickId(mode, pick_id) != GizmoAxis_None)
		{
			return true;
		}
	}
	return false;
}

/** Two directions across a ring around axis (perpendicular to it and to each other). */
internal_f void
EditorRingBasis(u32 axis, vec3_t *u, vec3_t *v)
{
	if(axis == GizmoAxis_X)
	{
		*u = { 0.0f, 1.0f, 0.0f };
		*v = { 0.0f, 0.0f, 1.0f };
	}
	else if(axis == GizmoAxis_Y)
	{
		*u = { 0.0f, 0.0f, 1.0f };
		*v = { 1.0f, 0.0f, 0.0f };
	}
	else
	{
		*u = { 1.0f, 0.0f, 0.0f };
		*v = { 0.0f, 1.0f, 0.0f };
	}
}

/** A press on a lit handle: starts dragging it, if the mouse ray gives an answer for it (an axis that points at the
 * camera, or a ring seen edge on, cannot be dragged). */
internal_f b32
EditorGizmoBeginDrag(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray, s32 mouse_y)
{
	u32 axis = editor->select.hot_axis;
	actor_t *actor = EditorSelectedActor(editor);
	vec3_t origin = actor->transform.position;
	if(editor->select.gizmo_mode == GizmoMode_Rotate)
	{
		vec3_t hit = {};
		if(!EditorRayPlane(mouse_ray, origin, k_gizmo_axes[axis].direction, &hit))
		{
			return false;
		}
		editor->select.drag_last_vector = Vec3Sub(hit, origin);
		editor->select.drag_angle = 0.0f;
	}
	else if(axis == GizmoAxis_All)
	{
		editor->select.drag_start_mouse_y = mouse_y;
	}
	else
	{
		f32 parameter = 0.0f;
		if(!EditorAxisParameterUnderRay(mouse_ray, origin, k_gizmo_axes[axis].direction, &parameter))
		{
			return false;
		}
		if((editor->select.gizmo_mode == GizmoMode_Scale) && (parameter < 1e-3f) && (parameter > -1e-3f))
		{
			return false; // on the centre: no distance to scale by
		}
		editor->select.drag_start_parameter = parameter;
	}

	editor->select.drag_axis = axis;
	editor->select.drag_start_transform = actor->transform;
	return true;
}

/** Dragging: the actor follows the mouse from where the drag started. Move: the point of the axis under the mouse.
 * Rotate: the angle the mouse turned around the ring's axis (in its plane). Scale: how much farther along the axis
 * the mouse is (the middle cube: how far up the screen). */
internal_f void
EditorUpdateDrag(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray, s32 mouse_y)
{
	actor_t *actor = EditorSelectedActor(editor);
	if(!IsMouseButtonPressed(MouseButton_Left))
	{
		LOG(LogEditor, Log, "%s of actor %u done", k_gizmo_modes[editor->select.gizmo_mode].name, actor->id);
		editor->select.drag_axis = GizmoAxis_None;
		return;
	}

	u32 axis_index = editor->select.drag_axis;
	vec3_t axis = k_gizmo_axes[axis_index].direction;
	transform_t start = editor->select.drag_start_transform;
	transform_t transform = actor->transform;
	b32 b_snap = IsKeyPressed(InputKey_Ctrl);

	if(editor->select.gizmo_mode == GizmoMode_Move)
	{
		f32 parameter = 0.0f;
		if(!EditorAxisParameterUnderRay(mouse_ray, start.position, axis, &parameter))
		{
			return;
		}
		vec3_t offset = axis;
		Vec3MultiplyF32(&offset, parameter - editor->select.drag_start_parameter);
		Vec3Add(start.position, offset, &transform.position);
		if(b_snap)
		{
			f32 *component = EditorVec3Component(&transform.position, axis_index);
			*component = EditorSnapTo(*component, EDITOR_SNAP);
		}
	}
	else if(editor->select.gizmo_mode == GizmoMode_Rotate)
	{
		vec3_t hit = {};
		if(!EditorRayPlane(mouse_ray, start.position, axis, &hit))
		{
			return;
		}
		// Frame by frame, so turning more than half a turn keeps adding up. The sign: with these rotation matrices a
		// positive angle turns a vector v0 to v1 with cross(v0, v1) along +axis.
		vec3_t vector = Vec3Sub(hit, start.position);
		vec3_t last = editor->select.drag_last_vector;
		f32 turned = F32Atan2(Vec3Dot(Vec3Cross(last, vector), axis), Vec3Dot(last, vector));
		editor->select.drag_angle += turned;
		editor->select.drag_last_vector = vector;

		f32 *component = EditorVec3Component(&transform.rotation, axis_index);
		*component = *EditorVec3Component(&start.rotation, axis_index) + editor->select.drag_angle;
		if(b_snap)
		{
			f32 step = EDITOR_ROTATION_SNAP / EDITOR_DEGREES_PER_RADIAN;
			*component = EditorSnapTo(*component, step);
		}
	}
	else
	{
		f32 factor = 1.0f;
		if(axis_index == GizmoAxis_All)
		{
			factor = 1.0f + (f32)(editor->select.drag_start_mouse_y - mouse_y) * EDITOR_GIZMO_SCALE_PER_PIXEL;
		}
		else
		{
			f32 parameter = 0.0f;
			if(!EditorAxisParameterUnderRay(mouse_ray, start.position, axis, &parameter))
			{
				return;
			}
			factor = parameter / editor->select.drag_start_parameter;
		}

		for(u32 idx = GizmoAxis_X;
			idx <= GizmoAxis_Z;
			++idx)
		{
			if((axis_index != GizmoAxis_All) && (idx != axis_index))
			{
				continue;
			}
			f32 *component = EditorVec3Component(&transform.scale, idx);
			*component = *EditorVec3Component(&start.scale, idx) * factor;
			if(b_snap)
			{
				*component = EditorSnapTo(*component, EDITOR_SCALE_SNAP);
			}
			if(*component < EDITOR_SCALE_MIN)
			{
				*component = EDITOR_SCALE_MIN;
			}
		}
	}

	if(!bytes_compare(&transform, &actor->transform, sizeof(transform_t)))
	{
		ActorManagerActorSetTransform(frame->actor_manager, editor->selected, &transform);
		editor->b_changed = true;
	}
}

/** A solid cube (two triangles per face) of side `size` around centre: the scale handles. */
internal_f void
EditorDrawSolidCube(debug_draw_list_t *list, vec3_t centre, f32 size, debug_color_t color, u32 pick_id)
{
	f32 h = size * 0.5f;
	vec3_t c[8];
	for(u32 idx = 0;
		idx < 8;
		++idx)
	{
		c[idx].x = centre.x + ((idx & 1) ? h : -h);
		c[idx].y = centre.y + ((idx & 2) ? h : -h);
		c[idx].z = centre.z + ((idx & 4) ? h : -h);
	}
	u32 faces[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };
	for(u32 face = 0;
		face < 6;
		++face)
	{
		DebugDrawTriangle(list, c[faces[face][0]], c[faces[face][1]], c[faces[face][2]], color, pick_id);
		DebugDrawTriangle(list, c[faces[face][0]], c[faces[face][2]], c[faces[face][3]], color, pick_id);
	}
}

internal_f void
EditorDrawGizmo(editor_t *editor, editor_frame_t *frame)
{
	f32 length = frame->camera->view_height * EDITOR_GIZMO_LENGTH;
	f32 pixel = CameraWorldUnitsPerPixel(frame->camera, frame->window_height);
	f32 thickness = pixel * EDITOR_GIZMO_THICKNESS_PIXELS;
	vec3_t origin = EditorSelectedActor(editor)->transform.position;
	u32 mode = editor->select.gizmo_mode;

	for(u32 idx = GizmoAxis_X;
		idx <= k_gizmo_modes[mode].last_axis;
		++idx)
	{
		gizmo_axis_desc_t *axis = (gizmo_axis_desc_t*)&k_gizmo_axes[idx]; // k_ tables are the only const
		b32 b_hot = (editor->select.drag_axis == axis->axis) ||
			((editor->select.drag_axis == GizmoAxis_None) && (editor->select.hot_axis == axis->axis));
		debug_color_t color = b_hot ? axis->hot_color : axis->color;
		u32 pick_id = EditorGizmoPickId(mode, axis->axis);

		if(mode == GizmoMode_Move)
		{
			DebugDrawArrow(frame->debug_draw, frame->camera, origin, axis->direction, length, thickness, color, pick_id);
		}
		else if(mode == GizmoMode_Rotate)
		{
			vec3_t u = {};
			vec3_t v = {};
			EditorRingBasis(axis->axis, &u, &v);
			EditorDrawRing(frame, origin, u, v, length * EDITOR_GIZMO_RING_RADIUS, thickness, color, pick_id);
		}
		else if(axis->axis == GizmoAxis_All)
		{
			EditorDrawSolidCube(frame->debug_draw, origin, pixel * EDITOR_GIZMO_CUBE_PIXELS * 2.0f, color, pick_id);
		}
		else
		{
			vec3_t tip = axis->direction;
			Vec3MultiplyF32(&tip, length);
			Vec3Add(origin, tip, &tip);
			DebugDrawLine(frame->debug_draw, frame->camera, origin, tip, thickness, color, pick_id);
			EditorDrawSolidCube(frame->debug_draw, tip, pixel * EDITOR_GIZMO_CUBE_PIXELS, color, pick_id);
		}
	}
}

global_f EDITOR_MODE_UPDATE(EditorUpdateSelect)
{
	// Over the UI no pick is asked, so no answer would ever turn the lit arrow off: off now.
	if(frame->b_ui_wants_mouse)
	{
		editor->select.hot_axis = GizmoAxis_None;
	}
	if(frame->b_pick_answer)
	{
		editor->select.hot_axis = frame->b_ui_wants_mouse ? GizmoAxis_None :
			EditorGizmoAxisFromPickId(editor->select.gizmo_mode, frame->picked_id);
	}

	b32 b_has_window = (frame->window_width > 0) && (frame->window_height > 0);
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	if(EditorSelectedActor(editor) && (editor->select.drag_axis != GizmoAxis_None) && b_has_window)
	{
		EditorUpdateDrag(editor, frame, mouse_ray, mouse_y);
	}
	else if(IsMouseButtonJustPressed(MouseButton_Left) && b_has_window && !frame->b_ui_wants_mouse)
	{
		// On a handle of the gizmo (the one lit up): start dragging it. Anywhere else: select on the pick answer.
		b32 b_on_handle = EditorSelectedActor(editor) && (editor->select.hot_axis != GizmoAxis_None) &&
			EditorGizmoBeginDrag(editor, frame, mouse_ray, mouse_y);
		if(b_on_handle)
		{
			editor->pending_click_frame = 0;
		}
		else
		{
			EditorClickSelect(editor, frame);
		}
	}

	// Space: the next gizmo mode (not in the middle of a drag).
	b32 b_keys = !frame->b_ui_wants_keyboard;
	if(b_keys && IsKeyJustPressed(InputKey_Space) && (editor->select.drag_axis == GizmoAxis_None))
	{
		editor->select.gizmo_mode = (editor->select.gizmo_mode + 1) % GizmoMode_Num;
		editor->select.hot_axis = GizmoAxis_None; // the lit handle was of the other mode
	}
	return false;
}

global_f EDITOR_MODE_DRAW(EditorDrawSelect)
{
	if(EditorSelectedActor(editor) && (frame->window_width > 0) && (frame->window_height > 0))
	{
		EditorDrawGizmo(editor, frame);
	}
}
