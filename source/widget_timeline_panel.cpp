/* date = December 26th 2026 */

#if WITH_EDITOR

struct widget_animated_desc_t
{
	u32 what;      // enum_widget_animated
	char *name;
	f32 as_it_is;  // what it is when nothing moves it (Value: the element's own)
	f32 min;       // the same as max: it has no limits
	f32 max;
	f32 per_pixel; // dragging its number
	f32 snap;
};

static const widget_animated_desc_t k_widget_animated[] =
{
	{ WidgetAnimated_Opacity, "opacity", 1.0f, 0.0f, 1.0f, 0.005f, 0.1f },
	{ WidgetAnimated_X,       "x",       0.0f, 0.0f, 0.0f, 0.5f,   4.0f },
	{ WidgetAnimated_Y,       "y",       0.0f, 0.0f, 0.0f, 0.5f,   4.0f },
	{ WidgetAnimated_Value,   "value",   0.0f, 0.0f, 1.0f, 0.005f, 0.1f },
};
static_assert((ArrayCount(k_widget_animated)) == WidgetAnimated_Num, "A row per thing that moves, in enum order");

/////////////////////
//// What is picked

global_f void
WidgetTimelinePanelLetGo(widget_tool_t *tool)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	panel->b_picked = false;
	panel->track = WIDGET_TRACKS_MAX;
	panel->key = WIDGET_KEYS_MAX;
	panel->b_seen = false;
	panel->b_playing = false;
	panel->second = 0.0f;
	panel->drag = WidgetTimelineDrag_None;
}

global_f void
WidgetTimelinePanelReset(widget_tool_t *tool)
{
	WidgetTimelinePanelLetGo(tool);
	tool->timelines.timeline = (tool->widget.timeline_count > 0) ? 0 : WIDGET_TIMELINES_MAX;
	tool->timelines.first_row = 0;
}

global_f void
WidgetTimelinePanelCheck(widget_tool_t *tool)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	widget_asset_t *widget = &tool->widget;
	if(panel->timeline >= widget->timeline_count)
	{
		b32 b_picked = panel->b_picked;
		WidgetTimelinePanelReset(tool);
		panel->b_picked = b_picked && (panel->timeline < widget->timeline_count);
	}
	b32 b_track = (panel->track < widget->track_count) && NameEquals(widget->tracks[panel->track].timeline, widget->timelines[panel->timeline].name);
	if(!b_track)
	{
		panel->track = WIDGET_TRACKS_MAX;
	}
	if(!b_track || (panel->key >= widget->tracks[panel->track].key_count))
	{
		panel->key = WIDGET_KEYS_MAX;
	}
	if(tool->selected < widget->element_count)
	{
		// An element is picked: the timelines are not. A widget that plays is not one that is being changed.
		if(panel->b_picked || panel->b_seen)
		{
			WidgetTimelinePanelLetGo(tool);
		}
	}
}

/** Something of the timelines is picked, and no element. */
internal_f void
WidgetTimelinePick(widget_tool_t *tool, u32 track, u32 key)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	tool->selected = WIDGET_ELEMENTS_MAX;
	panel->b_picked = true;
	panel->track = track;
	panel->key = key;

	// A key is seen while it is changed.
	if((track < tool->widget.track_count) && (key < tool->widget.tracks[track].key_count))
	{
		panel->b_seen = true;
		panel->b_playing = false;
		panel->second = tool->widget.tracks[track].keys[key].time;
	}
}

/////////////////////
//// Changing them

/* Where a key can be, near of a second. */
internal_f f32
WidgetTimelineSnap(f32 second, b32 b_snap)
{
	f32 steps = b_snap ? WIDGET_TIMELINE_SNAP_STEPS : WIDGET_TIMELINE_STEPS;
	return F32Round(second * steps) / steps;
}

/** The second of the last key of a timeline, 0 without any. */
internal_f f32
WidgetTimelineLastKey(widget_asset_t *widget, u32 timeline)
{
	f32 last = 0.0f;
	for(u32 idx = 0;
		idx < widget->track_count;
		++idx)
	{
		widget_track_t *track = &widget->tracks[idx];
		if((track->key_count > 0) && NameEquals(track->timeline, widget->timelines[timeline].name) && (track->keys[track->key_count - 1].time > last))
		{
			last = track->keys[track->key_count - 1].time;
		}
	}
	return last;
}

global_f u32
WidgetTimelineAdd(widget_tool_t *tool)
{
	widget_asset_t *widget = &tool->widget;
	if(widget->timeline_count == WIDGET_TIMELINES_MAX)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT added: a widget has %u timelines at most", WIDGET_TIMELINES_MAX);
		return WIDGET_TIMELINES_MAX;
	}

	// The first name that is free: there is always one among as many as fit, and one more.
	name_t name = NAME_NONE;
	for(u32 number = 1;
		number <= WIDGET_TIMELINES_MAX + 1;
		++number)
	{
		char text[WIDGET_TOOL_NAME_MAX];
		text_format(text, sizeof(text), (char*)((number == 1) ? "timeline" : "timeline_%u"), number);
		name = NameFromText(tool->string_table, text);
		if(WidgetAssetFindTimeline(widget, name) == WIDGET_TIMELINES_MAX)
		{
			break;
		}
	}
	u32 made = widget->timeline_count++;
	widget->timelines[made] = {};
	widget->timelines[made].name = name;
	widget->timelines[made].seconds = WIDGET_TIMELINE_NEW_SECONDS;
	WidgetTimelinePanelLetGo(tool);
	tool->timelines.timeline = made;
	tool->timelines.b_folded = false;
	WidgetTimelinePick(tool, WIDGET_TRACKS_MAX, WIDGET_KEYS_MAX);
	return made;
}

global_f void
WidgetTimelineDeleteTrack(widget_tool_t *tool, u32 track)
{
	widget_asset_t *widget = &tool->widget;
	if(track >= widget->track_count)
	{
		return;
	}
	for(u32 idx = track + 1;
		idx < widget->track_count;
		++idx)
	{
		widget->tracks[idx - 1] = widget->tracks[idx];
	}
	widget->tracks[--widget->track_count] = {};
	tool->timelines.track = WIDGET_TRACKS_MAX;
	tool->timelines.key = WIDGET_KEYS_MAX;
}

global_f void
WidgetTimelineDelete(widget_tool_t *tool, u32 timeline)
{
	widget_asset_t *widget = &tool->widget;
	if(timeline >= widget->timeline_count)
	{
		return;
	}
	name_t name = widget->timelines[timeline].name;
	for(u32 idx = widget->track_count;
		idx > 0;
		--idx)
	{
		if(NameEquals(widget->tracks[idx - 1].timeline, name))
		{
			WidgetTimelineDeleteTrack(tool, idx - 1);
		}
	}
	for(u32 idx = timeline + 1;
		idx < widget->timeline_count;
		++idx)
	{
		widget->timelines[idx - 1] = widget->timelines[idx];
	}
	widget->timelines[--widget->timeline_count] = {};
	WidgetTimelinePanelReset(tool);
}

global_f b32
WidgetTimelineRename(widget_tool_t *tool, u32 timeline, char *name, u32 length)
{
	widget_asset_t *widget = &tool->widget;
	if((timeline >= widget->timeline_count) || (length == 0))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "A timeline needs a name");
		return false;
	}
	char text[WIDGET_TOOL_NAME_MAX];
	text_format(text, sizeof(text), "%.*s", (s32)length, name);
	name_t from = widget->timelines[timeline].name;
	name_t to = NameFromText(tool->string_table, text);
	u32 other = WidgetAssetFindTimeline(widget, to);
	if((other != WIDGET_TIMELINES_MAX) && (other != timeline))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "Another timeline is called %s", text);
		return false;
	}
	if(NameEquals(from, to))
	{
		return true;
	}
	widget->timelines[timeline].name = to;
	for(u32 idx = 0;
		idx < widget->track_count;
		++idx)
	{
		if(NameEquals(widget->tracks[idx].timeline, from))
		{
			widget->tracks[idx].timeline = to;
		}
	}
	if(tool->rename_count < ArrayCount(tool->renames))
	{
		tool->renames[tool->rename_count++] = { from, to, true }; // for its blueprint, when it is saved
	}
	return true;
}

global_f void
WidgetTimelineSetSeconds(widget_tool_t *tool, u32 timeline, f32 seconds)
{
	f32 last = WidgetTimelineLastKey(&tool->widget, timeline);
	f32 least = (last > 0.0f) ? last : (1.0f / WIDGET_TIMELINE_STEPS);
	seconds = WidgetTimelineSnap(seconds, false);
	if(seconds < least)
	{
		if(last > 0.0f)
		{
			EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "It cannot last less: it has a key at %.2f s", last);
		}
		seconds = least;
	}
	tool->widget.timelines[timeline].seconds = seconds;
}

/** If this timeline moves this of the element already. */
internal_f b32
WidgetTimelineMoves(widget_asset_t *widget, name_t timeline, name_t element, u32 what)
{
	for(u32 idx = 0;
		idx < widget->track_count;
		++idx)
	{
		widget_track_t *track = &widget->tracks[idx];
		if((track->what == what) && NameEquals(track->timeline, timeline) && NameEquals(track->element, element))
		{
			return true;
		}
	}
	return false;
}

/** If this can move of the element: a value, only of a bar. */
internal_f b32
WidgetTimelineHasWhat(widget_asset_t *widget, name_t element, u32 what)
{
	u32 found = NameIsNone(element) ? WIDGET_ELEMENTS_MAX : WidgetAssetFindElement(widget, NameText(element), NameSize(element));
	return (what != WidgetAnimated_Value) || ((found != WIDGET_ELEMENTS_MAX) && (widget->elements[found].type == WidgetElement_ProgressBar));
}

global_f u32
WidgetTimelineAddTrack(widget_tool_t *tool, u32 element)
{
	widget_asset_t *widget = &tool->widget;
	u32 timeline = tool->timelines.timeline;
	if((timeline >= widget->timeline_count) || (widget->track_count == WIDGET_TRACKS_MAX))
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT added: a widget has %u tracks at most", WIDGET_TRACKS_MAX);
		return WIDGET_TRACKS_MAX;
	}
	name_t name = (element < widget->element_count) ? widget->elements[element].name : NAME_NONE;
	u32 what = 0;
	while((what < WidgetAnimated_Num) && (!WidgetTimelineHasWhat(widget, name, what) || WidgetTimelineMoves(widget, widget->timelines[timeline].name, name, what)))
	{
		++what;
	}
	if(what == WidgetAnimated_Num)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "NOT added: everything that can move of it moves already");
		return WIDGET_TRACKS_MAX;
	}

	u32 made = widget->track_count++;
	widget_track_t *track = &widget->tracks[made];
	*track = {};
	track->timeline = widget->timelines[timeline].name;
	track->element = name;
	track->what = (enum_widget_animated)what;
	f32 now = (what == WidgetAnimated_Value) ? widget->elements[element].value : k_widget_animated[what].as_it_is;
	track->key_count = 2;
	track->keys[0].value = now;
	track->keys[1].time = widget->timelines[timeline].seconds;
	track->keys[1].value = now;
	if(what == WidgetAnimated_Opacity)
	{
		track->keys[0].value = 0.0f; // it appears: a new one does something already
	}
	track->keys[1].ease = WidgetEase_Smooth;
	WidgetTimelinePick(tool, made, 0);
	return made;
}

global_f b32
WidgetTimelineSetWhat(widget_tool_t *tool, u32 track_idx, u32 what)
{
	widget_track_t *track = &tool->widget.tracks[track_idx];
	if(track->what == what)
	{
		return true;
	}
	char *reason = !WidgetTimelineHasWhat(&tool->widget, track->element, what) ? (char*)"only a bar has a value" :
	               WidgetTimelineMoves(&tool->widget, track->timeline, track->element, what) ? (char*)"another track moves that" : 0;
	if(reason)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Warning, "NOT changed: %s", reason);
		return false;
	}

	// Its keys say what it is when nothing moves it: a 1 of opacity is not a pixel.
	track->what = (enum_widget_animated)what;
	u32 element = NameIsNone(track->element) ? WIDGET_ELEMENTS_MAX : WidgetAssetFindElement(&tool->widget, NameText(track->element), NameSize(track->element));
	for(u32 idx = 0;
		idx < track->key_count;
		++idx)
	{
		track->keys[idx].value = (what == WidgetAnimated_Value) ? tool->widget.elements[element].value : k_widget_animated[what].as_it_is;
	}
	return true;
}

global_f b32
WidgetTimelineAddKey(widget_tool_t *tool, u32 track_idx, f32 second)
{
	widget_track_t *track = &tool->widget.tracks[track_idx];
	u32 timeline = WidgetAssetFindTimeline(&tool->widget, track->timeline);
	second = F32Clamp(WidgetTimelineSnap(second, false), 0.0f, tool->widget.timelines[timeline].seconds);

	// Its place, after the ones before it.
	u32 at = 0;
	while((at < track->key_count) && (track->keys[at].time < second))
	{
		++at;
	}
	if((at < track->key_count) && (track->keys[at].time == second))
	{
		WidgetTimelinePick(tool, track_idx, at);
		return true;
	}
	if(track->key_count == WIDGET_KEYS_MAX)
	{
		EditorNoticeSay(&tool->notice, LogVerbosity_Error, "NOT added: a track has %u keys at most", WIDGET_KEYS_MAX);
		return false;
	}
	widget_key_t key = {};
	key.time = second;
	key.value = WidgetTrackNumberAt(track, second);
	key.ease = track->keys[(at < track->key_count) ? at : (track->key_count - 1)].ease; // as the stretch it is in
	for(u32 idx = track->key_count;
		idx > at;
		--idx)
	{
		track->keys[idx] = track->keys[idx - 1];
	}
	track->keys[at] = key;
	++track->key_count;
	WidgetTimelinePick(tool, track_idx, at);
	return true;
}

global_f void
WidgetTimelineDeleteKey(widget_tool_t *tool, u32 track_idx, u32 key)
{
	widget_track_t *track = &tool->widget.tracks[track_idx];
	if(track->key_count == 1)
	{
		WidgetTimelineDeleteTrack(tool, track_idx);
		return;
	}
	for(u32 idx = key + 1;
		idx < track->key_count;
		++idx)
	{
		track->keys[idx - 1] = track->keys[idx];
	}
	track->keys[--track->key_count] = {}; // past the last one there is nothing to be written
	tool->timelines.key = WIDGET_KEYS_MAX;
}

global_f void
WidgetTimelineMoveKey(widget_tool_t *tool, u32 track_idx, u32 key, f32 second)
{
	widget_track_t *track = &tool->widget.tracks[track_idx];
	f32 step = 1.0f / WIDGET_TIMELINE_STEPS;
	u32 timeline = WidgetAssetFindTimeline(&tool->widget, track->timeline);
	f32 min = (key > 0) ? WidgetTimelineSnap(track->keys[key - 1].time + step, false) : 0.0f;
	f32 max = (key + 1 < track->key_count) ? WidgetTimelineSnap(track->keys[key + 1].time - step, false) : tool->widget.timelines[timeline].seconds;
	if(min <= max) // two keys nearer than a step, typed in the file: they stay
	{
		track->keys[key].time = F32Clamp(second, min, max);
	}
}

global_f void
WidgetTimelineFollowElement(widget_tool_t *tool, name_t from, name_t to)
{
	for(u32 idx = tool->widget.track_count;
		(idx > 0) && !NameIsNone(from);
		--idx)
	{
		if(!NameEquals(tool->widget.tracks[idx - 1].element, from))
		{
			continue;
		}
		if(NameIsNone(to))
		{
			WidgetTimelineDeleteTrack(tool, idx - 1);
		}
		else
		{
			tool->widget.tracks[idx - 1].element = to;
		}
	}
}

global_f void
WidgetTimelinePanelDeletePicked(widget_tool_t *tool)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	if(!panel->b_picked || (panel->track >= tool->widget.track_count))
	{
		return;
	}
	if(panel->key < tool->widget.tracks[panel->track].key_count)
	{
		WidgetTimelineDeleteKey(tool, panel->track, panel->key);
	}
	else
	{
		WidgetTimelineDeleteTrack(tool, panel->track);
	}
}

/////////////////////
//// The panel

/** The tracks of the timeline shown, in the order of the asset. */
internal_f u32
WidgetTimelineRows(widget_tool_t *tool, u32 *out_tracks)
{
	u32 count = 0;
	for(u32 idx = 0;
		(tool->timelines.timeline < tool->widget.timeline_count) && (idx < tool->widget.track_count);
		++idx)
	{
		if(NameEquals(tool->widget.tracks[idx].timeline, tool->widget.timelines[tool->timelines.timeline].name))
		{
			out_tracks[count++] = idx;
		}
	}
	return count;
}

global_f f32
WidgetTimelinePanelHeight(widget_tool_t *tool, f32 window_height)
{
	if((tool->timelines.timeline >= tool->widget.timeline_count) || tool->timelines.b_folded)
	{
		return WIDGET_TIMELINE_TOP;
	}
	u32 tracks[WIDGET_TRACKS_MAX];
	u32 rows = WidgetTimelineRows(tool, tracks);
	rows = (rows > 3) ? rows : 3; // room for what is said when it is empty
	f32 height = WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER + WIDGET_TIMELINE_ROW * (f32)rows + WIDGET_TOOL_MARGIN;
	f32 most = window_height * 0.4f; // the drawing is what matters
	return (height < most) ? height : most;
}

internal_f f32
WidgetTimelineSecondToX(widget_tool_t *tool, f32 second)
{
	ui_rect_t lanes = tool->timelines.lanes;
	f32 seconds = tool->widget.timelines[tool->timelines.timeline].seconds;
	return lanes.x0 + WIDGET_TIMELINE_SIDE + (lanes.x1 - lanes.x0 - 2.0f * WIDGET_TIMELINE_SIDE) * second / seconds;
}

internal_f f32
WidgetTimelineXToSecond(widget_tool_t *tool, f32 x)
{
	ui_rect_t lanes = tool->timelines.lanes;
	f32 seconds = tool->widget.timelines[tool->timelines.timeline].seconds;
	f32 width = lanes.x1 - lanes.x0 - 2.0f * WIDGET_TIMELINE_SIDE;
	return (width > 1.0f) ? F32Clamp((x - lanes.x0 - WIDGET_TIMELINE_SIDE) * seconds / width, 0.0f, seconds) : 0.0f;
}

/** How far apart the seconds that are written are, so their texts do not touch. */
internal_f f32
WidgetTimelineRulerStep(widget_tool_t *tool)
{
	static const f32 k_steps[] = { 0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f, 60.0f };
	f32 pixels = WidgetTimelineSecondToX(tool, 1.0f) - WidgetTimelineSecondToX(tool, 0.0f);
	for(u32 idx = 0;
		idx < ArrayCount(k_steps);
		++idx)
	{
		if(k_steps[idx] * pixels >= 44.0f)
		{
			return k_steps[idx];
		}
	}
	return tool->widget.timelines[tool->timelines.timeline].seconds;
}

/* The lines, their keys and the second that is seen. */
internal_f void
WidgetTimelineDrawLanes(ui_draw_list_t *draw, ui_box_t *box)
{
	widget_tool_t *tool = g_widget_tool_drawn;
	widget_timeline_panel_t *panel = &tool->timelines;
	ui_rect_t lanes = panel->lanes;
	u32 tracks[WIDGET_TRACKS_MAX];
	u32 rows = WidgetTimelineRows(tool, tracks);
	UIDrawSetClip(draw, box->visible_rect);
	f32 top = lanes.y0 + WIDGET_TIMELINE_RULER;
	f32 step = WidgetTimelineRulerStep(tool);
	f32 seconds = tool->widget.timelines[panel->timeline].seconds;
	for(f32 second = 0.0f;
		second <= seconds + 0.001f;
		second += step)
	{
		f32 x = F32Floor(WidgetTimelineSecondToX(tool, second));
		UIDrawRect(draw, ui_rect_t{ x, top - 4.0f, x + 1.0f, lanes.y1 }, UI_COLOR(255, 255, 255, 18));
	}
	for(u32 row = panel->first_row;
		row < rows;
		++row)
	{
		widget_track_t *track = &tool->widget.tracks[tracks[row]];
		f32 y0 = top + WIDGET_TIMELINE_ROW * (f32)(row - panel->first_row);
		f32 y = y0 + WIDGET_TIMELINE_ROW * 0.5f;
		b32 b_picked = (tracks[row] == panel->track);
		if(b_picked)
		{
			UIDrawRect(draw, ui_rect_t{ lanes.x0, y0, lanes.x1, y0 + WIDGET_TIMELINE_ROW }, WIDGET_TOOL_AREA_BACK);
		}
		f32 first = WidgetTimelineSecondToX(tool, track->keys[0].time);
		f32 last = WidgetTimelineSecondToX(tool, track->keys[(track->key_count > 0) ? (track->key_count - 1) : 0].time);
		UIDrawRect(draw, ui_rect_t{ first, F32Floor(y) - 1.0f, last, F32Floor(y) + 1.0f }, WIDGET_TOOL_AREA);
		for(u32 idx = 0;
			idx < track->key_count;
			++idx)
		{
			// A square on its corner: a short line as wide as it is long.
			f32 x = WidgetTimelineSecondToX(tool, track->keys[idx].time);
			f32 half = WIDGET_TIMELINE_KEY * 0.5f;
			ui_point_t points[2] = { { x - half, y - half }, { x + half, y + half } };
			UIDrawLine(draw, points, 2, WIDGET_TIMELINE_KEY * 1.4f, (b_picked && (idx == panel->key)) ? WIDGET_TOOL_PICKED : UI_COLOR(200, 205, 220, 255));
		}
	}
	if(panel->b_seen)
	{
		f32 x = F32Floor(WidgetTimelineSecondToX(tool, panel->second));
		UIDrawRect(draw, ui_rect_t{ x - 4.0f, lanes.y0 + 2.0f, x + 5.0f, lanes.y0 + 8.0f }, WIDGET_TOOL_PICKED);
		UIDrawRect(draw, ui_rect_t{ x, lanes.y0 + 2.0f, x + 1.0f, lanes.y1 }, WIDGET_TOOL_PICKED);
	}
}

/** Its buttons. */
internal_f void
WidgetTimelineBuildButtons(widget_tool_t *tool, ui_state_t *ui)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	widget_asset_t *widget = &tool->widget;
	b32 b_any = (panel->timeline < widget->timeline_count);
	UIRowBegin(ui, "");
	u32 picked = WIDGET_TIMELINES_MAX;
	if(b_any)
	{
		char *shown = NameText(widget->timelines[panel->timeline].name);
		if(UIDropdownBegin(ui, "###timeline", shown, cstr_size(shown), 130.0f))
		{
			for(u32 idx = 0;
				idx < widget->timeline_count;
				++idx)
			{
				char item[WIDGET_TOOL_NAME_MAX + 32];
				text_format(item, sizeof(item), "%s###timeline_%u", NameText(widget->timelines[idx].name), idx);
				if(UIDropdownItem(ui, item, idx == panel->timeline))
				{
					picked = idx;
				}
			}
			UIDropdownEnd(ui);
		}
	}
	b32 b_new = UIButton(ui, b_any ? (char*)"+ New###new_timeline" : (char*)"+ New timeline###new_timeline").b_clicked;
	b32 b_play = b_any && UIButton(ui, panel->b_playing ? (char*)"Stop###play_timeline" : (char*)"Play###play_timeline").b_clicked;
	b32 b_fold = false;
	u32 add = WIDGET_ELEMENTS_MAX + 1;
	if(b_any)
	{
		char *add_text = (char*)"+ Track";
		if(UIDropdownBegin(ui, "###add_track", add_text, cstr_size(add_text), 70.0f, 200.0f))
		{
			if(UIDropdownItem(ui, "(the whole widget)###track_of_all", false))
			{
				add = WIDGET_ELEMENTS_MAX;
			}
			for(u32 idx = 0;
				idx < widget->element_count;
				++idx)
			{
				char item[WIDGET_TOOL_NAME_MAX + 32];
				text_format(item, sizeof(item), "%s###track_of_%u", NameText(widget->elements[idx].name), idx);
				if(UIDropdownItem(ui, item, false))
				{
					add = idx;
				}
			}
			UIDropdownEnd(ui);
		}
		b_fold = UIButton(ui, panel->b_folded ? (char*)"Unfold###fold_timelines" : (char*)"Fold###fold_timelines").b_clicked;
		char seconds[48];
		text_format(seconds, sizeof(seconds), "%.2f / %.2f s", panel->second, widget->timelines[panel->timeline].seconds);
		UILabel(ui, seconds).box->text_color = ui->theme.text_weak;
	}
	UIRowEnd(ui);

	// One of them, after the row: they change what it shows.
	if(picked != WIDGET_TIMELINES_MAX)
	{
		WidgetTimelinePanelLetGo(tool);
		panel->timeline = picked;
		panel->first_row = 0;
		WidgetTimelinePick(tool, WIDGET_TRACKS_MAX, WIDGET_KEYS_MAX);
	}
	if(b_new)
	{
		WidgetTimelineAdd(tool);
	}
	if(b_play)
	{
		WidgetTimelinePick(tool, panel->track, WIDGET_KEYS_MAX);
		panel->b_playing = !panel->b_playing;
		panel->b_seen = true;
		if(panel->b_playing && (panel->second >= widget->timelines[panel->timeline].seconds))
		{
			panel->second = 0.0f;
		}
	}
	if(b_fold)
	{
		panel->b_folded = !panel->b_folded;
	}
	if(add <= WIDGET_ELEMENTS_MAX)
	{
		panel->b_folded = false;
		WidgetTimelineAddTrack(tool, add);
	}
}

/** The key of this track under x, WIDGET_KEYS_MAX if none. */
internal_f u32
WidgetTimelineKeyAt(widget_tool_t *tool, u32 track, f32 x)
{
	for(u32 idx = 0;
		idx < tool->widget.tracks[track].key_count;
		++idx)
	{
		if(F32Abs(WidgetTimelineSecondToX(tool, tool->widget.tracks[track].keys[idx].time) - x) <= WIDGET_TIMELINE_KEY + 1.0f)
		{
			return idx;
		}
	}
	return WIDGET_KEYS_MAX;
}

/** The mouse over the seconds and the lines. */
internal_f void
WidgetTimelineUseLanes(widget_tool_t *tool, ui_input_t *input, ui_signal_t signal, u32 *tracks, u32 rows)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	f32 row_y = input->mouse_y - panel->lanes.y0 - WIDGET_TIMELINE_RULER;
	u32 row = (row_y >= 0.0f) ? (panel->first_row + (u32)(row_y / WIDGET_TIMELINE_ROW)) : WIDGET_TRACKS_MAX;
	u32 track = (row < rows) ? tracks[row] : WIDGET_TRACKS_MAX;
	if(signal.b_pressed)
	{
		if(row_y < 0.0f)
		{
			WidgetTimelinePick(tool, panel->track, WIDGET_KEYS_MAX);
			panel->drag = WidgetTimelineDrag_Second;
		}
		else
		{
			u32 key = (track != WIDGET_TRACKS_MAX) ? WidgetTimelineKeyAt(tool, track, input->mouse_x) : WIDGET_KEYS_MAX;
			WidgetTimelinePick(tool, track, key);
			panel->drag = (key != WIDGET_KEYS_MAX) ? WidgetTimelineDrag_Key : WidgetTimelineDrag_None;
		}
	}
	f32 second = WidgetTimelineSnap(WidgetTimelineXToSecond(tool, input->mouse_x), input->b_ctrl);
	if(signal.b_dragging && (panel->drag == WidgetTimelineDrag_Second))
	{
		panel->b_seen = true;
		panel->b_playing = false;
		panel->second = F32Clamp(second, 0.0f, tool->widget.timelines[panel->timeline].seconds);
	}
	if(signal.b_dragging && signal.b_drag_started && (panel->drag == WidgetTimelineDrag_Key) && (panel->key != WIDGET_KEYS_MAX))
	{
		WidgetTimelineMoveKey(tool, panel->track, panel->key, second);
		WidgetTimelinePick(tool, panel->track, panel->key); // it is seen where it is now
	}
	if(signal.b_double_clicked && (track != WIDGET_TRACKS_MAX) && (WidgetTimelineKeyAt(tool, track, input->mouse_x) == WIDGET_KEYS_MAX))
	{
		WidgetTimelineAddKey(tool, track, second);
	}
	if(!signal.b_dragging)
	{
		panel->drag = WidgetTimelineDrag_None;
	}
}

global_f void
WidgetTimelinePanelBuild(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_rect_t rect, f32 dt)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	widget_asset_t *widget = &tool->widget;
	if(panel->b_playing && (panel->timeline < widget->timeline_count))
	{
		widget_timeline_t *timeline = &widget->timelines[panel->timeline];
		panel->second += dt;
		if((panel->second >= timeline->seconds) && timeline->b_loop)
		{
			panel->second -= timeline->seconds * F32Floor(panel->second / timeline->seconds);
		}
		else if(panel->second >= timeline->seconds)
		{
			panel->second = timeline->seconds; // it is seen as it ends
			panel->b_playing = false;
		}
	}

	ui_box_t *back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip, (char*)"###timelines", rect);
	back->background_color = ui->theme.panel_background;
	back->border_color = ui->theme.border;
	back->child_layout_axis = UIAxis_Y;
	back->side_padding = ui->theme.panel_padding;
	UIPushParent(ui, back);
	UISpacer(ui, 4.0f);
	WidgetTimelineBuildButtons(tool, ui);
	if((panel->timeline >= widget->timeline_count) || panel->b_folded || (rect.y1 - rect.y0 <= WIDGET_TIMELINE_TOP))
	{
		UIPopParent(ui); // a new one has its room in the next frame
		return;
	}

	// As many lines as fit, from the one the wheel says.
	u32 tracks[WIDGET_TRACKS_MAX];
	u32 rows = WidgetTimelineRows(tool, tracks);
	panel->lanes = { rect.x0 + WIDGET_TIMELINE_NAMES_WIDTH, rect.y0 + WIDGET_TIMELINE_TOP, rect.x1 - 1.0f, rect.y1 - 1.0f };
	u32 fit = (u32)((panel->lanes.y1 - panel->lanes.y0 - WIDGET_TIMELINE_RULER) / WIDGET_TIMELINE_ROW);
	b32 b_over = (input->mouse_x >= rect.x0) && (input->mouse_x < rect.x1) && (input->mouse_y >= panel->lanes.y0) && (input->mouse_y < rect.y1) && !input->b_mouse_elsewhere;
	u32 most = (rows > fit) ? (rows - fit) : 0;
	if(b_over && (input->wheel != 0.0f))
	{
		panel->first_row = (input->wheel > 0.0f) ? ((panel->first_row > 0) ? (panel->first_row - 1) : 0) : (panel->first_row + 1);
	}
	panel->first_row = (panel->first_row < most) ? panel->first_row : most;

	// The names of the lines: inside the panel, so from its corner.
	for(u32 row = panel->first_row;
		(row < rows) && (row < panel->first_row + fit);
		++row)
	{
		widget_track_t *track = &widget->tracks[tracks[row]];
		char text[WIDGET_TOOL_NAME_MAX + 64];
		text_format(text, sizeof(text), "%s  %s###track_%u", NameIsNone(track->element) ? (char*)"(widget)" : NameText(track->element),
		            k_widget_animated[track->what % (ArrayCount(k_widget_animated))].name, tracks[row]);
		f32 y = WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER + WIDGET_TIMELINE_ROW * (f32)(row - panel->first_row);
		ui_box_t *name = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip, text,
		                              ui_rect_t{ 4.0f, y, WIDGET_TIMELINE_NAMES_WIDTH - 4.0f, y + WIDGET_TIMELINE_ROW });
		name->text_color = (tracks[row] == panel->track) ? ui->theme.accent : ui->theme.text;
		if(UISignalFromBox(ui, name).b_clicked)
		{
			WidgetTimelinePick(tool, tracks[row], WIDGET_KEYS_MAX);
		}
	}
	if(rows == 0)
	{
		ui_box_t *empty = UIBuildBoxAt(ui, UIBoxFlag_DrawText | UIBoxFlag_NoMouse, (char*)"Nothing moves yet: + Track, and pick an element",
		                               ui_rect_t{ 4.0f, WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER, rect.x1 - rect.x0, WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER + WIDGET_TIMELINE_ROW });
		empty->text_color = ui->theme.text_weak;
	}

	// The seconds, written over their lines.
	f32 step = WidgetTimelineRulerStep(tool);
	f32 seconds = widget->timelines[panel->timeline].seconds;
	for(f32 second = 0.0f;
		second <= seconds + 0.001f;
		second += step)
	{
		char text[16];
		text_format(text, sizeof(text), (char*)((step < 0.1f) ? "%.2f" : (step < 1.0f) ? "%.1f" : "%.0f"), second);
		f32 x = WidgetTimelineSecondToX(tool, second) - rect.x0;
		ui_box_t *label = UIBuildBoxAt(ui, UIBoxFlag_DrawText | UIBoxFlag_TextCenterX | UIBoxFlag_NoMouse, (char*)"",
		                               ui_rect_t{ x - 20.0f, WIDGET_TIMELINE_TOP - 3.0f, x + 20.0f, WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER - 3.0f });
		label->text_color = ui->theme.text_weak;
		label->text_padding = 0.0f;
		UIBoxSetText(ui, label, text, cstr_size(text));
	}

	ui_box_t *lanes = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_Clip, (char*)"###timeline_lanes",
	                               ui_rect_t{ panel->lanes.x0 - rect.x0, panel->lanes.y0 - rect.y0, panel->lanes.x1 - rect.x0, panel->lanes.y1 - rect.y0 });
	lanes->custom_draw = WidgetTimelineDrawLanes;
	WidgetTimelineUseLanes(tool, input, UISignalFromBox(ui, lanes), tracks, rows);

	// The number of each key, by its side; not the ones that would be over the next key.
	for(u32 row = panel->first_row;
		(row < rows) && (row < panel->first_row + fit);
		++row)
	{
		widget_track_t *track = &widget->tracks[tracks[row]];
		f32 y = WIDGET_TIMELINE_TOP + WIDGET_TIMELINE_RULER + WIDGET_TIMELINE_ROW * (f32)(row - panel->first_row);
		for(u32 idx = 0;
			idx < track->key_count;
			++idx)
		{
			char text[16];
			text_format(text, sizeof(text), (char*)((k_widget_animated[track->what].per_pixel < 0.1f) ? "%.2f" : "%.0f"), track->keys[idx].value);
			f32 width = FontTextWidth(UI_STACK_TOP(ui, font), text, cstr_size(text)) + 4.0f;
			f32 x = WidgetTimelineSecondToX(tool, track->keys[idx].time) - rect.x0;
			b32 b_last = (idx + 1 == track->key_count);
			b32 b_left = b_last && (idx > 0); // the last one, before it: after it there is no room
			f32 other = !b_last ? (WidgetTimelineSecondToX(tool, track->keys[idx + 1].time) - rect.x0) : b_left ? (WidgetTimelineSecondToX(tool, track->keys[idx - 1].time) - rect.x0) : (x + 1000.0f);
			f32 room = F32Abs(other - x) - 2.0f * WIDGET_TIMELINE_KEY - 4.0f;
			if(room < (((idx + 2 >= track->key_count) && (track->key_count > 1)) ? 2.0f * width : width))
			{
				continue; // the last two are written between them
			}
			f32 from = b_left ? (x - WIDGET_TIMELINE_KEY - 3.0f - width) : (x + WIDGET_TIMELINE_KEY + 3.0f);
			ui_box_t *number = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_TextCenterX | UIBoxFlag_NoMouse, (char*)"", ui_rect_t{ from, y + 2.0f, from + width, y + WIDGET_TIMELINE_ROW - 2.0f });
			number->background_color = ui->theme.panel_background; // the line of the track is cut under it
			number->text_color = ui->theme.text_weak;
			number->text_padding = 0.0f;
			UIBoxSetText(ui, number, text, cstr_size(text));
		}
	}
	UIPopParent(ui);
}

/** The numbers of the key picked. */
internal_f void
WidgetTimelineBuildKey(widget_tool_t *tool, ui_state_t *ui)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	widget_track_t *track = &tool->widget.tracks[panel->track];
	widget_key_t *key = &track->keys[panel->key];
	f32 time = key->time;
	UIDragNumber(ui, "time###key_time", &time, 0.005f, 1.0f / WIDGET_TIMELINE_SNAP_STEPS);
	if(time != key->time)
	{
		WidgetTimelineMoveKey(tool, panel->track, panel->key, WidgetTimelineSnap(time, false));
		WidgetTimelinePick(tool, panel->track, panel->key);
	}
	widget_animated_desc_t *desc = (widget_animated_desc_t*)&k_widget_animated[track->what];
	UIDragNumber(ui, "value###key_value", &key->value, desc->per_pixel, desc->snap);
	if(desc->min != desc->max)
	{
		key->value = F32Clamp(key->value, desc->min, desc->max);
	}
	if(panel->key > 0) // the first one is not reached from another
	{
		EditorDrawEnumDropdown(ui, (char*)"ease###key_ease", ReflectionFindType(MetaType_enum_widget_ease), &key->ease);
	}
	if(UIButton(ui, "Delete the key###delete_key").b_clicked)
	{
		WidgetTimelineDeleteKey(tool, panel->track, panel->key);
	}
}

global_f void
WidgetTimelinePanelBuildProperties(widget_tool_t *tool, ui_state_t *ui)
{
	widget_timeline_panel_t *panel = &tool->timelines;
	widget_asset_t *widget = &tool->widget;
	widget_timeline_t *timeline = &widget->timelines[panel->timeline];

	// Keyed by what is picked: another one starts every field again.
	char column[64];
	text_format(column, sizeof(column), "###timeline_values_%u_%u_%u", panel->timeline, panel->track, panel->key);
	UIColumnBegin(ui, column);
	UILabel(ui, "Timeline");
	char *name = NameText(timeline->name);
	if(UITextField(ui, "name###timeline_name", name, cstr_size(name)).b_committed)
	{
		u32 length = 0;
		char *typed = UIEditText(ui, &length);
		WidgetTimelineRename(tool, panel->timeline, typed, length);
	}
	f32 seconds = timeline->seconds;
	UIDragNumber(ui, "seconds###timeline_seconds", &seconds, 0.01f, 0.1f);
	if(seconds != timeline->seconds)
	{
		WidgetTimelineSetSeconds(tool, panel->timeline, seconds);
	}
	b32 b_loop = timeline->b_loop;
	if(UICheckbox(ui, "loop: it begins again and again", &b_loop).b_clicked)
	{
		timeline->b_loop = (b_loop != 0);
	}
	b32 b_delete = UIButton(ui, "Delete the timeline###delete_timeline").b_clicked;

	if(panel->track < widget->track_count)
	{
		widget_track_t *track = &widget->tracks[panel->track];
		UISeparator(ui);
		char title[WIDGET_TOOL_NAME_MAX + 32];
		text_format(title, sizeof(title), "Track of %s", NameIsNone(track->element) ? (char*)"the whole widget" : NameText(track->element));
		UILabel(ui, title);
		enum_widget_animated what = track->what;
		if(EditorDrawEnumDropdown(ui, (char*)"moves###track_what", ReflectionFindType(MetaType_enum_widget_animated), &what))
		{
			WidgetTimelineSetWhat(tool, panel->track, what);
		}
		b32 b_delete_track = UIButton(ui, "Delete the track###delete_track").b_clicked;
		UISeparator(ui);
		if(panel->key < track->key_count)
		{
			UILabel(ui, "Key");
			WidgetTimelineBuildKey(tool, ui);
		}
		else
		{
			UILabel(ui, "Click a key to change it.").box->text_color = ui->theme.text_weak;
			UILabel(ui, "Double click on its line: a new one.").box->text_color = ui->theme.text_weak;
		}
		if(b_delete_track)
		{
			WidgetTimelineDeleteTrack(tool, panel->track);
		}
	}
	UIColumnEnd(ui);
	if(b_delete)
	{
		WidgetTimelineDelete(tool, panel->timeline);
	}
}

#endif // WITH_EDITOR
