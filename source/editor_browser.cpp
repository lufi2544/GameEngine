/* date = December 23rd 2026 */

/* editor_browser.h. Included by editor.cpp. */

/////////////////////
//// How each class looks

struct editor_asset_look_t
{
	u32 asset_type;
	char *name;
	ui_color_t color;
};

static const editor_asset_look_t k_editor_asset_looks[] =
{
	{ AssetType_None,       "Folder",    UI_COLOR(196, 164, 92, 255)  },
	{ AssetType_Actor,      "Actor",     UI_COLOR(84, 148, 232, 255)  },
	{ AssetType_Mesh,       "Mesh",      UI_COLOR(72, 186, 176, 255)  },
	{ AssetType_Texture,    "Texture",   UI_COLOR(206, 84, 88, 255)   },
	{ AssetType_AddonShape, "Addon",     UI_COLOR(92, 176, 92, 255)   },
	{ AssetType_Animation,  "Animation", UI_COLOR(168, 108, 224, 255) },
	{ AssetType_Widget,     "Widget",    UI_COLOR(224, 128, 188, 255) },
	{ AssetType_Level,      "Level",     UI_COLOR(236, 150, 62, 255)  },
	{ AssetType_Blueprint,  "Blueprint", UI_COLOR(96, 122, 236, 255)  },
	{ AssetType_InputAction, "Input action", UI_COLOR(196, 196, 206, 255) },
	{ AssetType_ActionSet,  "Action set", UI_COLOR(142, 152, 172, 255) },
	{ AssetType_GameMode,   "Game mode", UI_COLOR(208, 176, 120, 255) },
	{ AssetType_CameraEffect, "Camera effect", UI_COLOR(120, 200, 224, 255) },
	{ AssetType_WidgetAnimation, "Widget animation", UI_COLOR(236, 160, 160, 255) },
};
static_assert((ArrayCount(k_editor_asset_looks)) == AssetType_Num, "One row per class of asset of the engine, in enum order");

/* The game's classes take turns with these. */
static const ui_color_t k_editor_game_asset_colors[] =
{
	UI_COLOR(214, 200, 84, 255), UI_COLOR(120, 200, 236, 255), UI_COLOR(236, 112, 132, 255), UI_COLOR(152, 208, 120, 255),
	UI_COLOR(200, 150, 110, 255), UI_COLOR(150, 150, 236, 255),
};

global_f ui_color_t
EditorAssetTypeColor(u32 asset_type)
{
	if(asset_type < AssetType_Num)
	{
		return k_editor_asset_looks[asset_type].color;
	}
	return k_editor_game_asset_colors[(asset_type - GAME_TYPE_FIRST) % ArrayCount(k_editor_game_asset_colors)];
}

global_f char*
EditorAssetTypeName(u32 asset_type)
{
	if(asset_type < AssetType_Num)
	{
		return k_editor_asset_looks[asset_type].name;
	}
	asset_type_desc_t *desc = AssetTypeDesc(asset_type);
	return (desc && desc->file_name) ? desc->file_name : (char*)"?";
}

/** The colour, darker: behind a text. */
internal_f ui_color_t
EditorAssetTypeDarkColor(u32 asset_type)
{
	ui_color_t color = EditorAssetTypeColor(asset_type);
	return UI_COLOR((color & 0xFF) * 2 / 5, ((color >> 8) & 0xFF) * 2 / 5, ((color >> 16) & 0xFF) * 2 / 5, 255);
}

/////////////////////
//// What there is to see (no UI)

/** Where a class goes in editor_browser_t::b_types: the engine's by their number, the game's after them. */
internal_f u32
EditorBrowserTypeSlot(u32 asset_type)
{
	u32 slot = (asset_type < AssetType_Num) ? asset_type : (AssetType_Num + (asset_type - GAME_TYPE_FIRST));
	return (slot < EDITOR_BROWSER_TYPES_MAX) ? slot : 0;
}

/** The length of the folder a path is in ("../data/a.png" -> 7), 0 if it is in none that can be opened: ".." is outside the project. */
internal_f u32
EditorBrowserParentLength(char *path, u32 length)
{
	u32 parent = 0;
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if(path[idx] == '/')
		{
			parent = idx;
		}
	}
	b32 b_outside = (parent == 0) || ((parent >= 2) && (path[parent - 1] == '.') && (path[parent - 2] == '.')) ||
	                ((parent == 1) && (path[0] == '.'));
	return b_outside ? 0 : parent;
}

/** The folder a path is in, as a name. NAME_NONE: none. */
internal_f name_t
EditorBrowserParent(string_table_t *string_table, name_t path)
{
	char folder[PLATFORM_MAX_PATH];
	u32 length = EditorBrowserParentLength(NameText(path), NameSize(path));
	if((length == 0) || (length >= sizeof(folder)))
	{
		return NAME_NONE;
	}
	text_format(folder, sizeof(folder), "%.*s", (s32)length, NameText(path));
	return NameFromText(string_table, folder);
}

/** a < b with '/' before every other letter: what is in a folder goes right after it ("meshes/city" before "meshes_old"). */
internal_f b32
EditorBrowserPathBefore(char *a, char *b)
{
	while(*a && (*a == *b))
	{
		++a;
		++b;
	}
	u32 letter_a = (*a == '/') ? 1 : (u32)(u8)*a;
	u32 letter_b = (*b == '/') ? 1 : (u32)(u8)*b;
	return letter_a < letter_b;
}

global_f name_t*
EditorBrowserFolders(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, u32 *count)
{
	*count = 0;

	// At most, a folder per level of each asset's path; in practice a few: the array takes what there is and is cut at the end.
	u32 capacity = (u32)((arena->size - arena->used) / sizeof(name_t));
	capacity = (capacity < ASSETS_MAX) ? capacity : ASSETS_MAX;
	name_t *folders = push_array(arena, capacity, name_t);
	name_t last = NAME_NONE; // the registry goes by path: nearly always the same folder as the one before
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		name_t path = asset_registry->assets[idx].path;
		u32 length = EditorBrowserParentLength(NameText(path), NameSize(path));
		if((length == NameSize(last)) && bytes_compare(NameText(path), NameText(last), length))
		{
			continue;
		}
		last = EditorBrowserParent(string_table, path);

		// It and the ones it is in, until one that is already here, each in its place.
		for(name_t folder = last;
			!NameIsNone(folder) && (*count < capacity);
			folder = EditorBrowserParent(string_table, folder))
		{
			u32 place = 0;
			while((place < *count) && EditorBrowserPathBefore(NameText(folders[place]), NameText(folder)))
			{
				++place;
			}
			if((place < *count) && NameEquals(folders[place], folder))
			{
				break;
			}
			for(u32 move = *count;
				move > place;
				--move)
			{
				folders[move] = folders[move - 1];
			}
			folders[place] = folder;
			++*count;
		}
	}
	return folders;
}

/** True if path is inside folder; b_deep: or in one inside it. */
internal_f b32
EditorBrowserIsInside(name_t folder, name_t path, b32 b_deep)
{
	u32 length = NameSize(folder);
	char *text = NameText(path);
	if((NameSize(path) <= length) || !bytes_compare(text, NameText(folder), length) || (text[length] != '/'))
	{
		return false;
	}
	return b_deep || (EditorBrowserParentLength(text, NameSize(path)) == length);
}

internal_f char
EditorBrowserLowerCase(char c)
{
	return ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
}

/** True if every word of the search is somewhere in the name. */
global_f b32
EditorBrowserMatches(char *name, char *search)
{
	char *word = search;
	while(*word)
	{
		if(*word == ' ')
		{
			++word;
			continue;
		}
		u32 length = 0;
		while(word[length] && (word[length] != ' '))
		{
			++length;
		}

		// This word, from any letter of the name.
		b32 b_found = false;
		for(char *from = name;
			*from && !b_found;
			++from)
		{
			u32 same = 0;
			while((same < length) && from[same] && (EditorBrowserLowerCase(from[same]) == EditorBrowserLowerCase(word[same])))
			{
				++same;
			}
			b_found = (same == length);
		}
		if(!b_found)
		{
			return false;
		}
		word += length;
	}
	return true;
}

/** If some class is asked for. */
internal_f b32
EditorBrowserHasTypes(editor_browser_t *browser)
{
	for(u32 slot = 0;
		slot < EDITOR_BROWSER_TYPES_MAX;
		++slot)
	{
		if(browser->b_types[slot])
		{
			return true;
		}
	}
	return false;
}

global_f b32
EditorBrowserIsFiltering(editor_browser_t *browser)
{
	return (browser->search[0] != 0) || EditorBrowserHasTypes(browser);
}

global_f void
EditorBrowserPickType(editor_browser_t *browser, u32 asset_type, b32 b_add)
{
	b32 *b_on = &browser->b_types[EditorBrowserTypeSlot(asset_type)];
	if(b_add)
	{
		*b_on = !*b_on;
		return;
	}

	// Alone, or with others: of several, the one clicked stays.
	b32 b_was_on = *b_on;
	*b_on = false;
	b32 b_others = EditorBrowserHasTypes(browser);
	bytes_set(browser->b_types, 0, sizeof(browser->b_types));
	*b_on = !b_was_on || b_others;
}

global_f void
EditorBrowserClearFilters(editor_browser_t *browser)
{
	browser->search[0] = 0;
	bytes_set(browser->b_types, 0, sizeof(browser->b_types));
}

global_f editor_browser_item_t*
EditorBrowserFind(arena_t *arena, editor_browser_t *browser, asset_registry_t *asset_registry, name_t *folders, u32 folder_count,
                  u32 *count)
{
	*count = 0;
	u32 most = folder_count + asset_registry->count;
	if(arena->used + sizeof(editor_browser_item_t) * (u64)(most + 1) > arena->size)
	{
		LOG(LogEditor, Error, "No room to list the assets");
		return 0;
	}
	editor_browser_item_t *items = push_array(arena, most + 1, editor_browser_item_t);

	// The folders inside, to go into them. Looking for something, only what is found.
	b32 b_filtering = EditorBrowserIsFiltering(browser);
	for(u32 idx = 0;
		!b_filtering && (idx < folder_count);
		++idx)
	{
		if(EditorBrowserIsInside(browser->folder, folders[idx], false))
		{
			items[(*count)++] = { folders[idx], 0 };
		}
	}

	b32 b_some_types = EditorBrowserHasTypes(browser);
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		b32 b_type = !b_some_types || browser->b_types[EditorBrowserTypeSlot(asset->type)];
		if(b_type && EditorBrowserIsInside(browser->folder, asset->path, b_filtering) && EditorBrowserMatches(asset->name, browser->search))
		{
			items[(*count)++] = { asset->path, asset };
		}
	}
	return items;
}

/////////////////////
//// New assets

global_f b32
EditorBrowserCanMakeAsset(u32 asset_type)
{
	return AssetTypeIsDataAsset(asset_type) || (asset_type == AssetType_Actor) || (asset_type == AssetType_Animation) ||
	       (asset_type == AssetType_Widget) || (asset_type == AssetType_Level);
}

/** An asset of a class with Inputs (a camera effect) does nothing without its blueprint: a new one by its side, that begins with the event of its class,
 * and the asset (data) says it. False, with why, if it could not be written. */
internal_f b32
EditorBrowserWriteItsBlueprint(string_table_t *string_table, char *folder, char *name, type_definition *type, u32 asset_type, void *data, char **reason)
{
	char blueprint_name[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];
	text_format(blueprint_name, sizeof(blueprint_name), "%s_blueprint", name);
	char *event = 0;
	for(u32 idx = 0;
		(idx < BlueprintFunctionCount()) && !event;
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		event = ((function->kind == BlueprintFunction_Event) && (function->asset_type == asset_type)) ? function->name : 0;
	}
	if(!AssetFileNewPath(path, folder, blueprint_name, reason, (char*)ASSET_FILE_EXTENSION) || !BlueprintEditorWriteNew(string_table, path, event))
	{
		return false;
	}
	member_definition *blueprint = BlueprintFindMember(type, (char*)"blueprint", cstr_size((char*)"blueprint"));
	if(blueprint)
	{
		*(soft_asset_t*)((u8*)data + blueprint->offset) = { NameFromText(string_table, path) };
	}
	if(asset_type == AssetType_CameraEffect)
	{
		camera_effect_t *effect = (camera_effect_t*)data;
		effect->strength = 1.0f;
		effect->seconds = 1.0f;
	}
	else if(asset_type == AssetType_WidgetAnimation)
	{
		((widget_animation_t*)data)->seconds = 0.3f;
	}
	return true;
}

global_f name_t
EditorBrowserNewAsset(engine_shared_data_t *shared_data, char *folder, char *name, u32 asset_type, char **reason)
{
	SCRATCH_ARENA(&g_memory.transient);
	string_table_t *string_table = SUBSYSTEM(shared_data, StringTable);
	asset_type_desc_t *desc = AssetTypeDesc(asset_type);
	char path[PLATFORM_MAX_PATH];
	*reason = "it needs a name";
	if(!name[0] || !desc ||
	   !AssetFileNewPath(path, folder, name, reason, (asset_type == AssetType_Level) ? desc->extension : (char*)ASSET_FILE_EXTENSION))
	{
		return NAME_NONE;
	}

	// Each class with what makes it valid; a Data Asset, all zero.
	b32 b_written = false;
	*reason = "the file could not be written";
	switch(asset_type)
	{
		case AssetType_Actor:
		{
			level_actor_desc_t *actor = push_struct_zeroed(temp_arena, level_actor_desc_t);
			actor->transform = TransformIdentity();
			b_written = ActorAssetSave(path, actor);
		} break;
		case AssetType_Animation:
		{
			b_written = AnimationToolWriteNew(string_table, path);
		} break;
		case AssetType_Widget:
		{
			b_written = WidgetToolWriteNew(string_table, path);
		} break;
		case AssetType_Blueprint:
		{
			b_written = BlueprintEditorWriteNew(string_table, path, 0);
		} break;
		case AssetType_Level:
		{
			level_desc_t *level = LevelDescCreate(temp_arena, 1);
			if(level)
			{
				level->lighting = LightingDefault();
				b_written = LevelFileSave(temp_arena, path, level, 0);
			}
		} break;
		default:
		{
			type_definition *type = AssetTypeIsDataAsset(asset_type) ? ReflectionFindType(desc->meta_type) : 0;
			if(type)
			{
				void *data = push_size_zeroed(temp_arena, type->size);
				if(!AssetTypeHasInputs(asset_type) || EditorBrowserWriteItsBlueprint(string_table, folder, name, type, asset_type, data, reason))
				{
					b_written = AssetFileSaveReflected(path, asset_type, data);
				}
			}
			else
			{
				*reason = "assets of this class are not made here";
			}
		} break;
	}
	return b_written ? NameFromText(string_table, path) : NAME_NONE;
}

/////////////////////
//// Pictures

/** The picture of a texture's card. b_loaded: one was loaded this frame, the others wait (one a frame: the editor does not stop when a
 * folder is opened). 0 = none yet. */
internal_f editor_browser_thumbnail_t*
EditorBrowserThumbnail(editor_browser_t *browser, engine_shared_data_t *shared_data, asset_t *asset, u64 ui_frame, b32 *b_loaded)
{
	// The one it has, or the best place for it: free, or the one that has been out of sight the longest.
	editor_browser_thumbnail_t *place = 0;
	for(u32 idx = 0;
		idx < EDITOR_BROWSER_THUMBNAILS_MAX;
		++idx)
	{
		editor_browser_thumbnail_t *thumbnail = &browser->thumbnails[idx];
		if(!NameIsNone(thumbnail->path) && NameEquals(thumbnail->path, asset->path))
		{
			thumbnail->seen_frame = ui_frame;
			return thumbnail->texture ? thumbnail : 0;
		}
		if(!place || (!NameIsNone(place->path) && (NameIsNone(thumbnail->path) || (thumbnail->seen_frame < place->seen_frame))))
		{
			place = thumbnail;
		}
	}
	asset_manager_t *asset_manager = shared_data ? SUBSYSTEM(shared_data, AssetManager) : 0;
	b32 b_on_screen = !NameIsNone(place->path) && (place->seen_frame + 1 >= ui_frame);
	if(*b_loaded || !asset_manager || b_on_screen || NameIsNone(asset->desc.texture.source))
	{
		return 0;
	}

	*b_loaded = true;
	AssetManagerRelease(shared_data, AssetType_Texture, place->texture);
	*place = {};
	place->path = asset->path;
	place->seen_frame = ui_frame;
	u32 width = 0;
	u32 height = 0;
	if(!ImagePNGSize(&g_memory.transient, NameText(asset->desc.texture.source), &width, &height) && width && height)
	{
		place->width = (f32)width;
		place->height = (f32)height;
		place->texture = AssetManagerTexture(asset_manager, asset->desc.texture.source);
	}
	return place->texture ? place : 0;
}

/** The class of the Data Asset that a blueprint is of (a quest), 0 = an actor's, or not a blueprint. Aside from the asset manager: what is only looked at
 * in the browser does not take its place there. */
internal_f asset_type_desc_t*
EditorBrowserBlueprintOwner(editor_browser_t *browser, engine_shared_data_t *shared_data, asset_t *asset, u64 ui_frame)
{
	if(!asset || (asset->type != AssetType_Blueprint) || !shared_data)
	{
		return 0;
	}

	// The one it has, or the best place for it: free, or the one that has been out of sight the longest.
	editor_browser_blueprint_t *place = 0;
	for(u32 idx = 0;
		idx < EDITOR_BROWSER_BLUEPRINTS_MAX;
		++idx)
	{
		editor_browser_blueprint_t *blueprint = &browser->blueprints[idx];
		if(NameEquals(blueprint->path, asset->path))
		{
			place = blueprint;
			break;
		}
		if(!place || (!NameIsNone(place->path) && (NameIsNone(blueprint->path) || (blueprint->seen_frame < place->seen_frame))))
		{
			place = blueprint;
		}
	}
	place->seen_frame = ui_frame;

	// Its file, only if it is another one or it was written since.
	u64 write_time = 0;
	PlatformFileWriteTime(NameText(asset->path), &write_time);
	if(!NameEquals(place->path, asset->path) || (place->write_time != write_time))
	{
		place->path = asset->path;
		place->write_time = write_time;
		place->asset_type = AssetType_None;
		SCRATCH_ARENA(&g_memory.transient);
		blueprint_asset_t *blueprint = push_struct_zeroed(temp_arena, blueprint_asset_t);
		char error[SERIALIZER_ERROR_MAX];
		if(AssetFileLoadReflected(shared_data, NameText(asset->path), AssetType_Blueprint, blueprint, error))
		{
			blueprint_needs_t needs;
			BlueprintNeeds(blueprint, &needs);
			place->asset_type = needs.asset_type;
		}
	}
	return place->asset_type ? AssetTypeDesc(place->asset_type) : 0;
}

/** Lets go of them all (the browser is closed). */
internal_f void
EditorBrowserReleaseThumbnails(editor_browser_t *browser, engine_shared_data_t *shared_data)
{
	for(u32 idx = 0;
		idx < EDITOR_BROWSER_THUMBNAILS_MAX;
		++idx)
	{
		if(browser->thumbnails[idx].texture)
		{
			AssetManagerRelease(shared_data, AssetType_Texture, browser->thumbnails[idx].texture);
		}
		browser->thumbnails[idx] = {};
	}
}

/////////////////////
//// The UI

/** The name on a card: without ".asset", which they all have. */
internal_f u32
EditorBrowserShownLength(char *name)
{
	u32 length = cstr_size(name);
	u32 extension = cstr_size(ASSET_FILE_EXTENSION);
	b32 b_asset = (length > extension) && bytes_compare(name + length - extension, (void*)ASSET_FILE_EXTENSION, extension);
	return b_asset ? (length - extension) : length;
}

/** A box at a rect of its parent showing length letters of text. Without background: the mouse is its card's. */
internal_f ui_box_t*
EditorBrowserTextAt(ui_state_t *ui, ui_rect_t rect, char *text, u32 length, ui_color_t color)
{
	ui_box_t *box = UIBuildBoxAt(ui, UIBoxFlag_DrawText, "", rect);
	UIBoxSetText(ui, box, text, length);
	box->text_color = color;
	return box;
}

/** What a card shows inside: its picture (or its class), a strip of its colour, and its name in two lines. */
internal_f void
EditorBrowserBuildCard(editor_browser_t *browser, editor_frame_t *frame, ui_state_t *ui, editor_browser_item_t *item, char *name,
                       b32 *b_loaded)
{
	u32 asset_type = item->asset ? item->asset->type : AssetType_None;
	f32 width = EDITOR_BROWSER_CARD_WIDTH;
	ui_rect_t area = { 1.0f, 1.0f, width - 1.0f, EDITOR_BROWSER_PICTURE_HEIGHT };
	ui_box_t *back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "", area);
	back->background_color = ui->theme.field_background;

	editor_browser_thumbnail_t *picture = 0;
	if(asset_type == AssetType_Texture)
	{
		picture = EditorBrowserThumbnail(browser, frame->shared_data, item->asset, ui->frame_index, b_loaded);
	}
	if(picture)
	{
		// As big as it fits, in the middle, with its own shape.
		f32 scale_x = (area.x1 - area.x0) / picture->width;
		f32 scale_y = (area.y1 - area.y0) / picture->height;
		f32 scale = (scale_x < scale_y) ? scale_x : scale_y;
		f32 left = F32Round(area.x0 + ((area.x1 - area.x0) - picture->width * scale) * 0.5f);
		f32 top = F32Round(area.y0 + ((area.y1 - area.y0) - picture->height * scale) * 0.5f);
		ui_rect_t rect = { left, top, left + F32Round(picture->width * scale), top + F32Round(picture->height * scale) };
		ui_box_t *image = UIBuildBoxAt(ui, UIBoxFlag_DrawImage, "", rect);
		UIBoxSetImage(image, picture->texture, { 0.0f, 0.0f, 1.0f, 1.0f }, UI_COLOR(255, 255, 255, 255));
	}
	else
	{
		back->background_color = EditorAssetTypeDarkColor(asset_type);
		char *type_name = EditorAssetTypeName(asset_type);
		ui_rect_t type_area = area;
		asset_type_desc_t *owner = EditorBrowserBlueprintOwner(browser, frame->shared_data, item->asset, ui->frame_index);
		if(owner)
		{
			// Whose it is, under its class.
			f32 middle = F32Round((area.y0 + area.y1) * 0.5f);
			f32 type_line = FontLineHeight(UI_STACK_TOP(ui, font));
			type_area = { area.x0, middle - type_line, area.x1, middle };
			ui_box_t *owner_label = EditorBrowserTextAt(ui, { area.x0, middle, area.x1, middle + type_line }, owner->file_name, cstr_size(owner->file_name), ui->theme.text);
			owner_label->flags |= UIBoxFlag_TextCenterX;
		}
		ui_box_t *label = EditorBrowserTextAt(ui, type_area, type_name, cstr_size(type_name), EditorAssetTypeColor(asset_type));
		label->flags |= UIBoxFlag_TextCenterX;
	}
	ui_box_t *strip = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "", { 1.0f, area.y1, width - 1.0f, area.y1 + 3.0f });
	strip->background_color = EditorAssetTypeColor(asset_type);

	// The name: the letters that fit in the first line, the rest in the second (cut there if it does not end).
	font_t *font = UI_STACK_TOP(ui, font);
	u32 length = EditorBrowserShownLength(name);
	u32 first = length;
	f32 room = width - 2.0f * UI_STACK_TOP(ui, text_padding);
	while((first > 1) && (FontTextWidth(font, name, first) > room))
	{
		--first;
	}
	f32 line = FontLineHeight(font);
	f32 y = area.y1 + 4.0f;
	EditorBrowserTextAt(ui, { 0.0f, y, width, y + line }, name, first, ui->theme.text);
	EditorBrowserTextAt(ui, { 0.0f, y + line, width, y + 2.0f * line }, name + first, length - first, ui->theme.text);
}

/** A folder among the cards: small, its colour and its name. What is looked for are the assets. */
internal_f void
EditorBrowserBuildFolder(ui_state_t *ui, char *name)
{
	f32 height = EDITOR_BROWSER_FOLDER_HEIGHT;
	ui_box_t *color = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "", { 6.0f, 8.0f, 18.0f, height - 8.0f });
	color->background_color = EditorAssetTypeColor(AssetType_None);
	ui_box_t *text = EditorBrowserTextAt(ui, { 20.0f, 0.0f, EDITOR_BROWSER_CARD_WIDTH, height }, name, 0, ui->theme.text);
	EditorToolSetTextCut(ui, text, name, EDITOR_BROWSER_CARD_WIDTH - 20.0f - 2.0f * text->text_padding);
}

/** The same as a row: its colour, its name, its class and the folder it is in. */
internal_f void
EditorBrowserBuildRow(editor_browser_t *browser, editor_frame_t *frame, ui_state_t *ui, editor_browser_item_t *item, char *name, f32 width)
{
	u32 asset_type = item->asset ? item->asset->type : AssetType_None;
	f32 height = EDITOR_BROWSER_ROW_HEIGHT;
	ui_box_t *color = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "", { 4.0f, 5.0f, 16.0f, height - 5.0f });
	color->background_color = EditorAssetTypeColor(asset_type);
	asset_type_desc_t *owner = EditorBrowserBlueprintOwner(browser, frame->shared_data, item->asset, ui->frame_index);
	char type_name[64];
	text_format(type_name, sizeof(type_name), (char*)(owner ? "%s: %s" : "%s%s"), EditorAssetTypeName(asset_type), owner ? owner->file_name : (char*)"");
	f32 type_x = F32Floor(width * 0.45f);
	f32 folder_x = type_x + 130.0f;
	EditorBrowserTextAt(ui, { 20.0f, 0.0f, type_x, height }, name, EditorBrowserShownLength(name), ui->theme.text);
	EditorBrowserTextAt(ui, { type_x, 0.0f, folder_x, height }, type_name, cstr_size(type_name), ui->theme.text_weak);
	if(folder_x < width)
	{
		char *path = NameText(item->path);
		EditorBrowserTextAt(ui, { folder_x, 0.0f, width, height }, path, EditorBrowserParentLength(path, NameSize(item->path)), ui->theme.text_weak);
	}
}

/** The items, as cards or rows. Only the ones that can be seen are built. */
internal_f void
EditorBrowserBuildItems(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, editor_browser_item_t *items, u32 count, f32 width, f32 height,
                        u64 menu_key)
{
	editor_browser_t *browser = &editor->browser;
	ui_box_t *area = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###browser_items");
	area->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	area->pref_size[UIAxis_Y] = UIPixels(height, 1.0f);
	area->child_layout_axis = UIAxis_Y;
	UIPushParent(ui, area);

	// How they are laid out: columns of cards, or one of rows.
	f32 step_x = browser->b_list ? width : (EDITOR_BROWSER_CARD_WIDTH + EDITOR_BROWSER_GAP);
	f32 step_y = browser->b_list ? EDITOR_BROWSER_ROW_HEIGHT : (EDITOR_BROWSER_CARD_HEIGHT + EDITOR_BROWSER_GAP);
	f32 item_width = browser->b_list ? (width - UI_SCROLLBAR_WIDTH - 2.0f) : EDITOR_BROWSER_CARD_WIDTH;
	u32 columns = browser->b_list ? 1 : (u32)((width - UI_SCROLLBAR_WIDTH) / step_x);
	columns = (columns > 0) ? columns : 1;

	// Among the cards, the folders go first and are not as tall: rows of their own.
	u32 folders = 0;
	while(!browser->b_list && (folders < count) && !items[folders].asset)
	{
		++folders;
	}
	f32 folder_step = EDITOR_BROWSER_FOLDER_HEIGHT + EDITOR_BROWSER_GAP;
	f32 folders_height = (f32)((folders + columns - 1) / columns) * folder_step;
	u32 rows = (count - folders + columns - 1) / columns;

	// The room they all take: what the box scrolls. They float over it, where they go.
	f32 content = folders_height + (f32)rows * step_y;
	UISpacer(ui, content);
	f32 most = (content > height) ? (content - height) : 0.0f;
	f32 scroll = (area->scroll_y < most) ? area->scroll_y : most;

	b32 b_loaded = false;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		b32 b_folder = (idx < folders);
		u32 place = b_folder ? idx : (idx - folders);
		f32 x = (f32)(place % columns) * step_x;
		f32 y = (b_folder ? ((f32)(place / columns) * folder_step) : (folders_height + (f32)(place / columns) * step_y)) - scroll;
		f32 item_height = b_folder ? EDITOR_BROWSER_FOLDER_HEIGHT : (browser->b_list ? EDITOR_BROWSER_ROW_HEIGHT : EDITOR_BROWSER_CARD_HEIGHT);
		if(y + item_height <= 0.0f)
		{
			continue;
		}
		if(y >= height)
		{
			break;
		}
		editor_browser_item_t *item = &items[idx];
		char *path = NameText(item->path);
		char *name = item->asset ? item->asset->name : EditorFileName(path);

		// Keyed by the path: the same card after a Refresh, whatever its index.
		char key[PLATFORM_MAX_PATH + 16];
		text_format(key, sizeof(key), "###asset_%s", path);
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip;
		ui_box_t *card = UIBuildBoxAt(ui, flags, key, { x, y, x + item_width, y + item_height });
		b32 b_selected = NameEquals(item->path, editor->selected_asset);
		if(b_selected)
		{
			browser->selected_rect = { area->rect.x0 + x, area->rect.y0 + y, area->rect.x0 + x + item_width, area->rect.y0 + y + item_height };
		}
		card->background_color = b_selected ? EDITOR_LOG_SELECTED_COLOR : (browser->b_list ? ui->theme.panel_background : ui->theme.button_background);
		card->border_color = ui->theme.accent;
		card->flags |= (b_selected && !browser->b_list) ? UIBoxFlag_DrawBorder : 0;

		ui_signal_t signal = UISignalFromBox(ui, card);
		if(signal.b_clicked || signal.b_right_clicked)
		{
			frame->asset_clicked = item->path;
		}
		if(signal.b_double_clicked)
		{
			if(item->asset)
			{
				frame->asset_opened = item->path;
				frame->b_open_in_window = ui->input.b_ctrl;
			}
			else
			{
				browser->folder = item->path;
			}
		}
		if(signal.b_right_clicked)
		{
			browser->menu_path = item->path;
			UIPopupOpen(ui, menu_key);
		}
		if(signal.b_drag_started && item->asset && (item->asset->type == AssetType_Actor))
		{
			frame->asset_dragged = item->path;
		}

		UIPushParent(ui, card);
		if(browser->b_list)
		{
			EditorBrowserBuildRow(browser, frame, ui, item, name, item_width);
		}
		else if(b_folder)
		{
			EditorBrowserBuildFolder(ui, name);
		}
		else
		{
			EditorBrowserBuildCard(browser, frame, ui, item, name, &b_loaded);
		}
		UIPopParent(ui);
	}

	// Nothing: why, and the way out.
	if(count == 0)
	{
		b32 b_filtering = EditorBrowserIsFiltering(browser);
		ui_box_t *box = UIBuildBoxAt(ui, 0, "###browser_empty", { 8.0f, 8.0f, width, 64.0f });
		box->child_layout_axis = UIAxis_Y;
		UIPushParent(ui, box);
		UILabel(ui, b_filtering ? (char*)"Nothing here with this search and filters" : (char*)"This folder is empty");
		if(b_filtering && UIButton(ui, "Clear filters###browser_empty_clear").b_clicked)
		{
			EditorBrowserClearFilters(browser);
		}
		UIPopParent(ui);
	}
	UIPopParent(ui);
}

/** If a folder of the tree is folded; b_toggle: now the other way. */
internal_f b32
EditorBrowserFolderClosed(editor_browser_t *browser, name_t folder, b32 b_toggle)
{
	name_t *free_place = 0;
	for(u32 idx = 0;
		idx < EDITOR_BROWSER_CLOSED_MAX;
		++idx)
	{
		name_t *closed = &browser->closed_folders[idx];
		if(NameEquals(*closed, folder))
		{
			if(b_toggle)
			{
				*closed = NAME_NONE;
				return false;
			}
			return true;
		}
		if(NameIsNone(*closed) && !free_place)
		{
			free_place = closed;
		}
	}
	if(b_toggle && free_place)
	{
		*free_place = folder;
		return true;
	}
	return false;
}

/** The folders on the left: a click opens one, its arrow folds it. */
internal_f void
EditorBrowserBuildTree(editor_browser_t *browser, ui_state_t *ui, name_t *folders, u32 count, f32 height)
{
	ui_box_t *tree = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###browser_tree");
	tree->pref_size[UIAxis_X] = UIPixels(EDITOR_BROWSER_TREE_WIDTH, 1.0f);
	tree->pref_size[UIAxis_Y] = UIPixels(height, 1.0f);
	tree->child_layout_axis = UIAxis_Y;
	UIPushParent(ui, tree);

	name_t hidden = NAME_NONE; // a folded one: what is inside it is not shown
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		name_t folder = folders[idx];
		if(!NameIsNone(hidden) && EditorBrowserIsInside(hidden, folder, true))
		{
			continue;
		}
		hidden = NAME_NONE;

		// How deep it is, and if there is something to fold (the next one is inside it).
		char *path = NameText(folder);
		u32 depth = 0;
		for(u32 length = EditorBrowserParentLength(path, NameSize(folder));
			length > 0;
			length = EditorBrowserParentLength(path, length))
		{
			++depth;
		}
		b32 b_has_folders = (idx + 1 < count) && EditorBrowserIsInside(folder, folders[idx + 1], true);
		b32 b_closed = EditorBrowserFolderClosed(browser, folder, false);

		char key[PLATFORM_MAX_PATH + 16];
		text_format(key, sizeof(key), "###folder_%s", path);
		ui_box_t *row = UIBuildBox(ui, 0, key);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
		row->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
		row->child_layout_axis = UIAxis_X;
		UIPushParent(ui, row);
		UISpacer(ui, 14.0f * (f32)depth);
		ui_box_t *arrow = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText, b_closed ? (char*)">###arrow" : (char*)"v###arrow");
		arrow->pref_size[UIAxis_X] = UIPixels(16.0f, 1.0f);
		arrow->text_color = b_has_folders ? ui->theme.text_weak : 0; // nothing to fold: only its room
		if(UISignalFromBox(ui, arrow).b_clicked && b_has_folders)
		{
			b_closed = EditorBrowserFolderClosed(browser, folder, true);
		}
		char name[PLATFORM_MAX_PATH + 16];
		text_format(name, sizeof(name), "%s###name", EditorFileName(path));
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *label = UIBuildBox(ui, flags, name);
		label->pref_size[UIAxis_X] = UIPixels(EDITOR_BROWSER_TREE_WIDTH - 24.0f - 14.0f * (f32)depth, 0.0f);
		b32 b_current = NameEquals(folder, browser->folder);
		label->background_color = b_current ? ui->theme.title_background : ui->theme.panel_background;
		label->text_color = b_current ? ui->theme.accent : ui->theme.text;
		if(UISignalFromBox(ui, label).b_clicked)
		{
			browser->folder = folder;
		}
		UIPopParent(ui);
		if(b_closed)
		{
			hidden = folder;
		}
	}
	UIPopParent(ui);
}

/** Where the open folder is, each part a button that goes there. */
internal_f void
EditorBrowserBuildPath(editor_browser_t *browser, string_table_t *string_table, ui_state_t *ui)
{
	name_t parts[16];
	u32 count = 0;
	for(name_t folder = browser->folder;
		!NameIsNone(folder) && (count < ArrayCount(parts));
		folder = EditorBrowserParent(string_table, folder))
	{
		parts[count++] = folder;
	}
	for(u32 idx = count;
		idx > 0;
		--idx)
	{
		char text[PLATFORM_MAX_PATH + 32];
		text_format(text, sizeof(text), "%s###path_%u", EditorFileName(NameText(parts[idx - 1])), idx);
		ui_box_t *part = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText, text);
		ui_signal_t signal = UISignalFromBox(ui, part);
		part->text_color = signal.b_hovering ? ui->theme.accent : ui->theme.text;
		if(signal.b_clicked)
		{
			browser->folder = parts[idx - 1];
		}
		if(idx > 1)
		{
			UILabel(ui, ">").box->text_color = ui->theme.text_weak;
		}
	}
}

/** A button per class the project has assets of, with how many: pressed, only those are shown; with Ctrl, those too. In as many rows
 * as they need in this width: returns how many. */
internal_f u32
EditorBrowserBuildFilters(editor_browser_t *browser, asset_registry_t *asset_registry, ui_state_t *ui, f32 width)
{
	u32 row_count = 1;
	f32 x = 4.0f;
	UIRowBegin(ui, "");
	UISpacer(ui, 4.0f);
	for(u32 idx = 0;
		idx < AssetTypeCount();
		++idx)
	{
		asset_type_desc_t *desc = AssetTypeAt(idx);
		u32 count = 0;
		for(u32 asset = 0;
			asset < asset_registry->count;
			++asset)
		{
			count += (asset_registry->assets[asset].type == desc->asset_type) ? 1 : 0;
		}
		b32 *b_on = &browser->b_types[EditorBrowserTypeSlot(desc->asset_type)];
		if((desc->asset_type == AssetType_None) || ((count == 0) && !*b_on))
		{
			continue;
		}
		char text[96];
		text_format(text, sizeof(text), "%s %u###filter_%u", EditorAssetTypeName(desc->asset_type), count, desc->asset_type);
		EditorToolButtonRoom(ui, text, width, &x, &row_count);
		ui_signal_t signal = UIButton(ui, text);
		signal.box->background_color = *b_on ? EditorAssetTypeDarkColor(desc->asset_type) : ui->theme.button_background;
		signal.box->border_color = *b_on ? EditorAssetTypeColor(desc->asset_type) : ui->theme.border;
		signal.box->text_color = EditorAssetTypeColor(desc->asset_type);
		if(signal.b_clicked)
		{
			EditorBrowserPickType(browser, desc->asset_type, ui->input.b_ctrl);
		}
		UISpacer(ui, 4.0f);
	}
	if(EditorBrowserIsFiltering(browser))
	{
		char *text = (char*)"Clear filters###browser_clear";
		EditorToolButtonRoom(ui, text, width, &x, &row_count);
		if(UIButton(ui, text).b_clicked)
		{
			EditorBrowserClearFilters(browser);
		}
	}
	UIRowEnd(ui);
	return row_count;
}

/** The list of New: its name first, then what it is. */
internal_f void
EditorBrowserBuildNew(editor_browser_t *browser, editor_frame_t *frame, ui_state_t *ui)
{
	ui_signal_t button = UIButton(ui, "+ New###browser_new");
	if(button.b_clicked)
	{
		UIPopupOpen(ui, button.box->key);
	}
	ui_rect_t anchor = button.box->rect;
	anchor.x1 = anchor.x0 + 260.0f;
	if(!UIPopupBegin(ui, button.box->key, anchor))
	{
		return;
	}
	if(UITextField(ui, "Name###browser_new_name", browser->new_name, cstr_size(browser->new_name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(browser->new_name, sizeof(browser->new_name), "%.*s", (s32)length, text);
	}
	for(u32 idx = 0;
		idx < AssetTypeCount();
		++idx)
	{
		// What is made from nothing: the rest comes from a file (Import) or from the brush.
		asset_type_desc_t *desc = AssetTypeAt(idx);
		u32 asset_type = desc->asset_type;
		char item[96];
		text_format(item, sizeof(item), "%s###new_%u", EditorAssetTypeName(asset_type), asset_type);
		if(EditorBrowserCanMakeAsset(asset_type) && UIDropdownItem(ui, item, false))
		{
			frame->new_asset_type = asset_type;
		}
	}
	UIDropdownEnd(ui);
}

/** The menu of the right click: everything that can be done with that asset (or folder). */
internal_f void
EditorBrowserBuildMenu(editor_browser_t *browser, editor_frame_t *frame, ui_state_t *ui, u64 menu_key)
{
	if(!UIPopupBeginAtMouse(ui, menu_key, EDITOR_BROWSER_MENU_WIDTH))
	{
		return;
	}
	asset_t *asset = AssetRegistryFind(frame->asset_registry, browser->menu_path);
	if(UIDropdownItem(ui, "Open###menu_open", false))
	{
		if(asset)
		{
			frame->asset_opened = browser->menu_path;
		}
		else
		{
			browser->folder = browser->menu_path;
		}
	}
	if(asset && UIDropdownItem(ui, "Open in a new window###menu_window", false))
	{
		frame->asset_opened = browser->menu_path;
		frame->b_open_in_window = true;
	}
	if(asset && UIDropdownItem(ui, "References###menu_references", false))
	{
		frame->references_asked = browser->menu_path;
	}
	if(asset && UIDropdownItem(ui, "Duplicate###menu_duplicate", false))
	{
		frame->asset_duplicated = browser->menu_path;
	}
	if(asset && UIDropdownItem(ui, "Rename... (Ctrl+R)###menu_rename", false))
	{
		frame->asset_clicked = browser->menu_path;
		browser->b_rename_asked = true;
	}
	if(asset && UIDropdownItem(ui, "Delete...###menu_delete", false))
	{
		frame->asset_clicked = browser->menu_path;
		browser->b_delete_asked = true;
	}
	if(UIDropdownItem(ui, "Copy its path###menu_copy", false))
	{
		frame->path_copied = browser->menu_path;
	}
	if(UIDropdownItem(ui, "Show in its folder###menu_show", false))
	{
		frame->path_shown = browser->menu_path;
	}
	UIDropdownEnd(ui);
}

/** The box where the selected asset gets another name, under its card. What it changes is said before it is done. */
internal_f void
EditorBrowserBuildRename(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, u64 rename_key)
{
	editor_browser_t *browser = &editor->browser;
	asset_t *asset = AssetRegistryFind(frame->asset_registry, editor->selected_asset);
	b32 b_new = browser->b_rename_asked && asset && NameIsNone(frame->asset_clicked); // clicked in the menu, it is the selected one from the next frame
	if(b_new)
	{
		browser->b_rename_asked = false;
		browser->rename_path = asset->path;
		SCRATCH_ARENA(&g_memory.transient);
		name_t *users = 0;
		AssetFilesUsers(temp_arena, frame->asset_registry, SUBSYSTEM(frame->shared_data, StringTable), AssetsDir(), asset->path, &users, &browser->rename_users);
		text_format(browser->rename_name, sizeof(browser->rename_name), "%.*s", (s32)AssetFilesExtensionAt(asset->name), asset->name);
		UIPopupOpen(ui, rename_key);
	}
	ui_rect_t anchor = browser->selected_rect;
	if(anchor.x1 <= anchor.x0)
	{
		anchor = { ui->popup_open_x, ui->popup_open_y, ui->popup_open_x, ui->popup_open_y }; // out of sight
	}
	anchor.x1 = anchor.x0 + EDITOR_BROWSER_RENAME_WIDTH;
	if(!UIPopupBegin(ui, rename_key, anchor))
	{
		return;
	}

	// Enter renames; a click somewhere else only leaves what was written there.
	b32 b_done = false;
	ui_signal_t field = UITextField(ui, "New name###browser_rename_name", browser->rename_name, cstr_size(browser->rename_name));
	if(b_new)
	{
		UISetFocus(ui, field.box, browser->rename_name, cstr_size(browser->rename_name));
	}
	if(field.b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(browser->rename_name, sizeof(browser->rename_name), "%.*s", (s32)length, text);
		b_done = ui->input.b_enter_pressed;
	}
	char users[96];
	text_format(users, sizeof(users), (browser->rename_users == 0) ? (char*)"No file uses it" :
	            (browser->rename_users == 1) ? (char*)"%u file uses it: it will be changed too" : (char*)"%u files use it: they will be changed too",
	            browser->rename_users);
	UILabel(ui, users);
	b_done = UIButton(ui, "Rename###browser_rename_do").b_clicked || b_done;
	UIDropdownEnd(ui);
	if(b_done)
	{
		frame->asset_renamed = browser->rename_path;
		UIPopupClose(ui);
	}
}

/** The box where the selected asset is deleted, under its card: or, if somebody uses it, who. */
internal_f void
EditorBrowserBuildDelete(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, u64 delete_key)
{
	editor_browser_t *browser = &editor->browser;
	asset_t *asset = AssetRegistryFind(frame->asset_registry, editor->selected_asset);
	if(browser->b_delete_asked && asset && NameIsNone(frame->asset_clicked)) // clicked in the menu, it is the selected one from the next frame
	{
		browser->b_delete_asked = false;
		browser->delete_path = asset->path;
		browser->delete_made_from = AssetFilesMadeFrom(frame->shared_data, asset->path);
		SCRATCH_ARENA(&g_memory.transient);
		name_t *users = 0;
		AssetFilesUsers(temp_arena, frame->asset_registry, SUBSYSTEM(frame->shared_data, StringTable), AssetsDir(), asset->path, &users,
		                &browser->delete_user_count);
		for(u32 idx = 0;
			(idx < browser->delete_user_count) && (idx < ArrayCount(browser->delete_users));
			++idx)
		{
			browser->delete_users[idx] = users[idx];
		}
		UIPopupOpen(ui, delete_key);
	}
	ui_rect_t anchor = browser->selected_rect;
	if(anchor.x1 <= anchor.x0)
	{
		anchor = { ui->popup_open_x, ui->popup_open_y, ui->popup_open_x, ui->popup_open_y }; // out of sight
	}
	anchor.x1 = anchor.x0 + EDITOR_BROWSER_DELETE_WIDTH;
	if(!UIPopupBegin(ui, delete_key, anchor))
	{
		return;
	}
	char line[PLATFORM_MAX_PATH + 64];
	b32 b_done = false;
	if(browser->delete_user_count > 0)
	{
		// Who has to stop using it first.
		text_format(line, sizeof(line), "%s cannot be deleted: %u file%s use%s it", EditorFileName(NameText(browser->delete_path)), browser->delete_user_count,
		            (browser->delete_user_count == 1) ? (char*)"" : (char*)"s", (browser->delete_user_count == 1) ? (char*)"s" : (char*)"");
		UILabel(ui, line);
		u32 shown = (browser->delete_user_count < ArrayCount(browser->delete_users)) ? browser->delete_user_count : ArrayCount(browser->delete_users);
		for(u32 idx = 0;
			idx < shown;
			++idx)
		{
			text_format(line, sizeof(line), "    %s", EditorFileName(NameText(browser->delete_users[idx])));
			UILabel(ui, line);
		}
		if(shown < browser->delete_user_count)
		{
			text_format(line, sizeof(line), "    and %u more", browser->delete_user_count - shown);
			UILabel(ui, line);
		}
		if(UIButton(ui, "See its references###browser_delete_references").b_clicked)
		{
			frame->references_asked = browser->delete_path;
			b_done = true;
		}
	}
	else
	{
		text_format(line, sizeof(line), "Delete %s? No file uses it", EditorFileName(NameText(browser->delete_path)));
		UILabel(ui, line);
		UILabel(ui, "The game's code may: that is not seen here");
		if(!NameIsNone(browser->delete_made_from))
		{
			text_format(line, sizeof(line), "%s stays: Import may make it again", EditorFileName(NameText(browser->delete_made_from)));
			UILabel(ui, line);
		}
		if(UIButton(ui, "Delete###browser_delete_do").b_clicked)
		{
			frame->asset_deleted = browser->delete_path;
			b_done = true;
		}
	}
	UIDropdownEnd(ui);
	if(b_done)
	{
		UIPopupClose(ui);
	}
}

/** The whole browser in rect. Returns its box. */
internal_f ui_box_t*
EditorBuildBrowser(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, ui_rect_t rect)
{
	SCRATCH_ARENA(&g_memory.transient);
	editor_browser_t *browser = &editor->browser;
	asset_registry_t *asset_registry = frame->asset_registry;
	string_table_t *string_table = SUBSYSTEM(frame->shared_data, StringTable);

	// The folder open may be gone (a Refresh): the nearest one that is still there.
	u32 folder_count = 0;
	name_t *folders = EditorBrowserFolders(temp_arena, asset_registry, string_table, &folder_count);
	b32 b_there = false;
	while(!NameIsNone(browser->folder) && !b_there)
	{
		for(u32 idx = 0;
			idx < folder_count;
			++idx)
		{
			b_there = b_there || NameEquals(folders[idx], browser->folder);
		}
		if(!b_there)
		{
			browser->folder = EditorBrowserParent(string_table, browser->folder);
		}
	}
	if(!b_there && (folder_count > 0))
	{
		browser->folder = folders[0];
	}

	u32 flags = UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip;
	ui_box_t *panel = UIBuildBoxAt(ui, flags, "###browser", rect);
	panel->background_color = ui->theme.panel_background;
	panel->border_color = ui->theme.border;
	panel->child_layout_axis = UIAxis_Y;
	u64 menu_key = UIKeyFromString(panel->key, "###browser_menu");
	browser->selected_rect = {};
	UIPushParent(ui, panel);

	// Its top edge: dragged, it is taller or shorter (EditorBuildUI keeps it in range).
	ui_box_t *edge = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects, "###browser_edge");
	edge->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	edge->pref_size[UIAxis_Y] = UIPixels(5.0f, 1.0f);
	edge->background_color = ui->theme.title_background;
	ui_signal_t drag = UISignalFromBox(ui, edge);
	if(drag.b_pressed)
	{
		ui->drag_start_value = browser->height;
	}
	if(drag.b_dragging)
	{
		browser->height = ui->drag_start_value - drag.drag_delta_y;
	}

	// What to do, where it is, and what to look for.
	UIRowBegin(ui, "");
	UISpacer(ui, 4.0f);
	EditorBrowserBuildNew(browser, frame, ui);
	UISpacer(ui, 4.0f);
	frame->b_import_assets = UIButton(ui, "Import").b_clicked;
	UISpacer(ui, 4.0f);
	frame->b_refresh_assets = UIButton(ui, "Refresh").b_clicked;
	UISpacer(ui, 4.0f);
	if(UIButton(ui, browser->b_list ? (char*)"Cards###browser_view" : (char*)"List###browser_view").b_clicked)
	{
		browser->b_list = !browser->b_list;
	}
	if(!NameIsNone(browser->deleted_path))
	{
		UISpacer(ui, 4.0f);
		char put_back[PLATFORM_MAX_PATH + 32];
		text_format(put_back, sizeof(put_back), "Put back %s###browser_put_back", EditorFileName(NameText(browser->deleted_path)));
		frame->b_put_back = UIButton(ui, put_back).b_clicked;
	}
	UISpacer(ui, 12.0f);
	UISearchField(ui, "Search###browser_search", browser->search, sizeof(browser->search), EDITOR_BROWSER_SEARCH_WIDTH);
	UISpacer(ui, 12.0f);
	EditorBrowserBuildPath(browser, string_table, ui);
	UIRowEnd(ui);
	UISpacer(ui, 4.0f);
	u32 filter_rows = EditorBrowserBuildFilters(browser, asset_registry, ui, rect.x1 - rect.x0);
	UISpacer(ui, 4.0f);

	// The folders and what is in the open one.
	u32 count = 0;
	editor_browser_item_t *items = EditorBrowserFind(temp_arena, browser, asset_registry, folders, folder_count, &count);
	f32 body_height = (rect.y1 - rect.y0) - (5.0f + UITextBoxHeight(ui) + 8.0f + (f32)filter_rows * (UITextBoxHeight(ui) + 4.0f));
	body_height = (body_height > 1.0f) ? body_height : 1.0f;
	UIRowBegin(ui, "")->child_gap = 0.0f;
	EditorBrowserBuildTree(browser, ui, folders, folder_count, body_height);
	UISeparator(ui);
	f32 items_width = (rect.x1 - rect.x0) - EDITOR_BROWSER_TREE_WIDTH - 8.0f;
	EditorBrowserBuildItems(editor, frame, ui, items, count, (items_width > 1.0f) ? items_width : 1.0f, body_height, menu_key);
	UIRowEnd(ui);
	UIPopParent(ui);

	EditorBrowserBuildMenu(browser, frame, ui, menu_key);
	EditorBrowserBuildRename(editor, frame, ui, UIKeyFromString(panel->key, "###browser_rename"));
	EditorBrowserBuildDelete(editor, frame, ui, UIKeyFromString(panel->key, "###browser_delete"));
	return panel;
}
