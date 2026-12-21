/* date = December 18th 2026 */

/* editor_brush.h. Included from editor.cpp. */

global_f void
EditorBrushInit(editor_brush_t *brush)
{
	*brush = {};
	brush->brush.radius = 0.75f;
	brush->brush.hardness = 0.5f;
	brush->brush.strength = 1.0f;
	brush->effect = AddonEffect_Water;
}

global_f b32
EditorBrushIsOn(editor_t *editor)
{
	return (editor->mode == EditorMode_Brush) && !editor->b_playing && NameIsNone(editor->type_path);
}

/** The selected actor's addon of the brush's effect, 0 = none. out_count: how many addons it has, of any effect. */
internal_f addon_component_t*
EditorBrushComponent(editor_t *editor, u32 *out_count = 0)
{
	addon_component_t *found = 0;
	u32 count = 0;
	if(EditorSelectedActor(editor))
	{
		SCRATCH_ARENA(&g_memory.transient);
		addon_component_t **addons = ACTOR_FIND_COMPONENTS(temp_arena, EditorSelectedActor(editor), Addon, &count);
		for(u32 idx = 0;
			(idx < count) && !found;
			++idx)
		{
			if((u32)addons[idx]->effect == editor->brush.effect)
			{
				found = addons[idx];
			}
		}
	}
	if(out_count)
	{
		*out_count = count;
	}
	return found;
}

/** Where the mouse is on the plane that is painted, in the actor's axes and in the world. False if there is no plane. */
internal_f b32
EditorBrushPoint(editor_t *editor, ray_t mouse_ray, addon_surface_t *surface, addon_point_t *out_point, vec3_t *out_world)
{
	if(!EditorSelectedActor(editor) || !AddonActorSurface(EditorSelectedActor(editor), surface) ||
	   !EditorRayPlane(mouse_ray, { 0.0f, surface->y, 0.0f }, { 0.0f, 1.0f, 0.0f }, out_world))
	{
		return false;
	}
	*out_point = AddonActorPoint(&EditorSelectedActor(editor)->transform, *out_world);
	return true;
}

/////////////////////
//// Undo

/** The shape of the command as it was with this many strokes. */
internal_f void
EditorSetShapeStrokes(editor_t *editor, name_t file, u32 count)
{
	addon_shape_t *shape = AddonShapesShapeOf(SUBSYSTEM(editor->shared_data, AddonShapes), AddonShapesFind(SUBSYSTEM(editor->shared_data, AddonShapes), file));
	if(shape)
	{
		AddonShapeSetStrokeCount(shape, count);
	}
}

callback_f void
EditorCommandAddonStrokeUndo(editor_t *editor, void *payload)
{
	editor_command_addon_stroke_t *stroke = (editor_command_addon_stroke_t*)payload;
	EditorSetShapeStrokes(editor, stroke->shape, stroke->before);
}

callback_f void
EditorCommandAddonStrokeRedo(editor_t *editor, void *payload)
{
	editor_command_addon_stroke_t *stroke = (editor_command_addon_stroke_t*)payload;
	EditorSetShapeStrokes(editor, stroke->shape, stroke->after);
}

/////////////////////
//// Strokes

internal_f void
EditorBrushNotifyFull(editor_t *editor)
{
	LOG(LogEditor, Warning, "The shape is full (ADDON_SHAPE_MAX_POINTS %u, ADDON_SHAPE_MAX_STROKES %u)",
	    ADDON_SHAPE_MAX_POINTS, ADDON_SHAPE_MAX_STROKES);
	EditorNotify(editor, LogVerbosity_Warning, "This shape is full: no more can be painted in it");
}

internal_f void
EditorBrushStrokeBegin(editor_t *editor, addon_shape_t *shape, addon_point_t point)
{
	editor_brush_t *brush = &editor->brush;
	u32 before = shape->stroke_count;
	if(!AddonShapeStrokeBegin(shape, &brush->brush, point))
	{
		EditorBrushNotifyFull(editor);
		return;
	}
	editor->b_mode_busy = true;
	brush->stroke_shape = shape->file;
	brush->stroke_before = before;
}

/** The left button went down, outside of the UI. False: not on the selected actor, it is a click like any other. True: a
 * stroke started, or cannot (a notice says why), or waits for its shape (frame->new_shape_request). */
internal_f b32
EditorBrushPress(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray)
{
	addon_surface_t surface;
	addon_point_t point;
	vec3_t world;
	if(!EditorBrushPoint(editor, mouse_ray, &surface, &point, &world) ||
	   !AddonSurfaceContains(&surface, point, editor->brush.brush.radius))
	{
		return false;
	}

	EditorHistoryFlush(editor); // an edit in progress is not part of the stroke
	u32 addon_count = 0;
	addon_component_t *component = EditorBrushComponent(editor, &addon_count);
	if(component && !NameIsNone(component->shape))
	{
		addon_shape_t *shape = AddonShapesShapeOf(SUBSYSTEM(editor->shared_data, AddonShapes), component->shape_handle);
		if(!shape)
		{
			EditorNotify(editor, LogVerbosity_Error, "%s could not be read: see Log (F1)",
			             EditorFileName(NameText(component->shape)));
			return true;
		}
		EditorBrushStrokeBegin(editor, shape, point);
		return true;
	}

	if(editor->brush.brush.b_erase)
	{
		EditorNotify(editor, LogVerbosity_Log, "Nothing to erase: this actor has no %s",
		             AddonEffectDesc(editor->brush.effect)->name);
		return true;
	}
	if(!component && ((EditorSelectedActor(editor)->components_num >= LEVEL_MAX_COMPONENTS_PER_ACTOR) ||
	                  (addon_count >= ADDONS_PER_ACTOR)))
	{
		EditorNotify(editor, LogVerbosity_Warning, "This actor has no room for another addon");
		return true;
	}
	editor->brush.pending_point = point;
	frame->new_shape_request = EditorNewShape_ForStroke;
	return true;
}

/** One frame of the stroke: the point under the mouse, or the end of it when the button goes up. */
internal_f void
EditorBrushStrokeUpdate(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray)
{
	editor_brush_t *brush = &editor->brush;
	addon_shape_t *shape = AddonShapesShapeOf(SUBSYSTEM(editor->shared_data, AddonShapes), AddonShapesFind(SUBSYSTEM(editor->shared_data, AddonShapes), brush->stroke_shape));
	b32 b_on = shape && IsMouseButtonPressed(MouseButton_Left) && (frame->window_width > 0) && (frame->window_height > 0);
	if(b_on)
	{
		addon_surface_t surface;
		addon_point_t point;
		vec3_t world;
		if(EditorBrushPoint(editor, mouse_ray, &surface, &point, &world))
		{
			// Further out nothing would be seen, and the mask would grow (and lose detail) for it.
			f32 radius = brush->brush.radius;
			point.x = AddonClamp(point.x, surface.x0 - radius, surface.x1 + radius);
			point.z = AddonClamp(point.z, surface.z0 - radius, surface.z1 + radius);
			if(!AddonShapeStrokePoint(shape, point))
			{
				EditorBrushNotifyFull(editor);
				b_on = false;
			}
		}
	}
	if(b_on)
	{
		return;
	}

	editor->b_mode_busy = false;
	if(shape)
	{
		// With the component, if the stroke made it: one Ctrl+Z for both.
		editor_command_addon_stroke_t payload = {};
		payload.shape = brush->stroke_shape;
		payload.before = brush->stroke_before;
		payload.after = shape->stroke_count;
		EditorHistoryGroupBegin(editor);
		EditorHistoryFlush(editor);
		EditorHistoryPush(editor, EditorCommand_AddonStroke, &payload, sizeof(payload));
		EditorHistoryGroupEnd(editor);
	}
}

global_f EDITOR_MODE_UPDATE(EditorUpdateBrush)
{
	if(editor->b_mode_busy)
	{
		EditorBrushStrokeUpdate(editor, frame, mouse_ray);
		return true;
	}

	editor->select.hot_axis = GizmoAxis_None; // there is no gizmo
	if(!frame->b_ui_wants_mouse && IsKeyPressed(InputKey_Ctrl)) // with Ctrl the camera does not zoom
	{
		editor->brush.brush.radius *= 1.0f + EDITOR_BRUSH_WHEEL * g_input.mouse.wheel;
		AddonBrushClamp(&editor->brush.brush);
	}

	b32 b_has_window = (frame->window_width > 0) && (frame->window_height > 0);
	if(IsMouseButtonJustPressed(MouseButton_Left) && b_has_window && !frame->b_ui_wants_mouse)
	{
		if(EditorBrushPress(editor, frame, mouse_ray))
		{
			// The frame is the stroke's: nothing else may touch the actor or the history.
			editor->pending_click_frame = 0;
			return true;
		}
		EditorClickSelect(editor, frame); // not on the actor: like in Select
	}

	if(frame->b_unique_shape_clicked && EditorSelectedActor(editor))
	{
		frame->new_shape_request = EditorNewShape_Unique;
	}
	return false;
}

global_f addon_shape_t*
EditorBrushNewShape(editor_t *editor, u32 request, char *name, u32 capacity)
{
	char *effect = AddonEffectDesc(editor->brush.effect)->name;
	name_t actor_name = EditorSelectedActor(editor) ? EditorSelectedActor(editor)->name : NAME_NONE;
	if(!NameIsNone(actor_name))
	{
		text_format(name, capacity, "%s_%s", NameText(actor_name), effect);
	}
	else
	{
		text_format(name, capacity, "%s", effect);
	}

	addon_component_t *component = EditorBrushComponent(editor);
	if((request != EditorNewShape_Unique) || !component)
	{
		return 0;
	}
	return AddonShapesShapeOf(SUBSYSTEM(editor->shared_data, AddonShapes), component->shape_handle);
}

global_f void
EditorBrushShapeReady(editor_t *editor, u32 request, name_t file)
{
	actor_t *actor = EditorSelectedActor(editor);
	component_type_desc_t *type = ComponentFindType(ComponentType_Addon);
	addon_component_t *component = EditorBrushComponent(editor);
	if(component)
	{
		component->shape = file;
		type->on_changed(editor->shared_data, actor, component);
	}
	else
	{
		addon_component_t made = AddonComponent();
		made.shape = file;
		made.effect = (enum_addon_effect)editor->brush.effect;
		if(!ActorManagerActorAttachComponent(editor->actor_manager, ActorHandleOf(actor), &made, sizeof(made), ComponentType_Addon,
		                                     type->on_attached))
		{
			EditorNotify(editor, LogVerbosity_Error, "The addon could not be added: see Log (F1)");
			return;
		}
		component = EditorBrushComponent(editor);
	}
	editor->b_changed = true;

	if(request == EditorNewShape_Unique)
	{
		EditorNotify(editor, LogVerbosity_Log, "Its own shape: %s", EditorFileName(NameText(file)));
		return;
	}
	addon_shape_t *shape = AddonShapesShapeOf(SUBSYSTEM(editor->shared_data, AddonShapes), component->shape_handle);
	if(shape)
	{
		EditorBrushStrokeBegin(editor, shape, editor->brush.pending_point);
	}
}

/////////////////////
//// What is seen

global_f EDITOR_MODE_DRAW(EditorDrawBrush)
{
	editor_brush_t *brush = &editor->brush;
	if((frame->window_width == 0) || (frame->window_height == 0) || (frame->b_ui_wants_mouse && !editor->b_mode_busy))
	{
		return;
	}
	addon_surface_t surface;
	addon_point_t point;
	vec3_t world;
	if(!EditorBrushPoint(editor, EditorMouseRay(frame), &surface, &point, &world) ||
	   !AddonSurfaceContains(&surface, point, brush->brush.radius))
	{
		return; // a click here does not paint
	}
	debug_color_t color = brush->brush.b_erase ? DebugColor(255, 255, 255, 255) : AddonEffectDesc(brush->effect)->color;
	f32 thickness = CameraWorldUnitsPerPixel(frame->camera, frame->window_height) * EDITOR_BRUSH_RING_PIXELS;
	vec3_t x = { 1.0f, 0.0f, 0.0f };
	vec3_t z = { 0.0f, 0.0f, 1.0f };
	EditorDrawRing(frame, world, x, z, brush->brush.radius, thickness, color, ENTITY_ID_NONE);
	if((brush->brush.hardness > 0.0f) && (brush->brush.hardness < 1.0f))
	{
		// Up to here it paints whole; from here it fades.
		EditorDrawRing(frame, world, x, z, brush->brush.radius * brush->brush.hardness, thickness * 0.5f, color, ENTITY_ID_NONE);
	}
}

/** How many addons of the level have this shape: painting on one is seen on all of them. */
internal_f u32
EditorCountShapeUsers(editor_frame_t *frame, name_t shape)
{
	u32 users = 0;
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &alive_count);
	for(u32 actor_idx = 0;
		actor_idx < alive_count;
		++actor_idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[actor_idx]);
		SCRATCH_ARENA(&g_memory.transient);
		u32 addon_count = 0;
		addon_component_t **addons = ACTOR_FIND_COMPONENTS(temp_arena, actor, Addon, &addon_count);
		for(u32 addon_idx = 0;
			addon_idx < addon_count;
			++addon_idx)
		{
			addon_component_t *addon = addons[addon_idx];
			if(NameEquals(addon->shape, shape))
			{
				++users;
			}
		}
	}
	return users;
}

global_f void
EditorBuildBrushUI(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, font_t *mono_font)
{
	if(!EditorBrushIsOn(editor))
	{
		return;
	}

	editor_brush_t *brush = &editor->brush;
	UIColumnBegin(ui, "###brush");
	char *effect = AddonEffectDesc(brush->effect)->name;
	if(UIDropdownBegin(ui, "Effect###brush_effect", effect, cstr_size(effect)))
	{
		for(u32 idx = 0;
			idx < AddonEffect_Num;
			++idx)
		{
			if(UIDropdownItem(ui, AddonEffectDesc(idx)->name, idx == brush->effect))
			{
				brush->effect = idx;
			}
		}
		UIDropdownEnd(ui);
	}
	UIPushFont(ui, mono_font);
	UIDragNumber(ui, "radius (Ctrl+wheel)###brush_radius", &brush->brush.radius, 0.01f, 0.25f);
	UIDragNumber(ui, "hardness###brush_hardness", &brush->brush.hardness, 0.005f, 0.1f);
	UIDragNumber(ui, "strength###brush_strength", &brush->brush.strength, 0.005f, 0.1f);
	UIPopFont(ui);
	AddonBrushClamp(&brush->brush);
	b32 b_erase = brush->brush.b_erase;
	UICheckbox(ui, "Erase###brush_erase", &b_erase);
	brush->brush.b_erase = (b_erase != 0);

	addon_surface_t surface;
	addon_component_t *component = EditorBrushComponent(editor);
	if(!EditorSelectedActor(editor))
	{
		UILabel(ui, "Select the actor to paint on.");
	}
	else if(!AddonActorSurface(EditorSelectedActor(editor), &surface))
	{
		UILabel(ui, "This actor has no mesh to paint on.");
	}
	else if(component && !NameIsNone(component->shape))
	{
		char shape_text[PLATFORM_MAX_PATH];
		u32 users = EditorCountShapeUsers(frame, component->shape);
		char *file = EditorFileName(NameText(component->shape));
		if(users > 1)
		{
			text_format(shape_text, sizeof(shape_text), "%s (used by %u)", file, users);
		}
		else
		{
			text_format(shape_text, sizeof(shape_text), "%s", file);
		}
		EditorDrawReadOnlyRow(ui, "Shape", shape_text);
		ui_signal_t unique = UIButton(ui, "Make unique###brush_unique");
		if(users < 2)
		{
			unique.box->text_color = ui->theme.text_weak; // it is already
		}
		frame->b_unique_shape_clicked = unique.b_clicked && (users > 1) && (component->shape_handle != 0);
	}
	else
	{
		EditorDrawReadOnlyRow(ui, "Shape", "(new with the first stroke)");
	}
	UIColumnEnd(ui);
	UISeparator(ui);
}
