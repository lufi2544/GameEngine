/* date = December 18th 2026 */

/* editor_brush.h. Included from editor.cpp. */

static const editor_mode_desc_t k_editor_modes[] =
{
	{ EditorMode_Select, "Select###mode_select"   },
	{ EditorMode_Brush,  "Brush (B)###mode_brush" },
};
static_assert((ArrayCount(k_editor_modes)) == EditorMode_Num, "One entry per editor mode, in enum order");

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
	return (editor->mode == EditorMode_Brush) && !editor->b_playing && !editor->type_path;
}

/** The selected actor's addon of the brush's effect, 0 = none. out_count: how many addons it has, of any effect. */
internal_f addon_component_t*
EditorBrushComponent(editor_t *editor, u32 *out_count = 0)
{
	addon_component_t *found = 0;
	u32 count = 0;
	for(u32 idx = 0;
		editor->selected && (idx < editor->selected->components_num);
		++idx)
	{
		if(editor->selected->components[idx].type != ComponentType_Addon)
		{
			continue;
		}
		++count;
		addon_component_t *addon = (addon_component_t*)editor->selected->components[idx].component;
		if(!found && ((u32)addon->effect == editor->brush.effect))
		{
			found = addon;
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
	if(!editor->selected || !AddonActorSurface(editor->selected, surface) ||
	   !EditorRayPlane(mouse_ray, { 0.0f, surface->y, 0.0f }, { 0.0f, 1.0f, 0.0f }, out_world))
	{
		return false;
	}
	*out_point = AddonActorPoint(&editor->selected->transform, *out_world);
	return true;
}

internal_f ray_t
EditorMouseRay(editor_frame_t *frame)
{
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	return CameraScreenRay(frame->camera, mouse_x, mouse_y, frame->window_width, frame->window_height);
}

/////////////////////
//// Undo

/** The shape of the command as it was with this many strokes. */
internal_f void
EditorSetShapeStrokes(string_t *file, u32 count)
{
	addon_shape_t *shape = AddonShapeOf(g_addon_shapes, AddonShapesGet(g_addon_shapes, file));
	if(shape)
	{
		AddonShapeSetStrokeCount(shape, count);
	}
}

callback_f void
EditorCommandAddonStrokeUndo(editor_t *editor, void *payload)
{
	editor_command_addon_stroke_t *stroke = (editor_command_addon_stroke_t*)payload;
	EditorSetShapeStrokes(stroke->shape, stroke->before);
}

callback_f void
EditorCommandAddonStrokeRedo(editor_t *editor, void *payload)
{
	editor_command_addon_stroke_t *stroke = (editor_command_addon_stroke_t*)payload;
	EditorSetShapeStrokes(stroke->shape, stroke->after);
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
	brush->b_painting = true;
	brush->stroke_shape = shape->file;
	brush->stroke_before = before;
}

global_f b32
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
	if(component && component->shape)
	{
		addon_shape_t *shape = AddonShapeOf(g_addon_shapes, component->shape_handle);
		if(!shape)
		{
			EditorNotify(editor, LogVerbosity_Error, "%s could not be read: see Log (F1)",
			             EditorFileName(component->shape->to_cstr()));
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
	if(!component && ((editor->selected->components_num >= LEVEL_MAX_COMPONENTS_PER_ACTOR) ||
	                  (addon_count >= ADDONS_PER_ACTOR)))
	{
		EditorNotify(editor, LogVerbosity_Warning, "This actor has no room for another addon");
		return true;
	}
	editor->brush.pending_point = point;
	frame->new_shape_request = EditorNewShape_ForStroke;
	return true;
}

global_f b32
EditorUpdateBrush(editor_t *editor, editor_frame_t *frame)
{
	editor_brush_t *brush = &editor->brush;
	if(!brush->b_painting)
	{
		return false;
	}

	addon_shape_t *shape = AddonShapeOf(g_addon_shapes, AddonShapesGet(g_addon_shapes, brush->stroke_shape));
	b32 b_on = shape && IsMouseButtonPressed(MouseButton_Left) && (frame->window_width > 0) && (frame->window_height > 0);
	if(b_on)
	{
		addon_surface_t surface;
		addon_point_t point;
		vec3_t world;
		if(EditorBrushPoint(editor, EditorMouseRay(frame), &surface, &point, &world))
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
		return true;
	}

	brush->b_painting = false;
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
	return true;
}

global_f addon_shape_t*
EditorBrushNewShape(editor_t *editor, u32 request, char *name, u32 capacity)
{
	char *effect = AddonEffectDesc(editor->brush.effect)->name;
	string_t *actor_name = editor->selected ? editor->selected->name : 0;
	if(actor_name)
	{
		text_format(name, capacity, "%s_%s", actor_name->to_cstr(), effect);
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
	return AddonShapeOf(g_addon_shapes, component->shape_handle);
}

global_f void
EditorBrushShapeReady(editor_t *editor, u32 request, string_t *file)
{
	actor_t *actor = editor->selected;
	component_type_desc_t *type = ComponentFindType(ComponentType_Addon);
	addon_component_t *component = EditorBrushComponent(editor);
	if(component)
	{
		component->shape = file;
		type->on_changed(actor, component);
	}
	else
	{
		addon_component_t made = AddonComponent();
		made.shape = file;
		made.effect = (enum_addon_effect)editor->brush.effect;
		if(!ActorAttachComponent(actor, &made, sizeof(made), ComponentType_Addon, type->on_attached))
		{
			EditorNotify(editor, LogVerbosity_Error, "The addon could not be added: see Log (F1)");
			return;
		}
		component = EditorBrushComponent(editor);
	}
	editor->b_changed = true;

	if(request == EditorNewShape_Unique)
	{
		EditorNotify(editor, LogVerbosity_Log, "Its own shape: %s", EditorFileName(file->to_cstr()));
		return;
	}
	addon_shape_t *shape = AddonShapeOf(g_addon_shapes, component->shape_handle);
	if(shape)
	{
		EditorBrushStrokeBegin(editor, shape, editor->brush.pending_point);
	}
}

/////////////////////
//// What is seen

global_f void
EditorDrawBrush(editor_t *editor, editor_frame_t *frame)
{
	editor_brush_t *brush = &editor->brush;
	if((frame->window_width == 0) || (frame->window_height == 0) || (frame->b_ui_wants_mouse && !brush->b_painting))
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
EditorCountShapeUsers(editor_frame_t *frame, string_t *shape)
{
	u32 users = 0;
	for(u32 actor_idx = 0;
		actor_idx < ActorManagerLiveCount(frame->actors);
		++actor_idx)
	{
		actor_t *actor = ActorManagerLiveActor(frame->actors, actor_idx);
		for(u32 idx = 0;
			idx < actor->components_num;
			++idx)
		{
			if((actor->components[idx].type == ComponentType_Addon) &&
			   (((addon_component_t*)actor->components[idx].component)->shape == shape))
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
	UIRowBegin(ui, "");
	for(u32 mode = 0;
		mode < EditorMode_Num;
		++mode)
	{
		ui_signal_t signal = UIButton(ui, k_editor_modes[mode].button);
		if(mode == editor->mode)
		{
			signal.box->text_color = ui->theme.accent;
		}
		if(signal.b_clicked)
		{
			frame->mode_clicked_plus_one = mode + 1;
		}
		UISpacer(ui, 4.0f);
	}
	UIRowEnd(ui);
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
	if(!editor->selected)
	{
		UILabel(ui, "Select the actor to paint on.");
	}
	else if(!AddonActorSurface(editor->selected, &surface))
	{
		UILabel(ui, "This actor has no mesh to paint on.");
	}
	else if(component && component->shape)
	{
		char shape_text[PLATFORM_MAX_PATH];
		u32 users = EditorCountShapeUsers(frame, component->shape);
		char *file = EditorFileName(component->shape->to_cstr());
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
