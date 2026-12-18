/* date = December 17th 2026 */

#if WITH_EDITOR

// The editor of this run (EditorInit / EditorRunFrame). The logic itself works on any editor_t (the tests make theirs).
global editor_t g_editor;
global editor_ui_resources_t g_editor_ui; // written once by EditorInit, read-only after

struct editor_font_desc_t
{
	enum_editor_font font;
	char *path;
	char *family_name; // the name inside the file (Windows picks the font by it)
	u32 pixel_size;    // em, pixels
};

static const editor_font_desc_t k_editor_fonts[] =
{
	{ EditorFont_UI,   "../data/editor/fonts/Inter-Regular.ttf",         "Inter",          15 },
	{ EditorFont_Mono, "../data/editor/fonts/JetBrainsMono-Regular.ttf", "JetBrains Mono", 14 },
};
static_assert((ArrayCount(k_editor_fonts)) == EditorFont_Num, "Every editor font needs an entry in k_editor_fonts");

static const gizmo_axis_desc_t k_gizmo_axes[] =
{
	{ GizmoAxis_None, ENTITY_ID_NONE,         { 0.0f, 0.0f, 0.0f }, 0,                             0                               },
	{ GizmoAxis_X,    EDITOR_PICK_ID_GIZMO_X, { 1.0f, 0.0f, 0.0f }, DEBUG_COLOR(220, 50, 50, 255),  DEBUG_COLOR(255, 170, 160, 255) },
	{ GizmoAxis_Y,    EDITOR_PICK_ID_GIZMO_Y, { 0.0f, 1.0f, 0.0f }, DEBUG_COLOR(60, 200, 60, 255),  DEBUG_COLOR(170, 255, 170, 255) },
	{ GizmoAxis_Z,    EDITOR_PICK_ID_GIZMO_Z, { 0.0f, 0.0f, 1.0f }, DEBUG_COLOR(60, 110, 240, 255), DEBUG_COLOR(170, 200, 255, 255) },
};
static_assert((ArrayCount(k_gizmo_axes)) == GizmoAxis_Num, "One entry per gizmo axis, in enum order");

/** The gizmo axis drawn with this pick id, GizmoAxis_None if it is not a gizmo arrow. */
internal_f u32
EditorGizmoAxisFromPickId(u32 pick_id)
{
	for(u32 idx = 1;
		idx < ArrayCount(k_gizmo_axes);
		++idx)
	{
		if(k_gizmo_axes[idx].pick_id == pick_id)
		{
			return k_gizmo_axes[idx].axis;
		}
	}
	return GizmoAxis_None;
}

/** The live actor the renderer knows by entity_id, 0 if none. */
internal_f actor_t*
EditorFindActorByEntityId(actor_manager_t *actors, u32 entity_id)
{
	u32 count = ActorManagerLiveCount(actors);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerLiveActor(actors, idx);
		if(ActorEntityId(actor) == entity_id)
		{
			return actor;
		}
	}
	return 0;
}

internal_f void
EditorSelect(editor_t *editor, actor_t *actor)
{
	if(editor->selected == actor)
	{
		return;
	}

	editor->selected = actor;
	editor->drag_axis = GizmoAxis_None;
	if(actor)
	{
		vec3_t p = actor->transform.position;
		MAYORANA_LOG("Editor: selected actor %u at (%.3f, %.3f, %.3f)", actor->id, p.x, p.y, p.z);
	}
	else
	{
		MAYORANA_LOG("Editor: nothing selected");
	}
}

/** Tab / Shift+Tab: the next / previous live actor in creation order, wrapping around. */
internal_f void
EditorSelectNext(editor_t *editor, actor_manager_t *actors, b32 b_backwards)
{
	u32 count = ActorManagerLiveCount(actors);
	if(count == 0)
	{
		return;
	}

	// Nothing selected: Tab starts at the first actor, Shift+Tab at the last one.
	u32 next = b_backwards ? (count - 1) : 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(ActorManagerLiveActor(actors, idx) == editor->selected)
		{
			next = b_backwards ? ((idx + count - 1) % count) : ((idx + 1) % count);
			break;
		}
	}
	EditorSelect(editor, ActorManagerLiveActor(actors, next));
}

global_f b32
EditorAxisParameterUnderRay(ray_t ray, vec3_t origin, vec3_t axis, f32 *out_parameter)
{
	/* The closest points of two lines, axis(s) = origin + s * axis and ray(t) = ray.origin + t * ray.direction, both
	 * unit length: the segment between them is perpendicular to both. Solving that gives
	 *     s = (b * e - c) / (1 - b * b),  b = axis . dir,  c = axis . w,  e = dir . w,  w = origin - ray.origin.
	 * 1 - b * b is 0 when the lines are parallel: then every point is as close, no answer. */
	vec3_t w = Vec3Sub(origin, ray.origin);
	f32 b = Vec3Dot(axis, ray.direction);
	f32 c = Vec3Dot(axis, w);
	f32 e = Vec3Dot(ray.direction, w);

	f32 denominator = 1.0f - b * b;
	if(denominator < 1e-4f)
	{
		return false;
	}

	*out_parameter = (b * e - c) / denominator;
	return true;
}

internal_f f32
EditorSnap(f32 value)
{
	return floorf(value / EDITOR_SNAP + 0.5f) * EDITOR_SNAP;
}

internal_f f32*
EditorVec3Component(vec3_t *v, u32 axis)
{
	if(axis == GizmoAxis_X)
	{
		return &v->x;
	}
	if(axis == GizmoAxis_Y)
	{
		return &v->y;
	}
	return &v->z;
}

global_f void
EditorStateInit(editor_t *editor, level_desc_t *snapshot)
{
	editor->b_dirty = false;
	editor->ui = {};
	editor->b_ui_ready = false;
	editor->b_playing = false;
	editor->snapshot = snapshot;
	editor->selected = 0;
	editor->selected_asset = 0;
	for(u32 idx = 0;
		idx < AssetType_Num;
		++idx)
	{
		editor->asset_category_open[idx] = false;
	}
	editor->hot_axis = GizmoAxis_None;
	editor->pending_click_frame = 0;
	editor->drag_axis = GizmoAxis_None;
	editor->drag_start_position = { 0.0f, 0.0f, 0.0f };
	editor->drag_start_parameter = 0.0f;
}

/** P: Play saves the level as it is and hands the frames to the game; Stop puts it back. Only transforms and the
 * camera come back: the game cannot create or destroy actors yet (ActorDestroy will need a full reload here). */
internal_f void
EditorTogglePlay(editor_t *editor, editor_frame_t *frame)
{
	if(!editor->b_playing)
	{
		if(!LevelCapture(frame->actors, frame->camera, editor->snapshot))
		{
			MAYORANA_LOG("Editor: could not save the level for Play, still editing");
			return;
		}
		editor->b_playing = true;
		editor->drag_axis = GizmoAxis_None;
		editor->pending_click_frame = 0;
		editor->hot_axis = GizmoAxis_None;
		MAYORANA_LOG("Editor: Play");
		return;
	}

	editor->b_playing = false;
	u32 count = ActorManagerLiveCount(frame->actors);
	if(count > editor->snapshot->actor_count)
	{
		count = editor->snapshot->actor_count;
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		ActorSetTransform(ActorManagerLiveActor(frame->actors, idx), &editor->snapshot->actors[idx].transform);
	}
	*frame->camera = editor->snapshot->camera;
	MAYORANA_LOG("Editor: Stop, level restored");
}

/** Text with no key: reflected member names and values can repeat across components. */
internal_f void
EditorDrawText(ui_state_t *ui, char *text, u32 length)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, box, text, length);
}

/** An unclickable name/value row. The displayed value is copied into this frame's UI memory. */
internal_f void
EditorDrawReadOnlyRow(ui_state_t *ui, char *name, char *value)
{
	UIRowBegin(ui, "");
	EditorDrawText(ui, name, cstr_size(name));
	u32 length = cstr_size(value);
	ui_box_t *value_box = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, value_box, value, length);
	value_box->text_color = ui->theme.text_weak;
	UIRowEnd(ui);
}

/** Read the reflected, serialized properties of a component. Pointer properties are display-only in this first
 * inspector; string_t is the only pointer property in the current component types. All keyless: nothing here is
 * clicked or remembered between frames, and two components with the same names can never collide. */
internal_f void
EditorDrawReadOnlyProperties(ui_state_t *ui, u32 meta_type, void *data)
{
	type_definition *type = SerializerFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return;
	}

	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		void *value = (u8*)data + member->offset;
		if((member->flags & MemberFlag_IsPointer) && (member->meta_type == MetaType_string_t))
		{
			string_t *string = *(string_t**)value;
			char *text = (string && string->buffer.data) ? string->to_cstr() : "(none)";
			EditorDrawReadOnlyRow(ui, member->name, text);
		}
		else if(member->meta_type == MetaType_f32)
		{
			char text[32];
			u32 length = UIFormatF32(text, sizeof(text), *(f32*)value, 3);
			text[length] = 0;
			EditorDrawReadOnlyRow(ui, member->name, text);
		}
		else
		{
			type_definition *member_type = SerializerFindType(member->meta_type);
			if(member_type && (member_type->flags & TypeFlag_IsStruct) && !(member->flags & MemberFlag_IsPointer))
			{
				UIColumnBegin(ui, "");
				EditorDrawText(ui, member->name, cstr_size(member->name));
				EditorDrawReadOnlyProperties(ui, member->meta_type, value);
				UIColumnEnd(ui);
			}
		}
	}
}

/** "###<prefix><number>": the key of a box that stands for one numbered thing (an actor, a component). */
internal_f void
EditorNumberedKey(char *dest, u32 capacity, char *prefix, u32 number)
{
	u32 length = 0;
	char *keyed = "###";
	for(char *at = keyed;
		*at && (length + 1 < capacity);
		++at)
	{
		dest[length++] = *at;
	}
	for(char *at = prefix;
		*at && (length + 1 < capacity);
		++at)
	{
		dest[length++] = *at;
	}
	length += TextWriteU32(dest + length, capacity - length - 1, number);
	dest[length] = 0;
}

/** Appends text to dest[length..capacity - 1]. Returns the new length. */
internal_f u32
EditorAppend(char *dest, u32 length, u32 capacity, char *text)
{
	for(char *at = text;
		*at && (length + 1 < capacity);
		++at)
	{
		dest[length++] = *at;
	}
	return length;
}

/** Where the editable properties come from and what they can take: the component type (its asset properties,
 * ComponentAssetPropertyType) and the asset selected in the Assets panel. */
struct editor_property_context_t
{
	string_table_t *strings;  // 0: strings are not shown
	u32 component_type;       // ComponentType_None: no asset properties
	string_t *selected_asset; // 0 = none
	asset_registry_t *assets; // 0 = none
};

/** The "<" button next to an asset property: assigns the asset selected in the Assets panel, if it is of the type
 * the property takes (dimmed and inert otherwise). Returns true if it assigned. */
internal_f b32
EditorDrawUseAssetButton(ui_state_t *ui, char *member_name, u32 asset_type, editor_property_context_t *context,
                         string_t **slot)
{
	asset_t *selected = 0;
	if(context->assets)
	{
		selected = AssetRegistryFind(context->assets, context->selected_asset);
	}
	b32 b_usable = selected && (selected->type == asset_type);

	char key[64];
	u32 length = EditorAppend(key, 0, sizeof(key), "<###use_");
	length = EditorAppend(key, length, sizeof(key), member_name);
	key[length] = 0;
	ui_signal_t signal = UIButton(ui, key);
	if(!b_usable)
	{
		signal.box->text_color = ui->theme.text_weak;
		return false;
	}
	if(signal.b_clicked && (*slot != selected->path))
	{
		*slot = selected->path;
		return true;
	}
	return false;
}

/** An asset property as a dropdown: shows the current asset's file name (the whole path if it is not a known asset)
 * and lists the assets of its type by file name. Returns true if another one was picked (*slot = its path). */
internal_f b32
EditorDrawAssetDropdown(ui_state_t *ui, char *member_name, u32 asset_type, editor_property_context_t *context,
                        string_t **slot)
{
	asset_t *current = context->assets ? AssetRegistryFind(context->assets, *slot) : 0;
	char *shown = current ? current->name : ((*slot && (*slot)->buffer.data) ? (*slot)->to_cstr() : "");
	if(!UIDropdownBegin(ui, member_name, shown, cstr_size(shown)))
	{
		return false;
	}

	b32 b_changed = false;
	b32 b_any = false;
	if(context->assets)
	{
		for(u32 idx = 0;
			idx < context->assets->count;
			++idx)
		{
			asset_t *asset = &context->assets->assets[idx];
			if(asset->type != asset_type)
			{
				continue;
			}
			b_any = true;
			// "name###path": shown by file name, keyed by path (two folders can have the same file name).
			char item[PLATFORM_MAX_PATH * 2];
			u32 length = EditorAppend(item, 0, sizeof(item), asset->name);
			length = EditorAppend(item, length, sizeof(item), "###");
			length = EditorAppend(item, length, sizeof(item), asset->path->to_cstr());
			item[length] = 0;
			if(UIDropdownItem(ui, item, asset->path == *slot) && (asset->path != *slot))
			{
				*slot = asset->path;
				b_changed = true;
			}
		}
	}
	if(!b_any)
	{
		ui_box_t *none = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, none, "No assets of this type", cstr_size("No assets of this type"));
		none->text_color = ui->theme.text_weak;
	}
	UIDropdownEnd(ui);
	return b_changed;
}

/** Edits the reflected properties of a struct in place: f32 with UIDragNumber (drag or type), string_t* with
 * UITextField (typed; the accepted text goes through the string table, empty is refused: every string property
 * today is a file) and, if the property is an asset, a "<" button that assigns the selected asset; nested structs
 * recursively. Returns true if something changed this frame. */
internal_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data, font_t *mono_font,
                             editor_property_context_t *context)
{
	string_table_t *strings = context->strings;
	type_definition *type = SerializerFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return false;
	}

	b32 b_changed = false;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		void *value = (u8*)data + member->offset;
		if(member->flags & MemberFlag_IsPointer)
		{
			if((member->meta_type == MetaType_string_t) && strings)
			{
				string_t **slot = (string_t**)value;
				u32 asset_type = ComponentAssetPropertyType(context->component_type, member->name);
				if(asset_type != AssetType_None)
				{
					// An asset: picked from a list of the assets of its type (never typed: no path that does not
					// exist gets in), or the "<" button with the one selected in the Assets panel.
					UIRowBegin(ui, "");
					if(EditorDrawAssetDropdown(ui, member->name, asset_type, context, slot))
					{
						b_changed = true;
					}
					if(EditorDrawUseAssetButton(ui, member->name, asset_type, context, slot))
					{
						b_changed = true;
					}
					UIRowEnd(ui);
					continue;
				}

				char *text = (*slot && (*slot)->buffer.data) ? (*slot)->to_cstr() : "";
				ui_signal_t signal = UITextField(ui, member->name, text, cstr_size(text));
				if(signal.b_committed)
				{
					u32 typed_length = 0;
					char *typed = UIEditText(ui, &typed_length);
					if(typed_length > 0)
					{
						char typed_cstr[UI_EDIT_MAX + 1];
						bytes_copy(typed_cstr, typed, typed_length);
						typed_cstr[typed_length] = 0;
						string_t *interned = StringTableRequestString(strings, typed_cstr);
						if(interned != *slot)
						{
							*slot = interned;
							b_changed = true;
						}
					}
				}
			}
			continue;
		}

		if(member->meta_type == MetaType_f32)
		{
			f32 before = *(f32*)value;
			UIPushFont(ui, mono_font);
			UIDragNumber(ui, member->name, (f32*)value, EDITOR_UI_VALUE_PER_PIXEL, EDITOR_SNAP);
			UIPopFont(ui);
			if(before != *(f32*)value)
			{
				b_changed = true;
			}
		}
		else
		{
			type_definition *member_type = SerializerFindType(member->meta_type);
			if(member_type && (member_type->flags & TypeFlag_IsStruct))
			{
				UIColumnBegin(ui, member->name);
				EditorDrawText(ui, member->name, cstr_size(member->name));
				if(EditorDrawEditableProperties(ui, member->meta_type, value, mono_font, context))
				{
					b_changed = true;
				}
				UIColumnEnd(ui);
			}
		}
	}
	return b_changed;
}

enum enum_editor_vector_kind
{
	EditorVector_Position,
	EditorVector_Rotation, // radians in the actor, degrees in the inspector
	EditorVector_Scale,    // never below EDITOR_SCALE_MIN
};

/** One vec3 of the transform: a column with x, y, z (keys "<name>" / "x"...). Returns true if it changed. */
internal_f b32
EditorDrawTransformVector(ui_state_t *ui, char *name, vec3_t *vector, u32 kind, font_t *mono_font)
{
	b32 b_changed = false;
	UIColumnBegin(ui, name);
	EditorDrawText(ui, name, cstr_size(name));
	UIPushFont(ui, mono_font);

	char *axis_names[3] = { "x", "y", "z" };
	f32 *values[3] = { &vector->x, &vector->y, &vector->z };
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		if(kind == EditorVector_Rotation)
		{
			// Shown and edited in degrees. Written back only if the degrees changed: opening the inspector never
			// changes the saved radians (degrees -> radians is not an exact round trip).
			f32 degrees = *values[idx] * EDITOR_DEGREES_PER_RADIAN;
			f32 before = degrees;
			UIDragNumber(ui, axis_names[idx], &degrees, EDITOR_DEGREES_PER_PIXEL, EDITOR_ROTATION_SNAP);
			if(degrees != before)
			{
				*values[idx] = degrees / EDITOR_DEGREES_PER_RADIAN;
				b_changed = true;
			}
		}
		else
		{
			f32 before = *values[idx];
			UIDragNumber(ui, axis_names[idx], values[idx], EDITOR_UI_VALUE_PER_PIXEL, EDITOR_SNAP);
			if((kind == EditorVector_Scale) && (*values[idx] < EDITOR_SCALE_MIN))
			{
				*values[idx] = EDITOR_SCALE_MIN;
			}
			if(*values[idx] != before)
			{
				b_changed = true;
			}
		}
	}

	UIPopFont(ui);
	UIColumnEnd(ui);
	return b_changed;
}

/** The transform: position (world units), rotation (degrees), scale (with a minimum). Returns true if it changed. */
internal_f b32
EditorDrawTransform(ui_state_t *ui, transform_t *transform, font_t *mono_font)
{
	b32 b_changed = false;
	b_changed |= EditorDrawTransformVector(ui, "position", &transform->position, EditorVector_Position, mono_font);
	b_changed |= EditorDrawTransformVector(ui, "rotation", &transform->rotation, EditorVector_Rotation, mono_font);
	b_changed |= EditorDrawTransformVector(ui, "scale", &transform->scale, EditorVector_Scale, mono_font);
	return b_changed;
}

/** What the Actors panel shows for an actor: its name, or "Actor <id>" without one, then its component types. */
internal_f u32
EditorActorLabel(actor_t *actor, char *dest, u32 capacity)
{
	u32 length = 0;
	char *name = (actor->name && actor->name->buffer.data) ? actor->name->to_cstr() : 0;
	if(name)
	{
		for(char *at = name;
			*at && (length + 1 < capacity);
			++at)
		{
			dest[length++] = *at;
		}
	}
	else
	{
		char *prefix = "Actor ";
		for(char *at = prefix;
			*at && (length + 1 < capacity);
			++at)
		{
			dest[length++] = *at;
		}
		length += TextWriteU32(dest + length, capacity - length - 1, actor->id);
	}

	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_type_desc_t *type = ComponentFindType(actor->components[idx].type);
		if(!type || (type->meta_type == MetaType_none))
		{
			continue;
		}
		char *separator = (idx == 0) ? "  " : ", ";
		for(char *at = separator;
			*at && (length + 1 < capacity);
			++at)
		{
			dest[length++] = *at;
		}
		for(char *at = type->name;
			*at && (length + 1 < capacity);
			++at)
		{
			dest[length++] = *at;
		}
	}
	return length;
}

/** The Actors panel: every live actor in creation order (click = select), Duplicate and Delete for the selected one.
 * Only decides: what was clicked goes into the frame. Returns the panel box. */
internal_f ui_box_t*
EditorBuildActorList(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	ui_rect_t rect = { EDITOR_UI_MARGIN, EDITOR_UI_MARGIN, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, EDITOR_UI_MARGIN };
	ui_box_t *contents = UIPanelBegin(ui, "Actors", rect);

	UIRowBegin(ui, "");
	ui_signal_t duplicate = UIButton(ui, "Duplicate");
	ui_signal_t destroy = UIButton(ui, "Delete");
	if(!editor->selected)
	{
		// Nothing to act on: shown dimmed, clicks do nothing.
		duplicate.box->text_color = ui->theme.text_weak;
		destroy.box->text_color = ui->theme.text_weak;
	}
	frame->b_duplicate_clicked = duplicate.b_clicked && (editor->selected != 0);
	frame->b_delete_clicked = destroy.b_clicked && (editor->selected != 0);
	UIRowEnd(ui);
	UISeparator(ui);

	u32 count = ActorManagerLiveCount(frame->actors);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerLiveActor(frame->actors, idx);
		char key[32];
		EditorNumberedKey(key, sizeof(key), "list_actor_", actor->id);
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *row = UIBuildBox(ui, flags, key);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);

		char label[128];
		u32 length = EditorActorLabel(actor, label, sizeof(label));
		UIBoxSetText(ui, row, label, length);

		b32 b_selected = (actor == editor->selected);
		row->background_color = b_selected ? ui->theme.title_background : ui->theme.panel_background;
		row->text_color = b_selected ? ui->theme.accent : ui->theme.text;
		if(UISignalFromBox(ui, row).b_clicked)
		{
			frame->list_clicked = actor;
		}
	}
	if(count == 0)
	{
		UILabel(ui, "No actors");
	}

	UIPanelEnd(ui);
	return contents->parent;
}

/** The Assets panel, below the Actors one (top = where that one ended last frame): one foldable header per asset type
 * ("> Meshes (12)"), its assets by file name; a click selects one. Refresh scans again. Without scrolling yet: what
 * does not fit is clipped. Returns the panel box. */
internal_f ui_box_t*
EditorBuildAssetsPanel(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 top)
{
	ui_rect_t rect = { EDITOR_UI_MARGIN, top, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, top };
	ui_box_t *contents = UIPanelBegin(ui, "Assets", rect);

	if(UIButton(ui, "Refresh").b_clicked)
	{
		frame->b_refresh_assets = true;
	}
	UISeparator(ui);

	asset_registry_t *assets = frame->assets;
	u32 first = 0;
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		// The assets are sorted by type: this type's are [first, end).
		u32 end = first;
		while((end < assets->count) && (assets->assets[end].type == type))
		{
			++end;
		}

		asset_type_desc_t *desc = AssetTypeDesc(type);
		b32 b_open = editor->asset_category_open[type];
		char header[64];
		u32 length = EditorAppend(header, 0, sizeof(header), b_open ? "v " : "> ");
		length = EditorAppend(header, length, sizeof(header), desc->name);
		length = EditorAppend(header, length, sizeof(header), " (");
		length += TextWriteU32(header + length, sizeof(header) - length - 1, end - first);
		length = EditorAppend(header, length, sizeof(header), ")");
		char key[32];
		EditorNumberedKey(key, sizeof(key), "asset_category_", type);
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *header_box = UIBuildBox(ui, flags, key);
		header_box->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
		header_box->background_color = ui->theme.title_background;
		UIBoxSetText(ui, header_box, header, length);
		if(UISignalFromBox(ui, header_box).b_clicked)
		{
			editor->asset_category_open[type] = !b_open;
		}

		if(b_open)
		{
			for(u32 idx = first;
				idx < end;
				++idx)
			{
				asset_t *asset = &assets->assets[idx];
				// Keyed by the path: the same row after a Refresh, whatever its index.
				char row_key[PLATFORM_MAX_PATH + 16];
				u32 key_length = EditorAppend(row_key, 0, sizeof(row_key), "###asset_");
				key_length = EditorAppend(row_key, key_length, sizeof(row_key), asset->path->to_cstr());
				row_key[key_length] = 0;
				ui_box_t *row = UIBuildBox(ui, flags, row_key);
				row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
				char label[PLATFORM_MAX_PATH];
				u32 label_length = EditorAppend(label, 0, sizeof(label), "  ");
				label_length = EditorAppend(label, label_length, sizeof(label), asset->name);
				UIBoxSetText(ui, row, label, label_length);

				b32 b_selected = (asset->path == editor->selected_asset);
				row->background_color = b_selected ? ui->theme.title_background : ui->theme.panel_background;
				row->text_color = b_selected ? ui->theme.accent : ui->theme.text;
				if(UISignalFromBox(ui, row).b_clicked)
				{
					frame->asset_clicked = asset->path;
				}
			}
		}
		first = end;
	}

	UIPanelEnd(ui);
	return contents->parent;
}

/** Builds this frame's editor panel. The UI owns input over its panel, so the world cannot also consume that mouse.
 * Only decides: what was clicked goes into the frame and EditorUpdate applies it. */
global_f void
EditorBuildUI(editor_t *editor, editor_frame_t *frame, ui_draw_list_t *draw, font_t *font, font_t *mono_font)
{
	frame->b_ui_wants_mouse = false;
	frame->b_play_stop_clicked = false;
	frame->b_ui_wants_keyboard = false;
	frame->list_clicked = 0;
	frame->b_duplicate_clicked = false;
	frame->b_delete_clicked = false;
	frame->asset_clicked = 0;
	frame->b_refresh_assets = false;
	if(!editor->b_ui_ready || !draw || !font || !mono_font || (frame->window_width == 0) ||
		(frame->window_height == 0))
	{
		return;
	}

	ui_input_t input = {};
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	input.mouse_x = (f32)mouse_x;
	input.mouse_y = (f32)mouse_y;
	input.b_left_down = IsMouseButtonPressed(MouseButton_Left);
	input.b_left_pressed = IsMouseButtonJustPressed(MouseButton_Left);
	input.b_left_released = IsMouseButtonJustReleased(MouseButton_Left);
	input.b_ctrl = IsKeyPressed(InputKey_Ctrl);
	input.text = InputText(&input.text_count);
	input.b_enter_pressed = IsKeyJustPressed(InputKey_Enter);
	input.b_escape_pressed = IsKeyJustPressed(InputKey_Escape);
	input.window_width = (f32)frame->window_width;
	input.window_height = (f32)frame->window_height;

	ui_state_t *ui = &editor->ui;
	UIBeginFrame(ui, &input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	f32 panel_width = (f32)frame->window_width;
	if(panel_width > EDITOR_UI_PANEL_WIDTH)
	{
		panel_width = EDITOR_UI_PANEL_WIDTH;
	}
	f32 panel_x = (f32)frame->window_width - panel_width - EDITOR_UI_MARGIN;
	if(panel_x < 0.0f)
	{
		panel_x = 0.0f;
	}
	ui_rect_t panel_rect = { panel_x, EDITOR_UI_MARGIN, panel_x + panel_width, EDITOR_UI_MARGIN };
	ui_box_t *contents = UIPanelBegin(ui, "Inspector", panel_rect);
	ui_box_t *panel = contents->parent;
	if(editor->b_playing)
	{
		frame->b_play_stop_clicked = UIButton(ui, "Stop###play_stop").b_clicked;
	}
	else
	{
		frame->b_play_stop_clicked = UIButton(ui, "Play###play_stop").b_clicked;
	}

	if(!editor->b_playing)
	{
		UISeparator(ui);
		if(editor->selected)
		{
			char actor_id[16];
			u32 actor_id_length = TextWriteU32(actor_id, sizeof(actor_id) - 1, editor->selected->id);
			actor_id[actor_id_length] = 0;

			// Everything of the actor hangs from a key with its id: another selection is other boxes, so a value
			// being dragged or typed is let go instead of being written into the newly selected actor.
			char actor_key[32];
			EditorNumberedKey(actor_key, sizeof(actor_key), "actor_", editor->selected->id);
			UIColumnBegin(ui, actor_key);

			// The name: typed, empty = no name.
			if(frame->strings)
			{
				actor_t *selected = editor->selected;
				char *name = (selected->name && selected->name->buffer.data) ? selected->name->to_cstr() : "";
				ui_signal_t name_signal = UITextField(ui, "name###actor_name", name, cstr_size(name));
				if(name_signal.b_committed)
				{
					u32 typed_length = 0;
					char *typed = UIEditText(ui, &typed_length);
					string_t *new_name = 0;
					if(typed_length > 0)
					{
						char typed_cstr[UI_EDIT_MAX + 1];
						bytes_copy(typed_cstr, typed, typed_length);
						typed_cstr[typed_length] = 0;
						new_name = StringTableRequestString(frame->strings, typed_cstr);
					}
					if(new_name != selected->name)
					{
						selected->name = new_name;
						editor->b_dirty = true;
					}
				}
			}
			EditorDrawReadOnlyRow(ui, "Id", actor_id);

			UISeparator(ui);
			UILabel(ui, "Transform");
			transform_t edited_transform = editor->selected->transform;
			if(EditorDrawTransform(ui, &edited_transform, mono_font))
			{
				ActorSetTransform(editor->selected, &edited_transform);
				editor->b_dirty = true;
			}

			UISeparator(ui);
			UILabel(ui, "Components");
			b32 b_has_component = false;
			for(u32 idx = 0;
				idx < editor->selected->components_num;
				++idx)
			{
				component_memory_t *component = &editor->selected->components[idx];
				component_type_desc_t *component_type = ComponentFindType(component->type);
				if(!component_type || (component_type->meta_type == MetaType_none))
				{
					continue;
				}

				b_has_component = true;
				char component_key[32];
				EditorNumberedKey(component_key, sizeof(component_key), "component_", idx);
				UIColumnBegin(ui, component_key);
				EditorDrawText(ui, component_type->name, cstr_size(component_type->name));
				if(component_type->on_changed)
				{
					// Edited in place; on_changed makes it show (the renderer's copy). Saved as it is (LevelCapture).
					editor_property_context_t context = {};
					context.strings = frame->strings;
					context.component_type = component_type->type;
					context.selected_asset = editor->selected_asset;
					context.assets = frame->assets;
					if(EditorDrawEditableProperties(ui, component_type->meta_type, component->component, mono_font,
					                                &context))
					{
						component_type->on_changed(editor->selected, component->component);
						editor->b_dirty = true;
					}
				}
				else
				{
					// No on_changed: an edit would not show, read only.
					EditorDrawReadOnlyProperties(ui, component_type->meta_type, component->component);
				}
				UIColumnEnd(ui);
			}
			if(!b_has_component)
			{
				UILabel(ui, "No components");
			}
			UIColumnEnd(ui);
		}
		else
		{
			UILabel(ui, "Select an actor to inspect it.");
		}
	}

	UIPanelEnd(ui);

	ui_box_t *list_panel = 0;
	ui_box_t *assets_panel = 0;
	if(!editor->b_playing)
	{
		list_panel = EditorBuildActorList(editor, frame, ui);
		if(frame->assets)
		{
			// Below the Actors panel as it was laid out last frame (its height changes with the actors).
			f32 top = list_panel->rect.y1 + EDITOR_UI_MARGIN;
			if(list_panel->rect.y1 <= list_panel->rect.y0)
			{
				top = EDITOR_UI_MARGIN; // first frame: no layout yet
			}
			assets_panel = EditorBuildAssetsPanel(editor, frame, ui, top);
		}
	}

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);

	// UIWantsMouse uses the previous layout for hit testing. The panels are stationary, so include their new rects
	// too; on the first frame this prevents a click through a panel while its first layout is being built.
	ui_box_t *panels[3] = { panel, list_panel, assets_panel };
	b32 b_over_current_panel = false;
	for(u32 idx = 0;
		idx < ArrayCount(panels);
		++idx)
	{
		if(panels[idx] && UIRectContains(panels[idx]->rect, input.mouse_x, input.mouse_y))
		{
			b_over_current_panel = true;
		}
	}
	frame->b_ui_wants_mouse = UIWantsMouse(ui) || b_over_current_panel;
	frame->b_ui_wants_keyboard = UIWantsKeyboard(ui);
}

/** Camera: the same controls as the game. Not while Ctrl is held (Ctrl+S must not pan down) nor while typing into the
 * UI (WASD are letters then). */
internal_f void
EditorUpdateCamera(editor_frame_t *frame)
{
	if(IsKeyPressed(InputKey_Ctrl) || frame->b_ui_wants_keyboard)
	{
		return;
	}
	CameraControlUpdateWithMouse(frame->camera, frame->dt, !frame->b_ui_wants_mouse);
}

/** Dragging: the actor follows the point of the axis under the mouse, from where the drag started. */
internal_f void
EditorUpdateDrag(editor_t *editor, editor_frame_t *frame, ray_t mouse_ray)
{
	if(!IsMouseButtonPressed(MouseButton_Left))
	{
		vec3_t p = editor->selected->transform.position;
		MAYORANA_LOG("Editor: moved actor %u to (%.3f, %.3f, %.3f)", editor->selected->id, p.x, p.y, p.z);
		editor->drag_axis = GizmoAxis_None;
		return;
	}

	vec3_t axis = k_gizmo_axes[editor->drag_axis].direction;
	f32 parameter = 0.0f;
	if(!EditorAxisParameterUnderRay(mouse_ray, editor->drag_start_position, axis, &parameter))
	{
		return;
	}

	vec3_t offset = axis;
	Vec3MultiplyF32(&offset, parameter - editor->drag_start_parameter);
	transform_t transform = editor->selected->transform;
	Vec3Add(editor->drag_start_position, offset, &transform.position);

	if(IsKeyPressed(InputKey_Ctrl))
	{
		f32 *component = EditorVec3Component(&transform.position, editor->drag_axis);
		*component = EditorSnap(*component);
	}

	vec3_t current = editor->selected->transform.position;
	b32 b_moved = (current.x != transform.position.x) || (current.y != transform.position.y) ||
		(current.z != transform.position.z);
	if(b_moved)
	{
		ActorSetTransform(editor->selected, &transform);
		editor->b_dirty = true;
	}
}

internal_f void
EditorDrawGizmo(editor_t *editor, editor_frame_t *frame)
{
	f32 length = frame->camera->view_height * EDITOR_GIZMO_LENGTH;
	f32 thickness = CameraWorldUnitsPerPixel(frame->camera, frame->window_height) * EDITOR_GIZMO_THICKNESS_PIXELS;
	vec3_t origin = editor->selected->transform.position;

	for(u32 idx = 1;
		idx < ArrayCount(k_gizmo_axes);
		++idx)
	{
		gizmo_axis_desc_t *axis = (gizmo_axis_desc_t*)&k_gizmo_axes[idx]; // k_ tables are the only const
		b32 b_hot = (editor->drag_axis == axis->axis) ||
			((editor->drag_axis == GizmoAxis_None) && (editor->hot_axis == axis->axis));
		debug_color_t color = b_hot ? axis->hot_color : axis->color;
		DebugDrawArrow(frame->debug_draw, frame->camera, origin, axis->direction, length, thickness, color, axis->pick_id);
	}
}

/** Delete: the selected actor is destroyed (its meshes and sprites go with it) and nothing is selected. */
internal_f void
EditorDeleteSelected(editor_t *editor, editor_frame_t *frame)
{
	actor_t *actor = editor->selected;
	if(!actor)
	{
		return;
	}
	MAYORANA_LOG("Editor: actor %u deleted", actor->id);
	EditorSelect(editor, 0);
	editor->pending_click_frame = 0;
	ActorManagerDestroyActor(frame->actors, actor);
	editor->b_dirty = true;
}

/** Duplicate (Ctrl+D): a copy of the selected actor in the same place, selected (the gizmo is ready to move it). */
internal_f void
EditorDuplicateSelected(editor_t *editor, editor_frame_t *frame)
{
	if(!editor->selected)
	{
		return;
	}
	actor_t *copy = ActorManagerDuplicateActor(frame->actors, editor->selected);
	if(!copy)
	{
		MAYORANA_LOG("Editor: no free actor to duplicate into (MAX_ACTORS %u)", MAX_ACTORS);
		return;
	}
	MAYORANA_LOG("Editor: actor %u duplicated as %u", editor->selected->id, copy->id);
	EditorSelect(editor, copy);
	editor->b_dirty = true;
}

global_f void
EditorUpdate(editor_t *editor, editor_frame_t *frame)
{
	frame->b_run_game = false;
	frame->b_save_request = false;
	frame->b_pick_request = false;
	frame->pick_x = 0;
	frame->pick_y = 0;
	frame->selected_entity_id = ENTITY_ID_NONE;

	// The key and the button do the same; both in one frame toggle once.
	b32 b_keys = !frame->b_ui_wants_keyboard; // typing into the UI: the letters are text, not editor keys
	if((b_keys && IsKeyJustPressed(InputKey_P)) || frame->b_play_stop_clicked)
	{
		EditorTogglePlay(editor, frame);
	}
	if(editor->b_playing)
	{
		// The game as the player sees it: no gizmo, no outline, no picking.
		frame->b_run_game = true;
		return;
	}

	EditorUpdateCamera(frame);

	if(frame->asset_clicked)
	{
		editor->selected_asset = frame->asset_clicked;
	}

	// The Actors panel and its keys. Not in the middle of a gizmo drag (the dragged actor must stay the selected one).
	if(frame->list_clicked)
	{
		EditorSelect(editor, frame->list_clicked);
	}
	if(editor->drag_axis == GizmoAxis_None)
	{
		if(frame->b_delete_clicked || (b_keys && IsKeyJustPressed(InputKey_Delete)))
		{
			EditorDeleteSelected(editor, frame);
		}
		if(frame->b_duplicate_clicked || (b_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_D)))
		{
			EditorDuplicateSelected(editor, frame);
		}
	}

	b32 b_has_window = (frame->window_width > 0) && (frame->window_height > 0);
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);

	// What is under the mouse, every frame: hover of the gizmo now, and the answer for a click later.
	if(b_has_window && !frame->b_ui_wants_mouse)
	{
		frame->b_pick_request = true;
		frame->pick_x = mouse_x;
		frame->pick_y = mouse_y;
	}

	// Over the UI no pick is asked, so no answer would ever turn the lit arrow off: off now.
	if(frame->b_ui_wants_mouse)
	{
		editor->hot_axis = GizmoAxis_None;
	}

	if(frame->b_pick_answer)
	{
		editor->hot_axis = frame->b_ui_wants_mouse ? GizmoAxis_None :
			EditorGizmoAxisFromPickId(frame->picked_id);

		// The click's own answer: select what was under the mouse when it was clicked.
		if(editor->pending_click_frame && (frame->picked_frame >= editor->pending_click_frame))
		{
			editor->pending_click_frame = 0;
			if(EditorGizmoAxisFromPickId(frame->picked_id) == GizmoAxis_None)
			{
				EditorSelect(editor, EditorFindActorByEntityId(frame->actors, frame->picked_id));
			}
		}
	}

	ray_t mouse_ray = {};
	if(b_has_window)
	{
		mouse_ray = CameraScreenRay(frame->camera, mouse_x, mouse_y, frame->window_width, frame->window_height);
	}

	if(editor->selected && (editor->drag_axis != GizmoAxis_None) && b_has_window)
	{
		EditorUpdateDrag(editor, frame, mouse_ray);
	}
	else if(IsMouseButtonJustPressed(MouseButton_Left) && b_has_window && !frame->b_ui_wants_mouse)
	{
		// On an arrow of the gizmo (the one lit up): start dragging it. Anywhere else: select on the pick answer.
		f32 parameter = 0.0f;
		b32 b_on_arrow = editor->selected && (editor->hot_axis != GizmoAxis_None) &&
			EditorAxisParameterUnderRay(mouse_ray, editor->selected->transform.position,
										k_gizmo_axes[editor->hot_axis].direction, &parameter);
		if(b_on_arrow)
		{
			editor->drag_axis = editor->hot_axis;
			editor->drag_start_position = editor->selected->transform.position;
			editor->drag_start_parameter = parameter;
			editor->pending_click_frame = 0;
		}
		else
		{
			editor->pending_click_frame = frame->frame_number;
		}
	}

	if(b_keys && IsKeyJustPressed(InputKey_Tab) && (editor->drag_axis == GizmoAxis_None))
	{
		EditorSelectNext(editor, frame->actors, IsKeyPressed(InputKey_Shift));
	}

	if(b_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_S)) // only while editing: Play returned above
	{
		frame->b_save_request = true;
	}

	if(editor->selected && b_has_window)
	{
		EditorDrawGizmo(editor, frame);
	}
	frame->selected_entity_id = editor->selected ? ActorEntityId(editor->selected) : ENTITY_ID_NONE;
}

global_f EDITOR_INIT(EditorInit)
{
	arena_t *memory = EngineRequestMemory(enum_memory_sandbox_editor);
	level_desc_t *snapshot = push_struct(memory, level_desc_t);
	EditorStateInit(&g_editor, snapshot);

	// The UI: atlas, fonts into it, then one upload. A font that fails falls back to the built in one (logged).
	arena_t *ui_memory = EngineRequestMemory(enum_memory_sandbox_ui);
	if(UIAtlasInit(&g_editor_ui.atlas, ui_memory))
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_editor_fonts);
			++idx)
		{
			editor_font_desc_t *desc = (editor_font_desc_t*)&k_editor_fonts[idx];
			FontLoad(&g_editor_ui.fonts[desc->font], &g_editor_ui.atlas, ui_memory, desc->path, desc->family_name,
			         desc->pixel_size);
		}
		UIAtlasUpload(&g_editor_ui.atlas);
		g_editor.b_ui_ready = UIInit(&g_editor.ui, ui_memory);
	}

	EngineScanAssets(engine);
}

global_f EDITOR_RUN_FRAME(EditorRunFrame)
{
	editor_t *editor = &g_editor;

	editor_frame_t frame = {};
	frame.actors = &engine->managers.actor_manager;
	frame.camera = g_engine_camera;
	WindowGetClientSize(&engine->main_window, &frame.window_width, &frame.window_height);
	frame.frame_number = EngineFrameNumber(engine);
	frame.b_pick_answer = RendererGetPickResult(&frame.picked_id, &frame.picked_frame);
	frame.debug_draw = EngineDebugDraw(engine);
	frame.dt = dt;
	frame.strings = &engine->shared_data.string_table;
	frame.assets = &engine->assets;

	EditorBuildUI(editor, &frame, EngineUIDraw(engine), &g_editor_ui.fonts[EditorFont_UI],
	              &g_editor_ui.fonts[EditorFont_Mono]);
	EditorUpdate(editor, &frame);

	if(frame.b_run_game)
	{
		ApplicationUpdate(&engine->shared_data, dt);
	}
	if(frame.b_save_request && EngineSaveLevel(engine))
	{
		editor->b_dirty = false;
	}
	if(frame.b_refresh_assets)
	{
		EngineScanAssets(engine);
	}
	engine->b_unsaved_changes = editor->b_dirty;
	engine->b_keyboard_captured = frame.b_ui_wants_keyboard;

	if(frame.b_pick_request)
	{
		EngineRequestPick(engine, frame.pick_x, frame.pick_y);
	}
	engine->selected_entity_id = frame.selected_entity_id;
	return true;
}

#endif // WITH_EDITOR
