/* date = December 20th 2026 */

global_f widget_element_t
WidgetElementDefault()
{
	widget_element_t element = {};
	element.type = WidgetElement_Panel;
	element.offsets = { 0.0f, 0.0f, 100.0f, 30.0f };
	element.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	element.back_color = { 0.1f, 0.1f, 0.12f, 1.0f };
	element.text_scale = 1;
	element.b_visible = true;
	return element;
}

global_f u32
WidgetAssetFindElement(widget_asset_t *asset, char *name, u32 length)
{
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		name_t candidate = asset->elements[idx].name;
		if(!NameIsNone(candidate) && (NameSize(candidate) == length) && bytes_compare(NameText(candidate), name, length))
		{
			return idx;
		}
	}
	return WIDGET_ELEMENTS_MAX;
}

global_f b32
WidgetAssetCheck(widget_asset_t *asset, char *error, u32 *out_bad_element)
{
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		widget_element_t *element = &asset->elements[idx];
		*out_bad_element = idx;
		asset->parent_of[idx] = WIDGET_NO_PARENT;
		if(NameIsNone(element->name))
		{
			SerializerCopyError(error, "an element without a name");
			return false;
		}
		if(WidgetAssetFindElement(asset, NameText(element->name), NameSize(element->name)) != idx)
		{
			SerializerCopyError(error, "two elements with the same name");
			return false;
		}
		if(element->type >= WidgetElement_Num)
		{
			SerializerCopyError(error, "an element of a type that does not exist");
			return false;
		}
		if(element->text_scale == 0)
		{
			element->text_scale = 1; // nothing said: the font as it is
		}
		if(!NameIsNone(element->parent))
		{
			u32 parent = WidgetAssetFindElement(asset, NameText(element->parent), NameSize(element->parent));
			if(parent >= idx)
			{
				SerializerCopyError(error, "its parent is not an element before it");
				return false;
			}
			asset->parent_of[idx] = (u8)parent;
		}
	}
	return true;
}

global_f u32
WidgetAssetFindTimeline(widget_asset_t *asset, name_t name)
{
	for(u32 idx = 0;
		idx < asset->timeline_count;
		++idx)
	{
		if(NameEquals(asset->timelines[idx].name, name))
		{
			return idx;
		}
	}
	return WIDGET_TIMELINES_MAX;
}

/** What is wrong with a track, 0 if nothing. */
internal_f char*
WidgetTrackProblem(widget_asset_t *asset, u32 track_idx)
{
	widget_track_t *track = &asset->tracks[track_idx];
	u32 timeline = WidgetAssetFindTimeline(asset, track->timeline);
	if(NameIsNone(track->timeline) || (timeline == WIDGET_TIMELINES_MAX))
	{
		return (char*)"a track of a timeline that is not there";
	}
	if(!NameIsNone(track->element) && (WidgetAssetFindElement(asset, NameText(track->element), NameSize(track->element)) == WIDGET_ELEMENTS_MAX))
	{
		return (char*)"a track of an element that is not there";
	}
	if((track->what >= WidgetAnimated_Num) || ((track->what == WidgetAnimated_Value) && NameIsNone(track->element)))
	{
		return (char*)"a track of something that does not move";
	}
	for(u32 idx = 0;
		idx < track_idx;
		++idx)
	{
		widget_track_t *other = &asset->tracks[idx];
		if((other->what == track->what) && NameEquals(other->timeline, track->timeline) && NameEquals(other->element, track->element))
		{
			return (char*)"two tracks that move the same";
		}
	}
	if((track->key_count == 0) || (track->key_count > WIDGET_KEYS_MAX))
	{
		return (char*)"a track without keys, or with more than WIDGET_KEYS_MAX";
	}
	for(u32 idx = 0;
		idx < track->key_count;
		++idx)
	{
		widget_key_t *key = &track->keys[idx];
		if((key->time < 0.0f) || (key->time > asset->timelines[timeline].seconds))
		{
			return (char*)"a key out of its timeline";
		}
		if((idx > 0) && (key->time <= track->keys[idx - 1].time))
		{
			return (char*)"a key that is not after the one before it";
		}
		if(key->ease >= WidgetEase_Num)
		{
			return (char*)"a key with an ease that does not exist";
		}
	}
	return 0;
}

global_f b32
WidgetAssetCheckTimelines(widget_asset_t *asset, char *error, u32 *out_bad)
{
	for(u32 idx = 0;
		idx < asset->timeline_count;
		++idx)
	{
		widget_timeline_t *timeline = &asset->timelines[idx];
		*out_bad = idx;
		if(NameIsNone(timeline->name))
		{
			SerializerCopyError(error, "a timeline without a name");
			return false;
		}
		if(WidgetAssetFindTimeline(asset, timeline->name) != idx)
		{
			SerializerCopyError(error, "two timelines with the same name");
			return false;
		}
		if(timeline->seconds <= 0.0f)
		{
			SerializerCopyError(error, "a timeline that lasts nothing");
			return false;
		}
	}
	for(u32 idx = 0;
		idx < asset->track_count;
		++idx)
	{
		char *problem = WidgetTrackProblem(asset, idx);
		if(problem)
		{
			*out_bad = WIDGET_TIMELINES_MAX + idx;
			SerializerCopyError(error, problem);
			return false;
		}
	}
	return true;
}

global_f f32
WidgetTrackNumberAt(widget_track_t *track, f32 second)
{
	// The first key that has not come yet: the number goes to it from the one before.
	u32 next = 0;
	while((next < track->key_count) && (track->keys[next].time <= second))
	{
		++next;
	}
	if(next == 0)
	{
		return track->keys[0].value;
	}
	widget_key_t *from = &track->keys[next - 1];
	if((next == track->key_count) || (track->keys[next].ease == WidgetEase_Step))
	{
		return from->value;
	}
	widget_key_t *to = &track->keys[next];
	f32 part = (second - from->time) / (to->time - from->time);
	if(to->ease == WidgetEase_Smooth)
	{
		part = part * part * (3.0f - 2.0f * part);
	}
	return from->value + (to->value - from->value) * part;
}

/* Adds the children of parent (WIDGET_NO_PARENT: the roots), each one followed by what is in it. */
internal_f void
WidgetAssetSortAdd(widget_asset_t *from, u32 parent, widget_asset_t *to)
{
	for(u32 idx = 0;
		idx < from->element_count;
		++idx)
	{
		if(from->parent_of[idx] == parent)
		{
			to->elements[to->element_count++] = from->elements[idx];
			WidgetAssetSortAdd(from, idx, to);
		}
	}
}

global_f void
WidgetAssetSortTree(widget_asset_t *asset)
{
	char error[SERIALIZER_ERROR_MAX];
	u32 bad = 0;
	if(!WidgetAssetCheck(asset, error, &bad))
	{
		return; // a tree that is not one: as it is
	}
	SCRATCH_ARENA(&g_memory.transient);
	widget_asset_t *sorted = push_struct(temp_arena, widget_asset_t);
	*sorted = *asset; // all the rest stays: its blueprint, its timelines
	sorted->element_count = 0;
	WidgetAssetSortAdd(asset, WIDGET_NO_PARENT, sorted);
	*asset = *sorted;
	WidgetAssetCheck(asset, error, &bad);
}

global_f u32
WidgetAssetSubtreeEnd(widget_asset_t *asset, u32 i)
{
	u32 end = i + 1;
	while(end < asset->element_count)
	{
		// In i if i is one of its ancestors.
		u32 ancestor = asset->parent_of[end];
		while((ancestor != WIDGET_NO_PARENT) && (ancestor != i))
		{
			ancestor = asset->parent_of[ancestor];
		}
		if(ancestor != i)
		{
			break;
		}
		++end;
	}
	return end;
}

global_f void
WidgetAssetLayout(widget_asset_t *asset, ui_rect_t area, f32 scale, ui_rect_t *out_rects)
{
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		widget_element_t *element = &asset->elements[idx];
		u32 parent = asset->parent_of[idx];
		ui_rect_t parent_rect = (parent == WIDGET_NO_PARENT) ? area : out_rects[parent];
		ui_anchors_t anchors = { element->anchors.min_x, element->anchors.min_y, element->anchors.max_x, element->anchors.max_y };
		ui_rect_t offsets = { element->offsets.x0, element->offsets.y0, element->offsets.x1, element->offsets.y1 };
		out_rects[idx] = UIRectFromAnchors(parent_rect, anchors, offsets, scale);
	}
}

global_f b32
WidgetAssetEqual(widget_asset_t *a, widget_asset_t *b)
{
	if((a->width != b->width) || (a->height != b->height) || !NameEquals(a->blueprint.path, b->blueprint.path) || (a->element_count != b->element_count) ||
	   (a->timeline_count != b->timeline_count) || (a->track_count != b->track_count))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < a->element_count;
		++idx)
	{
		if(!SerializerMembersEqual(MetaType_widget_element_t, &a->elements[idx], &b->elements[idx]))
		{
			return false;
		}
	}
	for(u32 idx = 0;
		idx < a->timeline_count;
		++idx)
	{
		if(!SerializerMembersEqual(MetaType_widget_timeline_t, &a->timelines[idx], &b->timelines[idx]))
		{
			return false;
		}
	}
	for(u32 idx = 0;
		idx < a->track_count;
		++idx)
	{
		if(!SerializerMembersEqual(MetaType_widget_track_t, &a->tracks[idx], &b->tracks[idx]))
		{
			return false;
		}
	}
	return true;
}

global_f b32
WidgetRead(serializer_reader_t *reader, widget_asset_t *asset)
{
	*asset = {};
	asset->width = 320.0f;
	asset->height = 180.0f;
	serializer_token_t element_keys[WIDGET_ELEMENTS_MAX + 1] = {}; // to say the line of an element that is wrong
	serializer_token_t timeline_keys[WIDGET_TIMELINES_MAX + WIDGET_TRACKS_MAX] = {}; // ... of a timeline, and of a track after them
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "width"))
		{
			if(!SerializerReadValue(reader, MetaType_f32, &asset->width))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "height"))
		{
			if(!SerializerReadValue(reader, MetaType_f32, &asset->height))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "blueprint"))
		{
			if(!SerializerReadValue(reader, MetaType_soft_asset_t, &asset->blueprint))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "element"))
		{
			if(asset->element_count >= WIDGET_ELEMENTS_MAX)
			{
				SerializerReaderFail(reader, "too many elements in this widget (WIDGET_ELEMENTS_MAX)", key);
				return false;
			}
			widget_element_t *element = &asset->elements[asset->element_count];
			*element = WidgetElementDefault();
			if(!SerializerReadValue(reader, MetaType_widget_element_t, element))
			{
				return false;
			}
			element_keys[asset->element_count++] = key;
		}
		else if(SerializerTokenEquals(key, "timeline"))
		{
			if(asset->timeline_count >= WIDGET_TIMELINES_MAX)
			{
				SerializerReaderFail(reader, "too many timelines in this widget (WIDGET_TIMELINES_MAX)", key);
				return false;
			}
			if(!SerializerReadValue(reader, MetaType_widget_timeline_t, &asset->timelines[asset->timeline_count]))
			{
				return false;
			}
			timeline_keys[asset->timeline_count++] = key;
		}
		else if(SerializerTokenEquals(key, "track"))
		{
			if(asset->track_count >= WIDGET_TRACKS_MAX)
			{
				SerializerReaderFail(reader, "too many tracks in this widget (WIDGET_TRACKS_MAX)", key);
				return false;
			}
			if(!SerializerReadValue(reader, MetaType_widget_track_t, &asset->tracks[asset->track_count]))
			{
				return false;
			}
			timeline_keys[WIDGET_TIMELINES_MAX + asset->track_count++] = key;
		}
		else
		{
			LOG(LogWidget, Warning, "Line %u: unknown '%.*s' in a widget, skipped", key.line, (int)key.length, key.text);
			++reader->warning_count;
			SerializerSkipValue(reader);
		}
	}
	if(!SerializerReadBlockEnd(reader))
	{
		return false;
	}

	char error[SERIALIZER_ERROR_MAX];
	u32 bad_element = 0;
	if(!WidgetAssetCheck(asset, error, &bad_element))
	{
		SerializerReaderFail(reader, error, element_keys[bad_element]);
		return false;
	}
	u32 bad_timeline = 0;
	if(!WidgetAssetCheckTimelines(asset, error, &bad_timeline))
	{
		SerializerReaderFail(reader, error, timeline_keys[bad_timeline]);
		return false;
	}
	return true;
}

global_f void
WidgetWriteMembers(serializer_writer_t *writer, widget_asset_t *asset)
{
	SerializerWriteValue(writer, "width", MetaType_f32, &asset->width);
	SerializerWriteValue(writer, "height", MetaType_f32, &asset->height);
	if(!NameIsNone(asset->blueprint.path))
	{
		SerializerWriteValue(writer, "blueprint", MetaType_soft_asset_t, &asset->blueprint);
	}
	for(u32 idx = 0;
		idx < asset->element_count;
		++idx)
	{
		SerializerWriteValue(writer, "element", MetaType_widget_element_t, &asset->elements[idx]);
	}
	for(u32 idx = 0;
		idx < asset->timeline_count;
		++idx)
	{
		SerializerWriteValue(writer, "timeline", MetaType_widget_timeline_t, &asset->timelines[idx]);
	}
	for(u32 idx = 0;
		idx < asset->track_count;
		++idx)
	{
		SerializerWriteValue(writer, "track", MetaType_widget_track_t, &asset->tracks[idx]);
	}
}
