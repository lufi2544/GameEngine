/* editor_tags.h. */

#if WITH_EDITOR

global_f void
EditorTagsCountAgain(editor_tags_t *editor_tags)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	bytes_set(editor_tags->uses, 0, sizeof(editor_tags->uses));
	editor_tags->next_file = 0;
	editor_tags->counted_write_time = gameplay_tags->write_time;
	editor_tags->counted_count = gameplay_tags->count;
}

/** The next files, and which tags each one says. True if they are all looked at. */
internal_f b32
EditorTagsCountStep(editor_tags_t *editor_tags)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	asset_registry_t *asset_registry = SUBSYSTEM(editor_tags->shared_data, AssetRegistry);
	string_table_t *string_table = SUBSYSTEM(editor_tags->shared_data, StringTable);
	for(u32 left = EDITOR_TAGS_FILES_PER_FRAME;
		(left > 0) && (editor_tags->next_file < asset_registry->count);
		--left)
	{
		SCRATCH_ARENA(&g_memory.transient);
		buffer_t text = {};
		asset_t *asset = &asset_registry->assets[editor_tags->next_file++];
		if(!PlatformReadFile(temp_arena, NameText(asset->path), &text))
		{
			continue;
		}

		// Once per file: "Enemy" counts a file with "Enemy.Boss" and "Enemy.Thug" once.
		u32 said_count = 0;
		name_t *said = AssetFilesTagsOf(temp_arena, string_table, text, &said_count);
		for(u32 idx = 0;
			(said_count > 0) && (idx < gameplay_tags->count);
			++idx)
		{
			b32 b_said = false;
			for(u32 at = 0;
				at < said_count;
				++at)
			{
				b_said = b_said || GameplayTagIsUnder(NameText(said[at]), NameText(gameplay_tags->list.tags[idx].name));
			}
			editor_tags->uses[idx] += b_said ? 1 : 0;
		}
	}
	return editor_tags->next_file >= asset_registry->count;
}

global_f b32
EditorTagsNew(editor_tags_t *editor_tags, char *text)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	char reason[GAMEPLAY_TAGS_REASON_MAX];
	name_t added = GameplayTagsAdd(gameplay_tags, text, reason);
	if(NameIsNone(added))
	{
		EditorNoticeSay(&editor_tags->notice, LogVerbosity_Error, "NOT added: %s", reason);
		return false;
	}
	editor_tags->selected = added;
	if(!GameplayTagsSave(gameplay_tags))
	{
		EditorNoticeSay(&editor_tags->notice, LogVerbosity_Error, "%s could NOT be written: see Log (F1)", gameplay_tags->path);
		return false;
	}
	return true;
}

/////////////////////
//// Its UI

/** A text typed in a field, with its 0. */
internal_f void
EditorTagsTypedText(ui_state_t *ui, char *out, u32 capacity)
{
	u32 length = 0;
	char *text = UIEditText(ui, &length);
	text_format(out, capacity, "%.*s", (s32)length, text);
}

/** A line of the tree: the last level of the tag, how many files say it, and its description. b_whole: the whole tag, when the ones above it
 * may not be seen. */
internal_f void
EditorTagsBuildRow(editor_tags_t *editor_tags, ui_state_t *ui, font_t *font, gameplay_tag_t *tag, u32 uses, b32 b_whole, ui_rect_t rect)
{
	char key[GAMEPLAY_TAG_LENGTH_MAX + 16];
	text_format(key, sizeof(key), "###tag_%s", NameText(tag->name));
	ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip, key, rect);
	b32 b_selected = NameEquals(tag->name, editor_tags->selected);
	box->background_color = b_selected ? ui->theme.button_background : ui->theme.panel_background;
	if(UISignalFromBox(ui, box).b_clicked)
	{
		editor_tags->selected = tag->name;
	}

	// How deep it is, and where its last level starts.
	char *text = NameText(tag->name);
	u32 depth = 0;
	u32 last = 0;
	for(u32 idx = 0;
		text[idx] && !b_whole;
		++idx)
	{
		if(text[idx] == '.')
		{
			++depth;
			last = idx + 1;
		}
	}
	f32 height = rect.y1 - rect.y0;
	f32 width = rect.x1 - rect.x0;
	f32 x = 8.0f + (f32)depth * EDITOR_TAGS_INDENT;
	UIPushParent(ui, box);
	EditorBrowserTextAt(ui, { x, 0.0f, width, height }, text + last, cstr_size(text + last), b_selected ? ui->theme.accent : ui->theme.text);
	x += F32Round(FontTextWidth(font, text + last, cstr_size(text + last))) + 16.0f;
	char about[UI_EDIT_MAX + 64];
	text_format(about, sizeof(about), "%u file%s%s%s", uses, (uses == 1) ? (char*)"" : (char*)"s", NameIsNone(tag->description) ? (char*)"" : (char*)"   ",
	            NameText(tag->description));
	EditorBrowserTextAt(ui, { x, 0.0f, width, height }, about, cstr_size(about), ui->theme.text_weak);
	UIPopParent(ui);
}

/** The tree: only the lines that are seen. */
internal_f void
EditorTagsBuildTree(editor_tags_t *editor_tags, ui_state_t *ui, font_t *font, ui_rect_t rect)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	UIPanelBegin(ui, "The tags of the project###tags_tree", { rect.x0, rect.y0, rect.x1, rect.y0 })->side_padding = 0.0f; // its rows go from side to side
	f32 width = rect.x1 - rect.x0;
	f32 height = (rect.y1 - rect.y0) - UITextBoxHeight(ui) - 2.0f * UI_PANEL_MARGIN;
	height = (height > 1.0f) ? height : 1.0f;
	ui_box_t *area = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###rows");
	area->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	area->pref_size[UIAxis_Y] = UIPixels(height, 1.0f);
	area->child_layout_axis = UIAxis_Y;
	UIPushParent(ui, area);

	// The ones that are called like what is searched.
	SCRATCH_ARENA(&g_memory.transient);
	u32 *shown = push_array(temp_arena, GAMEPLAY_TAGS_MAX, u32);
	u32 count = 0;
	for(u32 idx = 0;
		idx < gameplay_tags->count;
		++idx)
	{
		if(EditorBrowserMatches(NameText(gameplay_tags->list.tags[idx].name), editor_tags->search))
		{
			shown[count++] = idx;
		}
	}

	// The room they all take, and over it the ones on screen.
	f32 content = (f32)count * EDITOR_TAGS_ROW_HEIGHT;
	UISpacer(ui, content);
	f32 most = (content > height) ? (content - height) : 0.0f;
	f32 scroll = (area->scroll_y < most) ? area->scroll_y : most;
	for(u32 idx = (u32)(scroll / EDITOR_TAGS_ROW_HEIGHT);
		idx < count;
		++idx)
	{
		f32 y = (f32)idx * EDITOR_TAGS_ROW_HEIGHT - scroll;
		if(y >= height)
		{
			break;
		}
		EditorTagsBuildRow(editor_tags, ui, font, &gameplay_tags->list.tags[shown[idx]], editor_tags->uses[shown[idx]], editor_tags->search[0] != 0,
		                   { 2.0f, y, width - UI_SCROLLBAR_WIDTH - 2.0f, y + EDITOR_TAGS_ROW_HEIGHT });
	}
	if(count == 0)
	{
		char *none = editor_tags->search[0] ? (char*)"Nothing found" : (char*)"There are no tags yet: write one above (Enemy.Boss) and press Enter";
		EditorBrowserTextAt(ui, { 8.0f, 4.0f, width, 4.0f + EDITOR_TAGS_ROW_HEIGHT }, none, cstr_size(none), ui->theme.text_weak);
	}
	UIPopParent(ui);
	UIPanelEnd(ui);
}

/** The one that is picked: its name, its description and what can be done with it. */
internal_f void
EditorTagsBuildPicked(editor_tags_t *editor_tags, ui_state_t *ui, ui_rect_t rect)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	gameplay_tag_t *tag = GameplayTagsFind(gameplay_tags, editor_tags->selected);
	UIPanelBegin(ui, tag ? NameText(tag->name) : (char*)"No tag picked###tags_picked", { rect.x0, rect.y0, rect.x1, rect.y0 });
	if(!tag)
	{
		UILabel(ui, "Click one to change it").box->text_color = ui->theme.text_weak;
		UIPanelEnd(ui);
		return;
	}

	// Its name, whole: the files that say it change with it.
	UIPushLabelWidth(ui, 90.0f);
	char *name = NameText(tag->name);
	if(UITextField(ui, "Name###tag_name", name, cstr_size(name)).b_committed)
	{
		char typed[UI_EDIT_MAX + 1];
		EditorTagsTypedText(ui, typed, sizeof(typed));
		if(cstr_size(typed) >= sizeof(editor_tags->asked_text))
		{
			EditorNoticeSay(&editor_tags->notice, LogVerbosity_Error, "NOT renamed: a tag has %u letters at most", GAMEPLAY_TAG_LENGTH_MAX - 1);
		}
		else if(!cstr_compare(typed, name))
		{
			text_format(editor_tags->asked_text, sizeof(editor_tags->asked_text), "%s", typed);
			editor_tags->asked = EditorTagsAsked_Rename;
		}
	}

	// What it is for.
	char *description = NameText(tag->description);
	if(UITextField(ui, "About###tag_about", description, cstr_size(description)).b_committed)
	{
		char typed[UI_EDIT_MAX + 1];
		EditorTagsTypedText(ui, typed, sizeof(typed));
		name_t about = typed[0] ? NameFromText(gameplay_tags->string_table, typed) : NAME_NONE;
		if(!NameEquals(about, tag->description))
		{
			tag->description = about;
			if(!GameplayTagsSave(gameplay_tags))
			{
				EditorNoticeSay(&editor_tags->notice, LogVerbosity_Error, "%s could NOT be written: see Log (F1)", gameplay_tags->path);
			}
		}
	}
	UIPopLabelWidth(ui);

	// Who says it.
	u32 uses = editor_tags->uses[(u32)(tag - gameplay_tags->list.tags)];
	char text[96];
	text_format(text, sizeof(text), "%u file%s it, or one under it", uses, (uses == 1) ? (char*)" says" : (char*)"s say");
	UILabel(ui, text).box->text_color = ui->theme.text_weak;
	UILabel(ui, "The code may say it too: that is not seen here").box->text_color = ui->theme.text_weak;
	if(UIButton(ui, "Delete###tag_delete").b_clicked)
	{
		editor_tags->asked = EditorTagsAsked_Delete;
	}
	UIPanelEnd(ui);
}

global_f void
EditorTagsUpdate(editor_tags_t *editor_tags, ui_input_t *input, ui_draw_list_t *draw, font_t *font)
{
	ui_state_t *ui = &editor_tags->ui;
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(editor_tags->shared_data, GameplayTags);
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);
	EditorToolBackground(ui, input);

	// The list is another one (its file changed, or one was made in the Inspector): who says each one, again.
	if((editor_tags->counted_write_time != gameplay_tags->write_time) || (editor_tags->counted_count != gameplay_tags->count))
	{
		EditorTagsCountAgain(editor_tags);
	}
	b32 b_counted = EditorTagsCountStep(editor_tags);

	// A new one, what is searched, and its file.
	f32 margin = EDITOR_TAGS_MARGIN;
	UIPanelBegin(ui, "Tags###tags", { margin, margin, input->window_width - margin, margin });
	UIRowBegin(ui, "");
	if(UITextField(ui, "New tag###tag_new", (char*)"", 0).b_committed)
	{
		char typed[UI_EDIT_MAX + 1];
		EditorTagsTypedText(ui, typed, sizeof(typed));
		if(typed[0])
		{
			EditorTagsNew(editor_tags, typed);
		}
	}
	UISpacer(ui, 12.0f);
	UISearchField(ui, "Find a tag###tags_search", editor_tags->search, sizeof(editor_tags->search), 220.0f);
	UISpacer(ui, 12.0f);
	if(UIButton(ui, "Refresh###tags_refresh").b_clicked)
	{
		if(GameplayTagsLoad(gameplay_tags))
		{
			EditorNoticeSay(&editor_tags->notice, LogVerbosity_Log, "%s read: %u tags", GAMEPLAY_TAGS_FILE, gameplay_tags->count);
		}
		else
		{
			EditorNoticeSay(&editor_tags->notice, LogVerbosity_Error, "%s could NOT be read, the tags stay as they were: see Log (F1)", GAMEPLAY_TAGS_FILE);
		}
		EditorTagsCountAgain(editor_tags);
	}
	UIRowEnd(ui);
	UILabel(ui, b_counted ? (char*)"A dot makes a level: whoever asks for Enemy finds an Enemy.Boss too. Every change is saved at once" :
	                        (char*)"Looking who says each one...").box->text_color = ui->theme.text_weak;
	UIPanelEnd(ui);

	// The tree, and the picked one at its right.
	f32 top = margin + 3.0f * UITextBoxHeight(ui) + 2.0f * UI_PANEL_MARGIN + margin;
	f32 split = input->window_width - margin - EDITOR_TAGS_SIDE_WIDTH;
	f32 bottom = input->window_height - margin;
	EditorTagsBuildTree(editor_tags, ui, font, { margin, top, split - margin, bottom });
	EditorTagsBuildPicked(editor_tags, ui, { split, top, input->window_width - margin, bottom });
	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
}

#endif // WITH_EDITOR
