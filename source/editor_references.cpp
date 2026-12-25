/* editor_references.h. */

#if WITH_EDITOR

/////////////////////
//// What it shows, without UI

global_f void
EditorReferencesShow(editor_references_t *editor_references, name_t asset)
{
	if(NameEquals(editor_references->center, asset))
	{
		return;
	}
	if(!NameIsNone(editor_references->center))
	{
		if(editor_references->back_count == EDITOR_REFERENCES_BACK_MAX)
		{
			for(u32 idx = 1;
				idx < EDITOR_REFERENCES_BACK_MAX;
				++idx)
			{
				editor_references->back[idx - 1] = editor_references->back[idx];
			}
			editor_references->back_count -= 1;
		}
		editor_references->back[editor_references->back_count++] = editor_references->center;
	}
	editor_references->center = asset;
	editor_references->open_count = 0;
}

global_f void
EditorReferencesBack(editor_references_t *editor_references)
{
	if(editor_references->back_count > 0)
	{
		editor_references->center = editor_references->back[--editor_references->back_count];
		editor_references->open_count = 0;
	}
}

/** Where this key is among the ones unfolded; open_count = it is folded. */
internal_f u32
EditorReferencesFindOpen(editor_references_t *editor_references, u64 key)
{
	u32 at = 0;
	while((at < editor_references->open_count) && (editor_references->open[at] != key))
	{
		++at;
	}
	return at;
}

global_f void
EditorReferencesToggle(editor_references_t *editor_references, u64 key)
{
	u32 at = EditorReferencesFindOpen(editor_references, key);
	if(at < editor_references->open_count)
	{
		editor_references->open[at] = editor_references->open[--editor_references->open_count];
		return;
	}
	if(editor_references->open_count == EDITOR_REFERENCES_OPEN_MAX)
	{
		EditorNoticeSay(&editor_references->notice, LogVerbosity_Warning, "Too many unfolded (%u): fold one first", EDITOR_REFERENCES_OPEN_MAX);
		return;
	}
	editor_references->open[editor_references->open_count++] = key;
}

/** The references of one side of an asset, by class and then by path: the order of the registry. */
internal_f asset_reference_t*
EditorReferencesNextTo(arena_t *arena, editor_references_t *editor_references, name_t asset, b32 b_used_by, u32 *out_count)
{
	asset_references_t *asset_references = &editor_references->asset_references;
	asset_registry_t *asset_registry = SUBSYSTEM(editor_references->shared_data, AssetRegistry);
	asset_reference_t *references = b_used_by ? AssetReferencesUsedBy(arena, asset_references, asset, out_count) :
	                                            AssetReferencesUses(arena, asset_references, asset, out_count);
	for(u32 idx = 1;
		idx < *out_count;
		++idx)
	{
		asset_reference_t reference = references[idx];
		asset_t *place = AssetRegistryFind(asset_registry, b_used_by ? reference.from : reference.to);
		u32 at = idx;
		while((at > 0) && (AssetRegistryFind(asset_registry, b_used_by ? references[at - 1].from : references[at - 1].to) > place))
		{
			references[at] = references[at - 1];
			--at;
		}
		references[at] = reference;
	}
	return references;
}

/* A side being listed. */
struct editor_references_list_t
{
	editor_references_t *editor_references;
	b32 b_used_by;
	editor_references_row_t *rows; // EDITOR_REFERENCES_ROWS_MAX
	u32 count;
	name_t branch[EDITOR_REFERENCES_DEPTH_MAX + 1]; // from the one in the middle down to the one whose lines are being added
};

/** The lines under the last one of the branch (depth of them), and under the unfolded ones, theirs. */
internal_f void
EditorReferencesAddRows(arena_t *arena, editor_references_list_t *list, u32 depth, u64 parent_key)
{
	SCRATCH_ARENA(arena);
	u32 count = 0;
	asset_reference_t *references = EditorReferencesNextTo(temp_arena, list->editor_references, list->branch[depth], list->b_used_by, &count);
	for(u32 idx = 0;
		(idx < count) && (list->count < EDITOR_REFERENCES_ROWS_MAX);
		++idx)
	{
		name_t asset = list->b_used_by ? references[idx].from : references[idx].to;
		editor_references_row_t *row = &list->rows[list->count++];
		*row = {};
		row->asset = asset;
		row->depth = depth;
		row->key = UIKeyFromString(parent_key, NameText(asset));
		row->count = references[idx].count;
		row->b_by_name = references[idx].b_by_name;
		for(u32 above = 0;
			above <= depth;
			++above)
		{
			row->b_again = row->b_again || NameEquals(list->branch[above], asset);
		}
		u32 next_count = 0;
		{
			SCRATCH_ARENA(arena);
			EditorReferencesNextTo(temp_arena, list->editor_references, asset, list->b_used_by, &next_count);
		}
		row->b_more = !row->b_again && (next_count > 0) && (depth + 1 < EDITOR_REFERENCES_DEPTH_MAX);
		row->b_open = row->b_more && (EditorReferencesFindOpen(list->editor_references, row->key) < list->editor_references->open_count);
		if(row->b_open)
		{
			list->branch[depth + 1] = asset;
			EditorReferencesAddRows(arena, list, depth + 1, row->key);
		}
	}
}

/** Every asset of the class asked for that is reached from the one in the middle, however deep: the nearest first. */
internal_f void
EditorReferencesAddReached(arena_t *arena, editor_references_list_t *list)
{
	SCRATCH_ARENA(arena);
	asset_registry_t *asset_registry = SUBSYSTEM(list->editor_references->shared_data, AssetRegistry);
	name_t *reached = push_array(temp_arena, ASSETS_MAX + 1, name_t);
	u32 reached_count = 0;
	reached[reached_count++] = list->branch[0];
	for(u32 at = 0;
		at < reached_count;
		++at)
	{
		SCRATCH_ARENA(arena);
		u32 count = 0;
		asset_reference_t *references = EditorReferencesNextTo(temp_arena, list->editor_references, reached[at], list->b_used_by, &count);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			// Each one once: the first way to it is the shortest.
			name_t asset = list->b_used_by ? references[idx].from : references[idx].to;
			b32 b_reached = false;
			for(u32 other = 0;
				(other < reached_count) && !b_reached;
				++other)
			{
				b_reached = NameEquals(reached[other], asset);
			}
			if(b_reached || (reached_count > ASSETS_MAX))
			{
				continue;
			}
			reached[reached_count++] = asset;
			asset_t *found = AssetRegistryFind(asset_registry, asset);
			if(found && (found->type == list->editor_references->show_type) && (list->count < EDITOR_REFERENCES_ROWS_MAX))
			{
				editor_references_row_t *row = &list->rows[list->count++];
				*row = {};
				row->asset = asset;
				row->key = UIKeyFromString(1, NameText(asset));
			}
		}
	}
}

global_f editor_references_row_t*
EditorReferencesRows(arena_t *arena, editor_references_t *editor_references, b32 b_used_by, u32 *out_count)
{
	*out_count = 0;
	if(arena->used + (EDITOR_REFERENCES_ROWS_MAX + 1) * sizeof(editor_references_row_t) > arena->size)
	{
		LOG(LogEditor, Error, "No memory for the lines of the references");
		return 0;
	}
	editor_references_list_t list = {};
	list.editor_references = editor_references;
	list.b_used_by = b_used_by;
	list.rows = push_array(arena, EDITOR_REFERENCES_ROWS_MAX, editor_references_row_t);
	list.branch[0] = editor_references->center;
	if(editor_references->show_type != AssetType_None)
	{
		EditorReferencesAddReached(arena, &list);
	}
	else
	{
		EditorReferencesAddRows(arena, &list, 0, UIKeyFromString(0, b_used_by ? (char*)"used by" : (char*)"uses"));
	}
	*out_count = list.count;
	return list.rows;
}

/////////////////////
//// Its UI

/** A line: its arrow, the colour of its class, its name, and in grey what it is. */
internal_f void
EditorReferencesBuildRow(editor_references_t *editor_references, ui_state_t *ui, font_t *font, editor_references_row_t *row, b32 b_used_by, ui_rect_t rect)
{
	asset_t *asset = AssetRegistryFind(SUBSYSTEM(editor_references->shared_data, AssetRegistry), row->asset);
	u32 asset_type = asset ? asset->type : (u32)AssetType_None;

	// Keyed by its path the ones next to the middle, and by its place the rest.
	char key[PLATFORM_MAX_PATH + 32];
	char *side = b_used_by ? (char*)"used_by" : (char*)"uses";
	if(row->depth == 0)
	{
		text_format(key, sizeof(key), "###%s_%s", side, NameText(row->asset));
	}
	else
	{
		text_format(key, sizeof(key), "###%s_%u_%u", side, (u32)(row->key >> 32), (u32)row->key);
	}
	ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip, key, rect);
	box->background_color = ui->theme.panel_background;
	ui_signal_t signal = UISignalFromBox(ui, box);

	f32 height = rect.y1 - rect.y0;
	f32 width = rect.x1 - rect.x0;
	f32 x = 4.0f + (f32)row->depth * EDITOR_REFERENCES_INDENT;
	UIPushParent(ui, box);
	b32 b_toggled = false;
	if(row->b_more)
	{
		ui_box_t *arrow = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_TextCenterX, row->b_open ? (char*)"-###arrow" : (char*)"+###arrow",
		                               { x, 0.0f, x + EDITOR_REFERENCES_INDENT, height });
		ui_signal_t arrow_signal = UISignalFromBox(ui, arrow);
		arrow->text_color = arrow_signal.b_hovering ? ui->theme.accent : ui->theme.text;
		b_toggled = arrow_signal.b_clicked;
	}
	x += EDITOR_REFERENCES_INDENT + 2.0f;
	f32 middle = F32Floor(height * 0.5f);
	ui_box_t *color = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, "", { x, middle - 5.0f, x + 10.0f, middle + 5.0f });
	color->background_color = EditorAssetTypeColor(asset_type);
	x += 12.0f;
	char *name = EditorFileName(NameText(row->asset));
	EditorBrowserTextAt(ui, { x, 0.0f, width, height }, name, cstr_size(name), ui->theme.text);
	x += F32Round(FontTextWidth(font, name, cstr_size(name))) + 14.0f;

	// What it is; how many times; and why it does not unfold.
	char times[32] = {};
	if(row->count > 1)
	{
		text_format(times, sizeof(times), "  x%u", row->count);
	}
	char about[128];
	text_format(about, sizeof(about), "%s%s%s%s", asset ? EditorAssetTypeName(asset_type) : (char*)"it is not there any more", times,
	            row->b_by_name ? (char*)"  by its name" : (char*)"", row->b_again ? (char*)"  (again)" : (char*)"");
	EditorBrowserTextAt(ui, { x, 0.0f, width, height }, about, cstr_size(about), ui->theme.text_weak);
	UIPopParent(ui);

	if(b_toggled)
	{
		EditorReferencesToggle(editor_references, row->key);
	}
	else if(signal.b_clicked && ui->input.b_ctrl)
	{
		editor_references->open_asset.path = row->asset;
	}
	else if(signal.b_clicked)
	{
		EditorReferencesShow(editor_references, row->asset);
	}
}

/** Who uses it, or what it uses: only the lines that are seen. */
internal_f void
EditorReferencesBuildSide(editor_references_t *editor_references, ui_state_t *ui, font_t *font, b32 b_used_by, ui_rect_t rect)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	editor_references_row_t *rows = EditorReferencesRows(temp_arena, editor_references, b_used_by, &count);

	// How many there are next to it: the unfolded ones are not counted.
	u32 total = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		total += (rows[idx].depth == 0) ? 1 : 0;
	}
	char title[64];
	text_format(title, sizeof(title), "%s (%u)###references_%u", b_used_by ? (char*)"Used by" : (char*)"Uses", total, b_used_by);
	UIPanelBegin(ui, title, { rect.x0, rect.y0, rect.x1, rect.y0 })->side_padding = 0.0f; // its rows go from side to side
	f32 width = rect.x1 - rect.x0;
	f32 height = (rect.y1 - rect.y0) - UITextBoxHeight(ui) - 2.0f * UI_PANEL_MARGIN;
	height = (height > 1.0f) ? height : 1.0f;
	ui_box_t *area = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###rows");
	area->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	area->pref_size[UIAxis_Y] = UIPixels(height, 1.0f);
	area->child_layout_axis = UIAxis_Y;
	UIPushParent(ui, area);

	// The room they all take, and over it the ones on screen.
	f32 content = (f32)count * EDITOR_REFERENCES_ROW_HEIGHT;
	UISpacer(ui, content);
	f32 most = (content > height) ? (content - height) : 0.0f;
	f32 scroll = (area->scroll_y < most) ? area->scroll_y : most;
	for(u32 idx = (u32)(scroll / EDITOR_REFERENCES_ROW_HEIGHT);
		idx < count;
		++idx)
	{
		f32 y = (f32)idx * EDITOR_REFERENCES_ROW_HEIGHT - scroll;
		if(y >= height)
		{
			break;
		}
		EditorReferencesBuildRow(editor_references, ui, font, &rows[idx], b_used_by,
		                         { 2.0f, y, width - UI_SCROLLBAR_WIDTH - 2.0f, y + EDITOR_REFERENCES_ROW_HEIGHT });
	}

	// Nothing: what that means.
	if(count == 0)
	{
		b32 b_class = editor_references->show_type != AssetType_None;
		char *none = b_class ? (char*)"None of this class" : b_used_by ? (char*)"No asset uses it. The code of the game may: that is not seen here" : (char*)"It uses no other asset";
		EditorBrowserTextAt(ui, { 8.0f, 4.0f, width, 4.0f + EDITOR_REFERENCES_ROW_HEIGHT }, none, cstr_size(none), ui->theme.text_weak);
	}
	UIPopParent(ui);
	UIPanelEnd(ui);
}

/** What is shown: the trees, or all of a class. */
internal_f void
EditorReferencesBuildShow(editor_references_t *editor_references, ui_state_t *ui)
{
	char current[96];
	text_format(current, sizeof(current), "%s", (char*)"The tree");
	if(editor_references->show_type != AssetType_None)
	{
		text_format(current, sizeof(current), "Every %s, however deep", EditorAssetTypeName(editor_references->show_type));
	}
	if(!UIDropdownBegin(ui, "show###references_show", current, cstr_size(current), 240.0f))
	{
		return;
	}
	if(UIDropdownItem(ui, "The tree###show_tree", editor_references->show_type == AssetType_None))
	{
		editor_references->show_type = AssetType_None;
	}
	for(u32 idx = 0;
		idx < AssetTypeCount();
		++idx)
	{
		u32 asset_type = AssetTypeAt(idx)->asset_type;
		if(asset_type == AssetType_None)
		{
			continue;
		}
		char item[96];
		text_format(item, sizeof(item), "Every %s, however deep###show_%u", EditorAssetTypeName(asset_type), asset_type);
		if(UIDropdownItem(ui, item, editor_references->show_type == asset_type))
		{
			editor_references->show_type = asset_type;
		}
	}
	UIDropdownEnd(ui);
}

global_f void
EditorReferencesUpdate(editor_references_t *editor_references, ui_input_t *input, ui_draw_list_t *draw, font_t *font, b32 b_unsaved)
{
	ui_state_t *ui = &editor_references->ui;
	editor_references->open_asset = {};
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);
	EditorToolBackground(ui, input);

	// What the one in the middle uses, at once; who uses it, as the pass over the rest goes on.
	asset_references_t *asset_references = &editor_references->asset_references;
	asset_registry_t *asset_registry = SUBSYSTEM(editor_references->shared_data, AssetRegistry);
	if(AssetRegistryFind(asset_registry, editor_references->center))
	{
		AssetReferencesReadFile(asset_references, asset_registry, editor_references->shared_data, editor_references->center);
	}
	b32 b_reading = !AssetReferencesStep(asset_references, asset_registry, editor_references->shared_data, EDITOR_REFERENCES_READ_MS);

	// The one in the middle, and what can be done with it.
	f32 margin = EDITOR_REFERENCES_MARGIN;
	asset_t *asset = AssetRegistryFind(asset_registry, editor_references->center);
	UIPanelBegin(ui, "References###references", { margin, margin, input->window_width - margin, margin });
	UIRowBegin(ui, "");
	if(EditorToolButton(ui, (char*)"< Back###references_back", editor_references->back_count > 0))
	{
		EditorReferencesBack(editor_references);
	}
	UISpacer(ui, 4.0f);
	if(EditorToolButton(ui, (char*)"Open###references_open", asset && (asset->type != AssetType_Level) && (asset->type != AssetType_AddonShape)))
	{
		editor_references->open_asset.path = editor_references->center;
		editor_references->open_asset.b_window = input->b_ctrl;
	}
	UISpacer(ui, 4.0f);
	if(UIButton(ui, "Refresh###references_refresh").b_clicked)
	{
		AssetReferencesBegin(&editor_references->asset_references, asset_registry);
	}
	UISpacer(ui, 12.0f);
	EditorReferencesBuildShow(editor_references, ui);
	UISpacer(ui, 12.0f);
	char *path = NameIsNone(editor_references->center) ? (char*)"" : NameText(editor_references->center);
	char text[PLATFORM_MAX_PATH + 64];
	text_format(text, sizeof(text), "%s  %s###references_center", EditorFileName(path), asset ? EditorAssetTypeName(asset->type) : (char*)"it is not there any more");
	UILabel(ui, text).box->text_color = asset ? EditorAssetTypeColor(asset->type) : EDITOR_TOOL_RED;
	UIRowEnd(ui);
	text_format(text, sizeof(text), "Click: to the middle   Ctrl + click: open it%s", b_unsaved ? (char*)"   What is not saved yet does not count" : (char*)"");
	if(b_reading)
	{
		text_format(text, sizeof(text), "Looking who uses it: %u of %u assets", asset_references->next, asset_registry->count);
	}
	UILabel(ui, text).box->text_color = b_reading ? ui->theme.accent : ui->theme.text_weak;
	UIPanelEnd(ui);

	// Both sides, under it.
	f32 top = margin + 3.0f * UITextBoxHeight(ui) + 2.0f * UI_PANEL_MARGIN + margin;
	f32 half = F32Floor(input->window_width * 0.5f);
	f32 bottom = input->window_height - margin;
	EditorReferencesBuildSide(editor_references, ui, font, true, { margin, top, half - margin * 0.5f, bottom });
	EditorReferencesBuildSide(editor_references, ui, font, false, { half + margin * 0.5f, top, input->window_width - margin, bottom });
	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
}

#endif // WITH_EDITOR
