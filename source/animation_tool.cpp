/* date = December 18th 2026 */

#if WITH_EDITOR

/** The tool whose UI is being drawn: the custom_draw of a box only gets the box. */
global animation_tool_t *g_animation_tool_drawn;

#define ANIMATION_TOOL_WHITE UI_COLOR(255, 255, 255, 255)
#define ANIMATION_TOOL_RED   UI_COLOR(255, 95, 95, 255)

struct animation_tool_preview_scale_desc_t
{
	u32 scale;   // enum_animation_tool_preview_scale
	char *name;
	f32 times;   // pixels of the screen per pixel of the drawing, 0 = as big as it fits
};

static const animation_tool_preview_scale_desc_t k_animation_tool_preview_scales[] =
{
	{ AnimationToolPreviewScale_Fit, "Fit", 0.0f },
	{ AnimationToolPreviewScale_1,   "1x",  1.0f },
	{ AnimationToolPreviewScale_2,   "2x",  2.0f },
	{ AnimationToolPreviewScale_4,   "4x",  4.0f },
	{ AnimationToolPreviewScale_8,   "8x",  8.0f },
};
static_assert((ArrayCount(k_animation_tool_preview_scales)) == AnimationToolPreviewScale_Num, "A row per scale, in enum order");

struct animation_tool_preview_background_desc_t
{
	u32 background;   // enum_animation_tool_preview_background
	char *name;
	ui_color_t color;
	ui_color_t second; // the other squares; the same as color = plain
};

static const animation_tool_preview_background_desc_t k_animation_tool_preview_backgrounds[] =
{
	{ AnimationToolPreviewBackground_Dark,    "Dark",    UI_COLOR(52, 52, 60, 255),    UI_COLOR(52, 52, 60, 255) },
	{ AnimationToolPreviewBackground_Checker, "Squares", UI_COLOR(150, 150, 150, 255), UI_COLOR(105, 105, 105, 255) },
	{ AnimationToolPreviewBackground_Light,   "Light",   UI_COLOR(225, 225, 230, 255), UI_COLOR(225, 225, 230, 255) },
};
static_assert((ArrayCount(k_animation_tool_preview_backgrounds)) == AnimationToolPreviewBackground_Num,
              "A row per background, in enum order");

internal_f void
AnimationToolNotify(animation_tool_t *tool, u32 verbosity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	EditorNoticeSet(&tool->notice, verbosity, format, args);
	va_end(args);
}

/////////////////////
//// Undo

internal_f animation_t*
AnimationToolHistoryEntry(animation_tool_t *tool, u32 position)
{
	return &tool->history[(tool->history_first + position) % ANIMATION_TOOL_UNDO_MAX];
}

/** The animation as it is now, if it changed. */
internal_f void
AnimationToolRecord(animation_tool_t *tool)
{
	if(NameIsNone(tool->file) || AnimationEqual(&tool->animation, AnimationToolHistoryEntry(tool, tool->history_position)))
	{
		return;
	}
	// What was undone cannot be done again after another change.
	tool->history_count = tool->history_position + 1;
	if(tool->history_saved > (s32)tool->history_position)
	{
		tool->history_saved = -1;
	}
	if(tool->history_count == ANIMATION_TOOL_UNDO_MAX)
	{
		tool->history_first = (tool->history_first + 1) % ANIMATION_TOOL_UNDO_MAX;
		--tool->history_count;
		tool->history_saved = (tool->history_saved > 0) ? (tool->history_saved - 1) : -1;
	}
	tool->history_position = tool->history_count++;
	*AnimationToolHistoryEntry(tool, tool->history_position) = tool->animation;
}

global_f b32
AnimationToolIsDirty(animation_tool_t *tool)
{
	return !NameIsNone(tool->file) && ((tool->history_saved != (s32)tool->history_position) ||
	                      !AnimationEqual(&tool->animation, AnimationToolHistoryEntry(tool, tool->history_position)));
}

internal_f void
AnimationToolGoTo(animation_tool_t *tool, u32 position)
{
	tool->history_position = position;
	tool->animation = *AnimationToolHistoryEntry(tool, position);
	if(!AnimationFindState(&tool->animation, tool->selected))
	{
		tool->selected = 0;
	}
}

global_f void
AnimationToolUndo(animation_tool_t *tool)
{
	AnimationToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position == 0))
	{
		AnimationToolNotify(tool, LogVerbosity_Log, "Nothing to undo");
		return;
	}
	AnimationToolGoTo(tool, tool->history_position - 1);
}

global_f void
AnimationToolRedo(animation_tool_t *tool)
{
	AnimationToolRecord(tool);
	if(NameIsNone(tool->file) || (tool->history_position + 1 >= tool->history_count))
	{
		AnimationToolNotify(tool, LogVerbosity_Log, "Nothing to redo");
		return;
	}
	AnimationToolGoTo(tool, tool->history_position + 1);
}

/////////////////////
//// Files

global_f void
AnimationToolInit(animation_tool_t *tool, arena_t *memory, asset_registry_t *asset_registry, asset_manager_t *asset_manager,
                  string_table_t *string_table, arena_t *scratch_arena)
{
	*tool = {};
	tool->history = push_array(memory, ANIMATION_TOOL_UNDO_MAX, animation_t);
	tool->asset_registry = asset_registry;
	tool->asset_manager = asset_manager;
	tool->string_table = string_table;
	tool->scratch = scratch_arena;
	tool->b_follow_arrows = true;
}

/** The nodes back in sight, from the top left one. */
internal_f void
AnimationToolFitGraph(animation_tool_t *tool)
{
	f32 left = 0.0f;
	f32 top = 0.0f;
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_node_t *node = &tool->animation.states[idx].node;
		left = ((idx == 0) || (node->x < left)) ? node->x : left;
		top = ((idx == 0) || (node->y < top)) ? node->y : top;
	}
	tool->graph_x = 24.0f - left;
	tool->graph_y = 48.0f - top; // under the buttons
}

global_f b32
AnimationToolOpen(animation_tool_t *tool, name_t file)
{
	char error[SERIALIZER_ERROR_MAX];
	u32 warning_count = 0;
	SCRATCH_ARENA(tool->scratch);
	animation_t *loaded = push_struct(temp_arena, animation_t);
	char *name = EditorFileName(NameText(file));
	if(!AnimationAssetLoad(temp_arena, NameText(file), tool->string_table, loaded, error, &warning_count))
	{
		LOG(LogAnimation, Error, "%s could not be opened: %s", NameText(file), error);
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT opened, %s: %s", name, error);
		return false;
	}
	tool->animation = *loaded;
	tool->file = file;
	tool->b_unknown_keys = (warning_count > 0);
	tool->selected = tool->animation.initial;
	tool->history_first = 0;
	tool->history_count = 1;
	tool->history_position = 0;
	tool->history_saved = 0;
	tool->history[0] = tool->animation;
	tool->b_assigning = false;
	tool->arrow_from = 0;
	tool->sheet_shown = NAME_NONE;
	AnimationToolFitGraph(tool);
	if(tool->b_unknown_keys)
	{
		AnimationToolNotify(tool, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
	}
	return true;
}

/** The picture of a Texture asset. Read the first time it is asked for. 0 = there is none, or it cannot be read. */
internal_f animation_tool_sheet_t*
AnimationToolSheet(animation_tool_t *tool, name_t texture)
{
	if(NameIsNone(texture))
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < tool->sheet_count;
		++idx)
	{
		if(NameEquals(tool->sheets[idx].texture, texture))
		{
			return !NameIsNone(tool->sheets[idx].source) ? &tool->sheets[idx] : 0;
		}
	}
	if(tool->sheet_count == ANIMATION_TOOL_MAX_SHEETS)
	{
		tool->sheet_count = 0; // the ones still in use are measured again; their pictures are already loaded
	}
	animation_tool_sheet_t *sheet = &tool->sheets[tool->sheet_count++];
	*sheet = {};
	sheet->texture = texture;
	name_t source = AssetRegistrySource(tool->asset_registry, texture, AssetType_Texture);
	if(NameIsNone(source))
	{
		return 0;
	}
	char *why = ImagePNGSize(tool->scratch, NameText(source), &sheet->width, &sheet->height);
	if(why)
	{
		LOG(LogAnimation, Error, "%s: %s", NameText(source), why);
		return 0;
	}
	sheet->source = source;
	sheet->handle = AssetManagerTexture(tool->asset_manager, source);
	return sheet;
}

/** Leaves every state ready to be drawn, and says what is wrong (error, bad_states). */
internal_f void
AnimationToolCheck(animation_tool_t *tool)
{
	tool->error[0] = 0;
	char error[SERIALIZER_ERROR_MAX];
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_state_t *state = &tool->animation.states[idx];
		tool->bad_states[idx] = false;
		state->columns = 0;
		state->source = NAME_NONE;
		if(NameIsNone(state->texture))
		{
			continue;
		}
		animation_tool_sheet_t *sheet = AnimationToolSheet(tool, state->texture);
		b32 b_fits = false;
		if(sheet)
		{
			b_fits = AnimationStateFit(state, sheet->source, sheet->width, sheet->height, error);
		}
		else
		{
			text_format(error, sizeof(error), "state %s: %s is not a picture that can be read", AnimationStateName(state),
			            NameText(state->texture));
		}
		if(!b_fits)
		{
			tool->bad_states[idx] = true;
			if(!tool->error[0])
			{
				text_format(tool->error, sizeof(tool->error), "%s", error);
			}
		}
	}
	u32 bad_state = 0;
	if(!AnimationCheck(&tool->animation, error, &bad_state))
	{
		tool->bad_states[bad_state] = true;
		text_format(tool->error, sizeof(tool->error), "%s", error);
	}
}

global_f b32
AnimationToolSave(animation_tool_t *tool)
{
	if(NameIsNone(tool->file))
	{
		return false;
	}
	AnimationToolRecord(tool);
	AnimationToolCheck(tool);
	if(tool->b_unknown_keys)
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT saved: the file has unknown keys that would be lost (see the log)");
		return false;
	}
	if(tool->error[0])
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT saved: %s", tool->error);
		return false;
	}
	char *name = EditorFileName(NameText(tool->file));
	if(!AnimationAssetSave(tool->scratch, NameText(tool->file), &tool->animation))
	{
		LOG(LogAnimation, Error, "Could NOT write %s", NameText(tool->file));
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT saved: %s could not be written", name);
		return false;
	}
	tool->history_saved = (s32)tool->history_position;
	LOG(LogAnimation, Log, "Saved %s", NameText(tool->file));
	AnimationToolNotify(tool, LogVerbosity_Log, "Saved %s", name);
	return true;
}

/** True if what is open can go. False: there are changes, and it has just been said; asked again, they are lost. */
internal_f b32
AnimationToolMayDiscard(animation_tool_t *tool)
{
	if(!AnimationToolIsDirty(tool) || (tool->notice.b_discard_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	AnimationToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
	tool->notice.b_discard_warning = true;
	return false;
}

global_f b32
AnimationToolMayClose(animation_tool_t *tool)
{
	if(!AnimationToolIsDirty(tool) || (tool->notice.b_quit_warning && (tool->notice.seconds_left > 0.0f)))
	{
		return true;
	}
	AnimationToolNotify(tool, LogVerbosity_Warning, "Unsaved changes: again closes WITHOUT saving (Ctrl+S saves)");
	tool->notice.b_quit_warning = true;
	return false;
}

/** A new file, called new_name, with a state to begin with; and opens it. Never over another. */
internal_f void
AnimationToolNew(animation_tool_t *tool)
{
	if(!AnimationToolMayDiscard(tool))
	{
		return;
	}
	char path[PLATFORM_MAX_PATH];
	char *reason = 0;
	if(!AssetFileNewPath(path, AnimationsDir(), tool->new_name, &reason))
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT made: %s", reason);
		return;
	}
	name_t file = NameFromText(tool->string_table, path);
	SCRATCH_ARENA(tool->scratch);
	animation_t *animation = push_struct_zeroed(temp_arena, animation_t);
	animation->states[0] = AnimationStateDefault();
	animation->states[0].id = 1;
	animation->states[0].name = NameFromText(tool->string_table, (char*)"idle");
	animation->state_count = 1;
	animation->initial = 1;
	if(!AnimationAssetSave(temp_arena, path, animation))
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "NOT made: %s could not be written", path);
		return;
	}
	AssetRegistryScan(tool->asset_registry, AssetsDir(), tool->string_table, temp_arena);
	if(AnimationToolOpen(tool, file))
	{
		tool->new_name[0] = 0;
		AnimationToolNotify(tool, LogVerbosity_Log, "New animation: %s", EditorFileName(path));
	}
}

/////////////////////
//// States

/** The first place in sight that no node has. */
internal_f animation_node_t
AnimationToolFreePlace(animation_tool_t *tool)
{
	f32 step_x = ANIMATION_TOOL_NODE_WIDTH + 48.0f;
	f32 step_y = ANIMATION_TOOL_NODE_HEIGHT + 24.0f;
	animation_node_t node = {};
	for(u32 place = 0;
		place < 4 * ANIMATION_MAX_STATES;
		++place)
	{
		node.x = UIRound(24.0f - tool->graph_x) + (f32)(place % 4) * step_x;
		node.y = UIRound(48.0f - tool->graph_y) + (f32)(place / 4) * step_y;
		b32 b_taken = false;
		for(u32 idx = 0;
			idx < tool->animation.state_count;
			++idx)
		{
			animation_node_t *other = &tool->animation.states[idx].node;
			b_taken = b_taken || ((F32Abs(other->x - node.x) < ANIMATION_TOOL_NODE_WIDTH) &&
			                      (F32Abs(other->y - node.y) < ANIMATION_TOOL_NODE_HEIGHT));
		}
		if(!b_taken)
		{
			break;
		}
	}
	return node;
}

global_f animation_state_t*
AnimationToolAddState(animation_tool_t *tool)
{
	animation_t *animation = &tool->animation;
	if(NameIsNone(tool->file) || (animation->state_count >= ANIMATION_MAX_STATES))
	{
		AnimationToolNotify(tool, LogVerbosity_Warning, "No room for more states (%u)", ANIMATION_MAX_STATES);
		return 0;
	}
	u32 id = 1;
	while(AnimationFindState(animation, id))
	{
		++id;
	}
	animation_state_t added = AnimationStateDefault();
	animation_state_t *like = AnimationFindState(animation, tool->selected);
	if(like)
	{
		added.texture = like->texture;
		added.cell_width = like->cell_width;
		added.cell_height = like->cell_height;
		added.fps = like->fps;
	}
	char name[32];
	text_format(name, sizeof(name), "state_%u", id);
	added.id = id;
	added.name = NameFromText(tool->string_table, name);
	added.node = AnimationToolFreePlace(tool);
	if(animation->state_count == 0)
	{
		animation->initial = id;
	}
	animation_state_t *state = &animation->states[animation->state_count++];
	*state = added;
	tool->selected = id;
	return state;
}

global_f animation_state_t*
AnimationToolDuplicateState(animation_tool_t *tool, u32 id)
{
	animation_t *animation = &tool->animation;
	animation_state_t *like = AnimationFindState(animation, id);
	if(!like)
	{
		return 0;
	}
	if(animation->state_count >= ANIMATION_MAX_STATES)
	{
		AnimationToolNotify(tool, LogVerbosity_Warning, "No room for more states (%u)", ANIMATION_MAX_STATES);
		return 0;
	}
	u32 new_id = 1;
	while(AnimationFindState(animation, new_id))
	{
		++new_id;
	}
	animation_state_t copy = *like;
	char name[ANIMATION_TOOL_NAME_MAX];
	text_format(name, sizeof(name), "%s_copy", AnimationStateName(like));
	copy.id = new_id;
	copy.name = NameFromText(tool->string_table, name);
	copy.node = AnimationToolFreePlace(tool);
	animation_state_t *state = &animation->states[animation->state_count++];
	*state = copy;
	tool->selected = new_id;
	return state;
}

global_f void
AnimationToolDeleteState(animation_tool_t *tool, u32 id)
{
	animation_t *animation = &tool->animation;
	animation_state_t *state = AnimationFindState(animation, id);
	if(!state)
	{
		return;
	}
	for(u32 idx = (u32)(state - animation->states);
		idx + 1 < animation->state_count;
		++idx)
	{
		animation->states[idx] = animation->states[idx + 1];
	}
	--animation->state_count;
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		if(animation->states[idx].next == id)
		{
			animation->states[idx].next = 0;
		}
	}
	if(animation->initial == id)
	{
		animation->initial = (animation->state_count > 0) ? animation->states[0].id : 0;
	}
	if(tool->selected == id)
	{
		tool->selected = 0;
	}
}

global_f b32
AnimationToolSetId(animation_tool_t *tool, u32 id, u32 new_id)
{
	animation_t *animation = &tool->animation;
	animation_state_t *state = AnimationFindState(animation, id);
	if(!state || (new_id == id))
	{
		return state != 0;
	}
	if(new_id == 0)
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "Ids are from 1");
		return false;
	}
	animation_state_t *taken = AnimationFindState(animation, new_id);
	if(taken)
	{
		AnimationToolNotify(tool, LogVerbosity_Error, "%u is already the id of %s", new_id, AnimationStateName(taken));
		return false;
	}
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		if(animation->states[idx].next == id)
		{
			animation->states[idx].next = new_id;
		}
	}
	animation->initial = (animation->initial == id) ? new_id : animation->initial;
	tool->selected = (tool->selected == id) ? new_id : tool->selected;
	state->id = new_id;
	return true;
}

/** What comes after it: another state, 0 = it stays in its last drawing. It stops repeating. */
internal_f void
AnimationToolSetNext(animation_state_t *state, u32 next)
{
	state->next = next;
	state->b_loop = false;
}

/////////////////////
//// Drawing

internal_f void
AnimationToolDrawFrame(ui_draw_list_t *draw, ui_rect_t rect, f32 thickness, ui_color_t color)
{
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y0, rect.x1, rect.y0 + thickness }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y1 - thickness, rect.x1, rect.y1 }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x0, rect.y0 + thickness, rect.x0 + thickness, rect.y1 - thickness }, color);
	UIDrawRect(draw, ui_rect_t{ rect.x1 - thickness, rect.y0 + thickness, rect.x1, rect.y1 - thickness }, color);
}

/** Where a drawing of width x height goes in rect: in the middle, standing on its bottom. times: pixels of the screen per
 * pixel of the drawing; 0 = as big as it fits, whole times if it can be (between two, some pixels would be bigger than others:
 * pixel art). Bigger than rect, it goes out of it: whoever draws cuts it. */
internal_f ui_rect_t
AnimationToolDrawingRect(ui_rect_t rect, u32 width, u32 height, f32 times)
{
	if(times <= 0.0f)
	{
		f32 across = (rect.x1 - rect.x0) / (f32)width;
		f32 down = (rect.y1 - rect.y0) / (f32)height;
		times = (across < down) ? across : down;
		times = (times >= 1.0f) ? F32Floor(times) : times;
	}
	f32 drawn_width = (f32)width * times;
	f32 drawn_height = (f32)height * times;
	f32 x = F32Floor((rect.x0 + rect.x1 - drawn_width) * 0.5f);
	f32 y = F32Floor(rect.y1 - drawn_height);
	return ui_rect_t{ x, y, x + drawn_width, y + drawn_height };
}

/** A drawing of the state in rect (AnimationToolDrawingRect), the image times color (its alpha: faint). */
internal_f void
AnimationToolDrawDrawing(animation_tool_t *tool, ui_draw_list_t *draw, animation_state_t *state, u32 frame, ui_rect_t rect,
                         f32 times, ui_color_t color)
{
	animation_tool_sheet_t *sheet = AnimationToolSheet(tool, state->texture);
	animation_cell_t cell = AnimationCell(state, frame);
	if(!sheet || (cell.width == 0))
	{
		return;
	}
	ui_rect_t uv = { (f32)cell.x / (f32)sheet->width, (f32)cell.y / (f32)sheet->height,
	                 (f32)(cell.x + cell.width) / (f32)sheet->width, (f32)(cell.y + cell.height) / (f32)sheet->height };
	UIDrawImage(draw, AnimationToolDrawingRect(rect, cell.width, cell.height, times), uv, color, sheet->handle);
}

/** The drawing before this one, for the onion skin. The first one has one only if the state repeats (its last); with a single
 * drawing there is none. */
internal_f b32
AnimationToolOnionFrame(animation_state_t *state, u32 frame, u32 *out_frame)
{
	if(state->frame_count < 2)
	{
		return false;
	}
	if(frame > 0)
	{
		*out_frame = frame - 1;
		return true;
	}
	if(state->b_loop)
	{
		*out_frame = state->frame_count - 1;
		return true;
	}
	return false;
}

/** rect filled with color, and every other square of side size with second, from its top left corner. */
internal_f void
AnimationToolDrawChecker(ui_draw_list_t *draw, ui_rect_t rect, f32 size, ui_color_t color, ui_color_t second)
{
	UIDrawRect(draw, rect, color);
	if(second == color)
	{
		return;
	}
	u32 row = 0;
	for(f32 y = rect.y0;
		y < rect.y1;
		y += size)
	{
		f32 y1 = (y + size < rect.y1) ? (y + size) : rect.y1;
		for(f32 x = rect.x0 + ((row % 2) ? size : 0.0f);
			x < rect.x1;
			x += 2.0f * size)
		{
			f32 x1 = (x + size < rect.x1) ? (x + size) : rect.x1;
			UIDrawRect(draw, ui_rect_t{ x, y, x1, y1 }, second);
		}
		++row;
	}
}

/** Where a cell of the sheet is in the window. */
internal_f ui_rect_t
AnimationToolCellRect(animation_tool_t *tool, animation_state_t *state, u32 columns, u32 cell)
{
	f32 width = (f32)state->cell_width * tool->sheet_zoom;
	f32 height = (f32)state->cell_height * tool->sheet_zoom;
	f32 x = tool->sheet_rect.x0 + tool->sheet_x + (f32)(cell % columns) * width;
	f32 y = tool->sheet_rect.y0 + tool->sheet_y + (f32)(cell / columns) * height;
	return ui_rect_t{ x, y, x + width, y + height };
}

internal_f void
AnimationToolDrawText(ui_draw_list_t *draw, font_t *font, f32 x, f32 y, char *text, ui_color_t color)
{
	FontEmit(draw, font, x, y, text, cstr_size(text), color);
}

/** The drawings of a state, over the sheet. */
internal_f void
AnimationToolDrawRun(animation_tool_t *tool, ui_draw_list_t *draw, animation_state_t *state, u32 columns, u32 cells,
                     ui_color_t color, f32 border)
{
	for(u32 idx = 0;
		(idx < state->frame_count) && (idx < 1024) && (state->first_cell + idx < cells);
		++idx)
	{
		ui_rect_t rect = AnimationToolCellRect(tool, state, columns, state->first_cell + idx);
		UIDrawRect(draw, rect, (color & 0x00FFFFFF) | (14u << 24));
		AnimationToolDrawFrame(draw, rect, border, color);
	}
}

/** The state the preview shows: where the arrows took it, or the one picked. 0 = none picked. */
internal_f animation_state_t*
AnimationToolPreviewShown(animation_tool_t *tool)
{
	animation_state_t *state = AnimationFindState(&tool->animation, tool->preview_state);
	return state ? state : AnimationFindState(&tool->animation, tool->selected);
}

internal_f u32
AnimationToolPreviewFrame(animation_tool_t *tool, animation_state_t *state)
{
	u32 frame = (tool->preview_at > 0.0f) ? (u32)tool->preview_at : 0;
	return (frame < state->frame_count) ? frame : (state->frame_count - 1);
}

internal_f void
AnimationToolDrawGrid(ui_draw_list_t *draw, f32 x0, f32 y0, f32 cell_width, f32 cell_height, u32 columns, u32 rows)
{
	ui_color_t color = UI_COLOR(255, 255, 255, 60);
	for(u32 column = 0;
		column <= columns;
		++column)
	{
		f32 x = UIRound(x0 + (f32)column * cell_width);
		UIDrawRect(draw, ui_rect_t{ x, y0, x + 1.0f, y0 + (f32)rows * cell_height }, color);
	}
	for(u32 row = 0;
		row <= rows;
		++row)
	{
		f32 y = UIRound(y0 + (f32)row * cell_height);
		UIDrawRect(draw, ui_rect_t{ x0, y, x0 + (f32)columns * cell_width, y + 1.0f }, color);
	}
}

/** The cell of the sheet of state (the one picked) that the preview is showing, also when the arrows took it to another state:
 * the white frame follows it ("walk 6, 7, 8, 9 -> sprint 10, 11"). False if what it shows is not on this sheet as it is cut
 * (another sheet, other cells): the preview's text says where it is. */
internal_f b32
AnimationToolShownCell(animation_tool_t *tool, animation_state_t *state, u32 *out_cell)
{
	animation_state_t *shown = AnimationToolPreviewShown(tool);
	if(!shown || (!NameEquals(shown->texture, state->texture)) || (shown->cell_width != state->cell_width) ||
	   (shown->cell_height != state->cell_height))
	{
		return false;
	}
	*out_cell = shown->first_cell + AnimationToolPreviewFrame(tool, shown);
	return true;
}

internal_f void
AnimationToolDrawSheet(ui_draw_list_t *draw, ui_box_t *box)
{
	animation_tool_t *tool = g_animation_tool_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	ui_color_t weak = UI_COLOR(170, 170, 180, 255);
	animation_state_t *state = AnimationFindState(&tool->animation, tool->selected);
	animation_tool_sheet_t *sheet = state ? AnimationToolSheet(tool, state->texture) : 0;
	if(!sheet)
	{
		char *what = NameIsNone(tool->file) ? (char*)"Pick an animation, or make a new one" :
			(!state ? (char*)"Pick a state, below" : (char*)"This state has no sheet: choose it on the right");
		AnimationToolDrawText(draw, tool->font, box->rect.x0 + 16.0f, box->rect.y0 + 16.0f, what, weak);
		return;
	}

	f32 x0 = tool->sheet_rect.x0 + tool->sheet_x;
	f32 y0 = tool->sheet_rect.y0 + tool->sheet_y;
	ui_rect_t whole = { x0, y0, x0 + (f32)sheet->width * tool->sheet_zoom, y0 + (f32)sheet->height * tool->sheet_zoom };
	UIDrawRect(draw, whole, UI_COLOR(52, 52, 60, 255)); // what is transparent
	UIDrawImage(draw, whole, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, ANIMATION_TOOL_WHITE, sheet->handle);

	u32 columns = sheet->width / state->cell_width;
	u32 rows = sheet->height / state->cell_height;
	u32 cells = columns * rows;
	if(cells == 0)
	{
		return; // a cell bigger than the sheet
	}
	f32 cell_width = (f32)state->cell_width * tool->sheet_zoom;
	f32 cell_height = (f32)state->cell_height * tool->sheet_zoom;
	if((cell_width >= 4.0f) && (cell_height >= 4.0f))
	{
		AnimationToolDrawGrid(draw, x0, y0, cell_width, cell_height, columns, rows);
	}

	// The other states of this sheet, to see which drawings are taken.
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_state_t *other = &tool->animation.states[idx];
		if((other != state) && (NameEquals(other->texture, state->texture)) && (other->cell_width == state->cell_width) &&
		   (other->cell_height == state->cell_height))
		{
			AnimationToolDrawRun(tool, draw, other, columns, cells, UI_COLOR(90, 150, 230, 130), 1.0f);
		}
	}
	AnimationToolDrawRun(tool, draw, state, columns, cells, UI_COLOR(255, 140, 0, 255), 2.0f);
	u32 shown = 0;
	if(AnimationToolShownCell(tool, state, &shown) && (shown < cells))
	{
		AnimationToolDrawFrame(draw, AnimationToolCellRect(tool, state, columns, shown), 2.0f, ANIMATION_TOOL_WHITE);
	}
	for(u32 cell = 0;
		(cell_width >= 36.0f) && (cell_height >= 36.0f) && (cell < cells);
		++cell)
	{
		ui_rect_t rect = AnimationToolCellRect(tool, state, columns, cell);
		if((rect.x1 > box->rect.x0) && (rect.x0 < box->rect.x1) && (rect.y1 > box->rect.y0) && (rect.y0 < box->rect.y1))
		{
			char number[16];
			text_format(number, sizeof(number), "%u", cell);
			AnimationToolDrawText(draw, tool->font, UIRound(rect.x0) + 5.0f, UIRound(rect.y0) + 3.0f, number, weak);
		}
	}
	if(tool->sheet_hover[0])
	{
		// Bottom left, on a dark strip so it reads over any drawing.
		f32 width = FontTextWidth(tool->font, tool->sheet_hover, cstr_size(tool->sheet_hover));
		f32 height = FontLineHeight(tool->font);
		f32 x = box->rect.x0 + 6.0f;
		f32 y = box->rect.y1 - height - 12.0f;
		UIDrawRect(draw, ui_rect_t{ x, y, x + width + 12.0f, y + height + 6.0f }, UI_COLOR(17, 17, 21, 220));
		AnimationToolDrawText(draw, tool->font, x + 6.0f, y + 3.0f, tool->sheet_hover, ANIMATION_TOOL_WHITE);
	}
}

/** Where a node is in the window. */
internal_f ui_rect_t
AnimationToolNodeRect(animation_tool_t *tool, animation_state_t *state)
{
	f32 x = UIRound(tool->graph_rect.x0 + tool->graph_x + state->node.x);
	f32 y = UIRound(tool->graph_rect.y0 + tool->graph_y + state->node.y);
	return ui_rect_t{ x, y, x + ANIMATION_TOOL_NODE_WIDTH, y + ANIMATION_TOOL_NODE_HEIGHT };
}

/** A stretch of an arrow, across or down. */
internal_f void
AnimationToolDrawStretch(ui_draw_list_t *draw, f32 x0, f32 y0, f32 x1, f32 y1, ui_color_t color)
{
	ui_rect_t rect = { (x0 < x1) ? x0 : x1, (y0 < y1) ? y0 : y1, ((x0 < x1) ? x1 : x0) + 2.0f, ((y0 < y1) ? y1 : y0) + 2.0f };
	UIDrawRect(draw, rect, color);
}

/** From the right of a node to the left of another, in straight stretches (the UI draws rectangles). If it has to go back,
 * it goes round below (y = lane). */
internal_f void
AnimationToolDrawArrow(ui_draw_list_t *draw, f32 x0, f32 y0, f32 x1, f32 y1, f32 lane, ui_color_t color)
{
	f32 end = x1 - 8.0f;
	if(end - x0 >= 16.0f)
	{
		f32 middle = UIRound((x0 + end) * 0.5f);
		AnimationToolDrawStretch(draw, x0, y0, middle, y0, color);
		AnimationToolDrawStretch(draw, middle, y0, middle, y1, color);
		AnimationToolDrawStretch(draw, middle, y1, end, y1, color);
	}
	else
	{
		f32 out = x0 + 12.0f;
		f32 in = end - 8.0f;
		AnimationToolDrawStretch(draw, x0, y0, out, y0, color);
		AnimationToolDrawStretch(draw, out, y0, out, lane, color);
		AnimationToolDrawStretch(draw, in, lane, out, lane, color);
		AnimationToolDrawStretch(draw, in, y1, in, lane, color);
		AnimationToolDrawStretch(draw, in, y1, end, y1, color);
	}
	for(u32 idx = 0;
		idx < 8;
		++idx)
	{
		f32 half = (f32)idx * 0.75f + 1.0f;
		UIDrawRect(draw, ui_rect_t{ x1 - 1.0f - (f32)idx, y1 + 1.0f - half, x1 - (f32)idx, y1 + 1.0f + half }, color);
	}
}

internal_f void
AnimationToolDrawGraph(ui_draw_list_t *draw, ui_box_t *box)
{
	animation_tool_t *tool = g_animation_tool_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	ui_color_t orange = UI_COLOR(255, 140, 0, 255);
	f32 half = ANIMATION_TOOL_NODE_HEIGHT * 0.5f;
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_state_t *state = &tool->animation.states[idx];
		animation_state_t *next = state->next ? AnimationFindState(&tool->animation, state->next) : 0;
		if(next && (tool->arrow_from != state->id))
		{
			ui_rect_t from = AnimationToolNodeRect(tool, state);
			ui_rect_t to = AnimationToolNodeRect(tool, next);
			f32 lane = ((from.y1 > to.y1) ? from.y1 : to.y1) + 10.0f;
			if(from.y0 > to.y1)
			{
				lane = UIRound((from.y0 + to.y1) * 0.5f); // one over the other: between them
			}
			else if(to.y0 > from.y1)
			{
				lane = UIRound((to.y0 + from.y1) * 0.5f);
			}
			ui_color_t color = (state->id == tool->selected) ? orange : UI_COLOR(170, 170, 185, 255);
			AnimationToolDrawArrow(draw, from.x1, from.y0 + half, to.x0, to.y0 + half, lane, color);
		}
	}
	animation_state_t *pulled = AnimationFindState(&tool->animation, tool->arrow_from);
	if(pulled)
	{
		ui_rect_t from = AnimationToolNodeRect(tool, pulled);
		AnimationToolDrawArrow(draw, from.x1, from.y0 + half, tool->mouse_x, tool->mouse_y, from.y1 + 10.0f, orange);
	}
}

/** custom_values[0]: which state. */
internal_f void
AnimationToolDrawThumbnail(ui_draw_list_t *draw, ui_box_t *box)
{
	animation_tool_t *tool = g_animation_tool_drawn;
	u32 idx = (u32)box->custom_values[0];
	if(idx < tool->animation.state_count) // one was deleted after its node was built
	{
		UIDrawSetClip(draw, box->visible_rect);
		AnimationToolDrawDrawing(tool, draw, &tool->animation.states[idx], 0, box->rect, 0.0f, ANIMATION_TOOL_WHITE);
	}
}

internal_f void
AnimationToolDrawPreview(ui_draw_list_t *draw, ui_box_t *box)
{
	animation_tool_t *tool = g_animation_tool_drawn;
	UIDrawSetClip(draw, box->visible_rect);
	animation_tool_preview_background_desc_t *background =
		(animation_tool_preview_background_desc_t*)&k_animation_tool_preview_backgrounds[tool->preview_background];
	AnimationToolDrawChecker(draw, box->rect, ANIMATION_TOOL_CHECKER, background->color, background->second);
	animation_state_t *state = AnimationToolPreviewShown(tool);
	if(state)
	{
		ui_rect_t rect = { box->rect.x0 + 8.0f, box->rect.y0 + 8.0f, box->rect.x1 - 8.0f, box->rect.y1 - 8.0f };
		f32 times = k_animation_tool_preview_scales[tool->preview_scale].times;
		u32 frame = AnimationToolPreviewFrame(tool, state);
		u32 before = 0;
		if(tool->b_onion_skin && AnimationToolOnionFrame(state, frame, &before))
		{
			AnimationToolDrawDrawing(tool, draw, state, before, rect, times, UI_COLOR(255, 255, 255, ANIMATION_TOOL_ONION_ALPHA));
		}
		AnimationToolDrawDrawing(tool, draw, state, frame, rect, times, ANIMATION_TOOL_WHITE);
	}
}

/////////////////////
//// Its UI

/** A box at this place of the window, that draws itself and takes the mouse. */
internal_f ui_box_t*
AnimationToolCanvas(ui_state_t *ui, char *key, ui_rect_t rect, ui_box_draw_t custom_draw)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip |
	                           UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, key);
	box->fixed_position[UIAxis_X] = rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0;
	box->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0, 1.0f);
	box->background_color = ui->theme.field_background;
	box->border_color = ui->theme.border;
	box->custom_draw = custom_draw;
	return box;
}

/** A button that can be off: it looks like it, and does nothing. */
internal_f b32
AnimationToolButton(ui_state_t *ui, char *text, b32 b_enabled)
{
	ui_signal_t signal = UIButton(ui, text);
	if(!b_enabled)
	{
		signal.box->text_color = ui->theme.text_weak;
	}
	UISpacer(ui, 4.0f);
	return signal.b_clicked && b_enabled;
}

/** A whole number between min and max: dragged or typed. */
internal_f void
AnimationToolNumber(ui_state_t *ui, char *string, u32 *value, u32 min, u32 max, f32 per_pixel)
{
	f32 number = (f32)*value;
	ui_signal_t signal = UIDragNumber(ui, string, &number, per_pixel, 0.0f);
	if(number != (f32)*value)
	{
		number = (number > (f32)min) ? UIRound(number) : (f32)min; // nan too
		*value = (number < (f32)max) ? (u32)number : max;
		char text[16];
		UIBoxSetText(ui, signal.box, text, TextWriteU32(text, sizeof(text), *value)); // not what there was before rounding
	}
}

/** The assets of a type, in a list that is open. Returns the one picked in this frame, 0 = none. */
internal_f name_t
AnimationToolAssetItems(animation_tool_t *tool, ui_state_t *ui, u32 type, name_t current)
{
	name_t picked = NAME_NONE;
	for(u32 idx = 0;
		idx < tool->asset_registry->count;
		++idx)
	{
		asset_t *asset = &tool->asset_registry->assets[idx];
		if(asset->type == type)
		{
			char item[PLATFORM_MAX_PATH * 2];
			text_format(item, sizeof(item), "%s###%s", asset->name, NameText(asset->path));
			if(UIDropdownItem(ui, item, NameEquals(asset->path, current)))
			{
				picked = asset->path;
			}
		}
	}
	return picked;
}

internal_f void
AnimationToolBuildFilePanel(animation_tool_t *tool, ui_state_t *ui, f32 width)
{
	ui_rect_t rect = { ANIMATION_TOOL_MARGIN, ANIMATION_TOOL_MARGIN, width - ANIMATION_TOOL_MARGIN, ANIMATION_TOOL_MARGIN };
	UIPanelBegin(ui, "Animation", rect);
	UIRowBegin(ui, "");
	char *current = !NameIsNone(tool->file) ? EditorFileName(NameText(tool->file)) : (char*)"(none)";
	name_t open = NAME_NONE;
	if(UIDropdownBegin(ui, "File###file", current, cstr_size(current)))
	{
		open = AnimationToolAssetItems(tool, ui, AssetType_Animation, tool->file);
		UIDropdownEnd(ui);
	}
	UISpacer(ui, 8.0f);
	if(AnimationToolButton(ui, "Save (Ctrl+S)", AnimationToolIsDirty(tool)))
	{
		AnimationToolSave(tool);
	}
	if(AnimationToolButton(ui, "Undo", tool->history_position > 0))
	{
		AnimationToolUndo(tool);
	}
	if(AnimationToolButton(ui, "Redo", tool->history_position + 1 < tool->history_count))
	{
		AnimationToolRedo(tool);
	}
	UISpacer(ui, 16.0f);
	if(UITextField(ui, "New one, called###new_name", tool->new_name, cstr_size(tool->new_name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		text_format(tool->new_name, sizeof(tool->new_name), "%.*s", (int)length, text);
	}
	UISpacer(ui, 4.0f);
	if(AnimationToolButton(ui, "Create", tool->new_name[0] != 0))
	{
		AnimationToolNew(tool);
	}
	UISpacer(ui, 12.0f);
	if(tool->error[0])
	{
		ui_box_t *error = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, error, tool->error, cstr_size(tool->error));
		error->text_color = ANIMATION_TOOL_RED;
	}
	else if(AnimationToolIsDirty(tool))
	{
		UILabel(ui, "Not saved");
	}
	UIRowEnd(ui);
	UIPanelEnd(ui);

	if(!NameIsNone(open) && (!NameEquals(open, tool->file)) && AnimationToolMayDiscard(tool))
	{
		AnimationToolOpen(tool, open);
	}
}

/** The sheet whole and in the middle. */
internal_f void
AnimationToolFitSheet(animation_tool_t *tool, animation_tool_sheet_t *sheet)
{
	f32 width = tool->sheet_rect.x1 - tool->sheet_rect.x0;
	f32 height = tool->sheet_rect.y1 - tool->sheet_rect.y0;
	f32 across = width / (f32)sheet->width;
	f32 down = height / (f32)sheet->height;
	f32 zoom = ((across < down) ? across : down) * 0.96f;
	zoom = (zoom > 0.05f) ? zoom : 0.05f; // a window with no room for it
	tool->sheet_zoom = (zoom >= 1.0f) ? F32Floor(zoom) : zoom;
	tool->sheet_x = UIRound((width - (f32)sheet->width * tool->sheet_zoom) * 0.5f);
	tool->sheet_y = UIRound((height - (f32)sheet->height * tool->sheet_zoom) * 0.5f);
}

/** Whole steps from 1 up: between two, some pixels of the drawing would be bigger than others. */
internal_f f32
AnimationToolZoomStep(f32 zoom, f32 wheel)
{
	f32 step = F32Floor(zoom * 0.25f);
	step = (step > 1.0f) ? step : 1.0f;
	if(wheel > 0.0f)
	{
		zoom = (zoom >= 1.0f) ? (F32Floor(zoom) + step) : (zoom * 1.25f);
		zoom = ((zoom > 0.95f) && (zoom < 1.25f)) ? 1.0f : zoom;
	}
	else
	{
		zoom = (zoom > 1.0f) ? (F32Floor(zoom) - step) : (zoom * 0.8f);
		zoom = (zoom < 0.05f) ? 0.05f : zoom;
	}
	return (zoom < 64.0f) ? zoom : 64.0f;
}

/** The cell under the mouse, or the nearest one. */
internal_f u32
AnimationToolCellAt(animation_tool_t *tool, animation_state_t *state, u32 columns, u32 rows, b32 *b_inside)
{
	f32 x = (tool->mouse_x - tool->sheet_rect.x0 - tool->sheet_x) / ((f32)state->cell_width * tool->sheet_zoom);
	f32 y = (tool->mouse_y - tool->sheet_rect.y0 - tool->sheet_y) / ((f32)state->cell_height * tool->sheet_zoom);
	*b_inside = (x >= 0.0f) && (y >= 0.0f) && (x < (f32)columns) && (y < (f32)rows);
	u32 column = (x > 0.0f) ? (u32)x : 0;
	u32 row = (y > 0.0f) ? (u32)y : 0;
	column = (column < columns) ? column : (columns - 1);
	row = (row < rows) ? row : (rows - 1);
	return row * columns + column;
}

internal_f b32
AnimationToolStateHasCell(animation_state_t *state, u32 cell)
{
	return (cell >= state->first_cell) && (cell < state->first_cell + state->frame_count);
}

/** Another state whose drawings, on the same sheet cut the same way, include this cell; 0 if none, or if it is one of
 * state's own (then it is the one that counts). If two have it, the first one. */
internal_f animation_state_t*
AnimationToolOtherStateAt(animation_tool_t *tool, animation_state_t *state, u32 cell)
{
	if(AnimationToolStateHasCell(state, cell))
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_state_t *other = &tool->animation.states[idx];
		if((other != state) && (NameEquals(other->texture, state->texture)) && (other->cell_width == state->cell_width) &&
		   (other->cell_height == state->cell_height) && AnimationToolStateHasCell(other, cell))
		{
			return other;
		}
	}
	return 0;
}

/** "cell 14 - walk (3 of 6)", or "cell 14 - free": whose drawing it is (the state picked first). */
internal_f void
AnimationToolCellInfo(animation_tool_t *tool, animation_state_t *state, u32 cell, char *out, u32 capacity)
{
	animation_state_t *owner = AnimationToolStateHasCell(state, cell) ? state : AnimationToolOtherStateAt(tool, state, cell);
	if(!owner)
	{
		text_format(out, capacity, "cell %u - free", cell);
		return;
	}
	text_format(out, capacity, "cell %u - %s (%u of %u)", cell, AnimationStateName(owner), cell - owner->first_cell + 1,
	            owner->frame_count);
}

internal_f void
AnimationToolBuildSheet(animation_tool_t *tool, ui_state_t *ui, ui_input_t *input)
{
	tool->sheet_hover[0] = 0;
	ui_signal_t signal = UISignalFromBox(ui, AnimationToolCanvas(ui, "###sheet", tool->sheet_rect, AnimationToolDrawSheet));
	animation_state_t *state = AnimationFindState(&tool->animation, tool->selected);
	animation_tool_sheet_t *sheet = state ? AnimationToolSheet(tool, state->texture) : 0;
	if(!sheet)
	{
		tool->b_assigning = false;
		return;
	}
	if(!NameEquals(tool->sheet_shown, sheet->texture))
	{
		tool->sheet_shown = sheet->texture;
		AnimationToolFitSheet(tool, sheet);
	}
	if(signal.b_hovering && (input->wheel != 0.0f))
	{
		// What is under the mouse stays under it.
		f32 zoom = AnimationToolZoomStep(tool->sheet_zoom, input->wheel);
		f32 x = tool->mouse_x - tool->sheet_rect.x0;
		f32 y = tool->mouse_y - tool->sheet_rect.y0;
		tool->sheet_x = UIRound(x - (x - tool->sheet_x) * zoom / tool->sheet_zoom);
		tool->sheet_y = UIRound(y - (y - tool->sheet_y) * zoom / tool->sheet_zoom);
		tool->sheet_zoom = zoom;
	}

	u32 columns = sheet->width / state->cell_width;
	u32 rows = sheet->height / state->cell_height;
	if((columns == 0) || (rows == 0))
	{
		tool->b_assigning = false;
		return;
	}
	b32 b_inside = false;
	u32 cell = AnimationToolCellAt(tool, state, columns, rows, &b_inside);
	if(signal.b_hovering && b_inside)
	{
		AnimationToolCellInfo(tool, state, cell, tool->sheet_hover, sizeof(tool->sheet_hover));
	}
	if(signal.b_pressed && b_inside)
	{
		animation_state_t *other = AnimationToolOtherStateAt(tool, state, cell);
		if(other)
		{
			// A drawing of another state: that one is picked, nothing is given. A drag that starts on a free drawing, or
			// on one of the state's own, still goes over the others'.
			tool->selected = other->id;
		}
		else
		{
			tool->b_assigning = true;
			tool->assign_from = cell;
		}
	}
	if(tool->b_assigning)
	{
		// The drawings of a state are in a row: from one to the other, in reading order.
		u32 first = (cell < tool->assign_from) ? cell : tool->assign_from;
		u32 last = (cell < tool->assign_from) ? tool->assign_from : cell;
		state->first_cell = first;
		state->frame_count = last - first + 1;
		tool->b_assigning = signal.b_pressed || signal.b_dragging;
	}
}

/** The arrow of a node was let go of: on another node, it goes there; on nothing, there is no arrow any more. */
internal_f void
AnimationToolDropArrow(animation_tool_t *tool, animation_state_t *state)
{
	tool->arrow_from = 0;
	u32 target = 0;
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		ui_rect_t rect = AnimationToolNodeRect(tool, &tool->animation.states[idx]);
		if((tool->mouse_x >= rect.x0) && (tool->mouse_x < rect.x1) && (tool->mouse_y >= rect.y0) && (tool->mouse_y < rect.y1))
		{
			target = tool->animation.states[idx].id; // the last one is on top
		}
	}
	if(target == 0)
	{
		state->next = 0;
	}
	else if(target != state->id)
	{
		AnimationToolSetNext(state, target);
	}
}

internal_f void
AnimationToolBuildNode(animation_tool_t *tool, ui_state_t *ui, u32 idx)
{
	animation_state_t *state = &tool->animation.states[idx];
	char key[32];
	text_format(key, sizeof(key), "###node_%u", state->id);
	ui_box_t *node = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip |
	                            UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, key);
	ui_signal_t signal = UISignalFromBox(ui, node);
	if(signal.b_pressed)
	{
		tool->selected = state->id;
		tool->drag_x = state->node.x;
		tool->drag_y = state->node.y;
	}
	if((signal.b_dragging || signal.b_released) && signal.b_drag_started)
	{
		state->node.x = UIRound(tool->drag_x + signal.drag_delta_x);
		state->node.y = UIRound(tool->drag_y + signal.drag_delta_y);
	}
	ui_rect_t rect = AnimationToolNodeRect(tool, state);
	node->fixed_position[UIAxis_X] = rect.x0 - tool->graph_rect.x0;
	node->fixed_position[UIAxis_Y] = rect.y0 - tool->graph_rect.y0;
	node->pref_size[UIAxis_X] = UIPixels(ANIMATION_TOOL_NODE_WIDTH, 1.0f);
	node->pref_size[UIAxis_Y] = UIPixels(ANIMATION_TOOL_NODE_HEIGHT, 1.0f);
	node->child_layout_axis = UIAxis_Y;
	node->background_color = ui->theme.panel_background | 0xFF000000;
	node->border_color = (state->id == tool->selected) ? ui->theme.accent : ui->theme.border;
	if(tool->bad_states[idx])
	{
		node->border_color = ANIMATION_TOOL_RED;
	}

	UIPushParent(ui, node);
	char title[96];
	b32 b_initial = (tool->animation.initial == state->id);
	text_format(title, sizeof(title), "%u  %s%s", state->id, AnimationStateName(state), b_initial ? " (start)" : "");
	ui_box_t *bar = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, bar, title, cstr_size(title));
	bar->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	bar->background_color = b_initial ? UI_COLOR(40, 84, 56, 255) : ui->theme.title_background;
	ui_box_t *thumbnail = UIBuildBox(ui, 0, "");
	thumbnail->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	thumbnail->pref_size[UIAxis_Y] = UIPixels(ANIMATION_TOOL_NODE_HEIGHT - 30.0f, 1.0f);
	thumbnail->custom_draw = AnimationToolDrawThumbnail;
	thumbnail->custom_values[0] = (f32)idx;

	ui_box_t *handle = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects |
	                              UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "###arrow");
	handle->fixed_position[UIAxis_X] = ANIMATION_TOOL_NODE_WIDTH - ANIMATION_TOOL_HANDLE;
	handle->fixed_position[UIAxis_Y] = (ANIMATION_TOOL_NODE_HEIGHT - ANIMATION_TOOL_HANDLE) * 0.5f;
	handle->pref_size[UIAxis_X] = UIPixels(ANIMATION_TOOL_HANDLE, 1.0f);
	handle->pref_size[UIAxis_Y] = UIPixels(ANIMATION_TOOL_HANDLE, 1.0f);
	handle->background_color = state->next ? ui->theme.accent : ui->theme.button_background;
	UIPopParent(ui);

	ui_signal_t pull = UISignalFromBox(ui, handle);
	if(pull.b_pressed)
	{
		tool->selected = state->id;
	}
	if(pull.b_dragging && pull.b_drag_started)
	{
		tool->arrow_from = state->id;
	}
	if(pull.b_released && (tool->arrow_from == state->id))
	{
		AnimationToolDropArrow(tool, state);
	}
}

internal_f void
AnimationToolBuildGraph(animation_tool_t *tool, ui_state_t *ui)
{
	ui_box_t *graph = AnimationToolCanvas(ui, "###graph", tool->graph_rect, AnimationToolDrawGraph);
	ui_signal_t signal = UISignalFromBox(ui, graph);
	if(signal.b_pressed)
	{
		tool->drag_x = tool->graph_x;
		tool->drag_y = tool->graph_y;
	}
	if(signal.b_dragging && signal.b_drag_started)
	{
		tool->graph_x = tool->drag_x + signal.drag_delta_x;
		tool->graph_y = tool->drag_y + signal.drag_delta_y;
	}

	UIPushParent(ui, graph);
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		AnimationToolBuildNode(tool, ui, idx);
	}

	// Last: over the nodes.
	ui_box_t *buttons = UIRowBegin(ui, "");
	buttons->flags |= UIBoxFlag_FloatingX | UIBoxFlag_FloatingY;
	buttons->fixed_position[UIAxis_X] = 8.0f;
	buttons->fixed_position[UIAxis_Y] = 8.0f;
	b32 b_add = AnimationToolButton(ui, "New state", !NameIsNone(tool->file));
	b32 b_duplicate = AnimationToolButton(ui, "Duplicate (Ctrl+D)", tool->selected != 0);
	b32 b_start = AnimationToolButton(ui, "Start here", (tool->selected != 0) && (tool->selected != tool->animation.initial));
	b32 b_delete = AnimationToolButton(ui, "Delete (Backspace)", tool->selected != 0);
	UIRowEnd(ui);
	UIPopParent(ui);

	// Once everything is built: they change the list of states.
	b_delete = b_delete || (IsKeyJustPressed(InputKey_Backspace) && !UIWantsKeyboard(ui) && (ui->active_key == 0));
	if(b_add)
	{
		AnimationToolAddState(tool);
	}
	if(b_duplicate)
	{
		AnimationToolDuplicateState(tool, tool->selected);
	}
	if(b_start)
	{
		tool->animation.initial = tool->selected;
	}
	if(b_delete)
	{
		AnimationToolDeleteState(tool, tool->selected);
	}
}

/** What happens after the last drawing, in one list: a state that repeats cannot have an arrow. */
internal_f void
AnimationToolBuildNext(animation_tool_t *tool, ui_state_t *ui, animation_state_t *state)
{
	char current[96];
	animation_state_t *next = state->next ? AnimationFindState(&tool->animation, state->next) : 0;
	if(next)
	{
		text_format(current, sizeof(current), "goes to %s", AnimationStateName(next));
	}
	else
	{
		text_format(current, sizeof(current), "%s", state->b_loop ? "repeats" : "stays in the last one");
	}
	if(!UIDropdownBegin(ui, "At the end###next", current, cstr_size(current)))
	{
		return;
	}
	if(UIDropdownItem(ui, "repeats", state->b_loop))
	{
		state->b_loop = true;
		state->next = 0;
	}
	if(UIDropdownItem(ui, "stays in the last one", !state->b_loop && !next))
	{
		AnimationToolSetNext(state, 0);
	}
	for(u32 idx = 0;
		idx < tool->animation.state_count;
		++idx)
	{
		animation_state_t *other = &tool->animation.states[idx];
		if(other == state)
		{
			continue;
		}
		char item[128];
		text_format(item, sizeof(item), "goes to %s###%u", AnimationStateName(other), other->id);
		if(UIDropdownItem(ui, item, other == next))
		{
			AnimationToolSetNext(state, other->id);
		}
	}
	UIDropdownEnd(ui);
}

/** The cells as columns and rows of the sheet, as sheets are usually made: 6 columns of a 384 pixels one are cells of 64. What
 * is kept is still the cell's size. Only with a sheet that could be measured. */
internal_f void
AnimationToolBuildSplit(animation_tool_t *tool, ui_state_t *ui, animation_state_t *state)
{
	animation_tool_sheet_t *sheet = AnimationToolSheet(tool, state->texture);
	if(!sheet || (sheet->width == 0) || (sheet->height == 0) || (state->cell_width == 0) || (state->cell_height == 0))
	{
		return;
	}
	u32 columns = sheet->width / state->cell_width;
	u32 rows = sheet->height / state->cell_height;
	u32 typed_columns = columns;
	u32 typed_rows = rows;
	AnimationToolNumber(ui, "Columns###columns", &typed_columns, 1, sheet->width, 0.05f);
	AnimationToolNumber(ui, "Rows###rows", &typed_rows, 1, sheet->height, 0.05f);
	if(typed_columns != columns)
	{
		state->cell_width = sheet->width / typed_columns;
	}
	if(typed_rows != rows)
	{
		state->cell_height = sheet->height / typed_rows;
	}
	u32 left_x = sheet->width % state->cell_width;
	u32 left_y = sheet->height % state->cell_height;
	if(left_x || left_y)
	{
		char text[96];
		text_format(text, sizeof(text), "Uneven: %u x %u px left over", left_x, left_y);
		UILabel(ui, text).box->text_color = ANIMATION_TOOL_RED;
	}
}

internal_f void
AnimationToolBuildState(animation_tool_t *tool, ui_state_t *ui, ui_rect_t rect)
{
	UIPanelBegin(ui, "State", rect);
	animation_state_t *state = AnimationFindState(&tool->animation, tool->selected);
	if(!state)
	{
		UILabel(ui, "Nothing picked");
		UIPanelEnd(ui);
		return;
	}
	// The keys hang from this state: picking another one while a value is being typed or dragged lets go of it.
	char key[32];
	text_format(key, sizeof(key), "###state_%u", state->id);
	UIColumnBegin(ui, key);

	char *name = NameText(state->name);
	if(UITextField(ui, "Name###name", name, cstr_size(name)).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		char typed[ANIMATION_TOOL_NAME_MAX];
		text_format(typed, sizeof(typed), "%.*s", (int)length, text);
		if(typed[0])
		{
			state->name = NameFromText(tool->string_table, typed);
		}
	}
	char number[16];
	u32 number_length = TextWriteU32(number, sizeof(number), state->id);
	u32 new_id = state->id;
	if(UITextField(ui, "Id###id", number, number_length).b_committed)
	{
		u32 length = 0;
		char *text = UIEditText(ui, &length);
		if(!TextParseU32(text, length, &new_id))
		{
			AnimationToolNotify(tool, LogVerbosity_Error, "An id is a whole number, from 1");
		}
	}
	UISeparator(ui);

	asset_t *sheet_asset = !NameIsNone(state->texture) ? AssetRegistryFind(tool->asset_registry, state->texture) : 0;
	char *sheet_name = NameIsNone(state->texture) ? (char*)"(none)" : (sheet_asset ? sheet_asset->name : NameText(state->texture));
	if(UIDropdownBegin(ui, "Sheet###sheet", sheet_name, cstr_size(sheet_name)))
	{
		b32 b_none = UIDropdownItem(ui, "(none)", NameIsNone(state->texture));
		name_t picked = AnimationToolAssetItems(tool, ui, AssetType_Texture, state->texture);
		if(b_none || !NameIsNone(picked))
		{
			state->texture = picked;
		}
		UIDropdownEnd(ui);
	}
	AnimationToolNumber(ui, "Cell width###cell_width", &state->cell_width, 1, ANIMATION_MAX_CELL, 0.25f);
	AnimationToolNumber(ui, "Cell height###cell_height", &state->cell_height, 1, ANIMATION_MAX_CELL, 0.25f);
	AnimationToolBuildSplit(tool, ui, state);
	AnimationToolNumber(ui, "First drawing###first", &state->first_cell, 0, 1000000, 0.1f);
	AnimationToolNumber(ui, "How many###count", &state->frame_count, 1, 1000000, 0.1f);
	UISeparator(ui);

	f32 fps = state->fps;
	UIDragNumber(ui, "Drawings per second###fps", &fps, 0.1f, 1.0f);
	if(fps != state->fps)
	{
		fps = (fps > 0.1f) ? fps : 0.1f; // nan too
		state->fps = (fps < ANIMATION_MAX_FPS) ? fps : ANIMATION_MAX_FPS;
	}
	AnimationToolBuildNext(tool, ui, state);
	UIColumnEnd(ui);
	UIPanelEnd(ui);
	AnimationToolSetId(tool, state->id, new_id); // at the end: the keys are of the id it had
}

/** To the next drawing, or the one before, and stays there. */
internal_f void
AnimationToolPreviewStep(animation_tool_t *tool, animation_state_t *state, b32 b_back)
{
	u32 frame = AnimationToolPreviewFrame(tool, state);
	frame = (frame + (b_back ? (state->frame_count - 1) : 1)) % state->frame_count;
	tool->preview_at = (f32)frame;
	tool->b_paused = true;
}

/** How it is looked at: scale, what is behind, the onion skin. */
internal_f void
AnimationToolBuildPreviewLook(animation_tool_t *tool, ui_state_t *ui)
{
	// One under the other: a list takes the whole width.
	char *scale_name = k_animation_tool_preview_scales[tool->preview_scale].name;
	if(UIDropdownBegin(ui, "Scale###preview_scale", scale_name, cstr_size(scale_name)))
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_animation_tool_preview_scales);
			++idx)
		{
			animation_tool_preview_scale_desc_t *desc = (animation_tool_preview_scale_desc_t*)&k_animation_tool_preview_scales[idx];
			if(UIDropdownItem(ui, desc->name, desc->scale == tool->preview_scale))
			{
				tool->preview_scale = desc->scale;
			}
		}
		UIDropdownEnd(ui);
	}
	char *background_name = k_animation_tool_preview_backgrounds[tool->preview_background].name;
	if(UIDropdownBegin(ui, "Behind###preview_background", background_name, cstr_size(background_name)))
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_animation_tool_preview_backgrounds);
			++idx)
		{
			animation_tool_preview_background_desc_t *desc =
				(animation_tool_preview_background_desc_t*)&k_animation_tool_preview_backgrounds[idx];
			if(UIDropdownItem(ui, desc->name, desc->background == tool->preview_background))
			{
				tool->preview_background = desc->background;
			}
		}
		UIDropdownEnd(ui);
	}
	UICheckbox(ui, "Onion skin###onion_skin", &tool->b_onion_skin);
	UICheckbox(ui, "Follow arrows###follow_arrows", &tool->b_follow_arrows);
}

/** The preview back to the start of the state picked. */
internal_f void
AnimationToolPreviewRestart(animation_tool_t *tool)
{
	tool->preview_picked = tool->selected;
	tool->preview_state = tool->selected;
	tool->preview_at = 0.0f;
	tool->preview_laps = 0;
}

/** dt seconds of the preview. Without the arrows, the state picked over and over (one that does not repeat, after a moment in
 * its last drawing: to see where it ends). With them, like the game: at its end a state that does not repeat goes on to its
 * next. Where it ends up, a state that repeats goes round ANIMATION_TOOL_FOLLOW_LAPS times, one that stays in its last drawing
 * waits a moment, and it starts again at the one picked: "shoot, idle, idle, shoot...". Once per frame at most, so a circle of
 * states that do not repeat never hangs it. */
internal_f void
AnimationToolPreviewAdvance(animation_tool_t *tool, f32 dt)
{
	if(tool->preview_picked != tool->selected)
	{
		AnimationToolPreviewRestart(tool);
	}
	animation_state_t *state = AnimationToolPreviewShown(tool);
	if(!state || tool->b_paused)
	{
		return;
	}
	if(state->id != tool->preview_state)
	{
		AnimationToolPreviewRestart(tool); // the one it showed is gone
	}
	tool->preview_at += dt * state->fps;
	f32 count = (f32)state->frame_count;
	f32 hold = ANIMATION_TOOL_HOLD_SECONDS * state->fps; // in drawings
	b32 b_picked = (state->id == tool->selected);
	animation_state_t *next = state->b_loop ? 0 : AnimationFindState(&tool->animation, state->next);
	if(tool->b_follow_arrows && next && (tool->preview_at >= count))
	{
		tool->preview_state = next->id;
		tool->preview_at = 0.0f;
		tool->preview_laps = 0;
	}
	else if(state->b_loop && b_picked)
	{
		tool->preview_at -= F32Floor(tool->preview_at / count) * count;
	}
	else if(state->b_loop)
	{
		while(tool->preview_at >= count)
		{
			tool->preview_at -= count;
			++tool->preview_laps;
		}
		if(tool->preview_laps >= ANIMATION_TOOL_FOLLOW_LAPS)
		{
			AnimationToolPreviewRestart(tool);
		}
	}
	else if(tool->preview_at >= count + hold)
	{
		AnimationToolPreviewRestart(tool);
	}
}

internal_f void
AnimationToolBuildPreview(animation_tool_t *tool, ui_state_t *ui, ui_rect_t rect, f32 dt)
{
	AnimationToolPreviewAdvance(tool, dt);
	animation_state_t *state = AnimationToolPreviewShown(tool);

	UIPanelBegin(ui, "Preview", rect);
	UIRowBegin(ui, "");
	b32 b_play = AnimationToolButton(ui, tool->b_paused ? (char*)"Play###play" : (char*)"Pause###play", state != 0);
	b32 b_back = AnimationToolButton(ui, "<", state != 0);
	b32 b_forward = AnimationToolButton(ui, ">", state != 0);
	if(!UIWantsKeyboard(ui))
	{
		b_play = b_play || IsKeyJustPressed(InputKey_Space);
		b_back = b_back || IsKeyJustPressed(InputKey_Left);
		b_forward = b_forward || IsKeyJustPressed(InputKey_Right);
	}
	if(b_play)
	{
		tool->b_paused = !tool->b_paused;
	}
	if(state && (b_back || b_forward))
	{
		AnimationToolPreviewStep(tool, state, b_back);
	}
	if(state)
	{
		char text[96];
		u32 length = 0;
		animation_state_t *picked = AnimationFindState(&tool->animation, tool->selected);
		if(picked && (picked != state))
		{
			// Where the arrows took it: "shoot -> idle".
			length = text_format(text, sizeof(text), "%s -> %s  ", AnimationStateName(picked), AnimationStateName(state));
		}
		text_format(text + length, sizeof(text) - length, "%u / %u", AnimationToolPreviewFrame(tool, state) + 1,
		            state->frame_count);
		ui_box_t *which = UIBuildBox(ui, UIBoxFlag_DrawText, "###preview_frame");
		UIBoxSetText(ui, which, text, cstr_size(text));
	}
	UIRowEnd(ui);
	AnimationToolBuildPreviewLook(tool, ui);
	ui_box_t *picture = UIBuildBox(ui, UIBoxFlag_Clip, "###preview_picture");
	picture->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	picture->pref_size[UIAxis_Y] = UIPixels(rect.y1 - rect.y0 - 165.0f, 1.0f);
	picture->custom_draw = AnimationToolDrawPreview;
	UIPanelEnd(ui);
}

/** The right or the middle button moves the sheet and the nodes. */
internal_f void
AnimationToolUpdatePan(animation_tool_t *tool, ui_state_t *ui)
{
	b32 b_pressed = IsMouseButtonJustPressed(MouseButton_Right) || IsMouseButtonJustPressed(MouseButton_Middle);
	b32 b_down = IsMouseButtonPressed(MouseButton_Right) || IsMouseButtonPressed(MouseButton_Middle);
	ui_rect_t *graph = &tool->graph_rect;
	ui_rect_t *sheet = &tool->sheet_rect;
	if(b_pressed && (ui->popup_key == 0) && (tool->mouse_x >= graph->x0) && (tool->mouse_x < graph->x1) &&
	   (tool->mouse_y >= sheet->y0) && (tool->mouse_y < graph->y1))
	{
		tool->b_panning = true;
		tool->b_panning_graph = (tool->mouse_y >= graph->y0);
	}
	else if(tool->b_panning && b_down)
	{
		f32 *x = tool->b_panning_graph ? &tool->graph_x : &tool->sheet_x;
		f32 *y = tool->b_panning_graph ? &tool->graph_y : &tool->sheet_y;
		*x += tool->mouse_x - tool->pan_mouse_x;
		*y += tool->mouse_y - tool->pan_mouse_y;
	}
	tool->b_panning = tool->b_panning && b_down;
	tool->pan_mouse_x = tool->mouse_x;
	tool->pan_mouse_y = tool->mouse_y;
}

internal_f void
AnimationToolUpdateKeys(animation_tool_t *tool, ui_state_t *ui)
{
	if(UIWantsKeyboard(ui) || (ui->active_key != 0))
	{
		return; // typing, or in the middle of a drag
	}
	if(IsKeyPressed(InputKey_Ctrl))
	{
		b32 b_shift = IsKeyPressed(InputKey_Shift);
		if(IsKeyJustPressed(InputKey_S))
		{
			AnimationToolSave(tool);
		}
		if(IsKeyJustPressed(InputKey_Z) && !b_shift)
		{
			AnimationToolUndo(tool);
		}
		if(IsKeyJustPressed(InputKey_Y) || (IsKeyJustPressed(InputKey_Z) && b_shift))
		{
			AnimationToolRedo(tool);
		}
		if(IsKeyJustPressed(InputKey_D))
		{
			AnimationToolDuplicateState(tool, tool->selected);
		}
	}
	else if(IsKeyJustPressed(InputKey_F))
	{
		tool->sheet_shown = NAME_NONE; // fitted again when it is built
		AnimationToolFitGraph(tool);
	}
}

global_f void
AnimationToolUpdate(animation_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt)
{
	TRACE(AnimationToolUpdate);
	if((input->window_width <= 0.0f) || (input->window_height <= 0.0f))
	{
		return; // minimized
	}
	g_animation_tool_drawn = tool;
	tool->font = font;
	tool->mouse_x = input->mouse_x;
	tool->mouse_y = input->mouse_y;

	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);

	f32 margin = ANIMATION_TOOL_MARGIN;
	f32 bottom = input->window_height - margin;
	f32 right = input->window_width - margin - ANIMATION_TOOL_RIGHT_WIDTH;
	f32 split = F32Floor(ANIMATION_TOOL_TOP + (bottom - ANIMATION_TOOL_TOP) * (1.0f - ANIMATION_TOOL_GRAPH_SHARE));
	tool->sheet_rect = { margin, ANIMATION_TOOL_TOP, right - margin, split - margin };
	tool->graph_rect = { margin, split, right - margin, bottom };
	ui_rect_t state = { right, ANIMATION_TOOL_TOP, right + ANIMATION_TOOL_RIGHT_WIDTH, bottom - ANIMATION_TOOL_PREVIEW - margin };
	ui_rect_t preview = { right, bottom - ANIMATION_TOOL_PREVIEW, right + ANIMATION_TOOL_RIGHT_WIDTH, bottom };

	AnimationToolUpdateKeys(tool, ui);
	AnimationToolUpdatePan(tool, ui);

	// Nothing of the (empty) level behind.
	ui_box_t *background = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	background->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	background->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	background->background_color = UI_COLOR(17, 17, 21, 255);

	AnimationToolBuildFilePanel(tool, ui, input->window_width);
	AnimationToolBuildSheet(tool, ui, input);
	AnimationToolBuildGraph(tool, ui);
	AnimationToolBuildState(tool, ui, state);
	AnimationToolBuildPreview(tool, ui, preview, dt);
	AnimationToolCheck(tool); // after everything that changes it, before drawing it

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
	EditorNoticeDraw(&tool->notice, ui, dt, draw, font, tool->graph_rect.x0, tool->graph_rect.x1, bottom - margin);

	if(ui->active_key == 0)
	{
		AnimationToolRecord(tool); // a whole drag is a single change
	}
}

/////////////////////
//// As a tool

global animation_tool_t g_animation_tool;

global_f void
AnimationToolStart(engine_t *engine, memory_manager_t *memory)
{
	// The assets' subsystems a tool also has (b_tools): empty until scanned.
	EngineScanAssets(engine);

	animation_tool_t *tool = &g_animation_tool;
	AnimationToolInit(tool, MemoryManagerRequest(memory, AnimationToolSandbox_History), SUBSYSTEM(&engine->shared_data, AssetRegistry),
	                  SUBSYSTEM(&engine->shared_data, AssetManager), SUBSYSTEM(&engine->shared_data, StringTable), &g_memory.transient);
	if(CommandLineHas("asset"))
	{
		AnimationToolOpen(tool, NameFromText(tool->string_table, CommandLineGet("asset")));
		return;
	}
	for(u32 idx = 0;
		idx < SUBSYSTEM(&engine->shared_data, AssetRegistry)->count;
		++idx)
	{
		if(SUBSYSTEM(&engine->shared_data, AssetRegistry)->assets[idx].type == AssetType_Animation)
		{
			AnimationToolOpen(tool, SUBSYSTEM(&engine->shared_data, AssetRegistry)->assets[idx].path);
			return;
		}
	}
}

global_f void
AnimationToolRun(editor_tool_frame_t *frame)
{
	AnimationToolUpdate(&g_animation_tool, frame->ui, frame->input, frame->draw, frame->font, frame->dt);
}

global_f b32
AnimationToolCanClose()
{
	return AnimationToolMayClose(&g_animation_tool);
}

#endif // WITH_EDITOR
