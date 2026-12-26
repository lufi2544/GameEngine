/* date = December 20th 2026 */

/////////////
/// Its assets: one copy each, shared by its widgets

/* The textures of an asset's elements: taken when somebody starts using it, let go when nobody does (as an animation's sheets). */
internal_f void
WidgetAssetTakeTextures(widget_manager_t *widget_manager, widget_asset_slot_t *slot, b32 b_take)
{
	engine_shared_data_t *shared_data = widget_manager->shared_data;
	for(u32 idx = 0;
		idx < slot->asset.element_count;
		++idx)
	{
		if(!b_take)
		{
			AssetManagerRelease(shared_data, AssetType_Texture, slot->textures[idx]);
			slot->textures[idx] = 0;
			continue;
		}
		name_t texture = slot->asset.elements[idx].texture;
		if(NameIsNone(texture))
		{
			continue;
		}
		name_t file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), texture, AssetType_Texture); // 0: it says why
		slot->textures[idx] = !NameIsNone(file) ? AssetManagerTexture(SUBSYSTEM(shared_data, AssetManager), file) : 0;
	}
}

/* The slot of this asset, read now if nobody had it: one more widget holds it. 0 (logged) if it can not be read or there is no room. */
internal_f u32
WidgetManagerTakeAsset(widget_manager_t *widget_manager, name_t file)
{
	u32 free_slot = 0;
	for(u32 handle = 1;
		handle <= widget_manager->max_assets;
		++handle)
	{
		widget_asset_slot_t *slot = &widget_manager->assets[handle];
		if(NameEquals(slot->file, file))
		{
			if(slot->ref_count == 0)
			{
				WidgetAssetTakeTextures(widget_manager, slot, true);
			}
			++slot->ref_count;
			return handle;
		}
		if(NameIsNone(slot->file) && !free_slot)
		{
			free_slot = handle;
		}
	}
	if(!free_slot)
	{
		LOG(LogWidget, Error, "No room for the widget %s (limits.max_widget_assets)", NameText(file));
		return 0;
	}

	widget_asset_slot_t *slot = &widget_manager->assets[free_slot];
	char error[SERIALIZER_ERROR_MAX];
	SCRATCH_ARENA(&g_memory.transient);
	if(!WidgetAssetLoad(widget_manager->shared_data, NameText(file), &slot->asset, error))
	{
		LOG(LogWidget, Error, "The widget %s could not be read: %s", NameText(file), error);
		*slot = {};
		return 0;
	}
	slot->file = file;
	slot->ref_count = 1;
	PlatformFileWriteTime(NameText(file), &slot->write_time);
	WidgetAssetTakeTextures(widget_manager, slot, true);
	return free_slot;
}

global_f void
WidgetAssetRelease(engine_shared_data_t *shared_data, u32 handle)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	if(!widget_manager || (handle == 0) || (handle > widget_manager->max_assets) || NameIsNone(widget_manager->assets[handle].file))
	{
		return;
	}
	widget_asset_slot_t *slot = &widget_manager->assets[handle];
	if(slot->ref_count == 0)
	{
		LOG(LogWidget, Warning, "Let go of %s more times than it was taken", NameText(slot->file));
		return;
	}
	--slot->ref_count;
	if(slot->ref_count == 0)
	{
		WidgetAssetTakeTextures(widget_manager, slot, false); // they go with the level change too, if nobody else holds them
	}
}

global_f u32
WidgetAssetUnloadUnused(engine_shared_data_t *shared_data)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	u32 unloaded = 0;
	for(u32 handle = 1;
		widget_manager && (handle <= widget_manager->max_assets);
		++handle)
	{
		widget_asset_slot_t *slot = &widget_manager->assets[handle];
		if(!NameIsNone(slot->file) && (slot->ref_count == 0))
		{
			*slot = {};
			++unloaded;
		}
	}
	return unloaded;
}

/////////////
/// The widgets

global_f u64
WidgetManagerMemoryFor(u32 max_widgets, u32 max_assets)
{
	return (u64)(max_assets + 1) * sizeof(widget_asset_slot_t) + (u64)(max_widgets + 1) * sizeof(widget_t) +
	       (u64)max_widgets * sizeof(u32) + Kilobyte(4); // and what aligning each array may take
}

global_f b32
WidgetManagerInit(widget_manager_t *widget_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*widget_manager = {};
	widget_manager->shared_data = shared_data;
	config_Engine_t *config = CONFIG(shared_data, Engine);
	if(!config || !memory)
	{
		LOG(LogWidget, Error, "The widget manager has no configuration or no memory");
		return false;
	}
	u32 max_widgets = config->limits.max_widgets;
	u32 max_assets = config->limits.max_widget_assets;
	// push_size asserts when the arena is full: checked first, it fails softly.
	if(memory->used + WidgetManagerMemoryFor(max_widgets, max_assets) > memory->size)
	{
		LOG(LogWidget, Error, "The widget manager's sandbox has no room for %u widgets and %u assets", max_widgets, max_assets);
		return false;
	}
	widget_manager->assets = push_array_zeroed(memory, max_assets + 1, widget_asset_slot_t);
	widget_manager->widgets = push_array_zeroed(memory, max_widgets + 1, widget_t);
	widget_manager->roots = push_array_zeroed(memory, max_widgets, u32);
	widget_manager->max_widgets = max_widgets;
	widget_manager->max_assets = max_assets;
	widget_manager->event = EventManagerCreateEvent(SUBSYSTEM(shared_data, EventManager), (char*)"widget", EventOwner_Engine);
	return true;
}

internal_f widget_handle_t
WidgetHandleOf(widget_manager_t *widget_manager, u32 slot)
{
	widget_handle_t handle = {};
	handle.value = (widget_manager->widgets[slot].version << 16) | slot;
	return handle;
}

/* Its slot, 0 if the handle names nobody (another version, out of range, gone). */
internal_f u32
WidgetManagerSlot(widget_manager_t *widget_manager, widget_handle_t handle)
{
	u32 slot = handle.value & 0xFFFF;
	if(!widget_manager || (slot == 0) || (slot > widget_manager->max_widgets))
	{
		return 0;
	}
	widget_t *widget = &widget_manager->widgets[slot];
	return (widget->b_alive && (widget->version == (handle.value >> 16))) ? slot : 0;
}

global_f widget_t*
WidgetManagerFindWidget(widget_manager_t *widget_manager, widget_handle_t widget)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	return slot ? &widget_manager->widgets[slot] : 0;
}

global_f widget_handle_t
WidgetManagerHandleOf(widget_manager_t *widget_manager, widget_t *widget)
{
	return (widget_manager && widget && widget->b_alive) ? WidgetHandleOf(widget_manager, (u32)(widget - widget_manager->widgets)) : WIDGET_HANDLE_NONE;
}

global_f soft_asset_t
WidgetManagerBlueprint(widget_manager_t *widget_manager, widget_t *widget)
{
	return widget_manager->assets[widget->asset].asset.blueprint;
}

global_f b32
WidgetManagerIsAlive(widget_manager_t *widget_manager, widget_handle_t widget)
{
	return WidgetManagerSlot(widget_manager, widget) != 0;
}

/* The game's names -> its elements (when it is made, and when its asset is read again). */
internal_f void
WidgetResolveNames(widget_manager_t *widget_manager, widget_t *widget)
{
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	for(u32 idx = 0;
		idx < WIDGET_VALUES_MAX;
		++idx)
	{
		// What its blueprint set stays with its element, if it is still there.
		name_t name = widget->values[idx].set_by_name;
		widget->values[idx].element = NameIsNone(name) ? WIDGET_ELEMENTS_MAX : WidgetAssetFindElement(asset, NameText(name), NameSize(name));
	}
	for(u32 idx = 0;
		idx < widget->name_count;
		++idx)
	{
		widget_element_name_desc_t *name = &widget->names[idx];
		if(name->id >= WIDGET_IDS_MAX)
		{
			LOG(LogWidget, Error, "The id %u of %s is out of WIDGET_IDS_MAX", name->id, name->name);
			continue;
		}
		u32 element = WidgetAssetFindElement(asset, name->name, cstr_size(name->name));
		if(element == WIDGET_ELEMENTS_MAX)
		{
			LOG(LogWidget, Warning, "%s has no element %s", NameText(widget_manager->assets[widget->asset].file), name->name);
		}
		widget->values[name->id].element = element;
	}
	widget->hovered = 0;
}

internal_f void
WidgetSyncInside(widget_manager_t *widget_manager, u32 slot);

/* A widget of this file, with the ones it has inside. parent_slot 0 = a root; in a parent, in the element of the game's id parent_id or, if inside is not none, in the one of
 * that name. Its slot, 0 (logged) if it could not be made. */
internal_f u32
WidgetMake(widget_manager_t *widget_manager, name_t file, u32 parent_slot, u32 parent_id, name_t inside, widget_element_name_desc_t *names, u32 count)
{
	u32 slot = 0;
	for(u32 idx = 1;
		idx <= widget_manager->max_widgets;
		++idx)
	{
		if(!widget_manager->widgets[idx].b_alive)
		{
			slot = idx;
			break;
		}
	}
	if(!slot)
	{
		LOG(LogWidget, Error, "No room for another widget, %s (limits.max_widgets)", NameText(file));
		return 0;
	}
	u32 asset_handle = WidgetManagerTakeAsset(widget_manager, file);
	if(!asset_handle)
	{
		return 0;
	}

	widget_t *widget = &widget_manager->widgets[slot];
	u32 version = widget->version ? widget->version : 1;
	*widget = {};
	widget->b_alive = true;
	widget->version = version;
	widget->asset = asset_handle;
	widget->names = names;
	widget->name_count = names ? count : 0;
	widget->b_visible = true;
	widget->follow = ACTOR_HANDLE_NONE;
	WidgetResolveNames(widget_manager, widget);

	if(parent_slot)
	{
		// At the end of its parent's children: the later ones on top.
		widget->parent = parent_slot;
		widget->parent_id = parent_id;
		widget->inside = inside;
		u32 *link = &widget_manager->widgets[parent_slot].first_child;
		while(*link)
		{
			link = &widget_manager->widgets[*link].next_sibling;
		}
		*link = slot;
	}
	else
	{
		widget_manager->roots[widget_manager->root_count++] = slot;
	}
	WidgetSyncInside(widget_manager, slot);
	return slot;
}

global_f widget_handle_t
WidgetManagerSpawn(widget_manager_t *widget_manager, char *asset, widget_handle_t parent, u32 parent_id,
                   widget_element_name_desc_t *names, u32 count)
{
	if(!widget_manager || !asset)
	{
		return WIDGET_HANDLE_NONE;
	}
	u32 parent_slot = 0;
	if(parent.value != 0)
	{
		parent_slot = WidgetManagerSlot(widget_manager, parent);
		widget_t *parent_widget = parent_slot ? &widget_manager->widgets[parent_slot] : 0;
		if(!parent_widget || (parent_id >= WIDGET_IDS_MAX) || (parent_widget->values[parent_id].element == WIDGET_ELEMENTS_MAX))
		{
			LOG(LogWidget, Error, "WidgetManagerSpawn: %s has no parent there (gone, or an element it did not name)", asset);
			return WIDGET_HANDLE_NONE;
		}
	}
	name_t file = NameFromText(SUBSYSTEM(widget_manager->shared_data, StringTable), asset);
	u32 slot = !NameIsNone(file) ? WidgetMake(widget_manager, file, parent_slot, parent_id, NAME_NONE, names, count) : 0;
	return slot ? WidgetHandleOf(widget_manager, slot) : WIDGET_HANDLE_NONE;
}

internal_f void
WidgetDestroySlot(widget_manager_t *widget_manager, u32 slot)
{
	widget_t *widget = &widget_manager->widgets[slot];
	while(widget->first_child)
	{
		WidgetDestroySlot(widget_manager, widget->first_child); // it unlinks itself
	}

	if(widget->parent)
	{
		u32 *link = &widget_manager->widgets[widget->parent].first_child;
		while(*link && (*link != slot))
		{
			link = &widget_manager->widgets[*link].next_sibling;
		}
		if(*link)
		{
			*link = widget->next_sibling;
		}
	}
	else
	{
		for(u32 idx = 0;
			idx < widget_manager->root_count;
			++idx)
		{
			if(widget_manager->roots[idx] == slot)
			{
				for(u32 next = idx + 1;
					next < widget_manager->root_count;
					++next)
				{
					widget_manager->roots[next - 1] = widget_manager->roots[next];
				}
				--widget_manager->root_count;
				break;
			}
		}
	}

	for(u32 idx = 0;
		idx < WIDGET_VALUES_MAX;
		++idx)
	{
		AssetManagerRelease(widget_manager->shared_data, AssetType_Texture, widget->values[idx].texture);
	}
	AssetManagerRelease(widget_manager->shared_data, AssetType_Widget, widget->asset);
	u32 version = widget->version + 1;
	*widget = {};
	widget->version = (version & 0xFFFF) ? (version & 0xFFFF) : 1; // a handle of before names nobody from now on
}

/////////////
/// The ones inside, that its asset says

/** The element of its parent where it is, WIDGET_ELEMENTS_MAX if the parent's asset has it no more. */
internal_f u32
WidgetPlaceInParent(widget_manager_t *widget_manager, widget_t *child)
{
	widget_t *parent = &widget_manager->widgets[child->parent];
	if(NameIsNone(child->inside))
	{
		return parent->values[child->parent_id].element;
	}
	return WidgetAssetFindElement(&widget_manager->assets[parent->asset].asset, NameText(child->inside), NameSize(child->inside));
}

/** The one that this element has inside, 0 if none. */
internal_f u32
WidgetFindInside(widget_manager_t *widget_manager, u32 slot, name_t element)
{
	for(u32 child = widget_manager->widgets[slot].first_child;
		child;
		child = widget_manager->widgets[child].next_sibling)
	{
		if(!NameIsNone(element) && NameEquals(widget_manager->widgets[child].inside, element))
		{
			return child;
		}
	}
	return 0;
}

/* The ones inside are the ones its asset says: when it is made, and when its file is read again. */
internal_f void
WidgetSyncInside(widget_manager_t *widget_manager, u32 slot)
{
	widget_t *widget = &widget_manager->widgets[slot];
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;

	// The ones it says no more, or that are of another file now, go.
	u32 next = 0;
	for(u32 child = widget->first_child;
		child;
		child = next)
	{
		widget_t *it = &widget_manager->widgets[child];
		next = it->next_sibling;
		if(NameIsNone(it->inside))
		{
			continue;
		}
		u32 element = WidgetPlaceInParent(widget_manager, it);
		if((element == WIDGET_ELEMENTS_MAX) || (asset->elements[element].type != WidgetElement_Widget) ||
		   !NameEquals(asset->elements[element].widget.path, widget_manager->assets[it->asset].file))
		{
			WidgetDestroySlot(widget_manager, child);
		}
	}

	// And the ones that are not there yet are made.
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		widget_element_t *element = &asset->elements[idx];
		name_t file = element->widget.path;
		if((element->type != WidgetElement_Widget) || NameIsNone(file) || WidgetFindInside(widget_manager, slot, element->name))
		{
			continue;
		}

		// One that it is in, or itself, would never end.
		b32 b_in_itself = false;
		for(u32 at = slot;
			at;
			at = widget_manager->widgets[at].parent)
		{
			b_in_itself = b_in_itself || NameEquals(widget_manager->assets[widget_manager->widgets[at].asset].file, file);
		}
		if(b_in_itself)
		{
			LOG(LogWidget, Error, "%s is inside itself, in the element %s of %s: that one is not made", NameText(file), NameText(element->name),
			    NameText(widget_manager->assets[widget->asset].file));
			continue;
		}
		WidgetMake(widget_manager, file, slot, 0, element->name, 0, 0);
	}
}

global_f widget_handle_t
WidgetManagerInside(widget_manager_t *widget_manager, widget_handle_t widget, char *element)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	widget_asset_t *asset = slot ? &widget_manager->assets[widget_manager->widgets[slot].asset].asset : 0;
	u32 found = (asset && element) ? WidgetAssetFindElement(asset, element, cstr_size(element)) : WIDGET_ELEMENTS_MAX;
	u32 inside = (found < WIDGET_ELEMENTS_MAX) ? WidgetFindInside(widget_manager, slot, asset->elements[found].name) : 0;
	return inside ? WidgetHandleOf(widget_manager, inside) : WIDGET_HANDLE_NONE;
}

global_f void
WidgetManagerDestroy(widget_manager_t *widget_manager, widget_handle_t widget)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	if(slot)
	{
		WidgetDestroySlot(widget_manager, slot);
	}
}

global_f void
WidgetManagerClear(widget_manager_t *widget_manager)
{
	while(widget_manager && (widget_manager->root_count > 0))
	{
		WidgetDestroySlot(widget_manager, widget_manager->roots[widget_manager->root_count - 1]);
	}
}

/** If the game's table has this id, also if the asset has no such element. */
internal_f b32
WidgetIdIsTheGames(widget_t *widget, u32 id)
{
	for(u32 idx = 0;
		idx < widget->name_count;
		++idx)
	{
		if(widget->names[idx].id == id)
		{
			return true;
		}
	}
	return false;
}

global_f widget_value_t*
WidgetManagerElementValue(widget_manager_t *widget_manager, widget_t *widget, name_t element)
{
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	u32 found = NameIsNone(element) ? WIDGET_ELEMENTS_MAX : WidgetAssetFindElement(asset, NameText(element), NameSize(element));
	if(found == WIDGET_ELEMENTS_MAX)
	{
		return 0;
	}

	// It has a place already: the game's, or one of before.
	widget_value_t *free_value = 0;
	for(u32 idx = 0;
		idx < WIDGET_VALUES_MAX;
		++idx)
	{
		widget_value_t *value = &widget->values[idx];
		if(value->element == found)
		{
			return value;
		}
		// Free: nobody's, or of an element that the asset does not have any more.
		if((value->element == WIDGET_ELEMENTS_MAX) && !WidgetIdIsTheGames(widget, idx) && (!free_value || NameIsNone(value->set_by_name)))
		{
			free_value = value;
		}
	}
	if(!free_value)
	{
		LOG(LogWidget, Error, "%s has no room for what is set on %s (WIDGET_VALUES_MAX)", NameText(widget_manager->assets[widget->asset].file), NameText(element));
		return 0;
	}
	*free_value = {};
	free_value->set_by_name = element;
	free_value->element = found;
	return free_value;
}

/** This number of the element now (none = of the whole widget), changed if b_set. False if there is no such element. */
internal_f b32
WidgetAnimatedNumber(widget_manager_t *widget_manager, widget_t *widget, name_t element, u32 what, b32 b_set, f32 *number)
{
	widget_value_t *value = NameIsNone(element) ? 0 : WidgetManagerElementValue(widget_manager, widget, element);
	if((!NameIsNone(element) && !value) || (NameIsNone(element) && (what == WidgetAnimated_Value)))
	{
		return false;
	}
	widget_shift_t *shift = value ? &value->shift : &widget->shift;
	if(what == WidgetAnimated_Opacity)
	{
		shift->transparency = b_set ? (1.0f - F32Clamp(*number, 0.0f, 1.0f)) : shift->transparency;
		*number = 1.0f - shift->transparency;
		return true;
	}
	f32 *at = (what == WidgetAnimated_X) ? &shift->x : (what == WidgetAnimated_Y) ? &shift->y : &value->value;
	*at = b_set ? *number : *at;
	*number = *at;
	if(b_set && (what == WidgetAnimated_Value))
	{
		value->b_value = true;
	}
	return true;
}

global_f b32
WidgetManagerAnimate(widget_manager_t *widget_manager, widget_t *widget, name_t element, u32 what, f32 from, f32 to, f32 seconds)
{
	// One of the same going on: this one takes its place, from where it is.
	widget_motion_t *motion = 0;
	for(u32 idx = 0;
		idx < widget->motion_count;
		++idx)
	{
		widget_motion_t *it = &widget->motions[idx];
		if((it->what == what) && NameEquals(it->element, element))
		{
			motion = it;
			WidgetAnimatedNumber(widget_manager, widget, element, what, false, &from);
		}
	}
	char *file = NameText(widget_manager->assets[widget->asset].file);

	// The timeline it plays was moving it: not any more, and it goes on from there too.
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	for(u32 idx = 0;
		!NameIsNone(widget->playing.timeline) && (idx < asset->track_count);
		++idx)
	{
		widget_track_t *track = &asset->tracks[idx];
		u32 bit = 1u << idx;
		if((track->what == what) && NameEquals(track->element, element) && NameEquals(track->timeline, widget->playing.timeline) && !(widget->playing.left_tracks & bit))
		{
			widget->playing.left_tracks |= bit;
			WidgetAnimatedNumber(widget_manager, widget, element, what, false, &from);
		}
	}
	if(!motion && (widget->motion_count == WIDGET_MOTIONS_MAX))
	{
		LOG(LogWidget, Error, "%s moves %u things already, no more fit (WIDGET_MOTIONS_MAX)", file, WIDGET_MOTIONS_MAX);
		return false;
	}

	// Where it begins, now: it is not seen where it was for a frame.
	if(!WidgetAnimatedNumber(widget_manager, widget, element, what, true, &from))
	{
		LOG(LogWidget, Warning, "%s has no element \"%s\" to be animated", file, NameIsNone(element) ? (char*)"" : NameText(element));
		return false;
	}
	if(!motion)
	{
		motion = &widget->motions[widget->motion_count++];
	}
	*motion = {};
	motion->element = element;
	motion->what = what;
	motion->from = from;
	motion->to = to;
	motion->seconds = seconds;
	return true;
}

/** Everything that is moving in a widget, one frame more. */
internal_f void
WidgetAdvanceMotions(widget_manager_t *widget_manager, widget_t *widget, f32 dt)
{
	for(u32 idx = widget->motion_count;
		idx > 0;
		--idx)
	{
		widget_motion_t *motion = &widget->motions[idx - 1];
		motion->at += dt;
		b32 b_over = (motion->at >= motion->seconds);
		f32 part = b_over ? 1.0f : (motion->at / motion->seconds);
		part = part * part * (3.0f - 2.0f * part); // slower at both ends
		f32 number = b_over ? motion->to : (motion->from + (motion->to - motion->from) * part);

		// It is there already, or its element is not in the asset any more: another one takes its place.
		if(!WidgetAnimatedNumber(widget_manager, widget, motion->element, motion->what, true, &number) || b_over)
		{
			*motion = widget->motions[--widget->motion_count];
		}
	}
}

/** What the timeline it plays says now, on everything it moves. */
internal_f void
WidgetApplyTimeline(widget_manager_t *widget_manager, widget_t *widget, widget_timeline_t *timeline)
{
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	f32 second = widget->playing.b_backwards ? (timeline->seconds - widget->playing.at) : widget->playing.at;
	for(u32 idx = 0;
		idx < asset->track_count;
		++idx)
	{
		widget_track_t *track = &asset->tracks[idx];
		if(NameEquals(track->timeline, timeline->name) && !(widget->playing.left_tracks & (1u << idx)))
		{
			f32 number = WidgetTrackNumberAt(track, second);
			WidgetAnimatedNumber(widget_manager, widget, track->element, track->what, true, &number);
		}
	}
}

/** The timeline it plays, one frame more. Its end is said to its blueprint. */
internal_f void
WidgetAdvanceTimeline(widget_manager_t *widget_manager, widget_t *widget, f32 dt)
{
	if(NameIsNone(widget->playing.timeline))
	{
		return;
	}
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	u32 found = WidgetAssetFindTimeline(asset, widget->playing.timeline);
	if(found == WIDGET_TIMELINES_MAX)
	{
		widget->playing = {}; // its file was saved without it
		return;
	}
	widget_timeline_t *timeline = &asset->timelines[found];
	widget->playing.at += dt;
	b32 b_over = (widget->playing.at >= timeline->seconds);
	if(b_over && timeline->b_loop)
	{
		widget->playing.at -= timeline->seconds * F32Floor(widget->playing.at / timeline->seconds);
		b_over = false;
	}
	widget->playing.at = b_over ? timeline->seconds : widget->playing.at;
	WidgetApplyTimeline(widget_manager, widget, timeline);
	if(b_over)
	{
		widget->playing = {};
		OnWidgetTimelineEnd(widget_manager->shared_data, widget, timeline->name);
	}
}

global_f b32
WidgetManagerPlayTimeline(widget_manager_t *widget_manager, widget_handle_t handle, char *name, b32 b_backwards)
{
	u32 slot = WidgetManagerSlot(widget_manager, handle);
	if(!slot)
	{
		return false;
	}
	widget_t *widget = &widget_manager->widgets[slot];
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	name_t timeline_name = name ? NameFromText(SUBSYSTEM(widget_manager->shared_data, StringTable), name) : NAME_NONE;
	u32 found = NameIsNone(timeline_name) ? WIDGET_TIMELINES_MAX : WidgetAssetFindTimeline(asset, timeline_name);
	if(found == WIDGET_TIMELINES_MAX)
	{
		LOG(LogWidget, Warning, "%s has no timeline \"%s\"", NameText(widget_manager->assets[widget->asset].file), name ? name : (char*)"");
		return false;
	}

	// The same one the other way: back from where it is, not from the end.
	widget_timeline_t *timeline = &asset->timelines[found];
	b32 b_back = NameEquals(widget->playing.timeline, timeline->name) && ((widget->playing.b_backwards != 0) != (b_backwards != 0));
	f32 at = b_back ? F32Clamp(timeline->seconds - widget->playing.at, 0.0f, timeline->seconds) : 0.0f;
	widget->playing = {};
	widget->playing.timeline = timeline->name;
	widget->playing.at = at;
	widget->playing.b_backwards = b_backwards;

	// What was moving its numbers stops: this one began later.
	for(u32 idx = 0;
		idx < asset->track_count;
		++idx)
	{
		widget_track_t *track = &asset->tracks[idx];
		for(u32 motion = widget->motion_count;
			(motion > 0) && NameEquals(track->timeline, timeline->name);
			--motion)
		{
			widget_motion_t *it = &widget->motions[motion - 1];
			if((it->what == track->what) && NameEquals(it->element, track->element))
			{
				*it = widget->motions[--widget->motion_count];
			}
		}
	}
	WidgetApplyTimeline(widget_manager, widget, timeline); // now: it is not seen where it was for a frame
	return true;
}

global_f b32
WidgetManagerStopTimeline(widget_manager_t *widget_manager, widget_handle_t handle)
{
	u32 slot = WidgetManagerSlot(widget_manager, handle);
	b32 b_playing = slot && !NameIsNone(widget_manager->widgets[slot].playing.timeline);
	if(b_playing)
	{
		widget_manager->widgets[slot].playing = {};
	}
	return b_playing;
}

global_f b32
WidgetManagerIsPlayingTimeline(widget_manager_t *widget_manager, widget_handle_t handle, char *timeline)
{
	u32 slot = WidgetManagerSlot(widget_manager, handle);
	name_t playing = slot ? widget_manager->widgets[slot].playing.timeline : NAME_NONE;
	return !NameIsNone(playing) && (!timeline || cstr_compare(NameText(playing), timeline));
}

/* What the game set on its element id, 0 if the widget is gone or it named no element id. */
internal_f widget_value_t*
WidgetManagerValue(widget_manager_t *widget_manager, widget_handle_t handle, u32 id)
{
	u32 slot = WidgetManagerSlot(widget_manager, handle);
	if(!slot || (id >= WIDGET_IDS_MAX))
	{
		return 0;
	}
	widget_value_t *value = &widget_manager->widgets[slot].values[id];
	return ((value->element != WIDGET_ELEMENTS_MAX) && NameIsNone(value->set_by_name)) ? value : 0;
}

global_f void
WidgetValueSetText(widget_value_t *value, char *text)
{
	u32 length = text ? cstr_size(text) : 0;
	length = (length < WIDGET_TEXT_MAX) ? length : (WIDGET_TEXT_MAX - 1);
	bytes_copy(value->text, text, length);
	value->text[length] = 0;
	value->b_text = true;
}

global_f b32
WidgetManagerSetText(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *text)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	WidgetValueSetText(value, text);
	return true;
}

global_f b32
WidgetManagerSetTextLetters(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, u32 letters)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	value->letters = letters;
	value->b_letters = true;
	return true;
}

global_f b32
WidgetManagerSetImage(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *texture)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	engine_shared_data_t *shared_data = widget_manager->shared_data;
	u32 taken = 0;
	if(texture)
	{
		name_t path = NameFromText(SUBSYSTEM(shared_data, StringTable), texture);
		name_t file = !NameIsNone(path) ? AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), path, AssetType_Texture) : NAME_NONE;
		taken = !NameIsNone(file) ? AssetManagerTexture(SUBSYSTEM(shared_data, AssetManager), file) : 0;
	}
	// The new one before letting go of the old one: the same texture again is not unloaded in between.
	AssetManagerRelease(shared_data, AssetType_Texture, value->texture);
	value->texture = taken;
	return true;
}

global_f b32
WidgetManagerSetValue(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, f32 to)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	value->value = to;
	value->b_value = true;
	return true;
}

global_f b32
WidgetManagerSetColor(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, color_t color)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	value->color = color;
	value->b_color = true;
	return true;
}

global_f b32
WidgetManagerSetVisible(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, b32 b_visible)
{
	widget_value_t *value = WidgetManagerValue(widget_manager, widget, id);
	if(!value)
	{
		return false;
	}
	value->b_visible = b_visible;
	value->b_visible_set = true;
	return true;
}

global_f b32
WidgetManagerSetWidgetVisible(widget_manager_t *widget_manager, widget_handle_t widget, b32 b_visible)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	if(!slot)
	{
		return false;
	}
	widget_t *it = &widget_manager->widgets[slot];
	if(b_visible && !it->b_visible)
	{
		// Seen again as it is, not as the animation that took it away left it.
		it->shift = {};
		for(u32 idx = it->motion_count;
			idx > 0;
			--idx)
		{
			if(NameIsNone(it->motions[idx - 1].element))
			{
				it->motions[idx - 1] = it->motions[--it->motion_count];
			}
		}
	}
	it->b_visible = b_visible;
	return true;
}

global_f b32
WidgetManagerSetZOrder(widget_manager_t *widget_manager, widget_handle_t widget, s32 z_order)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	if(!slot)
	{
		return false;
	}
	widget_manager->widgets[slot].z_order = z_order;
	return true;
}

global_f b32
WidgetManagerSetPosition(widget_manager_t *widget_manager, widget_handle_t widget, f32 x, f32 y)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	if(!slot)
	{
		return false;
	}
	widget_manager->widgets[slot].x = x;
	widget_manager->widgets[slot].y = y;
	return true;
}

global_f b32
WidgetManagerFollowActor(widget_manager_t *widget_manager, widget_handle_t widget, actor_handle_t actor, vec3_t offset)
{
	u32 slot = WidgetManagerSlot(widget_manager, widget);
	if(!slot)
	{
		return false;
	}
	widget_manager->widgets[slot].follow = actor;
	widget_manager->widgets[slot].follow_offset = offset;
	return true;
}

global_f u32
WidgetManagerEvent(widget_manager_t *widget_manager)
{
	return widget_manager ? widget_manager->event : 0;
}

/////////////
/// Building

/* opacity: 1 = as it is. */
internal_f ui_color_t
WidgetColorToUI(color_t color, f32 opacity)
{
	color.a *= opacity;
	f32 channels[4] = { color.r, color.g, color.b, color.a };
	u32 bytes[4] = {};
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		f32 channel = (channels[idx] < 0.0f) ? 0.0f : ((channels[idx] > 1.0f) ? 1.0f : channels[idx]);
		bytes[idx] = (u32)(channel * 255.0f + 0.5f);
	}
	return UI_COLOR(bytes[0], bytes[1], bytes[2], bytes[3]);
}

/** A colour of the UI, less seen. */
internal_f ui_color_t
WidgetFadeUIColor(ui_color_t color, f32 opacity)
{
	u32 alpha = (u32)((f32)(color >> 24) * opacity + 0.5f);
	return (color & 0x00FFFFFF) | (alpha << 24);
}

/* How an element is this frame: the asset's, with what the game set over it. */
struct widget_element_look_t
{
	color_t color;
	char *text;
	u32 text_length;
	u32 letters; // of the text, shown
	u32 texture;
	f32 value;
	b32 b_visible;
	f32 opacity;          // of it and of the ones it is in
	widget_shift_t shift; // its own
};

/* What a widget needs from the frame to tick. */
struct widget_frame_t
{
	ui_state_t *ui;
	camera_t *camera;
	actor_manager_t *actor_manager;
	u32 view_width;
	u32 view_height;
	f32 scale;
	f32 dt;
};

internal_f void
WidgetTick(widget_manager_t *widget_manager, u32 slot, widget_frame_t *frame, ui_rect_t area, f32 opacity, b32 b_build);

/* Where the widget's events go, and what it set (0: the asset as it is, the tool's preview). */
struct widget_build_target_t
{
	widget_manager_t *widget_manager;
	widget_t *widget;
	u32 slot;
	widget_frame_t *frame;      // the widgets inside tick with it
	widget_moment_t *moment;    // without a widget: how its elements are
	widget_insides_t *insides;  // without a widget: the ones inside, 0 = they are not drawn
	u32 depth;                  // ... and in how many this one is
	u32 value_of_element[WIDGET_ELEMENTS_MAX]; // where what was set on each element is (widget_t::values), WIDGET_ID_NONE if nothing was
};

internal_f widget_element_look_t
WidgetElementLook(widget_asset_t *asset, u32 *textures, u32 idx, widget_build_target_t *target)
{
	widget_element_t *element = &asset->elements[idx];
	widget_element_look_t look = {};
	look.color = element->color;
	look.text = !NameIsNone(element->text) ? NameText(element->text) : 0;
	look.text_length = NameSize(element->text);
	look.letters = look.text_length;
	look.texture = textures ? textures[idx] : 0;
	look.value = element->value;
	look.b_visible = element->b_visible;
	look.opacity = 1.0f;
	if(target && target->moment)
	{
		look.shift = target->moment->shifts[idx];
		look.value = target->moment->b_values[idx] ? target->moment->values[idx] : look.value;
	}
	u32 place = (target && target->widget) ? target->value_of_element[idx] : WIDGET_ID_NONE;
	if(place != WIDGET_ID_NONE)
	{
		widget_value_t *value = &target->widget->values[place];
		if(value->b_color)
		{
			look.color = value->color;
		}
		if(value->b_text)
		{
			look.text = value->text;
			look.text_length = cstr_size(value->text);
			look.letters = look.text_length;
		}
		if(value->b_letters && (value->letters < look.letters))
		{
			look.letters = value->letters;
		}
		if(value->texture)
		{
			look.texture = value->texture;
		}
		if(value->b_value)
		{
			look.value = value->value;
		}
		if(value->b_visible_set)
		{
			look.b_visible = value->b_visible;
		}
		look.shift = value->shift;
	}
	return look;
}

internal_f void
WidgetSendEvent(widget_build_target_t *target, u32 element, u32 type)
{
	widget_event_t payload = {};
	payload.widget = WidgetHandleOf(target->widget_manager, target->slot);
	u32 place = target->value_of_element[element];
	b32 b_named = (place != WIDGET_ID_NONE) && NameIsNone(target->widget->values[place].set_by_name);
	payload.id = b_named ? place : WIDGET_ID_NONE;
	payload.type = type;
	engine_shared_data_t *shared_data = target->widget_manager->shared_data;

	// To its blueprint, that begins with the next frame, and to whoever listens to the widgets (who may destroy it).
	if(type == WidgetEvent_Clicked)
	{
		widget_manager_t *widget_manager = target->widget_manager;
		name_t button = widget_manager->assets[target->widget->asset].asset.elements[element].name;
		OnWidgetButton(shared_data, target->widget, button);

		// And to the ones it is in, each with the element of its own that it comes from.
		widget_t *child = target->widget;
		while(child->parent != 0)
		{
			widget_t *parent = &widget_manager->widgets[child->parent];
			u32 place = WidgetPlaceInParent(widget_manager, child);
			name_t from = (place < WIDGET_ELEMENTS_MAX) ? widget_manager->assets[parent->asset].asset.elements[place].name : NAME_NONE;
			OnWidgetChildButton(shared_data, parent, from, button);
			child = parent;
		}
	}
	EventManagerBroadcast(SUBSYSTEM(shared_data, EventManager), target->widget_manager->event, &payload);
}

/* A label: its text in a line, or in as many as it needs if it does not fit in one and the label is tall enough for more (the ones past its
 * height are not seen). The first one is the element's box; they are cut with the whole text, also when only some letters are shown. */
internal_f void
WidgetBuildLabel(ui_state_t *ui, widget_element_t *element, widget_element_look_t *look, char *key, ui_rect_t rect, f32 scale, u32 flags)
{
	f32 text_scale = (f32)element->text_scale * scale;
	font_t *font = UI_STACK_TOP(ui, font);
	f32 line_height = font ? FontLineHeight(font) * text_scale : 0.0f;
	u32 lines_max = (line_height > 0.0f) ? (u32)((rect.y1 - rect.y0) / line_height) : 1;
	f32 width = (rect.x1 - rect.x0) / ((text_scale > 0.0f) ? text_scale : 1.0f);

	// How many it takes, to center them all in its height.
	u32 lines = 1;
	if(font && (lines_max > 1) && (FontTextWidth(font, look->text, look->text_length) > width))
	{
		u32 from = FontFitWords(font, look->text, look->text_length, width);
		while((from < look->text_length) && (lines < lines_max))
		{
			from += FontFitWords(font, look->text + from, look->text_length - from, width);
			++lines;
		}
	}

	u32 from = 0;
	f32 y = rect.y0 + F32Floor(((rect.y1 - rect.y0) - line_height * (f32)lines) * 0.5f);
	for(u32 idx = 0;
		idx < lines;
		++idx)
	{
		ui_rect_t line = rect;
		u32 length = look->text_length;
		if(lines > 1)
		{
			line.y0 = y + line_height * (f32)idx;
			line.y1 = line.y0 + line_height;
			length = FontFitWords(font, look->text + from, look->text_length - from, width);
		}
		u32 shown = (look->letters > from) ? (look->letters - from) : 0;
		ui_box_t *box = UIBuildBoxAt(ui, flags, (idx == 0) ? key : (char*)"", line);
		box->text_color = WidgetColorToUI(look->color, look->opacity);
		box->text_scale = text_scale;
		box->text_padding = 0.0f;
		UIBoxSetText(ui, box, look->text + from, (shown < length) ? shown : length);
		from += length;
	}
}

internal_f void
WidgetBuildInside(ui_state_t *ui, name_t file, widget_build_target_t *target, u32 key_seed, ui_rect_t area, f32 scale, f32 opacity, u32 extra_flags);

/* The elements of an asset laid out in area and, if b_build, built: rects, whether each one is shown and how much (opacity: of the widget). A button's mouse becomes the
 * target's events. */
internal_f void
WidgetBuildElements(ui_state_t *ui, widget_asset_t *asset, u32 *textures, widget_build_target_t *target, u32 key_seed, ui_rect_t area,
                    f32 scale, f32 opacity, b32 b_build, u32 extra_flags, ui_rect_t *out_rects, b32 *out_shown, f32 *out_opacity)
{
	WidgetAssetLayout(asset, area, scale, out_rects);
	f32 shift_x[WIDGET_ELEMENTS_MAX]; // pixels each one is moved, with the ones it is in
	f32 shift_y[WIDGET_ELEMENTS_MAX];
	u32 hovered = 0;
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		widget_element_t *element = &asset->elements[idx];
		widget_element_look_t look = WidgetElementLook(asset, textures, idx, target);
		u32 parent = asset->parent_of[idx];

		// Where the animations left it: with what is in it. Whole pixels, its texts stay sharp.
		b32 b_inside = (parent != WIDGET_NO_PARENT);
		shift_x[idx] = (b_inside ? shift_x[parent] : 0.0f) + look.shift.x * scale;
		shift_y[idx] = (b_inside ? shift_y[parent] : 0.0f) + look.shift.y * scale;
		f32 move_x = F32Floor(shift_x[idx] + 0.5f);
		f32 move_y = F32Floor(shift_y[idx] + 0.5f);
		out_rects[idx].x0 += move_x;
		out_rects[idx].x1 += move_x;
		out_rects[idx].y0 += move_y;
		out_rects[idx].y1 += move_y;
		look.opacity = (b_inside ? out_opacity[parent] : opacity) * (1.0f - look.shift.transparency);
		out_opacity[idx] = look.opacity;

		// One that is not seen at all is not there: its buttons are not pressed.
		ui_rect_t rect = out_rects[idx];
		b32 b_shown = look.b_visible && (look.opacity > 0.0f) && (!b_inside || out_shown[parent]);
		out_shown[idx] = b_shown;

		// Another widget, here: over the elements before it and under the ones after it. In the game it ticks, also if it is not seen.
		if(element->type == WidgetElement_Widget)
		{
			u32 inside = target->widget ? WidgetFindInside(target->widget_manager, target->slot, element->name) : 0;
			if(inside)
			{
				WidgetTick(target->widget_manager, inside, target->frame, rect, look.opacity, b_build && b_shown);
			}
			else if(!target->widget && b_build && b_shown)
			{
				WidgetBuildInside(ui, element->widget.path, target, key_seed * WIDGET_ELEMENTS_MAX + idx + 1, rect, scale, look.opacity, extra_flags);
			}
			continue;
		}
		if(!b_build || !b_shown)
		{
			continue;
		}

		char key[48];
		text_format(key, sizeof(key), (char*)"###widget_%u_%u", key_seed, idx);
		ui_color_t color = WidgetColorToUI(look.color, look.opacity);
		if(element->type == WidgetElement_Panel)
		{
			ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | extra_flags, key, rect);
			box->background_color = color;
		}
		else if(element->type == WidgetElement_Image)
		{
			ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_DrawImage | UIBoxFlag_NoMouse | extra_flags, key, rect);
			UIBoxSetImage(box, look.texture, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, color);
		}
		else if(element->type == WidgetElement_Label)
		{
			u32 flags = UIBoxFlag_DrawText | UIBoxFlag_NoMouse | (element->b_center_text ? UIBoxFlag_TextCenterX : 0) | extra_flags;
			WidgetBuildLabel(ui, element, &look, key, rect, scale, flags);
		}
		else if(element->type == WidgetElement_Button)
		{
			u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawHotEffects | UIBoxFlag_DrawText | UIBoxFlag_TextCenterX | extra_flags;
			flags |= look.texture ? UIBoxFlag_DrawImage : UIBoxFlag_DrawBackground;
			ui_box_t *box = UIBuildBoxAt(ui, flags, key, rect);
			box->background_color = color;
			UIBoxSetImage(box, look.texture, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, look.texture ? color : UI_COLOR(255, 255, 255, 255));
			box->text_color = WidgetFadeUIColor(box->text_color, look.opacity);
			box->text_scale = (f32)element->text_scale * scale;
			UIBoxSetText(ui, box, look.text, look.text_length);
			ui_signal_t signal = UISignalFromBox(ui, box);
			if(target && target->widget)
			{
				if(signal.b_hovering)
				{
					hovered |= (1u << idx);
				}
				if(signal.b_clicked)
				{
					WidgetSendEvent(target, idx, WidgetEvent_Clicked);
				}
			}
		}
		else if(element->type == WidgetElement_ProgressBar)
		{
			ui_box_t *back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse | extra_flags, key, rect);
			back->background_color = WidgetColorToUI(element->back_color, look.opacity);
			f32 filled = (look.value < 0.0f) ? 0.0f : ((look.value > 1.0f) ? 1.0f : look.value);
			ui_rect_t fill = rect;
			fill.x1 = rect.x0 + F32Floor((rect.x1 - rect.x0) * filled + 0.5f); // whole pixels: no blurred edge
			ui_box_t *bar = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, (char*)"", fill);
			bar->background_color = color;
		}
	}

	// The mouse came over a button, or left it (also by it not being shown).
	if(target && target->widget)
	{
		u32 before = target->widget->hovered;
		for(u32 idx = 0;
			idx < asset->element_count;
			++idx)
		{
			u32 bit = 1u << idx;
			if((hovered & bit) && !(before & bit))
			{
				WidgetSendEvent(target, idx, WidgetEvent_HoverBegin);
			}
			else if(!(hovered & bit) && (before & bit))
			{
				WidgetSendEvent(target, idx, WidgetEvent_HoverEnd);
			}
		}
		target->widget->hovered = hovered;
	}
}

global_f void
WidgetAssetMomentAt(widget_asset_t *asset, u32 timeline, f32 second, widget_moment_t *out_moment)
{
	*out_moment = {};
	for(u32 idx = 0;
		(timeline < asset->timeline_count) && (idx < asset->track_count);
		++idx)
	{
		widget_track_t *track = &asset->tracks[idx];
		u32 element = NameIsNone(track->element) ? WIDGET_ELEMENTS_MAX : WidgetAssetFindElement(asset, NameText(track->element), NameSize(track->element));
		if(!NameEquals(track->timeline, asset->timelines[timeline].name) || (track->key_count == 0) || (!NameIsNone(track->element) && (element == WIDGET_ELEMENTS_MAX)))
		{
			continue;
		}
		f32 number = WidgetTrackNumberAt(track, second);
		widget_shift_t *shift = NameIsNone(track->element) ? &out_moment->whole : &out_moment->shifts[element];
		if(track->what == WidgetAnimated_Opacity)
		{
			shift->transparency = 1.0f - F32Clamp(number, 0.0f, 1.0f);
		}
		else if(track->what == WidgetAnimated_X)
		{
			shift->x = number;
		}
		else if(track->what == WidgetAnimated_Y)
		{
			shift->y = number;
		}
		else if(element != WIDGET_ELEMENTS_MAX)
		{
			out_moment->b_values[element] = true;
			out_moment->values[element] = number;
		}
	}
}

global_f widget_inside_t*
WidgetInsidesFind(widget_insides_t *insides, name_t file)
{
	for(u32 idx = 0;
		insides && (idx < insides->count);
		++idx)
	{
		if(NameEquals(insides->items[idx].file, file))
		{
			return &insides->items[idx];
		}
	}
	return 0;
}

/* The widget that an element has inside, without a manager: as its asset is. */
internal_f void
WidgetBuildInside(ui_state_t *ui, name_t file, widget_build_target_t *target, u32 key_seed, ui_rect_t area, f32 scale, f32 opacity, u32 extra_flags)
{
	widget_inside_t *inside = WidgetInsidesFind(target->insides, file);
	if(!inside || (target->depth >= WIDGET_INSIDES_DEPTH_MAX))
	{
		return;
	}
	widget_build_target_t inside_target = {};
	inside_target.insides = target->insides;
	inside_target.depth = target->depth + 1;
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	b32 shown[WIDGET_ELEMENTS_MAX];
	f32 opacities[WIDGET_ELEMENTS_MAX];
	WidgetBuildElements(ui, &inside->asset, inside->textures, &inside_target, key_seed, area, scale, opacity, true, extra_flags, rects, shown, opacities);
}

global_f void
WidgetAssetBuild(ui_state_t *ui, widget_asset_t *asset, u32 *textures, ui_rect_t area, f32 scale, u32 key_seed, u32 extra_flags,
                 widget_moment_t *moment, widget_insides_t *insides)
{
	// At a moment: the whole of it is moved here, each element where it is built.
	widget_build_target_t target = {};
	target.moment = moment;
	target.insides = insides;
	widget_shift_t whole = moment ? moment->whole : widget_shift_t{};
	f32 move_x = F32Floor(whole.x * scale + 0.5f);
	f32 move_y = F32Floor(whole.y * scale + 0.5f);
	area = { area.x0 + move_x, area.y0 + move_y, area.x1 + move_x, area.y1 + move_y };
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	b32 shown[WIDGET_ELEMENTS_MAX];
	f32 opacity[WIDGET_ELEMENTS_MAX];
	WidgetBuildElements(ui, asset, textures, &target, key_seed, area, scale, 1.0f - whole.transparency, true, extra_flags, rects, shown, opacity);
}

/* One widget: where it is (its logic, always), then its elements built if it is shown, then the children somebody made in their elements (the ones its asset says are built with them). opacity: of the ones it is in. */
internal_f void
WidgetTick(widget_manager_t *widget_manager, u32 slot, widget_frame_t *frame, ui_rect_t area, f32 opacity, b32 b_build)
{
	widget_t *widget = &widget_manager->widgets[slot];
	widget_asset_slot_t *asset_slot = &widget_manager->assets[widget->asset];
	WidgetAdvanceTimeline(widget_manager, widget, frame->dt);
	WidgetAdvanceMotions(widget_manager, widget, frame->dt);
	if(!ActorHandleIsNone(widget->follow))
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, widget->follow);
		if(actor && frame->camera && (frame->view_width > 0) && (frame->view_height > 0))
		{
			vec3_t point = actor->transform.position;
			point.x += widget->follow_offset.x;
			point.y += widget->follow_offset.y;
			point.z += widget->follow_offset.z;
			f32 x = 0.0f;
			f32 y = 0.0f;
			CameraWorldToScreen(frame->camera, point, frame->view_width, frame->view_height, &x, &y);
			area = ui_rect_t{ F32Floor(x + 0.5f), F32Floor(y + 0.5f), F32Floor(x + 0.5f), F32Floor(y + 0.5f) };
		}
		else
		{
			b_build = false; // the actor is gone: nothing to show over
		}
	}
	f32 move_x = widget->x * frame->scale + F32Floor(widget->shift.x * frame->scale + 0.5f);
	f32 move_y = widget->y * frame->scale + F32Floor(widget->shift.y * frame->scale + 0.5f);
	area.x0 += move_x;
	area.x1 += move_x;
	area.y0 += move_y;
	area.y1 += move_y;
	opacity *= 1.0f - widget->shift.transparency;
	b_build = b_build && widget->b_visible && (opacity > 0.0f);

	widget_build_target_t target = {};
	target.widget_manager = widget_manager;
	target.widget = widget;
	target.slot = slot;
	target.frame = frame;
	for(u32 idx = 0;
		idx < WIDGET_ELEMENTS_MAX;
		++idx)
	{
		target.value_of_element[idx] = WIDGET_ID_NONE;
	}
	for(u32 idx = 0;
		idx < WIDGET_VALUES_MAX;
		++idx)
	{
		if(widget->values[idx].element < WIDGET_ELEMENTS_MAX)
		{
			target.value_of_element[widget->values[idx].element] = idx;
		}
	}
	ui_rect_t rects[WIDGET_ELEMENTS_MAX];
	b32 shown[WIDGET_ELEMENTS_MAX];
	f32 opacities[WIDGET_ELEMENTS_MAX];
	WidgetBuildElements(frame->ui, &asset_slot->asset, asset_slot->textures, &target, slot, area, frame->scale, opacity, b_build, 0, rects, shown, opacities);

	u32 next = 0;
	for(u32 child = widget->first_child;
		child && widget_manager->widgets[child].b_alive && (widget_manager->widgets[child].parent == slot);
		child = next)
	{
		next = widget_manager->widgets[child].next_sibling; // now: a click may destroy it while it is built
		if(!NameIsNone(widget_manager->widgets[child].inside))
		{
			continue; // its asset says it: it was built in its place
		}
		u32 element = WidgetPlaceInParent(widget_manager, &widget_manager->widgets[child]); // WIDGET_ELEMENTS_MAX: the asset has it no more
		b32 b_child_build = b_build && (element < asset_slot->asset.element_count) && shown[element];
		ui_rect_t child_area = (element < asset_slot->asset.element_count) ? rects[element] : area;
		f32 child_opacity = (element < asset_slot->asset.element_count) ? opacities[element] : opacity;
		WidgetTick(widget_manager, child, frame, child_area, child_opacity, b_child_build);
	}
}

/* The files of the assets in use: one saved again is read again (a broken one: the one there was goes on, logged). Its widgets keep
 * what the game set, by name. */
internal_f void
WidgetManagerReload(widget_manager_t *widget_manager)
{
	for(u32 handle = 1;
		handle <= widget_manager->max_assets;
		++handle)
	{
		widget_asset_slot_t *slot = &widget_manager->assets[handle];
		u64 write_time = 0;
		if(NameIsNone(slot->file) || (slot->ref_count == 0) || !PlatformFileWriteTime(NameText(slot->file), &write_time) ||
		   (write_time == slot->write_time))
		{
			continue;
		}
		slot->write_time = write_time;
		SCRATCH_ARENA(&g_memory.transient);
		widget_asset_t *again = push_struct(temp_arena, widget_asset_t);
		char error[SERIALIZER_ERROR_MAX];
		if(!WidgetAssetLoad(widget_manager->shared_data, NameText(slot->file), again, error))
		{
			LOG(LogWidget, Warning, "%s was saved and could not be read: the one there was goes on (%s)", NameText(slot->file), error);
			continue;
		}
		// Its new textures before letting go of the old ones: the same ones are not unloaded in between.
		u32 old_textures[WIDGET_ELEMENTS_MAX];
		bytes_copy(old_textures, slot->textures, sizeof(old_textures));
		u32 old_count = slot->asset.element_count;
		bytes_set(slot->textures, 0, sizeof(slot->textures));
		slot->asset = *again;
		WidgetAssetTakeTextures(widget_manager, slot, true);
		for(u32 idx = 0;
			idx < old_count;
			++idx)
		{
			AssetManagerRelease(widget_manager->shared_data, AssetType_Texture, old_textures[idx]);
		}
		for(u32 idx = 1;
			idx <= widget_manager->max_widgets;
			++idx)
		{
			widget_t *widget = &widget_manager->widgets[idx];
			if(widget->b_alive && (widget->asset == handle))
			{
				WidgetResolveNames(widget_manager, widget);
				WidgetSyncInside(widget_manager, idx);
			}
		}
		LOG(LogWidget, Log, "%s read again", NameText(slot->file));
	}
}

/** Whether an element of a widget is shown, and all it is in: what was set wins over its asset. False for one that the asset has not. */
internal_f b32
WidgetElementIsShown(widget_manager_t *widget_manager, widget_t *widget, u32 element)
{
	widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
	if(element >= asset->element_count)
	{
		return false;
	}
	for(u32 at = element;
		at != WIDGET_NO_PARENT;
		at = asset->parent_of[at])
	{
		b32 b_visible = asset->elements[at].b_visible;
		for(u32 idx = 0;
			idx < WIDGET_VALUES_MAX;
			++idx)
		{
			if((widget->values[idx].element == at) && widget->values[idx].b_visible_set)
			{
				b_visible = widget->values[idx].b_visible;
			}
		}
		if(!b_visible)
		{
			return false;
		}
	}
	return true;
}

global_f void
WidgetManagerSayAppeared(widget_manager_t *widget_manager)
{
	for(u32 idx = 1;
		widget_manager && (idx <= widget_manager->max_widgets);
		++idx)
	{
		widget_t *widget = &widget_manager->widgets[idx];
		if(!widget->b_alive)
		{
			continue;
		}
		// It is shown, and the ones it is in, with the element of each one where it lives.
		b32 b_shown = widget->b_visible;
		for(widget_t *child = widget;
			b_shown && (child->parent != 0);
			child = &widget_manager->widgets[child->parent])
		{
			widget_t *parent = &widget_manager->widgets[child->parent];
			b_shown = parent->b_visible && WidgetElementIsShown(widget_manager, parent, WidgetPlaceInParent(widget_manager, child));
		}
		b32 b_new = b_shown && !widget->b_appeared;
		widget->b_appeared = b_shown;
		if(b_new)
		{
			OnWidgetAppear(widget_manager->shared_data, widget);
		}
	}
}

global_f void
WidgetManagerProcess(widget_manager_t *widget_manager, ui_state_t *ui, camera_t *camera, actor_manager_t *actor_manager, u32 view_width,
                     u32 view_height, f32 top, f32 dt)
{
	if(!widget_manager || !ui)
	{
		return;
	}
	TRACE(WidgetManagerProcess);
	widget_manager->reload_seconds += dt;
	if(widget_manager->reload_seconds >= WIDGET_RELOAD_SECONDS)
	{
		widget_manager->reload_seconds = 0.0f;
		WidgetManagerReload(widget_manager);
	}

	widget_frame_t frame = {};
	frame.ui = ui;
	frame.camera = camera;
	frame.actor_manager = actor_manager;
	frame.view_width = view_width;
	frame.view_height = view_height;
	frame.dt = dt;
	frame.scale = (f32)UIScaleForWindow((f32)view_width, (f32)view_height, WIDGET_UI_DESIGN_WIDTH, WIDGET_UI_DESIGN_HEIGHT);
	ui_rect_t screen = { 0.0f, top, (f32)view_width, (f32)view_height };
	// A copy: a tick may not destroy, but the roots are walked by slot, not by pointer.
	SCRATCH_ARENA(&g_memory.transient);
	u32 root_count = widget_manager->root_count;
	u32 *roots = push_array(temp_arena, root_count + 1, u32);
	bytes_copy(roots, widget_manager->roots, sizeof(u32) * root_count);

	// By their z order, the smallest first: what is built later is over. Few, and nearly always in order already: each one goes back to its place, and with the
	// same number they stay as they were made.
	for(u32 idx = 1;
		idx < root_count;
		++idx)
	{
		u32 slot = roots[idx];
		u32 place = idx;
		while((place > 0) && (widget_manager->widgets[roots[place - 1]].z_order > widget_manager->widgets[slot].z_order))
		{
			roots[place] = roots[place - 1];
			--place;
		}
		roots[place] = slot;
	}
	for(u32 idx = 0;
		idx < root_count;
		++idx)
	{
		if(widget_manager->widgets[roots[idx]].b_alive)
		{
			WidgetTick(widget_manager, roots[idx], &frame, screen, 1.0f, true);
		}
	}
}
