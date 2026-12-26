/* date = December 17th 2026 */

#if WITH_EDITOR

// The editor of this run (EditorInit / EditorRunFrame). The logic itself works on any editor_t (the tests make theirs).
global editor_t g_editor;
global editor_ui_resources_t g_editor_ui; // written once by EditorInit, read-only after

struct editor_font_desc_t
{
	enum_editor_font font;
	char *path;        // in EditorContentDir(); 0 = the engine's
	char *family_name; // the name inside the file (Windows picks the font by it)
	u32 pixel_size;    // em, pixels
};

static const editor_font_desc_t k_editor_fonts[] =
{
	{ EditorFont_UI,   "fonts/Inter-Regular.ttf", "Inter", 15 },
	{ EditorFont_Mono, 0,                         0,       0  }, // the engine's: EngineFont_Mono
	{ EditorFont_UI75, "fonts/Inter-Regular.ttf", "Inter", 11 },
	{ EditorFont_UI50, "fonts/Inter-Regular.ttf", "Inter", 8  },
};
static_assert((ArrayCount(k_editor_fonts)) == EditorFont_Num, "Every editor font needs an entry in k_editor_fonts");

/** The live actor the renderer knows by entity_id (its handle), 0 if none: also if it was destroyed after it was drawn,
 * even if another actor has its slot now. */
internal_f actor_t*
EditorFindActorByEntityId(actor_manager_t *actor_manager, u32 entity_id)
{
	actor_handle_t handle;
	handle.value = entity_id;
	return ActorManagerFindActor(actor_manager, handle);
}

/** The actor a handle the editor keeps names, 0 if it is gone. What the editor keeps is always a handle. */
internal_f actor_t*
EditorActor(editor_t *editor, actor_handle_t handle)
{
	return editor->actor_manager ? ActorManagerFindActor(editor->actor_manager, handle) : 0;
}

internal_f actor_t*
EditorSelectedActor(editor_t *editor)
{
	return EditorActor(editor, editor->selected);
}

internal_f actor_t*
EditorIsolatedActor(editor_t *editor)
{
	return EditorActor(editor, editor->isolated);
}

internal_f actor_t*
EditorPlaceActor(editor_t *editor)
{
	return EditorActor(editor, editor->place_actor);
}

internal_f actor_t*
EditorTypeActor(editor_t *editor)
{
	return EditorActor(editor, editor->type_actor);
}

/////////////////////
//// Notices

struct editor_notice_desc_t
{
	u32 verbosity;
	f32 seconds;        // the more serious, the longer: there is more to read and it matters more
	ui_color_t color;   // its border
};

static const editor_notice_desc_t k_editor_notices[] =
{
	{ LogVerbosity_Error,   7.0f, UI_COLOR_ERROR   },
	{ LogVerbosity_Warning, 5.0f, UI_COLOR_WARNING  },
	{ LogVerbosity_Log,     2.0f, UI_COLOR_GOOD },
	{ LogVerbosity_Verbose, 2.0f, UI_COLOR_WEAK },
};
static_assert((ArrayCount(k_editor_notices)) == LogVerbosity_Num, "One entry per verbosity, in enum order");

global_f void
EditorNoticeSet(editor_notice_t *notice, u32 verbosity, char *format, va_list args)
{
	// The one there is goes up, unless this one says the same, or it is an "again does it": that is over when another one takes its place.
	char text[EDITOR_NOTICE_MAX];
	text_format_args(text, sizeof(text), format, args);
	b32 b_asks_again = notice->b_quit_warning || notice->b_discard_warning;
	if((notice->seconds_left > 0.0f) && !b_asks_again && !cstr_compare(text, notice->text))
	{
		for(u32 idx = EDITOR_NOTICES_BEFORE - 1;
			idx > 0;
			--idx)
		{
			notice->before[idx] = notice->before[idx - 1];
		}
		text_format(notice->before[0].text, sizeof(notice->before[0].text), "%s", notice->text);
		notice->before[0].verbosity = notice->verbosity;
		notice->before[0].seconds_left = notice->seconds_left;
	}
	text_format(notice->text, sizeof(notice->text), "%s", text);
	notice->verbosity = verbosity;
	notice->b_quit_warning = false;
	notice->b_discard_warning = false;
	notice->seconds_left = k_editor_notices[verbosity].seconds;
}

global_f void
EditorNotify(editor_t *editor, u32 verbosity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	EditorNoticeSet(&editor->notice, verbosity, format, args);
	va_end(args);
}

/** The first Esc with unsaved changes arms the engine: the next one quits without saving. Shows the notice, and returns if
 * it is still armed: only while the notice is on screen. Otherwise an Esc minutes later would lose the work. */
internal_f b32
EditorUpdateQuitWarning(editor_t *editor, b32 b_quit_armed)
{
	if(!b_quit_armed)
	{
		editor->b_quit_warned = false;
		return false;
	}
	if(!editor->b_quit_warned)
	{
		EditorNotify(editor, LogVerbosity_Warning, "Unsaved changes: Esc again quits WITHOUT saving (Ctrl+S saves)");
		editor->notice.b_quit_warning = true;
		editor->b_quit_warned = true;
		return true;
	}
	if(!editor->notice.b_quit_warning || (editor->notice.seconds_left <= 0.0f))
	{
		editor->b_quit_warned = false; // gone, or another notice took its place: the work goes on
		return false;
	}
	return true;
}

/** The colour with its alpha multiplied by 0..1. */
internal_f ui_color_t
EditorFadeColor(ui_color_t color, f32 fade)
{
	u32 alpha = (u32)((f32)(color >> 24) * fade + 0.5f);
	return (color & 0x00FFFFFF) | (alpha << 24);
}

/** One notice with its bottom edge there. Returns where the one over it ends. */
internal_f f32
EditorNoticeLineDraw(char *text, u32 verbosity, f32 *seconds_left, ui_state_t *ui, f32 dt, ui_draw_list_t *draw, font_t *font, f32 left, f32 right,
                     f32 bottom)
{
	if(*seconds_left <= 0.0f)
	{
		return bottom;
	}
	u32 length = cstr_size(text);
	f32 padding = 10.0f;
	f32 width = FontTextWidth(font, text, length) + 2.0f * padding;
	f32 height = FontLineHeight(font) + padding;
	if(right - left < width)
	{
		left = 0.0f;
		right = ui->input.window_width;
	}
	f32 x = F32Floor((left + right - width) * 0.5f);
	x = (x > 0.0f) ? x : 0.0f; // wider than the window: the end is what is cut
	f32 y = F32Floor(bottom - height);

	// Never over a menu that is open: it waits until it is closed.
	ui_rect_t popup = ui->popup_rect;
	if((ui->popup_key != 0) && (x < popup.x1) && (x + width > popup.x0) && (y < popup.y1) && (y + height > popup.y0))
	{
		return bottom;
	}
	f32 fade = *seconds_left / EDITOR_NOTICE_FADE_SECONDS;
	fade = (fade < 1.0f) ? fade : 1.0f;
	// A slow frame (saving, loading) does not take the notice's time with it.
	*seconds_left -= (dt < 0.1f) ? dt : 0.1f;

	ui_theme_t *theme = &ui->theme;
	ui_rect_t window = { 0.0f, 0.0f, ui->input.window_width, ui->input.window_height };
	ui_rect_t border = { x, y, x + width, y + height };
	ui_rect_t inside = { border.x0 + 1.0f, border.y0 + 1.0f, border.x1 - 1.0f, border.y1 - 1.0f };
	UIDrawSetClip(draw, window);
	UIDrawRect(draw, border, EditorFadeColor(k_editor_notices[verbosity].color, fade));
	UIDrawRect(draw, inside, EditorFadeColor(theme->title_background | 0xFF000000, fade));
	FontEmit(draw, font, x + padding, y + padding * 0.5f, text, length, EditorFadeColor(theme->text, fade));
	return y - theme->row_gap;
}

global_f void
EditorNoticeDraw(editor_notice_t *notice, ui_state_t *ui, f32 dt, ui_draw_list_t *draw, font_t *font, f32 left, f32 right,
                 f32 bottom)
{
	// The last one at the bottom, and over it the ones it found there, while they last.
	bottom = EditorNoticeLineDraw(notice->text, notice->verbosity, &notice->seconds_left, ui, dt, draw, font, left, right, bottom);
	for(u32 idx = 0;
		idx < EDITOR_NOTICES_BEFORE;
		++idx)
	{
		editor_notice_line_t *line = &notice->before[idx];
		bottom = EditorNoticeLineDraw(line->text, line->verbosity, &line->seconds_left, ui, dt, draw, font, left, right, bottom);
	}
}

/////////////////////
//// Undo / redo: the record of commands

internal_f editor_command_t*
EditorHistoryEntry(editor_t *editor, u32 position)
{
	return &editor->history.entries[(editor->history.first + position) % EDITOR_UNDO_MAX];
}

internal_f void
EditorHistoryGroupBegin(editor_t *editor)
{
	if(editor->history.group_depth == 0)
	{
		editor->history.group = ++editor->history.next_group;
	}
	++editor->history.group_depth;
}

internal_f void
EditorHistoryGroupEnd(editor_t *editor)
{
	if(editor->history.group_depth > 0)
	{
		--editor->history.group_depth;
	}
}

/** A done command goes on the record: what could be redone is gone; full, the oldest group goes whole. */
internal_f void
EditorHistoryPush(editor_t *editor, u32 type, void *payload, u32 size)
{
	if(!editor->history.entries || (size > EDITOR_COMMAND_PAYLOAD_MAX))
	{
		return;
	}

	if(editor->history.saved > (s32)editor->history.position)
	{
		editor->history.saved = -1;
	}
	editor->history.count = editor->history.position;

	if(editor->history.count == EDITOR_UNDO_MAX)
	{
		u32 oldest = EditorHistoryEntry(editor, 0)->group;
		while((editor->history.count > 0) && (EditorHistoryEntry(editor, 0)->group == oldest))
		{
			editor->history.first = (editor->history.first + 1) % EDITOR_UNDO_MAX;
			--editor->history.count;
			--editor->history.position;
			// The state before the dropped command cannot be reached any more.
			editor->history.saved = (editor->history.saved > 0) ? (editor->history.saved - 1) : -1;
		}
	}

	editor_command_t *command = EditorHistoryEntry(editor, editor->history.count);
	command->type = type;
	command->group = (editor->history.group_depth > 0) ? editor->history.group : ++editor->history.next_group;
	bytes_copy(command->payload, payload, size);
	++editor->history.count;
	++editor->history.position;
}

/** The same in everything a file keeps. */
internal_f b32
EditorActorDescEqual(level_actor_desc_t *a, level_actor_desc_t *b)
{
	if((!NameEquals(a->name, b->name)) || (!NameEquals(a->type, b->type)) || (a->component_count != b->component_count) ||
	   !SerializerMembersEqual(MetaType_transform_t, &a->transform, &b->transform))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < a->component_count;
		++idx)
	{
		if((a->components[idx].type != b->components[idx].type) ||
		   !SerializerMembersEqual(ComponentFindType(a->components[idx].type)->meta_type, a->components[idx].data,
		                           b->components[idx].data))
		{
			return false;
		}
	}
	return true;
}

/** The edit in progress becomes a command: the level's light, and the selected actor (ActorModify, before = how it was
 * after its last command). */
internal_f void
EditorHistoryFlush(editor_t *editor)
{
	if(editor->b_lighting_changed)
	{
		editor->b_lighting_changed = false;
		editor_command_lighting_t lighting = {};
		lighting.before = editor->lighting_before;
		lighting.after = *editor->lighting;
		if(!SerializerMembersEqual(MetaType_lighting_t, &lighting.before, &lighting.after))
		{
			EditorHistoryPush(editor, EditorCommand_Lighting, &lighting, sizeof(lighting));
		}
	}
	if(editor->b_game_mode_changed)
	{
		editor->b_game_mode_changed = false;
		editor_command_game_mode_t game_mode = {};
		game_mode.before = editor->game_mode_before;
		game_mode.after = editor->game_mode ? *editor->game_mode : NAME_NONE;
		if(!NameEquals(game_mode.before, game_mode.after))
		{
			EditorHistoryPush(editor, EditorCommand_GameMode, &game_mode, sizeof(game_mode));
		}
	}

	if(!editor->b_changed)
	{
		return;
	}
	editor->b_changed = false;
	actor_t *actor = EditorSelectedActor(editor);
	if(!editor->actor_manager || !actor)
	{
		return;
	}

	static editor_command_actor_modify_t payload; // big for the stack; engine thread only
	payload.live_index = ActorManagerLiveIndex(editor->actor_manager, actor);
	payload.before = editor->selected_before;
	if(!LevelActorCapture(actor, &payload.after))
	{
		return;
	}
	if(EditorActorDescEqual(&payload.before, &payload.after))
	{
		return; // dragged and back where it was: nothing to undo
	}
	editor->selected_before = payload.after;
	EditorHistoryPush(editor, EditorCommand_ActorModify, &payload, sizeof(payload));
}

/** An actor of that type follows its change. */
internal_f void
EditorDescFollowType(level_actor_desc_t *desc, name_t type, level_actor_desc_t *before, level_actor_desc_t *after)
{
	if(NameEquals(desc->type, type))
	{
		ActorDescFollowType(desc, before, after);
	}
}

/** The asset of an actor type was `before` and it is `after`: the actors of the level made from it follow it (actor_difference.h), also where they
 * are kept: what undo puts back, the level that comes back at Stop, the one that is being changed to (next_level, 0 = none). While it plays the live ones are the
 * game's: they are seen at Stop. How many it changed. */
internal_f u32
EditorLevelFollowType(editor_t *editor, level_desc_t *next_level, name_t type, level_actor_desc_t *before, level_actor_desc_t *after)
{
	EditorHistoryFlush(editor); // an edit in progress is a command first
	editor->inspected_type = NAME_NONE;
	u32 changed_count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	actor_manager_t *actor_manager = editor->actor_manager;
	u32 alive_count = 0;
	actor_handle_t *alive = (editor->b_playing || !actor_manager) ? 0 : ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		level_actor_desc_t desc;
		if(NameEquals(actor->type, type) && LevelActorCapture(actor, &desc) && ActorDescFollowType(&desc, before, after))
		{
			LevelActorApply(actor_manager, alive[idx], &desc);
			++changed_count;
		}
	}
	EditorDescFollowType(&editor->selected_before, type, before, after);

	// What undo and redo put back.
	for(u32 idx = 0;
		idx < editor->history.count;
		++idx)
	{
		editor_command_t *command = EditorHistoryEntry(editor, idx);
		if(command->type == EditorCommand_ActorModify)
		{
			editor_command_actor_modify_t *modify = (editor_command_actor_modify_t*)command->payload;
			EditorDescFollowType(&modify->before, type, before, after);
			EditorDescFollowType(&modify->after, type, before, after);
		}
		else if((command->type == EditorCommand_ActorCreate) || (command->type == EditorCommand_ActorDestroy))
		{
			EditorDescFollowType(&((editor_command_actor_t*)command->payload)->actor, type, before, after);
		}
	}

	// The levels that are waiting.
	level_desc_t *levels[] = { editor->b_playing ? editor->snapshot : 0, next_level };
	for(u32 level_idx = 0;
		level_idx < ArrayCount(levels);
		++level_idx)
	{
		for(u32 idx = 0;
			levels[level_idx] && (idx < levels[level_idx]->actor_count);
			++idx)
		{
			level_actor_desc_t *desc = &levels[level_idx]->actors[idx];
			changed_count += (NameEquals(desc->type, type) && ActorDescFollowType(desc, before, after)) ? 1 : 0;
		}
	}
	return changed_count;
}

internal_f actor_t*
EditorLiveActorAt(editor_t *editor, u32 live_index)
{
	if(live_index >= ActorManagerLiveCount(editor->actor_manager))
	{
		LOG(LogEditor, Warning, "Undo / redo found no actor at %u", live_index);
		return 0;
	}
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, editor->actor_manager, &alive_count);
	return (live_index < alive_count) ? ActorManagerFindActor(editor->actor_manager, alive[live_index]) : 0;
}

/** An actor made from its level data, put at live_index of the creation order. */
internal_f void
EditorCreateActorAt(editor_t *editor, u32 live_index, level_actor_desc_t *desc)
{
	actor_t *actor = ActorManagerFindActor(editor->actor_manager, ActorManagerCreateActor(editor->actor_manager, &desc->transform));
	if(!actor)
	{
		LOG(LogEditor, Warning, "Undo / redo has no free actor (limits.max_actors %u)", editor->actor_manager->max_actors);
		return;
	}
	LevelActorApply(editor->actor_manager, ActorHandleOf(actor), desc);
	ActorManagerMoveLive(editor->actor_manager, actor, live_index);
}

internal_f void
EditorDestroyActorAt(editor_t *editor, u32 live_index)
{
	actor_t *actor = EditorLiveActorAt(editor, live_index);
	if(actor)
	{
		ActorManagerDestroyActor(editor->actor_manager, ActorHandleOf(actor));
	}
}

callback_f void
EditorCommandActorModifyUndo(editor_t *editor, void *payload)
{
	editor_command_actor_modify_t *command = (editor_command_actor_modify_t*)payload;
	actor_t *actor = EditorLiveActorAt(editor, command->live_index);
	if(actor)
	{
		LevelActorApply(editor->actor_manager, ActorHandleOf(actor), &command->before);
	}
}

callback_f void
EditorCommandActorModifyRedo(editor_t *editor, void *payload)
{
	editor_command_actor_modify_t *command = (editor_command_actor_modify_t*)payload;
	actor_t *actor = EditorLiveActorAt(editor, command->live_index);
	if(actor)
	{
		LevelActorApply(editor->actor_manager, ActorHandleOf(actor), &command->after);
	}
}

callback_f void
EditorCommandActorMake(editor_t *editor, void *payload)
{
	editor_command_actor_t *command = (editor_command_actor_t*)payload;
	EditorCreateActorAt(editor, command->live_index, &command->actor);
}

callback_f void
EditorCommandActorUnmake(editor_t *editor, void *payload)
{
	editor_command_actor_t *command = (editor_command_actor_t*)payload;
	EditorDestroyActorAt(editor, command->live_index);
}

callback_f void
EditorCommandLightingUndo(editor_t *editor, void *payload)
{
	*editor->lighting = ((editor_command_lighting_t*)payload)->before;
}

callback_f void
EditorCommandLightingRedo(editor_t *editor, void *payload)
{
	*editor->lighting = ((editor_command_lighting_t*)payload)->after;
}

callback_f void
EditorCommandGameModeUndo(editor_t *editor, void *payload)
{
	*editor->game_mode = ((editor_command_game_mode_t*)payload)->before;
}

callback_f void
EditorCommandGameModeRedo(editor_t *editor, void *payload)
{
	*editor->game_mode = ((editor_command_game_mode_t*)payload)->after;
}

static const editor_command_desc_t k_editor_command_types[] =
{
	{ EditorCommand_ActorModify,  "Edit",   sizeof(editor_command_actor_modify_t),
	  EditorCommandActorModifyUndo, EditorCommandActorModifyRedo },
	{ EditorCommand_ActorCreate,  "Create", sizeof(editor_command_actor_t),
	  EditorCommandActorUnmake,     EditorCommandActorMake       },
	{ EditorCommand_ActorDestroy, "Delete", sizeof(editor_command_actor_t),
	  EditorCommandActorMake,       EditorCommandActorUnmake     },
	{ EditorCommand_Lighting,     "Ambient light", sizeof(editor_command_lighting_t),
	  EditorCommandLightingUndo,    EditorCommandLightingRedo    },
	{ EditorCommand_AddonStroke,  "Paint",  sizeof(editor_command_addon_stroke_t),
	  EditorCommandAddonStrokeUndo, EditorCommandAddonStrokeRedo },
	{ EditorCommand_GameMode,     "Game mode", sizeof(editor_command_game_mode_t),
	  EditorCommandGameModeUndo,    EditorCommandGameModeRedo    },
};
static_assert((ArrayCount(k_editor_command_types)) == EditorCommand_Num, "One entry per editor command, in enum order");
static_assert(sizeof(editor_command_actor_t) <= EDITOR_COMMAND_PAYLOAD_MAX, "Every payload fits in a command");

/** What an ActorModify did, from what is different: "Move", "Rename"... More than one thing: "Edit". */
internal_f char*
EditorModifyVerb(editor_command_actor_modify_t *command)
{
	level_actor_desc_t *before = &command->before;
	level_actor_desc_t *after = &command->after;
	if(after->component_count != before->component_count)
	{
		return (after->component_count > before->component_count) ? (char*)"Add component to" : (char*)"Remove component from";
	}

	struct { b32 b_different; char *verb; } changes[] =
	{
		{ !bytes_compare(&before->transform.position, &after->transform.position, sizeof(vec3_t)), "Move"     },
		{ !bytes_compare(&before->transform.rotation, &after->transform.rotation, sizeof(vec3_t)), "Rotate"   },
		{ !bytes_compare(&before->transform.scale, &after->transform.scale, sizeof(vec3_t)),       "Scale"    },
		{ !NameEquals(before->name, after->name),                                                             "Rename"   },
		{ !NameEquals(before->type, after->type),                                                             "Set type of" },
	};
	char *verb = 0;
	for(u32 idx = 0;
		idx < ArrayCount(changes);
		++idx)
	{
		if(changes[idx].b_different)
		{
			if(verb)
			{
				return "Edit";
			}
			verb = changes[idx].verb;
		}
	}
	if(!verb)
	{
		return "Edit"; // the values of its components
	}

	level_actor_desc_t rest = *after; // only that? (components)
	rest.transform = before->transform;
	rest.name = before->name;
	rest.type = before->type;
	return EditorActorDescEqual(&rest, before) ? verb : (char*)"Edit";
}

internal_f char*
EditorFileName(char *path);

/** "Move crate_01": for the log and the notice. */
internal_f void
EditorCommandDescribe(editor_command_t *command, char *dest, u32 capacity)
{
	char *verb = k_editor_command_types[command->type].name;
	name_t name = NAME_NONE;
	if((command->type == EditorCommand_Lighting) || (command->type == EditorCommand_GameMode))
	{
		text_format(dest, capacity, "%s", verb); // it is not about an actor
		return;
	}
	if(command->type == EditorCommand_AddonStroke)
	{
		name_t shape = ((editor_command_addon_stroke_t*)command->payload)->shape;
		text_format(dest, capacity, "%s %s", verb, EditorFileName(NameText(shape)));
		return;
	}
	if(command->type == EditorCommand_ActorModify)
	{
		editor_command_actor_modify_t *modify = (editor_command_actor_modify_t*)command->payload;
		verb = EditorModifyVerb(modify);
		name = !NameIsNone(modify->after.name) ? modify->after.name : modify->before.name;
	}
	else
	{
		name = ((editor_command_actor_t*)command->payload)->actor.name;
	}
	text_format(dest, capacity, "%s %s", verb, !NameIsNone(name) ? NameText(name) : (char*)"actor");
}

/** What was undone or redone: the first command of the group and how many more went with it. */
internal_f void
EditorNotifyHistory(editor_t *editor, char *action, char *description, u32 count)
{
	if(count > 1)
	{
		EditorNotify(editor, LogVerbosity_Log, "%s: %s (+%u)", action, description, count - 1);
		return;
	}
	EditorNotify(editor, LogVerbosity_Log, "%s: %s", action, description);
}

/** After undo / redo: what was selected may be gone; the next command starts from how things are now. */
internal_f void
EditorHistoryAfterApply(editor_t *editor)
{
	editor->select.drag_axis = GizmoAxis_None;
	editor->pending_click_frame = 0;
	if(!ActorHandleIsNone(editor->selected) && !EditorSelectedActor(editor))
	{
		editor->selected = ACTOR_HANDLE_NONE;
	}
	if(EditorSelectedActor(editor))
	{
		LevelActorCapture(EditorSelectedActor(editor), &editor->selected_before);
	}
}

/** Ctrl+Z: the last group of commands, last first. */
internal_f void
EditorUndo(editor_t *editor)
{
	EditorHistoryFlush(editor);
	if(editor->history.position == 0)
	{
		LOG(LogEditor, Log, "Nothing to undo");
		EditorNotify(editor, LogVerbosity_Log, "Nothing to undo");
		return;
	}
	char description[EDITOR_NOTICE_MAX];
	u32 count = 0;
	u32 group = EditorHistoryEntry(editor, editor->history.position - 1)->group;
	while((editor->history.position > 0) && (EditorHistoryEntry(editor, editor->history.position - 1)->group == group))
	{
		--editor->history.position;
		editor_command_t *command = EditorHistoryEntry(editor, editor->history.position);
		editor_command_desc_t *desc = (editor_command_desc_t*)&k_editor_command_types[command->type]; // k_ table
		EditorCommandDescribe(command, description, sizeof(description));
		LOG(LogEditor, Log, "Undo: %s", description);
		desc->undo(editor, command->payload);
		++count;
	}
	EditorNotifyHistory(editor, "Undo", description, count);
	EditorHistoryAfterApply(editor);
}

/** Ctrl+Y / Ctrl+Shift+Z: the next group of commands, in order. */
internal_f void
EditorRedo(editor_t *editor)
{
	EditorHistoryFlush(editor);
	if(editor->history.position == editor->history.count)
	{
		LOG(LogEditor, Log, "Nothing to redo");
		EditorNotify(editor, LogVerbosity_Log, "Nothing to redo");
		return;
	}
	char description[EDITOR_NOTICE_MAX];
	u32 count = 0;
	u32 group = EditorHistoryEntry(editor, editor->history.position)->group;
	while((editor->history.position < editor->history.count) &&
	      (EditorHistoryEntry(editor, editor->history.position)->group == group))
	{
		editor_command_t *command = EditorHistoryEntry(editor, editor->history.position);
		editor_command_desc_t *desc = (editor_command_desc_t*)&k_editor_command_types[command->type]; // k_ table
		EditorCommandDescribe(command, description, sizeof(description));
		LOG(LogEditor, Log, "Redo: %s", description);
		desc->redo(editor, command->payload);
		++editor->history.position;
		++count;
	}
	EditorNotifyHistory(editor, "Redo", description, count);
	EditorHistoryAfterApply(editor);
}

/** New or Duplicate made this actor: on the record. */
internal_f void
EditorHistoryPushActor(editor_t *editor, u32 type, actor_t *actor)
{
	static editor_command_actor_t payload; // big for the stack; engine thread only
	payload.live_index = ActorManagerLiveIndex(editor->actor_manager, actor);
	if(LevelActorCapture(actor, &payload.actor))
	{
		EditorHistoryPush(editor, type, &payload, sizeof(payload));
	}
}

internal_f void
EditorSelect(editor_t *editor, actor_t *actor)
{
	if(EditorSelectedActor(editor) == actor)
	{
		return;
	}

	EditorHistoryFlush(editor); // the edit of the one selected so far is recorded first
	editor->selected = ActorHandleOf(actor);
	editor->unreadable_blueprint = NAME_NONE;
	editor->inspected_type = NAME_NONE; // its type is read again
	editor->select.drag_axis = GizmoAxis_None;
	if(actor)
	{
		LevelActorCapture(actor, &editor->selected_before);
		vec3_t p = actor->transform.position;
		LOG(LogEditor, Log, "Selected actor %u at (%.3f, %.3f, %.3f)", actor->id, p.x, p.y, p.z);
	}
	else
	{
		LOG(LogEditor, Log, "Nothing selected");
	}
}

/** Tab / Shift+Tab: the next / previous live actor in creation order, wrapping around. */
internal_f void
EditorSelectNext(editor_t *editor, actor_manager_t *actor_manager, b32 b_backwards)
{
	u32 count = ActorManagerLiveCount(actor_manager);
	if(count == 0)
	{
		return;
	}

	// Nothing selected: Tab starts at the first actor, Shift+Tab at the last one.
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	count = alive_count;
	u32 next = b_backwards ? (count - 1) : 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(alive[idx].value == editor->selected.value)
		{
			next = b_backwards ? ((idx + count - 1) % count) : ((idx + 1) % count);
			break;
		}
	}
	EditorSelect(editor, (count > 0) ? ActorManagerFindActor(actor_manager, alive[next]) : 0);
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
EditorStateInit(editor_t *editor, level_desc_t *snapshot, editor_command_t *history)
{
	*editor = {};
	editor->snapshot = snapshot;
	editor->history.entries = history;
	editor->lighting_before = LightingDefault();
	editor->b_log_follow = true;
	editor->log_category = LogCategory_EngineNum;
	editor->log_verbosity = LogVerbosity_Verbose;
	editor->browser.b_open = true;
	editor->browser.height = EDITOR_BROWSER_HEIGHT;
	EditorSelectInit(&editor->select);
	EditorBrushInit(&editor->brush);
}

/** The isolated view: only the selected actor, on the grid, the camera on it; leaving puts the camera back. */
internal_f void
EditorIsolate(editor_t *editor, editor_frame_t *frame, b32 b_on)
{
	// In it = a handle kept, even if its actor is gone: leaving still puts the camera back.
	b32 b_isolated = !ActorHandleIsNone(editor->isolated);
	if(b_on && EditorSelectedActor(editor) && !b_isolated)
	{
		editor->isolated = ActorHandleOf(EditorSelectedActor(editor));
		editor->isolate_camera = *frame->camera;
		frame->camera->target = EditorSelectedActor(editor)->transform.position;
		CameraUpdate(frame->camera);
		LOG(LogEditor, Log, "Actor %u isolated", EditorSelectedActor(editor)->id);
	}
	else if(!b_on && b_isolated)
	{
		editor->isolated = ACTOR_HANDLE_NONE;
		*frame->camera = editor->isolate_camera;
		LOG(LogEditor, Log, "Back to the level");
	}
}

/** Play has begun: says which actor has a blueprint that is wrong or needs a component it has not, and how many more. The game is played all
 * the same: the rest of what the blueprint does is done. */
internal_f void
EditorWarnBlueprints(editor_t *editor, editor_frame_t *frame)
{
	asset_manager_t *asset_manager = editor->shared_data ? SUBSYSTEM(editor->shared_data, AssetManager) : 0;
	if(!asset_manager || !frame->asset_registry || !frame->string_table)
	{
		return;
	}
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &alive_count);
	char first[EDITOR_NOTICE_MAX] = {};
	u32 wrong_count = 0;
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		// Its blueprint, if it has one that can be read.
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		blueprint_component_t *component = actor ? (blueprint_component_t*)ActorFindComponent(actor, ComponentType_Blueprint) : 0;
		name_t path = component ? component->blueprint : NAME_NONE;
		asset_t *asset = NameIsNone(path) ? 0 : AssetRegistryFind(frame->asset_registry, path);
		soft_asset_t soft = { path };
		blueprint_asset_t *blueprint = (asset && (asset->type == AssetType_Blueprint)) ?
		                               (blueprint_asset_t*)AssetManagerGet(asset_manager, soft, AssetType_Blueprint) : 0;
		if(!blueprint)
		{
			continue;
		}

		// What is wrong in it, or what this actor has not.
		u32 box = 0;
		char problem[SERIALIZER_ERROR_MAX];
		b32 b_wrong = BlueprintFindProblem(blueprint, frame->string_table, &box, problem, asset_manager);
		if(!b_wrong)
		{
			blueprint_needs_t needs;
			BlueprintNeeds(blueprint, &needs);
			char missing[SERIALIZER_ERROR_MAX / 2];
			b_wrong = (BlueprintNeedsWriteMissing(&needs, actor, missing, sizeof(missing)) > 0);
			text_format(problem, sizeof(problem), "it needs %s", missing);
		}
		if(!b_wrong)
		{
			continue;
		}
		if(wrong_count == 0)
		{
			char actor_name[EDITOR_NOTICE_MAX];
			if(NameIsNone(actor->name))
			{
				text_format(actor_name, sizeof(actor_name), "Actor %u", actor->id);
			}
			else
			{
				text_format(actor_name, sizeof(actor_name), "%s", NameText(actor->name));
			}
			text_format(first, sizeof(first), "%s, its blueprint: %s", actor_name, problem);
		}
		++wrong_count;
	}
	if(wrong_count > 0)
	{
		char more[48] = {};
		if(wrong_count > 1)
		{
			text_format(more, sizeof(more), " (and %u more)", wrong_count - 1);
		}
		EditorNotify(editor, LogVerbosity_Warning, "%s%s", first, more);
	}
}

internal_f void
EditorPlaceCancel(editor_t *editor, editor_frame_t *frame);

/** The level as it is, into level: without the actor that is being placed, that is not in it yet (it is let go of). False (logged) if it does not fit. */
internal_f b32
EditorCaptureLevel(editor_t *editor, editor_frame_t *frame, level_desc_t *level)
{
	if(editor->place_state == EditorPlace_Dragging)
	{
		EditorPlaceCancel(editor, frame);
	}
	return LevelCapture(frame->actor_manager, frame->camera, frame->lighting, frame->game_mode ? *frame->game_mode : NAME_NONE, level);
}

/** P: Play saves the level as it is and hands the frames to the game; Stop puts it back: each actor as it
 * was (LevelActorApply) and the camera. If the game went to another level, or created or destroyed actors, the engine makes
 * them all again from the copy (b_restore_level_request).
 * b_cooked: with only what is marked in the cook. The level is made again from the copy at once, so that what it uses is looked for
 * again; the engine takes the rest away (EditorApplyPlayCooked). */
internal_f void
EditorTogglePlay(editor_t *editor, editor_frame_t *frame, b32 b_cooked)
{
	if(!editor->b_playing)
	{
		EditorIsolate(editor, frame, false); // the game sees the whole level
		EditorHistoryFlush(editor); // an edit in progress is recorded before the game runs
		if(!EditorCaptureLevel(editor, frame, editor->snapshot))
		{
			LOG(LogEditor, Error, "Could not save the level for Play, still editing");
			EditorNotify(editor, LogVerbosity_Error, "Cannot play: the level could not be kept to restore it (see the log)");
			return;
		}
		editor->play_level = frame->level ? *frame->level : live_level_t{};
		editor->b_level_changed_in_play = false;
		editor->b_playing = true;
		editor->b_settings_before_play = editor->b_settings_open;
		editor->select.drag_axis = GizmoAxis_None;
		editor->pending_click_frame = 0;
		editor->select.hot_axis = GizmoAxis_None;
		editor->b_playing_cooked = b_cooked;
		frame->b_restore_level_request = b_cooked;
		LOG(LogEditor, Log, "%s", b_cooked ? (char*)"Play cooked" : (char*)"Play");
		BlueprintManagerForgetErrors(editor->shared_data ? SUBSYSTEM(editor->shared_data, BlueprintManager) : 0, NAME_NONE); // the ones of the last time
		EditorWarnBlueprints(editor, frame);
		return;
	}

	editor->b_playing = false;
	editor->b_settings_open = editor->b_settings_before_play;
	// The game stops first, while the actors are still its own: its components' End does not see the editor's.
	game_module_t *game_module = SUBSYSTEM(frame->shared_data, GameModule);
	if(game_module)
	{
		GameModuleStop(game_module);
	}
	// The ones the game spawned are not the level's: not in the copy (and already gone if there is a game).
	SCRATCH_ARENA(&g_memory.transient);
	u32 live_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &live_count);
	u32 count = 0;
	for(u32 idx = 0;
		idx < live_count;
		++idx)
	{
		count += (ActorManagerActorFlags(frame->actor_manager, alive[idx]) & ActorFlag_Spawned) ? 0 : 1;
	}
	if(editor->b_playing_cooked || editor->b_level_changed_in_play || (count != editor->snapshot->actor_count))
	{
		editor->b_level_changed_in_play = false;
		editor->b_level_restoring = true;
		frame->b_restore_level_request = true;
		LOG(LogEditor, Log, "Stop, going back to the level");
		return;
	}
	u32 level_idx = 0;
	for(u32 idx = 0;
		idx < live_count;
		++idx)
	{
		if(!(ActorManagerActorFlags(frame->actor_manager, alive[idx]) & ActorFlag_Spawned))
		{
			LevelActorApply(frame->actor_manager, alive[idx], &editor->snapshot->actors[level_idx++]);
		}
	}
	if(SUBSYSTEM(frame->shared_data, AnimationsManager))
	{
		AnimationsManagerRestart(SUBSYSTEM(frame->shared_data, AnimationsManager), frame->actor_manager); // the state is not in the level: the snapshot does not have it
	}
	*frame->camera = editor->snapshot->camera;
	*frame->lighting = editor->snapshot->lighting;
	if(frame->game_mode)
	{
		*frame->game_mode = editor->snapshot->game_mode;
	}
	if(EditorSelectedActor(editor))
	{
		LevelActorCapture(EditorSelectedActor(editor), &editor->selected_before);
	}
	LOG(LogEditor, Log, "Stop, level restored");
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
	UIFieldLabel(ui, name);
	u32 length = cstr_size(value);
	ui_box_t *value_box = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, value_box, value, length);
	value_box->text_color = ui->theme.text_weak;
	UIRowEnd(ui);
}

/** "crate.asset" of "../data/actors/crate.asset": points inside path. */
internal_f char*
EditorFileName(char *path)
{
	char *name = path;
	for(char *at = path;
		*at;
		++at)
	{
		if(*at == '/')
		{
			name = at + 1;
		}
	}
	return name;
}

/** Read the reflected, serialized properties of a component: names (name.h) as their text, numbers, and the structs inside.
 * All keyless: nothing here is
 * clicked or remembered between frames, and two components with the same names can never collide. */
internal_f void
EditorDrawReadOnlyProperties(ui_state_t *ui, u32 meta_type, void *data)
{
	type_definition *type = ReflectionFindType(meta_type);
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
		char shown[64];
		EditorToolShownName((char*)member->name, shown, sizeof(shown));
		if((member->meta_type == MetaType_name_t) || (member->meta_type == MetaType_soft_asset_t))
		{
			name_t name = *(name_t*)value; // a soft asset is its path
			EditorDrawReadOnlyRow(ui, shown, NameIsNone(name) ? (char*)"(none)" : NameText(name));
		}
		else if(member->meta_type == MetaType_f32)
		{
			char text[32];
			u32 length = UIFormatF32(text, sizeof(text), *(f32*)value, 3);
			text[length] = 0;
			EditorDrawReadOnlyRow(ui, shown, text);
		}
		else
		{
			type_definition *member_type = ReflectionFindType(member->meta_type);
			if(member_type && (member_type->flags & TypeFlag_IsStruct) && !(member->flags & MemberFlag_IsPointer))
			{
				UIColumnBegin(ui, "");
				EditorDrawText(ui, shown, cstr_size(shown));
				EditorDrawReadOnlyProperties(ui, member->meta_type, value);
				UIColumnEnd(ui);
			}
		}
	}
}

/** The assets of a type as items of a dropdown, by file name. Returns the one picked, NAME_NONE if none. out_count (optional): how many
 * there are. */
global_f name_t
EditorDrawAssetItems(ui_state_t *ui, asset_registry_t *asset_registry, u32 asset_type, name_t current, u32 *out_count)
{
	name_t picked = NAME_NONE;
	u32 count = 0;
	for(u32 idx = 0;
		asset_registry && (idx < asset_registry->count);
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if(asset->type != asset_type)
		{
			continue;
		}
		++count;
		// "name###path": shown by file name, keyed by path (two folders can have the same file name).
		char item[PLATFORM_MAX_PATH * 2];
		text_format(item, sizeof(item), "%s###%s", asset->name, NameText(asset->path));
		if(UIDropdownItem(ui, item, NameEquals(asset->path, current)))
		{
			picked = asset->path;
		}
	}
	if(out_count)
	{
		*out_count = count;
	}
	return picked;
}

/** What the key of a label is made of: what is after its "###", or all of it. */
internal_f char*
EditorLabelKey(char *label)
{
	for(char *at = label;
		*at;
		++at)
	{
		if((at[0] == '#') && (at[1] == '#') && (at[2] == '#'))
		{
			return at + 3;
		}
	}
	return label;
}

/** The "<" button next to an asset property: assigns the asset selected in the browser, if it is of the type
 * the property takes (dimmed and inert otherwise). Returns true if it assigned. */
internal_f b32
EditorDrawUseAssetButton(ui_state_t *ui, char *member_name, u32 asset_type, editor_property_context_t *context,
                         name_t *slot)
{
	asset_t *selected = 0;
	if(context->asset_registry)
	{
		selected = AssetRegistryFind(context->asset_registry, context->selected_asset);
	}
	b32 b_usable = selected && (selected->type == asset_type);

	char key[64];
	text_format(key, sizeof(key), "<###use_%s", EditorLabelKey(member_name));
	ui_signal_t signal = UIButton(ui, key);
	if(!b_usable)
	{
		signal.box->text_color = ui->theme.text_weak;
		return false;
	}
	if(signal.b_clicked && !NameEquals(*slot, selected->path))
	{
		*slot = selected->path;
		return true;
	}
	return false;
}

global_f void
EditorDrawOpenAssetButton(ui_state_t *ui, char *member_name, editor_property_context_t *context, name_t path)
{
	if(!context->open_asset)
	{
		return;
	}

	// A level has no tab: it would take the place of the one that is being edited.
	asset_t *asset = (context->asset_registry && !NameIsNone(path)) ? AssetRegistryFind(context->asset_registry, path) : 0;
	b32 b_can_open = asset && (EditorTabKindOfAsset(asset->type) != EditorTab_None);
	char key[128];
	text_format(key, sizeof(key), "Open###open_%s", EditorLabelKey(member_name));
	if(EditorToolButton(ui, key, b_can_open))
	{
		context->open_asset->path = asset->path;
		context->open_asset->b_window = ui->input.b_ctrl;
	}
}

global_f void
EditorAssetShownName(char *path, char *out, u32 capacity)
{
	char *name = EditorFileName(path);
	u32 length = cstr_size(name);
	u32 extension = cstr_size((char*)ASSET_FILE_EXTENSION);
	if((length > extension) && cstr_compare(name + length - extension, (char*)ASSET_FILE_EXTENSION))
	{
		length -= extension;
	}
	text_format(out, capacity, "%.*s", (s32)length, name);
}

/** A new asset of this class, called name, where the others of its class are: in the shortest of their folders (not in the ones inside it). Its
 * path, NAME_NONE (logged) if it could not be made. The registry knows it. */
internal_f name_t
EditorMakeAsset(editor_property_context_t *context, u32 asset_type, char *name)
{
	asset_registry_t *asset_registry = context->asset_registry;
	char folder[PLATFORM_MAX_PATH];
	text_format(folder, sizeof(folder), "%s", AssetsDir());
	u32 shortest = PLATFORM_MAX_PATH;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		char *path = NameText(asset->path);
		u32 length = (u32)(EditorFileName(path) - path);
		if((asset->type == asset_type) && (length < shortest))
		{
			shortest = length;
			text_format(folder, sizeof(folder), "%.*s", (s32)length, path);
		}
	}
	char *reason = 0;
	name_t path = EditorBrowserNewAsset(context->shared_data, folder, name, asset_type, &reason);
	if(NameIsNone(path))
	{
		LOG(LogEditor, Error, "%s NOT made: %s", name, reason);
		return NAME_NONE;
	}
	LOG(LogEditor, Log, "New: %s", NameText(path));
	AssetRegistryScan(asset_registry, AssetsDir(), context->shared_data);
	return path;
}

/** An asset as a dropdown: shows the current one's name (the whole path if it is not a known asset) and lists the ones of the class, or every one with
 * a title for each class (AssetType_None; the registry is sorted by class). What is typed searches in it, and Enter picks the first; with a class,
 * it can be the name of a new one. none_text: what it is called when it is none; 0 = it cannot be. True if another one was picked (*slot = its
 * path). */
internal_f b32
EditorDrawAssetPicker(ui_state_t *ui, char *member_name, u32 asset_type, char *none_text, editor_property_context_t *context, name_t *slot)
{
	asset_t *current = context->asset_registry ? AssetRegistryFind(context->asset_registry, *slot) : 0;
	char shown[PLATFORM_MAX_PATH];
	text_format(shown, sizeof(shown), "%s", none_text ? none_text : (char*)"(none)");
	if(current)
	{
		EditorAssetShownName(current->name, shown, sizeof(shown));
	}
	else if(!NameIsNone(*slot))
	{
		text_format(shown, sizeof(shown), "%s", NameText(*slot));
	}
	if(!UIDropdownBegin(ui, member_name, shown, cstr_size(shown), EDITOR_ASSET_FIELD_WIDTH, EDITOR_ASSET_LIST_WIDTH))
	{
		return false;
	}
	char *search = UIDropdownSearch(ui);
	b32 b_enter = ui->input.b_enter_pressed && (search[0] != 0);

	// None, while nothing is searched.
	name_t picked = *slot;
	char none_item[128];
	text_format(none_item, sizeof(none_item), "%s###none", none_text);
	if(none_text && (search[0] == 0) && UIDropdownItem(ui, none_item, NameIsNone(*slot)))
	{
		picked = NAME_NONE;
	}

	// The ones that are called like that.
	u32 count = 0;
	b32 b_same_name = false;
	u32 last_type = AssetType_None;
	for(u32 idx = 0;
		context->asset_registry && (idx < context->asset_registry->count);
		++idx)
	{
		asset_t *asset = &context->asset_registry->assets[idx];
		asset_type_desc_t *type = AssetTypeDesc(asset->type);
		char name[PLATFORM_MAX_PATH];
		EditorAssetShownName(asset->name, name, sizeof(name));
		if(!type || (asset->type == AssetType_None) || ((asset_type != AssetType_None) && (asset->type != asset_type)) || !EditorBrowserMatches(name, search))
		{
			continue;
		}
		b_same_name = b_same_name || cstr_compare(name, search);
		if((asset_type == AssetType_None) && (asset->type != last_type))
		{
			last_type = asset->type;
			UILabel(ui, type->name).box->text_color = ui->theme.text_weak;
		}
		// "name###path": shown by its name, keyed by path (two folders can have the same file name).
		char item[PLATFORM_MAX_PATH * 2];
		text_format(item, sizeof(item), "%s%s###%s", (asset_type == AssetType_None) ? "   " : "", name, NameText(asset->path));
		if(UIDropdownItem(ui, item, NameEquals(asset->path, *slot)) || (b_enter && (count == 0)))
		{
			picked = asset->path;
			UIPopupClose(ui);
		}
		++count;
	}
	if(count == 0)
	{
		UILabel(ui, search[0] ? (char*)"Nothing found" : (char*)"No assets of this type").box->text_color = ui->theme.text_weak;
	}

	// What was typed is nobody's name: it can be a new one's.
	b32 b_can_make = context->shared_data && context->asset_registry && EditorBrowserCanMakeAsset(asset_type);
	if(b_can_make && (search[0] == 0))
	{
		UILabel(ui, "+ New: write its name above").box->text_color = ui->theme.text_weak;
	}
	else if(b_can_make && !b_same_name)
	{
		char item[128];
		text_format(item, sizeof(item), "+ New: %s###new_asset", search);
		if(UIDropdownItem(ui, item, false))
		{
			name_t made = EditorMakeAsset(context, asset_type, search); // the assets of the registry are others from here on
			picked = NameIsNone(made) ? picked : made;
		}
	}
	UIDropdownEnd(ui);

	if(NameEquals(picked, *slot))
	{
		return false;
	}
	*slot = picked;
	return true;
}

/** An asset property, that can only be of this class. */
internal_f b32
EditorDrawAssetDropdown(ui_state_t *ui, char *member_name, u32 asset_type, editor_property_context_t *context, name_t *slot)
{
	return EditorDrawAssetPicker(ui, member_name, asset_type, 0, context, slot);
}

/* The soft assets of the engine's Data Assets, and of its boxes, that can only be of one class: the asset does not say it, whoever loads it does. */
struct editor_soft_asset_class_t
{
	u32 meta_type; // the struct
	char *member;
	u32 asset_type;
};

static const editor_soft_asset_class_t k_editor_soft_asset_classes[] =
{
	{ MetaType_action_set_asset_t, "actions", AssetType_InputAction },
	{ MetaType_game_mode_asset_t, "blueprint", AssetType_Blueprint },
	{ MetaType_cook_executable_t, "icon", AssetType_Texture },
	{ MetaType_function_GameModeChange_t, "mode", AssetType_GameMode },
	{ MetaType_camera_effect_t, "blueprint", AssetType_Blueprint },
	{ MetaType_function_WidgetCreate_t, "asset", AssetType_Widget },
};

global_f u32
EditorSoftAssetClass(u32 meta_type, char *member)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_editor_soft_asset_classes);
		++idx)
	{
		editor_soft_asset_class_t *row = (editor_soft_asset_class_t*)&k_editor_soft_asset_classes[idx];
		if((row->meta_type == meta_type) && cstr_compare(row->member, member))
		{
			return row->asset_type;
		}
	}
	return AssetType_None;
}

/* The members that only mean something with a value of another one of their struct: with any other they are not shown. */
struct editor_member_condition_t
{
	u32 meta_type; // the struct
	char *member;
	char *enum_member; // the other one
	u32 value;
};

static const editor_member_condition_t k_editor_member_conditions[] =
{
	{ MetaType_input_binding_t,      "key",     "device", InputDevice_Keyboard },
	{ MetaType_input_binding_t,      "mouse",   "device", InputDevice_Mouse    },
	{ MetaType_input_action_asset_t, "trigger", "type",   ActionType_Button    },
};

/** The value of an enum, whatever its size. */
internal_f u32
EditorReadEnum(type_definition *type, void *value)
{
	u32 result = 0;
	bytes_copy(&result, value, type->size); // its low bytes
	return result;
}

global_f b32
EditorMemberIsShown(type_definition *type, u32 meta_type, member_definition *member, void *data)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_editor_member_conditions);
		++idx)
	{
		editor_member_condition_t *condition = (editor_member_condition_t*)&k_editor_member_conditions[idx];
		if((condition->meta_type != meta_type) || !cstr_compare(condition->member, member->name))
		{
			continue;
		}
		for(u32 other_idx = 0;
			other_idx < type->member_count;
			++other_idx)
		{
			member_definition *other = SerializerMember(type, other_idx);
			if(cstr_compare(other->name, condition->enum_member))
			{
				return EditorReadEnum(ReflectionFindType(other->meta_type), (u8*)data + other->offset) == condition->value;
			}
		}
	}
	return true;
}

/** A soft asset (asset_types.h): it does not know its class (whoever loads it does), so it can be any asset of the project, or only one of the
 * context's soft_asset_type. */
internal_f b32
EditorDrawSoftAssetDropdown(ui_state_t *ui, char *member_name, editor_property_context_t *context, soft_asset_t *slot)
{
	return EditorDrawAssetPicker(ui, member_name, context->soft_asset_type, (char*)"(none)", context, &slot->path);
}

/** The array that has the names this property can be: a struct with an array called like it in plural, of structs with a `name` (the `speaker`
 * of a line, one of the `speakers` of its dialog). 0 if there is none: it is typed. */
internal_f member_definition*
EditorFindNames(editor_property_context_t *context, char *property_name)
{
	type_definition *type = context->names_data ? ReflectionFindType(context->names_type) : 0;
	char plural[64];
	text_format(plural, sizeof(plural), "%ss", property_name);
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		type_definition *element = (member->flags & MemberFlag_IsArray) ? ReflectionFindType(member->meta_type) : 0;
		if(element && (element->flags & TypeFlag_IsStruct) && (element->member_count > 0) && cstr_compare(member->name, plural) &&
		   (SerializerMember(element, 0)->meta_type == MetaType_name_t) && cstr_compare(SerializerMember(element, 0)->name, "name"))
		{
			return member;
		}
	}
	return 0;
}

/** The rules of a GameMode asset, one of the modes the game declares. True if another one was picked. */
internal_f b32
EditorDrawGameModeRulesDropdown(ui_state_t *ui, char *label, editor_property_context_t *context, name_t *slot)
{
	char *shown = NameIsNone(*slot) ? (char*)"(none)" : NameText(*slot);
	if(!UIDropdownBegin(ui, label, shown, cstr_size(shown)))
	{
		return false;
	}
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(context->shared_data, GameModeManager);
	name_t picked = *slot;
	for(u32 idx = 0;
		idx < GameModeManagerModeCount(game_mode_manager);
		++idx)
	{
		char *name = GameModeManagerModeName(game_mode_manager, GameModeManagerModeAt(game_mode_manager, idx));
		if(UIDropdownItem(ui, name, !NameIsNone(*slot) && cstr_compare(NameText(*slot), name)))
		{
			picked = NameFromText(context->string_table, name);
		}
	}
	UIDropdownEnd(ui);
	b32 b_changed = !NameEquals(picked, *slot);
	*slot = picked;
	return b_changed;
}

/** A name that is one of the elements of names, as a dropdown. True if another one was picked, or (none). */
internal_f b32
EditorDrawNameDropdown(ui_state_t *ui, char *label, member_definition *names, void *data, name_t *slot)
{
	char *shown = NameIsNone(*slot) ? (char*)"(none)" : NameText(*slot);
	if(!UIDropdownBegin(ui, label, shown, cstr_size(shown)))
	{
		return false;
	}
	name_t picked = *slot;
	if(UIDropdownItem(ui, "(none)###none", NameIsNone(*slot)))
	{
		picked = NAME_NONE;
	}
	type_definition *element = ReflectionFindType(names->meta_type);
	u32 count = SerializerArrayUsed(names, data);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		name_t name = *(name_t*)((u8*)data + names->offset + (u64)idx * element->size + SerializerMember(element, 0)->offset);
		char item[UI_EDIT_MAX + 32];
		text_format(item, sizeof(item), "%s###name_%u", NameText(name), idx);
		if(!NameIsNone(name) && UIDropdownItem(ui, item, NameEquals(name, *slot)))
		{
			picked = name;
		}
	}
	if(count == 0)
	{
		char text[128];
		text_format(text, sizeof(text), "Add one to %s first", names->name);
		UILabel(ui, text).box->text_color = ui->theme.text_weak;
	}
	UIDropdownEnd(ui);
	b32 b_changed = !NameEquals(picked, *slot);
	*slot = picked;
	return b_changed;
}

/** "AddonEffect_Water" -> "Water": what its type already says is not repeated. */
internal_f char*
EditorEnumShownName(char *name)
{
	for(char *at = name;
		*at;
		++at)
	{
		if(*at == '_')
		{
			return at + 1;
		}
	}
	return name;
}

global_f char*
EditorEnumValueName(type_definition *type, void *value)
{
	u32 current = EditorReadEnum(type, value);
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx); // in an enum, its offset is the value
		if((u32)member->offset == current)
		{
			return EditorEnumShownName(member->name);
		}
	}
	return (char*)"?";
}

/** A reflected enum, of any size, as a dropdown of its names. Returns true if another one was picked. */
internal_f b32
EditorDrawEnumDropdown(ui_state_t *ui, char *member_name, type_definition *type, void *value)
{
	u32 current = EditorReadEnum(type, value);
	char *shown = EditorEnumValueName(type, value);
	if(!UIDropdownBegin(ui, member_name, shown, cstr_size(shown)))
	{
		return false;
	}
	b32 b_changed = false;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		char *name = EditorEnumShownName(member->name);
		if(cstr_compare(name, "Num"))
		{
			continue; // how many there are, not one of them
		}
		b32 b_current = ((u32)member->offset == current);
		if(UIDropdownItem(ui, name, b_current) && !b_current)
		{
			u32 picked = (u32)member->offset;
			bytes_copy(value, &picked, type->size);
			b_changed = true;
		}
	}
	UIDropdownEnd(ui);
	return b_changed;
}

/* The integers the Inspector edits, with the values their type holds. */
struct editor_integer_type_desc_t
{
	u32 meta_type;
	u32 size;
	b32 b_signed;
	s64 min;
	s64 max;
};

static const editor_integer_type_desc_t k_editor_integer_types[] =
{
	{ MetaType_u8,  1, false, 0,          255        },
	{ MetaType_u16, 2, false, 0,          65535      },
	{ MetaType_u32, 4, false, 0,          4294967295 },
	{ MetaType_s8,  1, true,  -128,       127        },
	{ MetaType_s16, 2, true,  -32768,     32767      },
	{ MetaType_s32, 4, true,  -2147483647 - 1, 2147483647 },
};

internal_f editor_integer_type_desc_t*
EditorFindIntegerType(u32 meta_type)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_editor_integer_types);
		++idx)
	{
		if(k_editor_integer_types[idx].meta_type == meta_type)
		{
			return (editor_integer_type_desc_t*)&k_editor_integer_types[idx];
		}
	}
	return 0;
}

internal_f s64
EditorReadInteger(editor_integer_type_desc_t *type, void *value)
{
	if(type->size == 1)
	{
		return type->b_signed ? (s64)*(s8*)value : (s64)*(u8*)value;
	}
	if(type->size == 2)
	{
		return type->b_signed ? (s64)*(s16*)value : (s64)*(u16*)value;
	}
	return type->b_signed ? (s64)*(s32*)value : (s64)*(u32*)value;
}

/* integer is inside the type: the low bytes are the value, signed or not. */
internal_f void
EditorWriteInteger(editor_integer_type_desc_t *type, void *value, s64 integer)
{
	if(type->size == 1)
	{
		*(u8*)value = (u8)integer;
	}
	else if(type->size == 2)
	{
		*(u16*)value = (u16)integer;
	}
	else
	{
		*(u32*)value = (u32)integer;
	}
}

/** An integer member, dragged or typed like an f32 (UIDragNumber, which keeps the value it had when pressed): whole and inside
 * its type when it is written. Returns true if it changed. */
internal_f b32
EditorDragInteger(ui_state_t *ui, char *name, editor_integer_type_desc_t *type, void *value)
{
	s64 before = EditorReadInteger(type, value);
	f32 shown = (f32)before;
	UIDragNumber(ui, name, &shown, EDITOR_UI_INTEGER_PER_PIXEL, 1.0f);
	f64 wanted = (f64)F32Floor(shown + 0.5f);
	if(wanted < (f64)type->min)
	{
		wanted = (f64)type->min;
	}
	if(wanted > (f64)type->max)
	{
		wanted = (f64)type->max;
	}
	s64 after = (s64)wanted;
	if(after == before)
	{
		return false;
	}
	EditorWriteInteger(type, value, after);
	return true;
}

/** If a text with this name is a gameplay tag: picked from the project's list. */
internal_f b32
EditorPropertyIsTag(char *property_name)
{
	return cstr_compare(property_name, "tag") || cstr_compare(property_name, "tags");
}

/** A gameplay tag, one of the project's (gameplay_tags.h): with a search, and what is typed there can be a new one. One that is not in the list
 * is said in red. True if it changed. */
internal_f b32
EditorDrawTagDropdown(ui_state_t *ui, char *label, editor_property_context_t *context, name_t *slot)
{
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(context->shared_data, GameplayTags);
	char shown[GAMEPLAY_TAG_LENGTH_MAX + 32];
	b32 b_missing = !NameIsNone(*slot) && !GameplayTagsFind(gameplay_tags, *slot);
	text_format(shown, sizeof(shown), "%s%s", NameIsNone(*slot) ? (char*)"(none)" : NameText(*slot), b_missing ? (char*)" (not a tag)" : (char*)"");
	if(b_missing)
	{
		ui_color_t before = ui->theme.text;
		ui->theme.text = EDITOR_TOOL_RED;
		b32 b_open = UIDropdownBegin(ui, label, shown, cstr_size(shown), EDITOR_ASSET_FIELD_WIDTH, EDITOR_ASSET_LIST_WIDTH);
		ui->theme.text = before;
		if(!b_open)
		{
			return false;
		}
	}
	else if(!UIDropdownBegin(ui, label, shown, cstr_size(shown), EDITOR_ASSET_FIELD_WIDTH, EDITOR_ASSET_LIST_WIDTH))
	{
		return false;
	}
	char *search = UIDropdownSearch(ui);
	b32 b_enter = ui->input.b_enter_pressed && (search[0] != 0);
	name_t picked = *slot;
	if((search[0] == 0) && UIDropdownItem(ui, "(none)###none", NameIsNone(*slot)))
	{
		picked = NAME_NONE;
	}

	// The ones that are called like that.
	u32 count = 0;
	b32 b_same_name = false;
	for(u32 idx = 0;
		idx < gameplay_tags->count;
		++idx)
	{
		name_t name = gameplay_tags->list.tags[idx].name;
		if(!EditorBrowserMatches(NameText(name), search))
		{
			continue;
		}
		b_same_name = b_same_name || cstr_compare(NameText(name), search);
		char item[GAMEPLAY_TAG_LENGTH_MAX * 2 + 16];
		text_format(item, sizeof(item), "%s###pick_%s", NameText(name), NameText(name));
		if(UIDropdownItem(ui, item, NameEquals(name, *slot)) || (b_enter && (count == 0)))
		{
			picked = name;
			UIPopupClose(ui);
		}
		++count;
	}

	// What was typed is not there: it can be a new one.
	if(search[0] == 0)
	{
		UILabel(ui, "+ New: write its name above").box->text_color = ui->theme.text_weak;
	}
	else if(!GameplayTagIsValid(search))
	{
		UILabel(ui, "Letters, numbers and _, with a dot between levels").box->text_color = ui->theme.text_weak;
	}
	else if(!b_same_name)
	{
		char item[GAMEPLAY_TAG_LENGTH_MAX * 2 + 32];
		text_format(item, sizeof(item), "+ New: %s###new_tag", search);
		if(UIDropdownItem(ui, item, false))
		{
			char reason[GAMEPLAY_TAGS_REASON_MAX];
			name_t made = GameplayTagsAdd(gameplay_tags, search, reason);
			if(NameIsNone(made))
			{
				LOG(LogEditor, Error, "Gameplay tags: %s", reason);
			}
			else
			{
				GameplayTagsSave(gameplay_tags); // it says why not
				picked = made;
			}
		}
	}
	UIDropdownEnd(ui);
	if(NameEquals(picked, *slot))
	{
		return false;
	}
	*slot = picked;
	return true;
}

/** Edits the reflected properties of a struct in place: f32 with UIDragNumber (drag or type), integers the same way (kept
 * whole and inside their type), name_t with
 * UITextField (typed; the accepted text goes through the string table, empty is refused: every string property
 * today is a file) and, if the property is an asset, a "<" button that assigns the selected asset; nested structs
 * recursively; a soft asset as a dropdown of every asset. Returns true if something changed this frame. */
global_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data, editor_property_context_t *context);

/** One value of a reflected type, editable in place: a member, or an element of an array. label: what it is called on screen (and its key);
 * property_name: the member it is (an element: its array's), for the asset properties of a component. True if it changed. */
global_f b32
EditorDrawEditableValue(ui_state_t *ui, char *label, char *property_name, u32 meta_type, void *value,
                        editor_property_context_t *context)
{
	string_table_t *string_table = context->string_table;
	b32 b_changed = false;

	// A name (name.h) is edited as its text.
	b32 b_name = (meta_type == MetaType_name_t);
	if(b_name)
	{
		if(string_table)
		{
			name_t *slot = (name_t*)value;
			u32 asset_type = ComponentAssetPropertyType(context->component_type, property_name);
			if(asset_type != AssetType_None)
			{
				// An asset: picked from a list of the assets of its type (never typed: no path that does not
				// exist gets in), or the "<" button with the one selected in the browser.
				UIRowBegin(ui, "");
				if(EditorDrawAssetDropdown(ui, label, asset_type, context, slot))
				{
					b_changed = true;
				}
				if(EditorDrawUseAssetButton(ui, label, asset_type, context, slot))
				{
					b_changed = true;
				}
				EditorDrawOpenAssetButton(ui, label, context, *slot);
				UIRowEnd(ui);
				return b_changed;
			}

			// A gameplay tag: one of the project's.
			if(EditorPropertyIsTag(property_name) && context->shared_data && SUBSYSTEM(context->shared_data, GameplayTags))
			{
				return EditorDrawTagDropdown(ui, label, context, slot);
			}

			// The rules of a game mode: one of the game's.
			if((context->names_type == MetaType_game_mode_asset_t) && cstr_compare(property_name, "mode") && context->shared_data)
			{
				return EditorDrawGameModeRulesDropdown(ui, label, context, slot);
			}

			// One of the names its asset has.
			member_definition *names = EditorFindNames(context, property_name);
			if(names)
			{
				return EditorDrawNameDropdown(ui, label, names, context->names_data, slot);
			}

			char *text = NameText(*slot);
			ui_signal_t signal = (context->text_width > 0.0f) ? UITextArea(ui, label, text, cstr_size(text), context->text_width) :
			                                                    UITextField(ui, label, text, cstr_size(text));
			if(signal.b_committed)
			{
				u32 typed_length = 0;
				char *typed = UIEditText(ui, &typed_length);
				if(typed_length > 0)
				{
					char typed_cstr[UI_EDIT_MAX + 1];
					bytes_copy(typed_cstr, typed, typed_length);
					typed_cstr[typed_length] = 0;
					name_t interned = NameFromText(string_table, typed_cstr);
					if(!NameEquals(interned, *slot))
					{
						*slot = interned;
						b_changed = true;
					}
				}
			}
		}
		return b_changed;
	}

	if(meta_type == MetaType_bool)
	{
		b32 b_value = *(bool*)value;
		if(UICheckbox(ui, label, &b_value).b_clicked)
		{
			*(bool*)value = (b_value != 0);
			b_changed = true;
		}
	}
	else if(meta_type == MetaType_f32)
	{
		f32 before = *(f32*)value;
		UIDragNumber(ui, label, (f32*)value, EDITOR_UI_VALUE_PER_PIXEL, EDITOR_SNAP);
		if(before != *(f32*)value)
		{
			b_changed = true;
		}
	}
	else if(EditorFindIntegerType(meta_type))
	{
		if(EditorDragInteger(ui, label, EditorFindIntegerType(meta_type), value))
		{
			b_changed = true;
		}
	}
	else
	{
		type_definition *member_type = ReflectionFindType(meta_type);
		if(meta_type == MetaType_soft_asset_t)
		{
			UIRowBegin(ui, "");
			if(EditorDrawSoftAssetDropdown(ui, label, context, (soft_asset_t*)value))
			{
				b_changed = true;
			}
			EditorDrawOpenAssetButton(ui, label, context, ((soft_asset_t*)value)->path);
			UIRowEnd(ui);
		}
		else if(meta_type == MetaType_actor_handle_t)
		{
			// Good only while the game runs: there is nothing to write.
			char shown[64];
			EditorDrawReadOnlyRow(ui, EditorToolShownName(property_name, shown, sizeof(shown)), (char*)"(an actor)");
		}
		else if(member_type && (member_type->flags & TypeFlag_IsStruct))
		{
			UIColumnBegin(ui, label);
			if(meta_type == MetaType_light_color_t)
			{
				// Seen, not only its numbers; a click opens the picker.
				static_assert(sizeof(light_color_t) == 3 * sizeof(f32), "r, g, b: what UIColorButton takes");
				UIRowBegin(ui, "");
				UIFieldLabel(ui, label);
				if(UIColorButton(ui, "###color_picker", (f32*)value))
				{
					b_changed = true;
				}
				UIRowEnd(ui);
			}
			else
			{
				EditorDrawText(ui, label, UIDisplayLength(label));
			}
			if(EditorDrawEditableProperties(ui, meta_type, value, context))
			{
				b_changed = true;
			}
			UIColumnEnd(ui);
		}
		else if(member_type && (member_type->flags & TypeFlag_IsEnum))
		{
			if(EditorDrawEnumDropdown(ui, label, member_type, value))
			{
				b_changed = true;
			}
		}
	}
	return b_changed;
}

/** A fixed array as a list: "cards (3/8)", each used element with its fields and Up, Down, Delete, and the empty one after them to fill in
 * (it counts once something is set in it: zero is empty). Delete moves the ones after it up and leaves the last one empty. True if it
 * changed. */
internal_f b32
EditorDrawEditableArray(ui_state_t *ui, member_definition *member, void *struct_data, editor_property_context_t *context)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!element_type)
	{
		return false;
	}
	editor_property_context_t row_context = *context;
	row_context.text_width = 0.0f; // its buttons go after it
	context = &row_context;
	u8 *elements = (u8*)struct_data + member->offset;
	u32 used = SerializerArrayUsed(member, struct_data);

	// Its name and how full it is.
	b32 b_changed = false;
	UIColumnBegin(ui, member->name);
	char title[128];
	char shown_name[64];
	text_format(title, sizeof(title), (char*)"%s (%u/%u)", EditorToolShownName((char*)member->name, shown_name, sizeof(shown_name)), used, member->array_count);
	UILabel(ui, title);

	// The used ones, and one empty after them while there is room.
	u32 shown = (used < member->array_count) ? (used + 1) : used;
	u32 move_up = member->array_count;
	u32 move_down = member->array_count;
	u32 remove = member->array_count;
	for(u32 idx = 0;
		idx < shown;
		++idx)
	{
		u8 *element = elements + (u64)idx * element_type->size;
		char key[128];
		text_format(key, sizeof(key), (char*)"###%s_element_%u", member->name, idx);
		char label[128];
		text_format(label, sizeof(label), (idx < used) ? (char*)"%u###%s_%u" : (char*)"%u (new)###%s_%u", idx + 1, member->name, idx);
		UIRowBegin(ui, key);
		if(EditorDrawEditableValue(ui, label, member->name, member->meta_type, element, context))
		{
			b_changed = true;
		}

		// What can be done with a used one.
		if(idx < used)
		{
			char button[128];
			text_format(button, sizeof(button), (char*)"Up###%s_up_%u", member->name, idx);
			if((idx > 0) && UIButton(ui, button).b_clicked)
			{
				move_up = idx;
			}
			text_format(button, sizeof(button), (char*)"Down###%s_down_%u", member->name, idx);
			if((idx + 1 < used) && UIButton(ui, button).b_clicked)
			{
				move_down = idx;
			}
			text_format(button, sizeof(button), (char*)"Delete###%s_delete_%u", member->name, idx);
			if(UIButton(ui, button).b_clicked)
			{
				remove = idx;
			}
		}
		UIRowEnd(ui);
	}
	UIColumnEnd(ui);

	// What was clicked, after drawing: a swap with the one before or after, or the ones after it up one and the last one empty.
	u32 swap_a = (move_up < used) ? (move_up - 1) : move_down;
	if(swap_a < used)
	{
		SerializerArraySwap(member, struct_data, swap_a, swap_a + 1);
		b_changed = true;
	}
	if(remove < used)
	{
		SerializerArrayRemove(member, struct_data, remove);
		b_changed = true;
	}
	return b_changed;
}

/** Under a member that is not as in the actor's type: a button with what the type says, that puts it back. True if it did. */
internal_f b32
EditorDrawBackToType(ui_state_t *ui, member_definition *member, void *data, void *type_data)
{
	if(SerializerMemberEqual(member, data, type_data))
	{
		return false;
	}

	// What the type says, as it is in a file: "height 2". What does not go in one short line is not said.
	u8 memory[1024];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	serializer_writer_t writer = SerializerWriterBegin(&arena, sizeof(memory) - 64);
	b32 b_array = (member->flags & MemberFlag_IsArray) != 0;
	char shown[96] = "its type";
	if(!b_array)
	{
		SerializerWriteMember(&writer, member, type_data);
		buffer_t line = SerializerWriterResult(&writer);
		u32 skipped = cstr_size(member->name) + 1;
		if(!writer.b_error && (line.size > skipped + 1) && (line.size - skipped < sizeof(shown)))
		{
			u32 length = (u32)line.size - skipped - 1; // without its end of line
			bytes_copy(shown, line.data + skipped, length);
			shown[length] = 0;
			if((shown[0] == '"') && (length >= 2))
			{
				// A text without its quotes; an asset, as the editor calls it.
				shown[length - 1] = 0;
				char path[96];
				text_format(path, sizeof(path), "%s", shown + 1);
				EditorAssetShownName(path, shown, sizeof(shown));
				if(!shown[0])
				{
					text_format(shown, sizeof(shown), "none");
				}
			}
		}
	}

	char label[192];
	text_format(label, sizeof(label), "Back to %s###back_%s", shown, member->name);
	UIRowBegin(ui, "");
	ui_signal_t back = UIButton(ui, label);
	back.box->text_color = ui->theme.accent;
	UIRowEnd(ui);
	if(back.b_clicked)
	{
		SerializerCopyMember(member, data, type_data);
	}
	return back.b_clicked;
}

global_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data,
                             editor_property_context_t *context)
{
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return false;
	}

	b32 b_changed = false;
	void *type_data = context->type_data;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		void *value = (u8*)data + member->offset;
		if(!EditorMemberIsShown(type, meta_type, member, data) || (context->b_skip_source && AssetFileMemberIsSource(member)))
		{
			continue;
		}

		// A struct inside says itself what it has different from the type; the rest, here, under its value.
		b32 b_block = ActorDescMemberIsBlock(member);
		context->type_data = (type_data && b_block) ? ((u8*)type_data + member->offset) : 0;

		// An array, as a list (unless whoever draws edits them elsewhere: the Data Asset Inspector, on its left). Pointers are not edited.
		if(member->flags & MemberFlag_IsArray)
		{
			if(!context->b_skip_arrays && EditorDrawEditableArray(ui, member, data, context))
			{
				b_changed = true;
			}
			if(type_data && !context->b_skip_arrays && EditorDrawBackToType(ui, member, data, type_data))
			{
				b_changed = true;
			}
			continue;
		}
		if(member->flags & MemberFlag_IsPointer)
		{
			continue;
		}
		// Called as people read it; its key is still its name in the code.
		char shown[64];
		char label[160];
		text_format(label, sizeof(label), "%s###%s", EditorToolShownName((char*)member->name, shown, sizeof(shown)), member->name);
		if(EditorDrawEditableValue(ui, label, member->name, member->meta_type, value, context))
		{
			b_changed = true;
		}
		if(type_data && !b_block && EditorDrawBackToType(ui, member, data, type_data))
		{
			b_changed = true;
		}
	}
	context->type_data = type_data;
	return b_changed;
}

enum enum_editor_vector_kind
{
	EditorVector_Position,
	EditorVector_Rotation, // radians in the actor, degrees in the inspector
	EditorVector_Scale,    // never below EDITOR_SCALE_MIN
};

/** One vec3 of the transform: x, y and z in a row (keys "<name>" / "x"...). Returns true if it changed. */
internal_f b32
EditorDrawTransformVector(ui_state_t *ui, char *name, vec3_t *vector, u32 kind)
{
	b32 b_changed = false;
	UIRowBegin(ui, name);
	UIPushLabelWidth(ui, EDITOR_UI_VECTOR_LABEL_WIDTH);
	UIFieldLabel(ui, name);
	UIPopLabelWidth(ui);
	UIPushLabelWidth(ui, 0.0f);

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
			UIDragNumber(ui, axis_names[idx], &degrees, EDITOR_DEGREES_PER_PIXEL, EDITOR_ROTATION_SNAP, EDITOR_UI_VECTOR_WIDTH);
			if(degrees != before)
			{
				*values[idx] = degrees / EDITOR_DEGREES_PER_RADIAN;
				b_changed = true;
			}
		}
		else
		{
			f32 before = *values[idx];
			UIDragNumber(ui, axis_names[idx], values[idx], EDITOR_UI_VALUE_PER_PIXEL, EDITOR_SNAP, EDITOR_UI_VECTOR_WIDTH);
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

	UIPopLabelWidth(ui);
	UIRowEnd(ui);
	return b_changed;
}

/** The transform: position (world units), rotation (degrees), scale (with a minimum). Returns true if it changed. */
internal_f b32
EditorDrawTransform(ui_state_t *ui, transform_t *transform)
{
	b32 b_changed = false;
	b_changed |= EditorDrawTransformVector(ui, "position", &transform->position, EditorVector_Position);
	b_changed |= EditorDrawTransformVector(ui, "rotation", &transform->rotation, EditorVector_Rotation);
	b_changed |= EditorDrawTransformVector(ui, "scale", &transform->scale, EditorVector_Scale);
	return b_changed;
}

/** What the Actors panel calls an actor: its name, or "Actor <id>" without one. */
internal_f void
EditorActorShownName(actor_t *actor, char *dest, u32 capacity)
{
	if(NameIsNone(actor->name))
	{
		text_format(dest, capacity, "Actor %u", actor->id);
		return;
	}
	text_format(dest, capacity, "%s", NameText(actor->name));
}

/** What it is made of: "Mesh, Light". */
internal_f void
EditorActorComponentsText(actor_t *actor, char *dest, u32 capacity)
{
	u32 length = 0;
	dest[0] = 0;
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		component_type_desc_t *type = ComponentFindType(actor->components[idx].type);
		if(type && (type->meta_type != MetaType_none))
		{
			length += text_format(dest + length, capacity - length, "%s%s", (length == 0) ? (char*)"" : (char*)", ", type->name);
		}
	}
}

/** The Actors panel: every live actor in creation order (click = select), or the ones with every word of the search in their name or their
 * components, Duplicate and Delete for the selected one.
 * Only decides: what was clicked goes into the frame. As tall as they need, down to bottom at most. Returns the panel box. */
internal_f ui_box_t*
EditorBuildActorList(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 bottom)
{
	bottom = (bottom > EDITOR_UI_MARGIN + 1.0f) ? bottom : (EDITOR_UI_MARGIN + 1.0f);
	ui_rect_t rect = { EDITOR_UI_MARGIN, EDITOR_UI_MARGIN, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, bottom };
	ui_box_t *contents = UIPanelBegin(ui, "Actors", rect);

	UIRowBegin(ui, "");
	frame->b_new_clicked = UIButton(ui, "New").b_clicked;
	ui_signal_t duplicate = UIButton(ui, "Duplicate");
	ui_signal_t destroy = UIButton(ui, "Delete");
	if(!EditorSelectedActor(editor))
	{
		// Nothing to act on: shown dimmed, clicks do nothing.
		duplicate.box->text_color = ui->theme.text_weak;
		destroy.box->text_color = ui->theme.text_weak;
	}
	frame->b_duplicate_clicked = duplicate.b_clicked && (EditorSelectedActor(editor) != 0);
	frame->b_delete_clicked = destroy.b_clicked && (EditorSelectedActor(editor) != 0);
	UIRowEnd(ui);
	UIRowBegin(ui, "");
	frame->b_new_player_start_clicked = UIButton(ui, "Player start").b_clicked;
	UISpacer(ui, 4.0f);
	frame->b_new_camera_clicked = UIButton(ui, "Camera").b_clicked;
	UIRowEnd(ui);
	UISearchField(ui, "Find an actor###actor_search", editor->actor_search, sizeof(editor->actor_search), EDITOR_UI_LIST_WIDTH - 40.0f);
	UISeparator(ui);

	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 shown_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		char name[128];
		char components[128];
		EditorActorShownName(actor, name, sizeof(name));
		EditorActorComponentsText(actor, components, sizeof(components));
		char searched[258];
		text_format(searched, sizeof(searched), "%s %s", name, components);
		if(!EditorBrowserMatches(searched, editor->actor_search))
		{
			continue;
		}
		++shown_count;
		char key[32];
		text_format(key, sizeof(key), "###list_actor_%u", actor->id);
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *row = UIBuildBox(ui, flags, key);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);

		b32 b_selected = (actor == EditorSelectedActor(editor));
		row->background_color = b_selected ? ui->theme.title_background : ui->theme.panel_background;
		if(UISignalFromBox(ui, row).b_clicked)
		{
			frame->list_clicked = actor;
		}

		// Its name, and in grey what it is made of.
		row->child_layout_axis = UIAxis_X;
		row->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
		UIPushParent(ui, row);
		UILabel(ui, name).box->text_color = b_selected ? ui->theme.accent : ui->theme.text;
		ui_box_t *components_box = UILabel(ui, components).box;
		components_box->text_color = ui->theme.text_weak;
		f32 name_width = FontTextWidth(components_box->font, name, cstr_size(name));
		EditorToolSetTextCut(ui, components_box, components, EDITOR_UI_LIST_WIDTH - name_width - 40.0f);
		UIPopParent(ui);
	}
	if(shown_count == 0)
	{
		UILabel(ui, (count == 0) ? (char*)"No actors" : (char*)"Nothing found");
	}

	UIPanelEnd(ui);
	return contents->parent;
}

global_f void
EditorForgetLevel(editor_t *editor)
{
	editor->selected = ACTOR_HANDLE_NONE;
	editor->isolated = ACTOR_HANDLE_NONE;
	editor->select.drag_axis = GizmoAxis_None;
	editor->select.hot_axis = GizmoAxis_None;
	editor->pending_click_frame = 0;
	editor->place_state = EditorPlace_None;
	editor->place_actor = ACTOR_HANDLE_NONE;
	editor->b_changed = false;
	editor->b_lighting_changed = false;
	editor->b_game_mode_changed = false;
	editor->b_mode_busy = false;

	if(editor->b_playing)
	{
		editor->b_level_changed_in_play = true;
	}
	else if(!editor->b_level_restoring)
	{
		editor_command_t *entries = editor->history.entries;
		editor->history = {};
		editor->history.entries = entries;
		if(editor->b_level_keeps_unsaved)
		{
			editor->history.saved = -1; // the saved state is not in the history any more
		}
		if(SUBSYSTEM(editor->shared_data, AddonShapes))
		{
			AddonShapesForgetChanges(SUBSYSTEM(editor->shared_data, AddonShapes)); // what was painted and not saved goes with the level
		}
	}
	editor->b_level_restoring = false;
	editor->b_level_keeps_unsaved = false;
}

#include "editor_browser.cpp"
#include "editor_cook.cpp"

/* The Settings panel (config.h): a tab per category, its file copy edited with its reflection (in its range), what waits for a
 * restart, and Save (the file, and its Live fields at once). */
internal_f void
EditorBuildSettings(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	config_t *config = SUBSYSTEM(frame->shared_data, Config);
	if(!config)
	{
		UILabel(ui, "No configuration");
		return;
	}
	UIRowBegin(ui, "");
	for(u32 category = 0;
		category < EDITOR_SETTINGS_TABS;
		++category)
	{
		char key[48];
		char *name = (category == EDITOR_SETTINGS_COOK) ? (char*)"Cook" : config->categories[category].name;
		text_format(key, sizeof(key), (char*)"%s%s###settings_tab_%u", name, editor->b_settings_dirty[category] ? "*" : "", category);
		ui_signal_t tab = UIButton(ui, key);
		if(category == editor->settings_category)
		{
			tab.box->text_color = ui->theme.accent;
		}
		if(tab.b_clicked)
		{
			editor->settings_category = category;
		}
	}
	UISpacer(ui, 8.0f);
	if(UIButton(ui, "Close###settings_close").b_clicked)
	{
		editor->b_settings_open = false;
	}
	UIRowEnd(ui);
	if(editor->settings_category == EDITOR_SETTINGS_COOK)
	{
		EditorBuildCook(editor, frame, ui);
		return;
	}

	config_category_t *it = &config->categories[editor->settings_category];
	if(!it->running || !it->file)
	{
		UILabel(ui, "The game declares no settings (GameConfig)");
		return;
	}
	// Save and what waits for a restart first: seen without scrolling down the fields.
	b32 b_can_save = editor->b_settings_dirty[editor->settings_category] && (it->path[0] != 0);
	UIRowBegin(ui, "");
	ui_signal_t save = UIButton(ui, "Save###settings_save");
	if(!b_can_save)
	{
		save.box->text_color = ui->theme.text_weak;
	}
	UISpacer(ui, 8.0f);
	if(it->path[0] == 0)
	{
		UILabel(ui, "No file (--config none)");
	}
	else if(editor->b_settings_dirty[editor->settings_category])
	{
		UILabel(ui, "Not saved");
	}
	UIRowEnd(ui);
	for(u32 idx = 0;
		idx < it->field_count;
		++idx)
	{
		if((it->fields[idx].desc->apply == ConfigApply_Restart) && ConfigFieldPending(config, editor->settings_category, idx))
		{
			char text[96];
			text_format(text, sizeof(text), (char*)"%s: at the next start", it->fields[idx].desc->path);
			ui_box_t *row = UIBuildBox(ui, UIBoxFlag_DrawText, "");
			UIBoxSetText(ui, row, text, cstr_size(text));
			row->text_color = ui->theme.text_weak;
		}
	}
	UISeparator(ui);
	char column[32];
	text_format(column, sizeof(column), (char*)"###settings_%u", editor->settings_category);
	UIColumnBegin(ui, column);
	UIPushLabelWidth(ui, EDITOR_UI_LABEL_WIDTH_WIDE);
	editor_property_context_t context = {};
	context.string_table = &config->string_table; // its texts are the config's
	if(EditorDrawEditableProperties(ui, it->meta_type, it->file, &context))
	{
		ConfigClamp(config, editor->settings_category, it->file);
		editor->b_settings_dirty[editor->settings_category] = true;
	}
	UIPopLabelWidth(ui);
	UIColumnEnd(ui);
	if(save.b_clicked && b_can_save)
	{
		if(ConfigSave(config, editor->settings_category, &g_memory.transient))
		{
			ConfigApplyLive(config, editor->settings_category);
			editor->b_settings_dirty[editor->settings_category] = false;
			EditorNotify(editor, LogVerbosity_Log, "Saved %s", it->path);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s could not be written", it->path);
		}
	}
}

struct editor_log_verbosity_desc_t
{
	u32 verbosity;
	char *filter_name;  // in the Show list: this one and the more serious ones
	u32 color;          // 0 = the theme's text
};

static const editor_log_verbosity_desc_t k_editor_log_verbosities[] =
{
	{ LogVerbosity_Error,   "Errors",            UI_COLOR_ERROR   },
	{ LogVerbosity_Warning, "Errors, warnings",  UI_COLOR_WARNING  },
	{ LogVerbosity_Log,     "All but verbose",   0                            },
	{ LogVerbosity_Verbose, "All",               UI_COLOR_WEAK },
};
static_assert((ArrayCount(k_editor_log_verbosities)) == LogVerbosity_Num, "Every verbosity has its colour");

enum enum_editor_log_copy
{
	EditorLogCopy_None,
	EditorLogCopy_Selected,
	EditorLogCopy_All, // the ones that pass the filters, not only the ones on screen
};

/** Clear, copy, the filters and, after scrolling up, the way back to the newest lines. Returns what to copy
 * (enum_editor_log_copy). */
internal_f u32
EditorBuildLogToolbar(editor_t *editor, ui_state_t *ui)
{
	u32 copy = EditorLogCopy_None;
	UIRowBegin(ui, "");
	if(UIButton(ui, "Clear").b_clicked)
	{
		editor->log_first_line = LogLinesWritten();
		editor->b_log_follow = true;
		editor->b_log_selected = false;
	}
	UISpacer(ui, 4.0f);
	ui_signal_t copy_selected = UIButton(ui, "Copy (Ctrl+C)###log_copy");
	if(!editor->b_log_selected)
	{
		copy_selected.box->text_color = ui->theme.text_weak;
	}
	// Ctrl+C while typing somewhere is not for the log.
	b32 b_copy_keys = IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_C) && !UIWantsKeyboard(ui);
	if(editor->b_log_selected && (copy_selected.b_clicked || b_copy_keys))
	{
		copy = EditorLogCopy_Selected;
	}
	UISpacer(ui, 4.0f);
	if(UIButton(ui, "Copy all###log_copy_all").b_clicked)
	{
		copy = EditorLogCopy_All;
	}
	UISpacer(ui, 8.0f);

	b32 b_all = (editor->log_category >= LogCategory_EngineNum);
	char *category = b_all ? (char*)"All" : LogCategoryName(editor->log_category);
	if(UIDropdownBegin(ui, "Category###log_category", category, cstr_size(category)))
	{
		if(UIDropdownItem(ui, "All", b_all))
		{
			editor->log_category = LogCategory_EngineNum;
		}
		for(u32 idx = 0;
			idx < LogCategory_EngineNum;
			++idx)
		{
			if(UIDropdownItem(ui, LogCategoryName(idx), idx == editor->log_category))
			{
				editor->log_category = idx;
			}
		}
		UIDropdownEnd(ui);
	}
	UISpacer(ui, 8.0f);

	char *show = k_editor_log_verbosities[editor->log_verbosity].filter_name;
	if(UIDropdownBegin(ui, "Show###log_show", show, cstr_size(show)))
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_editor_log_verbosities);
			++idx)
		{
			if(UIDropdownItem(ui, k_editor_log_verbosities[idx].filter_name, idx == editor->log_verbosity))
			{
				editor->log_verbosity = idx;
			}
		}
		UIDropdownEnd(ui);
	}

	if(!editor->b_log_follow)
	{
		UISpacer(ui, 8.0f);
		if(UIButton(ui, "Newest").b_clicked)
		{
			editor->b_log_follow = true;
		}
	}
	UIRowEnd(ui);
	return copy;
}

/** The numbers of the lines in the log that pass the filters, oldest first. Returns how many. */
internal_f u32
EditorCollectLogLines(editor_t *editor, u32 *numbers)
{
	u32 end = LogLinesWritten();
	u32 begin = (end > LOG_LINES_MAX) ? (end - LOG_LINES_MAX) : 0;
	if(begin < editor->log_first_line)
	{
		begin = editor->log_first_line;
	}
	u32 count = 0;
	for(u32 number = begin;
		number < end;
		++number)
	{
		log_line_t line;
		if(LogReadLine(number, &line) && (line.verbosity <= editor->log_verbosity) &&
		   ((editor->log_category >= LogCategory_EngineNum) || (line.category == editor->log_category)))
		{
			numbers[count++] = number;
		}
	}
	return count;
}

internal_f b32
EditorLogIsSelected(editor_t *editor, u32 number)
{
	u32 first = editor->log_select_from;
	u32 last = editor->log_select_to;
	if(first > last)
	{
		first = editor->log_select_to;
		last = editor->log_select_from;
	}
	return editor->b_log_selected && (number >= first) && (number <= last);
}

/** The lines as text, one per row, into the frame (EditorRunFrame gives it to the clipboard). */
internal_f void
EditorCopyLog(editor_t *editor, editor_frame_t *frame, u32 *numbers, u32 count, u32 what)
{
	static char text[LOG_LINES_MAX * (LOG_LINE_MAX + LOG_PREFIX_MAX)]; // all of them fit; engine thread only
	u32 length = 0;
	u32 lines = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		log_line_t line;
		if(((what == EditorLogCopy_Selected) && !EditorLogIsSelected(editor, numbers[idx])) ||
		   !LogReadLine(numbers[idx], &line))
		{
			continue;
		}
		if(lines > 0)
		{
			// Each platform's line end (Windows': Notepad and the like need both \r\n).
			for(u32 end = 0;
				end < sizeof(PLATFORM_LINE_END) - 1;
				++end)
			{
				text[length++] = PLATFORM_LINE_END[end];
			}
		}
		length += LogFormatLine(line.category, line.verbosity, line.text, text + length, LOG_LINE_MAX + LOG_PREFIX_MAX - 2);
		++lines;
	}
	if(lines > 0)
	{
		frame->log_copy = text;
		frame->log_copy_length = length;
		frame->log_copy_lines = lines;
	}
}

/** The Log panel, from left to right and with its bottom edge at bottom. The wheel scrolls it: up stops on those lines
 * (new ones do not move them), down to the end follows the newest again. A click selects a line, dragging or Shift+click
 * several. Returns the panel box, 0 if it does not fit. */
internal_f ui_box_t*
EditorBuildLogPanel(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 left, f32 right, f32 bottom)
{
	if(right - left < EDITOR_LOG_MIN_WIDTH)
	{
		return 0;
	}
	ui_rect_t rect = { left, 0.0f, right, 0.0f };
	ui_box_t *contents = UIPanelBegin(ui, "Log", rect);
	ui_box_t *panel = contents->parent;
	f32 height = panel->rect.y1 - panel->rect.y0; // always the same rows: last frame's height is this one's
	if(height <= 0.0f)
	{
		height = (f32)(EDITOR_LOG_ROWS + 3) * UITextBoxHeight(ui); // first frame: no layout yet
	}
	panel->fixed_position[UIAxis_Y] = bottom - height;

	u32 copy = EditorBuildLogToolbar(editor, ui);
	UISeparator(ui);

	static u32 numbers[LOG_LINES_MAX]; // big for the stack; engine thread only
	u32 count = EditorCollectLogLines(editor, numbers);
	if(copy != EditorLogCopy_None)
	{
		EditorCopyLog(editor, frame, numbers, count, copy);
	}

	// end: one past the line at the bottom. The first rows are always full if there are lines enough.
	u32 end = count;
	if(!editor->b_log_follow)
	{
		end = 0;
		while((end < count) && (numbers[end] <= editor->log_last_line))
		{
			++end;
		}
	}
	b32 b_over = UIRectContains(panel->rect, ui->input.mouse_x, ui->input.mouse_y) && (ui->popup_key == 0);
	if(b_over && (ui->input.wheel != 0.0f))
	{
		s32 moved = (s32)end - (s32)(ui->input.wheel * (f32)EDITOR_LOG_LINES_PER_NOTCH);
		end = (moved > 0) ? (u32)moved : 0;
	}
	u32 lowest = (count < EDITOR_LOG_ROWS) ? count : EDITOR_LOG_ROWS;
	if(end < lowest)
	{
		end = lowest;
	}
	if(end >= count)
	{
		end = count;
		editor->b_log_follow = true;
	}
	else
	{
		editor->b_log_follow = false;
		editor->log_last_line = numbers[end - 1];
	}

	u32 first = (end > EDITOR_LOG_ROWS) ? (end - EDITOR_LOG_ROWS) : 0;
	for(u32 row = 0;
		row < EDITOR_LOG_ROWS;
		++row)
	{
		char key[32];
		text_format(key, sizeof(key), "###log_row_%u", row);
		ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawText | UIBoxFlag_Clickable, key);
		box->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);

		char text[LOG_LINE_MAX + 64];
		u32 length = 0;
		log_line_t line;
		b32 b_line = (first + row < end) && LogReadLine(numbers[first + row], &line);
		ui_signal_t signal = UISignalFromBox(ui, box);
		if(signal.b_pressed)
		{
			if(b_line && !(IsKeyPressed(InputKey_Shift) && editor->b_log_selected))
			{
				editor->log_select_from = numbers[first + row];
			}
			editor->b_log_selected = b_line; // on an empty row: nothing selected
		}
		// Pressed on this row, and the mouse may be over another one by now (or past the first / last): up to that one.
		if(signal.b_dragging && editor->b_log_selected && (end > first) && (box->rect.y1 > box->rect.y0))
		{
			f32 rows_down = F32Floor((ui->input.mouse_y - box->rect.y0) / (box->rect.y1 - box->rect.y0));
			s32 over = (s32)(first + row) + (s32)rows_down;
			over = (over < (s32)first) ? (s32)first : over;
			over = (over > (s32)end - 1) ? (s32)end - 1 : over;
			editor->log_select_to = numbers[over];
		}
		if(b_line)
		{
			if(EditorLogIsSelected(editor, numbers[first + row]))
			{
				box->flags |= UIBoxFlag_DrawBackground;
				box->background_color = EDITOR_LOG_SELECTED_COLOR;
			}
			length = text_format(text, sizeof(text), "[%s] %s", LogCategoryName(line.category), line.text);
			u32 color = k_editor_log_verbosities[line.verbosity].color;
			box->text_color = color ? color : ui->theme.text;
		}
		UIBoxSetText(ui, box, text, length);
	}
	UIPanelEnd(ui);
	return panel;
}

/** Builds this frame's editor panel. The UI owns input over its panel, so the world cannot also consume that mouse.
 * Only decides: what was clicked goes into the frame and EditorUpdate applies it. */
/** What the level is played with: a GameMode asset (game_mode.h), or the default. */
internal_f void
EditorBuildGameModeDropdown(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	if(!frame->game_mode)
	{
		return;
	}
	UISeparator(ui);

	// The default: the configuration's asset, or the rules the game says.
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(frame->shared_data, GameModeManager);
	engine_config_t *config = CONFIG(frame->shared_data, Engine);
	char default_name[PLATFORM_MAX_PATH] = "none";
	char *default_rules = GameModeManagerModeName(game_mode_manager, GameModeManagerDefaultMode(game_mode_manager));
	if(config && !NameIsNone(config->game.game_mode))
	{
		EditorAssetShownName(NameText(config->game.game_mode), default_name, sizeof(default_name));
	}
	else if(default_rules)
	{
		text_format(default_name, sizeof(default_name), "%s", default_rules);
	}
	char default_text[96];
	text_format(default_text, sizeof(default_text), "Default (%s)", default_name);

	editor_open_asset_t open_asset = {};
	editor_property_context_t context = {};
	context.string_table = frame->string_table;
	context.asset_registry = frame->asset_registry;
	context.open_asset = &open_asset;
	context.shared_data = frame->shared_data;
	char *label = (char*)"Game mode###level_game_mode";
	name_t before = *frame->game_mode;
	UIRowBegin(ui, "");
	if(EditorDrawAssetPicker(ui, label, AssetType_GameMode, default_text, &context, frame->game_mode) && !editor->b_game_mode_changed)
	{
		editor->game_mode_before = before;
		editor->b_game_mode_changed = true;
	}
	EditorDrawOpenAssetButton(ui, label, &context, *frame->game_mode);
	UIRowEnd(ui);
	if(!NameIsNone(open_asset.path))
	{
		frame->asset_opened = open_asset.path;
		frame->b_open_in_window = open_asset.b_window;
	}
}

/** What went wrong in the blueprints while it played, over the level, with a button that goes to its box: one by one in the order it happened (the first
 * one is often why the others did), until they are closed or the next Play. 0 = there is nothing to say. */
internal_f ui_box_t*
EditorBuildBlueprintError(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 left, f32 right)
{
	u32 more = 0;
	blueprint_error_t *error = editor->shared_data ? BlueprintManagerErrorAfter(SUBSYSTEM(editor->shared_data, BlueprintManager), editor->blueprint_errors_closed, &more) : 0;
	if(!error)
	{
		return 0;
	}
	f32 width = (right - left - 2.0f * EDITOR_UI_MARGIN < EDITOR_BLUEPRINT_ERROR_WIDTH) ? (right - left - 2.0f * EDITOR_UI_MARGIN) : EDITOR_BLUEPRINT_ERROR_WIDTH;
	f32 x = F32Floor((left + right - width) * 0.5f);
	ui_box_t *contents = UIPanelBegin(ui, "A blueprint went wrong###blueprint_error", { x, EDITOR_UI_MARGIN, x + width, EDITOR_UI_MARGIN });

	// Which one, whose and in which box; and what.
	char text[EDITOR_NOTICE_MAX];
	text_format(text, sizeof(text), "%s, box %u%s%s", EditorFileName(NameText(error->blueprint)), error->node, (char*)(error->who[0] ? ", of " : ""), error->who);
	UILabel(ui, text);
	EditorToolBuildText(ui, UI_STACK_TOP(ui, font), error->text, width - 2.0f * EDITOR_UI_MARGIN, EDITOR_TOOL_RED);
	UIRowBegin(ui, "");
	if(UIButton(ui, "Open it###blueprint_error_open").b_clicked)
	{
		frame->asset_opened = error->blueprint;
		frame->asset_opened_by = error->actor;
		frame->asset_opened_node = error->node;
		editor->blueprint_errors_closed = error->first;
	}
	char close[EDITOR_NOTICE_MAX];
	text_format(close, sizeof(close), (char*)(more ? "Next (%u more)###blueprint_error_close" : "Close###blueprint_error_close"), more);
	if(UIButton(ui, close).b_clicked)
	{
		editor->blueprint_errors_closed = error->first;
	}
	UIRowEnd(ui);
	UIPanelEnd(ui);
	return contents->parent;
}

/** With nothing selected the Inspector shows the level: its file, New level, and a name to save it as another one. */
internal_f void
EditorBuildLevelInspector(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	char *path = frame->level ? frame->level->path : 0;
	EditorDrawReadOnlyRow(ui, "Level", path ? EditorFileName(path) : (char*)"new, without a file");

	ui_signal_t name = UITextField(ui, "Name###level_name", editor->level_name, cstr_size(editor->level_name));
	if(name.b_committed)
	{
		u32 length = 0;
		char *typed = UIEditText(ui, &length);
		length = (length < EDITOR_LEVEL_NAME_MAX) ? length : (EDITOR_LEVEL_NAME_MAX - 1);
		bytes_copy(editor->level_name, typed, length);
		editor->level_name[length] = 0;
	}

	UIRowBegin(ui, "");
	b32 b_has_name = (editor->level_name[0] != 0);
	ui_signal_t save_as = UIButton(ui, "Save as###level_save_as");
	if(!b_has_name)
	{
		save_as.box->text_color = ui->theme.text_weak;
	}
	frame->b_save_level_as_clicked = save_as.b_clicked && b_has_name;
	UISpacer(ui, 4.0f);
	frame->b_new_level_clicked = UIButton(ui, "New level###level_new").b_clicked;
	UIRowEnd(ui);

	if(frame->b_level_changing)
	{
		return; // the light of the next level is not here yet
	}
	editor_property_context_t context = {};
	// How the level starts, which is how it is seen now: moving over it changes these, and so does typing them.
	UISeparator(ui);
	UILabel(ui, "Camera at the start");
	UIColumnBegin(ui, "level_camera");
	if(EditorDrawEditableProperties(ui, MetaType_camera_t, frame->camera, &context))
	{
		CameraZoom(frame->camera, &CONFIG(frame->shared_data, Engine)->camera, 1.0f); // within its least and its most
		CameraUpdate(frame->camera);
		editor->history.saved = -1; // to be saved: moving the camera is not in the history, so nothing undone is the saved one again
	}
	UIColumnEnd(ui);

	// The light of the level that comes from nowhere: at 1 1 1 everything is seen as it is painted.
	UISeparator(ui);
	UILabel(ui, "Lighting");
	lighting_t before = *frame->lighting;
	UIColumnBegin(ui, "level_lighting");
	if(EditorDrawEditableProperties(ui, MetaType_lighting_t, frame->lighting, &context))
	{
		LightingClamp(frame->lighting);
		if(!editor->b_lighting_changed)
		{
			editor->lighting_before = before;
			editor->b_lighting_changed = true;
		}
	}
	UIColumnEnd(ui);

	EditorBuildGameModeDropdown(editor, frame, ui);
}

/** This frame's mouse, keys and text, for a UI. */
global_f ui_input_t
EditorUIInput(u32 window_width, u32 window_height)
{
	ui_input_t input = {};
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	input.mouse_x = (f32)mouse_x;
	input.mouse_y = (f32)mouse_y;
	input.b_left_down = IsMouseButtonPressed(MouseButton_Left);
	input.b_left_pressed = IsMouseButtonJustPressed(MouseButton_Left);
	input.b_left_released = IsMouseButtonJustReleased(MouseButton_Left);
	input.b_right_pressed = IsMouseButtonJustPressed(MouseButton_Right);
	input.b_ctrl = IsKeyPressed(InputKey_Ctrl);
	input.time = PlatformNow() / 1000.0;
	input.text = InputText(&input.text_count);
	input.b_enter_pressed = IsKeyJustPressed(InputKey_Enter);
	input.b_escape_pressed = IsKeyJustPressed(InputKey_Escape);
	input.window_width = (f32)window_width;
	input.window_height = (f32)window_height;
	input.wheel = InputMouseWheel();
	return input;
}

/** At the bottom of the window: the browser or the log, one of the two, with their buttons on top. Where the buttons start. */
internal_f f32
EditorBuildDrawer(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 drawer_right, f32 panel_bottom, ui_box_t **out_drawer,
                  ui_box_t **out_tabs)
{
	// At the bottom, up to the Inspector: the browser or the log, one of the two, with their buttons on top. The log in Play too.
	f32 drawer_top = panel_bottom;
	b32 b_can_browse = frame->asset_registry && !editor->b_playing;
	if(b_can_browse && editor->browser.b_open && (drawer_right - EDITOR_UI_MARGIN > EDITOR_BROWSER_TREE_WIDTH + EDITOR_BROWSER_CARD_WIDTH))
	{
		f32 most = (f32)frame->window_height * EDITOR_BROWSER_HEIGHT_MAX_SHARE;
		editor_browser_t *browser = &editor->browser;
		browser->height = (browser->height > most) ? most : browser->height;
		browser->height = (browser->height < EDITOR_BROWSER_HEIGHT_MIN) ? EDITOR_BROWSER_HEIGHT_MIN : browser->height;
		drawer_top = panel_bottom - F32Round(browser->height);
		*out_drawer = EditorBuildBrowser(editor, frame, ui, ui_rect_t{ EDITOR_UI_MARGIN, drawer_top, drawer_right, panel_bottom });
	}
	else if(editor->b_log_open)
	{
		*out_drawer = EditorBuildLogPanel(editor, frame, ui, EDITOR_UI_MARGIN, drawer_right, panel_bottom);
		drawer_top = *out_drawer ? (*out_drawer)->fixed_position[UIAxis_Y] : panel_bottom;
	}
	f32 tabs_top = drawer_top - UITextBoxHeight(ui);
	ui_rect_t tabs_rect = { EDITOR_UI_MARGIN, tabs_top, EDITOR_UI_MARGIN + EDITOR_UI_DRAWER_TABS_WIDTH, drawer_top };
	ui_box_t *drawer_tabs = UIBuildBoxAt(ui, 0, "###drawer_tabs", tabs_rect);
	drawer_tabs->child_layout_axis = UIAxis_X;
	UIPushParent(ui, drawer_tabs);
	if(b_can_browse)
	{
		ui_signal_t content = UIButton(ui, "Content (Ctrl+B)###browser_toggle");
		content.box->text_color = editor->browser.b_open ? ui->theme.accent : ui->theme.text;
		frame->b_browser_clicked = content.b_clicked;
		UISpacer(ui, 4.0f);
	}
	ui_signal_t log = UIButton(ui, "Log (F1)###log_toggle");
	log.box->text_color = editor->b_log_open ? ui->theme.accent : ui->theme.text;
	frame->b_log_clicked = log.b_clicked;
	UIPopParent(ui);
	*out_tabs = drawer_tabs;
	return tabs_top;
}

/** Play and Play cooked: the top of the level's Inspector. */
internal_f void
EditorBuildGameButtons(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	UIRowBegin(ui, "");
	frame->b_play_stop_clicked = UIButton(ui, editor->b_playing ? (char*)"Stop###play_stop" : (char*)"Play###play_stop").b_clicked;
	UISpacer(ui, 4.0f);
	if(!editor->b_playing)
	{
		frame->b_play_cooked_clicked = UIButton(ui, "Play cooked###play_cooked").b_clicked;
	}
	UIRowEnd(ui);
}

/** Its logic, in one click: the blueprint it has, opened, or a new one. */
internal_f void
EditorBuildBlueprintButton(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	actor_t *actor = EditorSelectedActor(editor);
	blueprint_component_t *component = (blueprint_component_t*)ACTOR_FIND_COMPONENT(actor, Blueprint);
	if(component && !NameIsNone(component->blueprint))
	{
		// Off if its file is not there: the component below says which one.
		asset_t *asset = frame->asset_registry ? AssetRegistryFind(frame->asset_registry, component->blueprint) : 0;
		if(EditorToolButton(ui, "Edit blueprint###actor_blueprint", asset && (asset->type == AssetType_Blueprint)))
		{
			frame->asset_opened = component->blueprint;
			frame->b_open_in_window = ui->input.b_ctrl;
			frame->asset_opened_by = editor->selected;
		}
		return;
	}
	b32 b_room = component || (actor->components_num < LEVEL_MAX_COMPONENTS_PER_ACTOR);
	frame->b_add_blueprint_clicked = EditorToolButton(ui, "Add blueprint###actor_blueprint", b_room);
}

/** Under the component Blueprint: what its blueprint needs and this actor has not, each one with a button that adds it. As it is saved. */
internal_f void
EditorBuildBlueprintNeeds(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, name_t path)
{
	// Its asset. One that cannot be read says why in the log, once.
	asset_t *asset = (frame->asset_registry && !NameIsNone(path)) ? AssetRegistryFind(frame->asset_registry, path) : 0;
	if(!asset || (asset->type != AssetType_Blueprint) || NameEquals(path, editor->unreadable_blueprint))
	{
		return;
	}
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(editor->shared_data, AssetManager), soft, AssetType_Blueprint);
	if(!blueprint)
	{
		editor->unreadable_blueprint = path;
		return;
	}

	// A box that is wrong: what it does stops there.
	u32 wrong_box = 0;
	char problem[SERIALIZER_ERROR_MAX];
	if(BlueprintFindProblem(blueprint, SUBSYSTEM(editor->shared_data, StringTable), &wrong_box, problem, SUBSYSTEM(editor->shared_data, AssetManager)))
	{
		char wrong[64];
		UIRowBegin(ui, "");
		text_format(wrong, sizeof(wrong), "Box %u of it is wrong", wrong_box);
		UILabel(ui, wrong).box->text_color = EDITOR_TOOL_RED;
		UISpacer(ui, 8.0f);
		if(EditorToolButton(ui, "See it###blueprint_problem", true))
		{
			frame->asset_opened = path;
			frame->b_open_in_window = ui->input.b_ctrl;
			frame->asset_opened_by = editor->selected;
		}
		UIRowEnd(ui);
	}

	blueprint_needs_t needs;
	BlueprintNeeds(blueprint, &needs);
	actor_t *actor = EditorSelectedActor(editor);
	for(u32 idx = 0;
		idx < needs.component_count;
		++idx)
	{
		component_type_desc_t *component = ComponentFindType(needs.components[idx]);
		if(!component || ActorFindComponent(actor, (u8)component->type))
		{
			continue;
		}
		char text[128];
		UIRowBegin(ui, "");
		text_format(text, sizeof(text), "It needs %s", component->name);
		UILabel(ui, text).box->text_color = EDITOR_TOOL_RED;
		UISpacer(ui, 8.0f);
		text_format(text, sizeof(text), "Add %s###add_needed_%u", component->name, component->type);
		if(EditorToolButton(ui, text, actor->components_num < LEVEL_MAX_COMPONENTS_PER_ACTOR))
		{
			frame->add_component_type = component->type;
		}
		UIRowEnd(ui);
	}
	if(needs.asset_event)
	{
		char text[128];
		text_format(text, sizeof(text), "%s: an actor never hears it", needs.asset_event);
		UILabel(ui, text).box->text_color = EDITOR_TOOL_RED;
	}
}

/** What the type of the selected actor says, read when it is another one. 0 = it has none, it could not be read, or the type itself is edited. */
internal_f level_actor_desc_t*
EditorInspectedType(editor_t *editor, editor_frame_t *frame)
{
	name_t type = EditorSelectedActor(editor)->type;
	if(!NameIsNone(editor->type_path) || NameIsNone(type) || !frame->shared_data)
	{
		return 0;
	}
	if(!NameEquals(editor->inspected_type, type))
	{
		char error[SERIALIZER_ERROR_MAX];
		editor->inspected_type = type;
		editor->b_inspected_type = ActorAssetLoad(frame->shared_data, NameText(type), &editor->inspected_type_desc, error);
		if(!editor->b_inspected_type)
		{
			LOG(LogEditor, Warning, "The type %s could not be read: %s", NameText(type), error);
		}
	}
	return editor->b_inspected_type ? &editor->inspected_type_desc : 0;
}

/** How many components of this type the selected actor has. */
internal_f u32
EditorComponentCount(editor_t *editor, u8 type)
{
	actor_t *actor = EditorSelectedActor(editor);
	u32 count = 0;
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		count += (actor->components[idx].type == type) ? 1 : 0;
	}
	return count;
}

/** Which one of its type the component idx of the selected actor is: 0 = the first one. */
internal_f u32
EditorComponentNumber(editor_t *editor, u32 component_idx)
{
	actor_t *actor = EditorSelectedActor(editor);
	u32 number = 0;
	for(u32 idx = 0;
		idx < component_idx;
		++idx)
	{
		number += (actor->components[idx].type == actor->components[component_idx].type) ? 1 : 0;
	}
	return number;
}

global_f void
EditorBuildUI(editor_t *editor, editor_frame_t *frame, ui_draw_list_t *draw, font_t *font)
{
	TRACE(EditorBuildUI);
	if(!editor->b_ui_ready || !draw || !font || (frame->window_width == 0) ||
		(frame->window_height == 0))
	{
		return;
	}

	ui_input_t input = frame->ui_input ? *frame->ui_input : EditorUIInput(frame->window_width, frame->window_height);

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
	f32 panel_bottom = (f32)frame->window_height - EDITOR_UI_MARGIN;
	if(panel_bottom < EDITOR_UI_MARGIN + 1.0f)
	{
		panel_bottom = EDITOR_UI_MARGIN + 1.0f;
	}
	ui_rect_t panel_rect = { panel_x, EDITOR_UI_MARGIN, panel_x + panel_width, panel_bottom };
	// While it plays the screen is the game's: its buttons are up in the menu bar and the tabs (EditorTabsBuildStop), and here only the Settings, if they are open.
	b32 b_panel = !editor->b_playing || editor->b_settings_open;
	ui_box_t *panel = b_panel ? UIPanelBegin(ui, editor->b_playing ? (char*)"Settings###Inspector" : (char*)"Inspector", panel_rect)->parent : 0;
	UIPushLabelWidth(ui, EDITOR_UI_LABEL_WIDTH);
	if(NameIsNone(editor->type_path) && !editor->b_playing) // an actor type is not played
	{
		EditorBuildGameButtons(editor, frame, ui);
	}

	if(editor->b_settings_open)
	{
		UISeparator(ui);
		EditorBuildSettings(editor, frame, ui);
	}
	else if(!editor->b_playing)
	{
		UISeparator(ui);
		if(NameIsNone(editor->type_path))
		{
			EditorBuildModeUI(editor, frame, ui);
			EditorBuildBrushUI(editor, frame, ui);
		}
		if(EditorSelectedActor(editor))
		{
			char actor_id[16];
			u32 actor_id_length = TextWriteU32(actor_id, sizeof(actor_id) - 1, EditorSelectedActor(editor)->id);
			actor_id[actor_id_length] = 0;

			// Everything of the actor hangs from a key with its id: another selection is other boxes, so a value
			// being dragged or typed is let go instead of being written into the newly selected actor.
			char actor_key[32];
			text_format(actor_key, sizeof(actor_key), "###actor_%u", EditorSelectedActor(editor)->id);
			UIColumnBegin(ui, actor_key);
			if(!NameIsNone(editor->type_path))
			{
				// A type has no name or id: it is its file.
				EditorDrawReadOnlyRow(ui, "Editing type", EditorFileName(NameText(editor->type_path)));
				frame->b_save_edited_type_clicked = UIButton(ui, "Save (Ctrl+S)###type_save").b_clicked;
			}
			else
			{
				char *isolate_text = !ActorHandleIsNone(editor->isolated) ? (char*)"Back to level (I)###isolate" : (char*)"Isolate (I)###isolate";
				frame->b_isolate_clicked = UIButton(ui, isolate_text).b_clicked;
			}

			// The name: typed, empty = no name.
			if(frame->string_table && NameIsNone(editor->type_path))
			{
				actor_t *selected = EditorSelectedActor(editor);
				char *name = NameText(selected->name);
				ui_signal_t name_signal = UITextField(ui, "name###actor_name", name, cstr_size(name));
				if(name_signal.b_committed)
				{
					u32 typed_length = 0;
					char *typed = UIEditText(ui, &typed_length);
					name_t new_name = NAME_NONE;
					if(typed_length > 0)
					{
						char typed_cstr[UI_EDIT_MAX + 1];
						bytes_copy(typed_cstr, typed, typed_length);
						typed_cstr[typed_length] = 0;
						new_name = NameFromText(frame->string_table, typed_cstr);
					}
					if(!NameEquals(new_name, selected->name))
					{
						selected->name = new_name;
						editor->b_changed = true;
					}
				}
			}
			if(NameIsNone(editor->type_path))
			{
				EditorDrawReadOnlyRow(ui, "Id", actor_id);

				// The actor asset it was made from, and a new one made from it (called like the actor: it needs a name).
				name_t actor_type = EditorSelectedActor(editor)->type;
				UIRowBegin(ui, "");
				EditorDrawReadOnlyRow(ui, "Type", !NameIsNone(actor_type) ? EditorFileName(NameText(actor_type)) : (char*)"(none)");
				editor_open_asset_t open_type = {};
				editor_property_context_t type_context = {};
				type_context.asset_registry = frame->asset_registry;
				type_context.open_asset = &open_type;
				EditorDrawOpenAssetButton(ui, (char*)"type", &type_context, actor_type);
				UIRowEnd(ui);
				if(!NameIsNone(open_type.path))
				{
					frame->asset_opened = open_type.path;
					frame->b_open_in_window = open_type.b_window;
				}
				ui_signal_t save_type = UIButton(ui, "Save as type");
				if(NameIsNone(EditorSelectedActor(editor)->name))
				{
					save_type.box->text_color = ui->theme.text_weak;
				}
				frame->b_save_type_clicked = save_type.b_clicked && !NameIsNone(EditorSelectedActor(editor)->name);
			}

			// Its blueprint, and what it asks this actor for.
			EditorBuildBlueprintButton(editor, frame, ui);
			blueprint_component_t *blueprint_component = (blueprint_component_t*)ACTOR_FIND_COMPONENT(EditorSelectedActor(editor), Blueprint);
			if(blueprint_component)
			{
				EditorBuildBlueprintNeeds(editor, frame, ui, blueprint_component->blueprint);
			}

			// Where it is: a click on its title folds it.
			UISeparator(ui);
			if(UIButton(ui, editor->b_transform_folded ? (char*)"> Transform###transform_title" : (char*)"v Transform###transform_title").b_clicked)
			{
				editor->b_transform_folded = !editor->b_transform_folded;
			}
			if(!EditorBrushIsOn(editor)) // the brush has no gizmo
			{
				char gizmo_text[48];
				text_format(gizmo_text, sizeof(gizmo_text), "Gizmo: %s (Space)", EditorGizmoModeName(editor->select.gizmo_mode));
				UILabel(ui, gizmo_text).box->text_color = ui->theme.text_weak;
			}
			transform_t edited_transform = EditorSelectedActor(editor)->transform;
			if(!editor->b_transform_folded && EditorDrawTransform(ui, &edited_transform))
			{
				ActorManagerActorSetTransform(editor->actor_manager, editor->selected, &edited_transform);
				editor->b_changed = true;
			}

			UISeparator(ui);
			UILabel(ui, "Components");
			level_actor_desc_t *type_desc = EditorInspectedType(editor, frame);
			b32 b_has_component = false;
			for(u32 idx = 0;
				idx < EditorSelectedActor(editor)->components_num;
				++idx)
			{
				component_memory_t *component = &EditorSelectedActor(editor)->components[idx];
				component_type_desc_t *component_type = ComponentFindType(component->type);
				if(!component_type || (component_type->meta_type == MetaType_none))
				{
					continue;
				}

				b_has_component = true;
				char component_key[32];
				text_format(component_key, sizeof(component_key), "###component_%u", idx);
				UIColumnBegin(ui, component_key);
				UIRowBegin(ui, "");
				EditorDrawText(ui, component_type->name, cstr_size(component_type->name));
				level_component_desc_t *of_type = type_desc ? ActorDescFindComponent(type_desc, component->type, EditorComponentNumber(editor, idx)) : 0;
				if(type_desc && !of_type)
				{
					UISpacer(ui, 6.0f);
					UILabel(ui, "only here###only_here").box->text_color = ui->theme.accent;
					UISpacer(ui, 6.0f);
				}
				if(UIButton(ui, "x###remove").b_clicked)
				{
					frame->remove_component_plus_one = idx + 1;
				}
				UIRowEnd(ui);
				if(component_type->on_changed)
				{
					// Edited in place; on_changed makes it show (the renderer's copy). Saved as it is (LevelCapture).
					editor_property_context_t context = {};
					context.string_table = frame->string_table;
					context.component_type = component_type->type;
					context.selected_asset = editor->selected_asset;
					context.asset_registry = frame->asset_registry;
					editor_open_asset_t open_asset = {};
					context.open_asset = &open_asset;
					context.shared_data = frame->shared_data;
					context.type_data = of_type ? of_type->data : 0;
					if(EditorDrawEditableProperties(ui, component_type->meta_type, component->component,
					                                &context))
					{
						component_type->on_changed(editor->shared_data, EditorSelectedActor(editor), component->component);
						editor->b_changed = true;
					}
					if(!NameIsNone(open_asset.path))
					{
						frame->asset_opened = open_asset.path;
						frame->b_open_in_window = open_asset.b_window;
						frame->asset_opened_by = editor->selected;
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

			// What its type has and it does not.
			for(u32 idx = 0;
				type_desc && (idx < type_desc->component_count);
				++idx)
			{
				u8 type = type_desc->components[idx].type;
				if(EditorComponentCount(editor, type) > ActorDescComponentNumber(type_desc, idx))
				{
					continue;
				}
				char text[96];
				text_format(text, sizeof(text), "Put back %s###put_back_%u", ComponentFindType(type)->name, idx);
				UIRowBegin(ui, "");
				ui_signal_t put_back = UIButton(ui, text);
				put_back.box->text_color = ui->theme.accent;
				UIRowEnd(ui);
				if(put_back.b_clicked)
				{
					frame->put_back_component_plus_one = idx + 1;
				}
			}

			// Add component: a list of the component types. Up to what a level file holds.
			if(EditorSelectedActor(editor)->components_num < LEVEL_MAX_COMPONENTS_PER_ACTOR)
			{
				char *add_text = "Choose...";
				if(UIDropdownBegin(ui, "Add component###add_component", add_text, cstr_size(add_text)))
				{
					// The engine's and the game's (game_module_data.h).
					for(u32 idx = 0;
						idx < ComponentTypeCount();
						++idx)
					{
						component_type_desc_t *desc = ComponentTypeAt(idx);
						if(desc && UIDropdownItem(ui, desc->name, false))
						{
							frame->add_component_type = desc->type;
						}
					}
					UIDropdownEnd(ui);
				}
			}
			else
			{
				EditorDrawReadOnlyRow(ui, "Add component", "full (LEVEL_MAX_COMPONENTS_PER_ACTOR)");
			}
			UIColumnEnd(ui);
		}
		else
		{
			UILabel(ui, "Select an actor to inspect it.");
			UISeparator(ui);
			EditorBuildLevelInspector(editor, frame, ui);
		}
	}

	UIPopLabelWidth(ui);
	if(b_panel)
	{
		UIPanelEnd(ui);
	}
	ui_box_t *error_panel = NameIsNone(editor->type_path) ? EditorBuildBlueprintError(editor, frame, ui, editor->b_playing ? EDITOR_UI_MARGIN : (EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH), panel_x) : 0;

	// The level's: what opens at the bottom, and the actors in the rest of the left side. An actor type has only its Inspector.
	ui_box_t *drawer = 0;
	ui_box_t *drawer_tabs = 0;
	ui_box_t *list_panel = 0;
	f32 tabs_top = panel_bottom;
	if(NameIsNone(editor->type_path))
	{
		tabs_top = EditorBuildDrawer(editor, frame, ui, panel_x - EDITOR_UI_MARGIN, panel_bottom, &drawer, &drawer_tabs);
		if(!editor->b_playing)
		{
			list_panel = EditorBuildActorList(editor, frame, ui, tabs_top - EDITOR_UI_MARGIN);
		}
	}

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);

	f32 notice_bottom = tabs_top - EDITOR_UI_MARGIN;
	EditorNoticeDraw(&editor->notice, ui, frame->dt, draw, font, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, panel_x, notice_bottom);

	// UIWantsMouse uses the previous layout for hit testing. The panels are stationary, so include their new rects
	// too; on the first frame this prevents a click through a panel while its first layout is being built.
	ui_box_t *panels[5] = { panel, list_panel, drawer, drawer_tabs, error_panel };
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
	frame->b_mouse_over_panels = b_over_current_panel;
	frame->b_ui_wants_mouse = UIWantsMouse(ui) || b_over_current_panel;
	frame->b_ui_wants_keyboard = UIWantsKeyboard(ui);

	// A level opened in the browser takes the place of this one; the rest have their tabs (EditorRunLevel asks for them).
	asset_t *opened = !NameIsNone(frame->asset_opened) ? AssetRegistryFind(frame->asset_registry, frame->asset_opened) : 0;
	frame->b_open_level_clicked = opened && (opened->type == AssetType_Level);
	if(opened)
	{
		editor->selected_asset = opened->path;
	}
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
	engine_config_camera_t *config = &CONFIG(frame->shared_data, Engine)->camera;
	CameraControlUpdateWithMouse(frame->camera, config, &g_input, frame->dt, !frame->b_ui_wants_mouse);
}

/** Where the ray meets the plane through origin with this normal. False if the ray runs along the plane. */
internal_f b32
EditorRayPlane(ray_t ray, vec3_t origin, vec3_t normal, vec3_t *out_hit)
{
	f32 along = Vec3Dot(ray.direction, normal);
	if((along > -1e-4f) && (along < 1e-4f))
	{
		return false;
	}
	f32 t = Vec3Dot(Vec3Sub(origin, ray.origin), normal) / along;
	vec3_t step = ray.direction;
	Vec3MultiplyF32(&step, t);
	Vec3Add(ray.origin, step, out_hit);
	return true;
}

internal_f f32
EditorSnapTo(f32 value, f32 step)
{
	return F32Floor(value / step + 0.5f) * step;
}

/** A circle of this radius in the plane of u and v (both unit length, perpendicular). */
internal_f void
EditorDrawRing(editor_frame_t *frame, vec3_t centre, vec3_t u, vec3_t v, f32 radius, f32 thickness, debug_color_t color,
               u32 pick_id)
{
	vec3_t previous = {};
	for(u32 segment = 0;
		segment <= EDITOR_RING_SEGMENTS;
		++segment)
	{
		f32 angle = (f32)segment * (2.0f * 3.14159265f / (f32)EDITOR_RING_SEGMENTS);
		vec3_t a = u;
		vec3_t b = v;
		Vec3MultiplyF32(&a, F32Cos(angle) * radius);
		Vec3MultiplyF32(&b, F32Sin(angle) * radius);
		vec3_t point = {};
		Vec3Add(a, b, &point);
		Vec3Add(centre, point, &point);
		if(segment > 0)
		{
			DebugDrawLine(frame->debug_draw, frame->camera, previous, point, thickness, color, pick_id);
		}
		previous = point;
	}
}

/** A diamond that faces the camera. */
internal_f void
EditorDrawDiamond(editor_frame_t *frame, vec3_t centre, vec3_t right, vec3_t up, f32 size, debug_color_t color, u32 pick_id)
{
	vec3_t corners[4];
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		vec3_t to_corner = (idx & 1) ? right : up;
		Vec3MultiplyF32(&to_corner, (idx & 2) ? -size : size);
		Vec3Add(centre, to_corner, &corners[idx]);
	}
	DebugDrawTriangle(frame->debug_draw, corners[0], corners[1], corners[2], color, pick_id);
	DebugDrawTriangle(frame->debug_draw, corners[0], corners[2], corners[3], color, pick_id);
}

/** Where each light is: a light cannot be seen, only what it lights. A diamond of its colour that selects its actor, and
 * for the selected one how far it reaches: its sphere seen from the camera, and its cut at the height of the light. In the
 * isolated view, only that actor's. */
internal_f void
EditorDrawLights(editor_t *editor, editor_frame_t *frame)
{
	if((frame->window_width == 0) || (frame->window_height == 0))
	{
		return;
	}
	f32 pixel = CameraWorldUnitsPerPixel(frame->camera, frame->window_height);
	vec3_t forward = CameraViewDirection(frame->camera);
	vec3_t right = Vec3Normalize(Vec3Cross(frame->camera->up, forward));
	vec3_t up = Vec3Cross(forward, right);

	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &alive_count);
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		if(EditorIsolatedActor(editor) && (actor != EditorIsolatedActor(editor)))
		{
			continue;
		}
		b32 b_selected = (actor == EditorSelectedActor(editor)) || (actor == EditorPlaceActor(editor));
		SCRATCH_ARENA(&g_memory.transient);
		u32 component_count = 0;
		light_component_t **components = ACTOR_FIND_COMPONENTS(temp_arena, actor, Light, &component_count);
		for(u32 component_idx = 0;
			component_idx < component_count;
			++component_idx)
		{
			light_component_t *component = components[component_idx];
			light_t *light = &component->light;
			vec3_t position = LightWorldPosition(light, &actor->transform);
			debug_color_t color = DebugColor((u8)(light->color.r * 255.0f + 0.5f), (u8)(light->color.g * 255.0f + 0.5f),
			                                 (u8)(light->color.b * 255.0f + 0.5f), 255);
			debug_color_t border = b_selected ? DebugColor(255, 255, 255, 255) : DebugColor(0, 0, 0, 255);
			if(b_selected)
			{
				f32 thickness = pixel * EDITOR_LIGHT_RING_PIXELS;
				EditorDrawRing(frame, position, right, up, light->radius, thickness, color, ENTITY_ID_NONE);
				EditorDrawRing(frame, position, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, light->radius, thickness, color,
				               ENTITY_ID_NONE);
			}
			f32 size = pixel * EDITOR_LIGHT_MARKER_PIXELS;
			EditorDrawDiamond(frame, position, right, up, size, border, ActorEntityId(actor));
			EditorDrawDiamond(frame, position, right, up, size * 0.7f, color, ActorEntityId(actor));
		}
	}
}

/** Where each player start is: in the game there is nothing to see, in the editor a mark that selects its actor. A circle on the
 * ground, a post as tall as a character, and an arrow on the ground towards where the one born looks (the actor's +Z turned by
 * its rotation). White when selected. In the isolated view, only that actor's. */
internal_f void
EditorDrawPlayerStarts(editor_t *editor, editor_frame_t *frame)
{
	if((frame->window_width == 0) || (frame->window_height == 0))
	{
		return;
	}
	f32 thickness = CameraWorldUnitsPerPixel(frame->camera, frame->window_height) * EDITOR_PLAYER_START_PIXELS;
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &alive_count);
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		if(!ACTOR_FIND_COMPONENT(actor, PlayerStart) || (EditorIsolatedActor(editor) && (actor != EditorIsolatedActor(editor))))
		{
			continue;
		}
		b32 b_selected = (actor == EditorSelectedActor(editor)) || (actor == EditorPlaceActor(editor));
		debug_color_t color = b_selected ? DebugColor(255, 255, 255, 255) : DebugColor(80, 220, 120, 255);
		u32 pick_id = ActorEntityId(actor);
		vec3_t feet = actor->transform.position;
		vec3_t head = { feet.x, feet.y + EDITOR_PLAYER_START_HEIGHT, feet.z };
		EditorDrawRing(frame, feet, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, EDITOR_PLAYER_START_RADIUS, thickness, color, pick_id);
		DebugDrawLine(frame->debug_draw, frame->camera, feet, head, thickness, color, pick_id);
		f32 yaw = actor->transform.rotation.y;
		vec3_t facing = { F32Sin(yaw), 0.0f, F32Cos(yaw) };
		DebugDrawArrow(frame->debug_draw, frame->camera, feet, facing, EDITOR_PLAYER_START_ARROW, thickness, color, pick_id);
	}
}

/** The cameras, only in the editor: a cross where each one looks and, of the selected one, the rectangle of what it sees. */
internal_f void
EditorDrawCameras(editor_t *editor, editor_frame_t *frame)
{
	if((frame->window_width == 0) || (frame->window_height == 0))
	{
		return;
	}
	f32 thickness = CameraWorldUnitsPerPixel(frame->camera, frame->window_height) * EDITOR_PLAYER_START_PIXELS;
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &alive_count);
	for(u32 idx = 0;
		idx < alive_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		camera_component_t *camera = ACTOR_FIND_COMPONENT(actor, Camera);
		if(!camera || (EditorIsolatedActor(editor) && (actor != EditorIsolatedActor(editor))))
		{
			continue;
		}
		b32 b_selected = (actor == EditorSelectedActor(editor)) || (actor == EditorPlaceActor(editor));
		debug_color_t color = b_selected ? DebugColor(255, 255, 255, 255) : DebugColor(90, 170, 255, 255);
		u32 pick_id = ActorEntityId(actor);

		// The screen's directions, all of them the same for every camera: what it sees is a rectangle in front of us.
		vec3_t right;
		vec3_t forward;
		CameraGroundAxes(frame->camera, &right, &forward);
		vec3_t up = Vec3Cross(CameraViewDirection(frame->camera), right);
		vec3_t centre = actor->transform.position;
		Vec3Add(centre, camera->offset, &centre);
		f32 sizes[] = { 0.5f, 0.0f }; // half the height: of its mark, and of what it sees
		sizes[1] = b_selected ? ((camera->view_height > 0.0f) ? camera->view_height : frame->camera->view_height) * 0.5f : 0.0f;
		for(u32 size = 0;
			size < ArrayCount(sizes);
			++size)
		{
			if(sizes[size] <= 0.0f)
			{
				continue;
			}
			vec3_t corners[4];
			for(u32 corner = 0;
				corner < ArrayCount(corners);
				++corner)
			{
				f32 across = ((corner == 0) || (corner == 3)) ? -sizes[size] * EDITOR_CAMERA_ASPECT : sizes[size] * EDITOR_CAMERA_ASPECT;
				f32 above = (corner < 2) ? sizes[size] : -sizes[size];
				corners[corner] = { centre.x + right.x * across + up.x * above, centre.y + right.y * across + up.y * above,
				                    centre.z + right.z * across + up.z * above };
			}
			for(u32 corner = 0;
				corner < ArrayCount(corners);
				++corner)
			{
				DebugDrawLine(frame->debug_draw, frame->camera, corners[corner], corners[(corner + 1) % (ArrayCount(corners))], thickness, color, pick_id);
			}
			if(size == 0)
			{
				DebugDrawLine(frame->debug_draw, frame->camera, corners[0], corners[2], thickness, color, pick_id);
				DebugDrawLine(frame->debug_draw, frame->camera, corners[1], corners[3], thickness, color, pick_id);
			}
		}
	}
}

/** The marks of what cannot be seen by itself: lights, player starts and cameras. */
internal_f void
EditorDrawMarks(editor_t *editor, editor_frame_t *frame)
{
	EditorDrawLights(editor, frame);
	EditorDrawPlayerStarts(editor, frame);
	EditorDrawCameras(editor, frame);
}

/** Delete: the selected actor is destroyed (its meshes and sprites go with it) and nothing is selected. */
internal_f void
EditorDeleteSelected(editor_t *editor, editor_frame_t *frame)
{
	actor_t *actor = EditorSelectedActor(editor);
	if(!actor)
	{
		return;
	}
	LOG(LogEditor, Log, "Actor %u deleted", actor->id);
	EditorSelect(editor, 0); // records its edit in progress first
	editor->pending_click_frame = 0;
	static editor_command_actor_t payload; // big for the stack; engine thread only
	payload.live_index = ActorManagerLiveIndex(frame->actor_manager, actor);
	b32 b_recorded = LevelActorCapture(actor, &payload.actor);
	ActorManagerDestroyActor(frame->actor_manager, ActorHandleOf(actor));
	if(b_recorded)
	{
		EditorHistoryPush(editor, EditorCommand_ActorDestroy, &payload, sizeof(payload));
	}
}

/** New: an actor where the camera looks (on the floor), selected: empty (ComponentType_None; components are added in the
 * Inspector) or with one component of this type and its defaults (Player start: its actor_type is chosen in the Inspector). One
 * step of undo. */
internal_f void
EditorNewActor(editor_t *editor, editor_frame_t *frame, u32 component_type)
{
	transform_t transform = TransformIdentity();
	transform.position = frame->camera->target;
	actor_t *actor = ActorManagerFindActor(frame->actor_manager, ActorManagerCreateActor(frame->actor_manager, &transform));
	if(!actor)
	{
		LOG(LogEditor, Warning, "No free actor for a new one (limits.max_actors %u)", frame->actor_manager->max_actors);
		EditorNotify(editor, LogVerbosity_Warning, "The level is full: %u actors at most", frame->actor_manager->max_actors);
		return;
	}
	if(component_type != ComponentType_None)
	{
		ActorManagerActorAddComponent(frame->actor_manager, ActorHandleOf(actor), component_type, 0); // before it is recorded: undo / redo keep it
	}
	LOG(LogEditor, Log, "New actor %u", actor->id);
	EditorHistoryFlush(editor);
	EditorHistoryPushActor(editor, EditorCommand_ActorCreate, actor);
	EditorSelect(editor, actor);
}

/** Add component: a new one of this type, as ComponentTypeInit makes it (assets empty: chosen in its dropdowns), attached with its
 * on_attached (nothing is drawn until it has its assets). */
internal_f void
EditorAddComponent(editor_t *editor, u32 type, void *saved = 0)
{
	component_type_desc_t *desc = ComponentFindType(type);
	actor_t *actor = EditorSelectedActor(editor);
	if(!desc || (actor->components_num >= LEVEL_MAX_COMPONENTS_PER_ACTOR))
	{
		return;
	}
	u8 data[MAX_COMPONENT_SIZE];
	bytes_set(data, 0, sizeof(data));
	ComponentTypeInit(desc, data);
	if(saved)
	{
		SerializerCopyMembers(desc->meta_type, data, saved);
	}
	if(ActorManagerActorAddComponent(editor->actor_manager, ActorHandleOf(actor), desc->type, data))
	{
		LOG(LogEditor, Log, "%s added to actor %u", desc->name, actor->id);
		editor->b_changed = true;
	}
}

/** Duplicate (Ctrl+D): a copy of the selected actor in the same place, selected (the gizmo is ready to move it). */
internal_f void
EditorDuplicateSelected(editor_t *editor, editor_frame_t *frame)
{
	if(!EditorSelectedActor(editor))
	{
		return;
	}
	EditorHistoryFlush(editor); // the original's edit in progress comes first
	actor_t *copy = ActorManagerFindActor(frame->actor_manager, ActorManagerDuplicateActor(frame->actor_manager, editor->selected));
	if(!copy)
	{
		LOG(LogEditor, Warning, "No free actor to duplicate into (limits.max_actors %u)", frame->actor_manager->max_actors);
		EditorNotify(editor, LogVerbosity_Warning, "The level is full: %u actors at most", frame->actor_manager->max_actors);
		return;
	}
	LOG(LogEditor, Log, "Actor %u duplicated as %u", EditorSelectedActor(editor)->id, copy->id);
	EditorHistoryPushActor(editor, EditorCommand_ActorCreate, copy);
	EditorSelect(editor, copy);
}

global_f void
EditorSetType(editor_t *editor, name_t type)
{
	if(EditorSelectedActor(editor) && (!NameEquals(EditorSelectedActor(editor)->type, type)))
	{
		EditorSelectedActor(editor)->type = type;
		editor->b_changed = true;
	}
}

global_f void
EditorSetBlueprint(editor_t *editor, name_t blueprint)
{
	actor_t *actor = EditorSelectedActor(editor);
	if(!actor)
	{
		return;
	}
	blueprint_component_t *component = (blueprint_component_t*)ACTOR_FIND_COMPONENT(actor, Blueprint);
	if(component)
	{
		component->blueprint = blueprint;
	}
	else
	{
		blueprint_component_t added = { blueprint };
		if(!ActorManagerActorAddComponent(editor->actor_manager, editor->selected, ComponentType_Blueprint, &added))
		{
			return;
		}
	}
	// Recorded now: another tab goes to the front, and this one may not be looked at for a while.
	editor->b_changed = true;
	EditorHistoryFlush(editor);
	editor->b_dirty = true;
}

global_f void
EditorAddBlueprint(editor_t *editor, editor_frame_t *frame, engine_t *engine)
{
	// Called like the actor; without a name, like its type.
	actor_t *actor = EditorSelectedActor(editor);
	name_t type = !NameIsNone(editor->type_path) ? editor->type_path : actor->type;
	char name[PLATFORM_MAX_PATH] = "blueprint";
	if(!NameIsNone(actor->name))
	{
		text_format(name, sizeof(name), "%s", NameText(actor->name));
	}
	else if(!NameIsNone(type))
	{
		char *file_name = EditorFileName(NameText(type));
		text_format(name, sizeof(name), "%.*s", (s32)(cstr_size(file_name) - cstr_size((char*)ASSET_FILE_EXTENSION)), file_name);
	}

	char *reason = 0;
	name_t path = EditorBrowserNewAsset(&engine->shared_data, BlueprintsDir(), name, AssetType_Blueprint, &reason);
	if(NameIsNone(path))
	{
		EditorNotify(editor, LogVerbosity_Error, "Blueprint NOT made: %s", reason);
		return;
	}
	EngineScanAssets(engine);
	EditorSetBlueprint(editor, path);
	frame->asset_opened = path;
	frame->b_open_in_window = false;
	frame->asset_opened_by = editor->selected;
	EditorNotify(editor, LogVerbosity_Log, "New: %s", EditorFileName(NameText(path)));
}

/** Something to save: an edit in progress, or a history that is not where it was saved. */
internal_f void
EditorUpdateDirty(editor_t *editor)
{
	editor->b_dirty = editor->b_changed || editor->b_lighting_changed || editor->b_game_mode_changed ||
		(editor->history.saved != (s32)editor->history.position);
}

/** What the actor type's asset says. False (logged) if it cannot be read. */
internal_f b32
EditorLoadType(editor_t *editor, editor_frame_t *frame, name_t path, level_actor_desc_t *desc)
{
	char error[SERIALIZER_ERROR_MAX];
	if(!frame->string_table)
	{
		return false;
	}
	if(!ActorAssetLoad(frame->shared_data, NameText(path), desc, error))
	{
		LOG(LogEditor, Error, "Could not read %s: %s", NameText(path), error);
		EditorNotify(editor, LogVerbosity_Error, "Could not read %s: %s", EditorFileName(NameText(path)), error);
		return false;
	}
	return true;
}

global_f b32
EditorTypeBegin(editor_t *editor, editor_frame_t *frame, name_t path, level_actor_desc_t *desc)
{
	SCRATCH_ARENA(&g_memory.transient);
	if(!desc)
	{
		desc = push_struct_zeroed(temp_arena, level_actor_desc_t);
		if(!EditorLoadType(editor, frame, path, desc))
		{
			return false;
		}
	}
	actor_t *actor = ActorManagerFindActor(frame->actor_manager, ActorManagerCreateActor(frame->actor_manager, &desc->transform));
	if(!actor)
	{
		LOG(LogEditor, Error, "No actor to edit %s with", NameText(path));
		return false;
	}
	LevelActorApply(frame->actor_manager, ActorHandleOf(actor), desc);

	editor->shared_data = frame->shared_data;
	editor->actor_manager = frame->actor_manager;
	editor->type_path = path;
	editor->type_actor = ActorHandleOf(actor);
	EditorSelect(editor, actor);
	EditorIsolate(editor, frame, true);
	LOG(LogEditor, Log, "Editing the type %s", NameText(path));
	return true;
}

global_f void
EditorTypeEnd(editor_t *editor)
{
	if(EditorTypeActor(editor))
	{
		ActorManagerDestroyActor(editor->actor_manager, editor->type_actor);
	}
	editor->type_path = NAME_NONE;
	editor->type_actor = ACTOR_HANDLE_NONE;
	editor->selected = ACTOR_HANDLE_NONE;
	editor->isolated = ACTOR_HANDLE_NONE;
}

global_f void
EditorMarkSaved(editor_t *editor)
{
	editor->history.saved = (s32)editor->history.position;
	EditorUpdateDirty(editor);
}

/** The row of an actor type started being dragged: its asset is read. */
internal_f void
EditorPlaceBegin(editor_t *editor, editor_frame_t *frame)
{
	name_t type = frame->asset_dragged;
	EditorHistoryFlush(editor); // the selected one's edit in progress comes first
	editor->selected_asset = type;
	editor->pending_click_frame = 0;
	editor->select.hot_axis = GizmoAxis_None;
	editor->place_actor = ACTOR_HANDLE_NONE;
	editor->place_state = EditorPlace_Cancelled;

	if(!EditorLoadType(editor, frame, type, &editor->place_desc))
	{
		return;
	}
	editor->place_desc.type = type;
	editor->place_state = EditorPlace_Dragging;
}

internal_f void
EditorPlaceCancel(editor_t *editor, editor_frame_t *frame)
{
	if(EditorPlaceActor(editor))
	{
		ActorManagerDestroyActor(frame->actor_manager, editor->place_actor);
		editor->place_actor = ACTOR_HANDLE_NONE;
		LOG(LogEditor, Log, "Placing cancelled");
	}
	editor->place_state = EditorPlace_Cancelled;
}

/** The actor being placed goes to the floor (y = 0) under the mouse; its height is the one of its type. Made the first
 * time. */
internal_f void
EditorPlaceMove(editor_t *editor, editor_frame_t *frame)
{
	if(!EditorPlaceActor(editor))
	{
		EditorIsolate(editor, frame, false); // it would not be drawn there. Before the ray: it moves the camera
	}

	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	ray_t ray = CameraScreenRay(frame->camera, mouse_x, mouse_y, frame->window_width, frame->window_height);
	vec3_t floor_point = {};
	if(!EditorRayPlane(ray, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, &floor_point))
	{
		return;
	}
	if(IsKeyPressed(InputKey_Ctrl))
	{
		floor_point.x = EditorSnapTo(floor_point.x, EDITOR_SNAP);
		floor_point.z = EditorSnapTo(floor_point.z, EDITOR_SNAP);
	}
	transform_t *transform = &editor->place_desc.transform;
	transform->position.x = floor_point.x;
	transform->position.z = floor_point.z;

	if(EditorPlaceActor(editor))
	{
		ActorManagerActorSetTransform(frame->actor_manager, editor->place_actor, transform);
		return;
	}
	editor->place_actor = ActorManagerCreateActor(frame->actor_manager, transform);
	if(!EditorPlaceActor(editor))
	{
		LOG(LogEditor, Warning, "No free actor to place (limits.max_actors %u)", frame->actor_manager->max_actors);
		editor->place_state = EditorPlace_Cancelled;
		return;
	}
	LevelActorApply(frame->actor_manager, editor->place_actor, &editor->place_desc);
}

/** One frame of placing. False if nothing is being placed: the frame is the rest of the editor's. */
internal_f b32
EditorUpdatePlacing(editor_t *editor, editor_frame_t *frame)
{
	b32 b_left_down = IsMouseButtonPressed(MouseButton_Left);
	if(editor->place_state == EditorPlace_None)
	{
		if(NameIsNone(frame->asset_dragged) || !b_left_down)
		{
			return false;
		}
		EditorPlaceBegin(editor, frame);
	}

	if(editor->place_state == EditorPlace_Dragging)
	{
		b32 b_has_window = (frame->window_width > 0) && (frame->window_height > 0);
		if(IsKeyJustPressed(InputKey_Escape) || !b_has_window || (!b_left_down && frame->b_mouse_over_panels))
		{
			EditorPlaceCancel(editor, frame);
		}
		else if(EditorPlaceActor(editor) || !frame->b_mouse_over_panels)
		{
			EditorPlaceMove(editor, frame); // over a panel it goes on behind it
		}
	}

	if(!b_left_down)
	{
		actor_t *actor = EditorPlaceActor(editor);
		if(actor)
		{
			vec3_t p = actor->transform.position;
			LOG(LogEditor, Log, "%s placed as actor %u at (%.3f, %.3f, %.3f)", NameText(actor->type), actor->id,
			             p.x, p.y, p.z);
			EditorHistoryPushActor(editor, EditorCommand_ActorCreate, actor);
			EditorSelect(editor, actor);
		}
		editor->place_actor = ACTOR_HANDLE_NONE;
		editor->place_state = EditorPlace_None;
	}
	return true;
}

/** Open and New level: what is on screen goes. With unsaved changes the first time only warns; the second counts while its
 * notice is on screen (as with Esc to quit). */
internal_f void
EditorUpdateLevelRequests(editor_t *editor, editor_frame_t *frame)
{
	frame->b_save_level_as_request = frame->b_save_level_as_clicked;
	if(!frame->b_open_level_clicked && !frame->b_new_level_clicked)
	{
		return;
	}

	EditorHistoryFlush(editor);
	EditorUpdateDirty(editor);
	if(editor->b_dirty && !(editor->notice.b_discard_warning && (editor->notice.seconds_left > 0.0f)))
	{
		LOG(LogEditor, Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
		EditorNotify(editor, LogVerbosity_Warning, "Unsaved changes: again loses them (Ctrl+S saves)");
		editor->notice.b_discard_warning = true;
		return;
	}
	if(frame->b_open_level_clicked)
	{
		frame->open_level_request = editor->selected_asset;
	}
	else
	{
		frame->b_new_level_request = true;
	}
}

/** What the engine draws marked: the selected actor, or the one being placed. And if there is something to save. */
internal_f void
EditorUpdateOutput(editor_t *editor, editor_frame_t *frame)
{
	actor_t *marked = EditorPlaceActor(editor) ? EditorPlaceActor(editor) : EditorSelectedActor(editor);
	EditorUpdateDirty(editor);
	frame->selected_entity_id = marked ? ActorEntityId(marked) : ENTITY_ID_NONE;
	frame->isolated_entity_id = EditorIsolatedActor(editor) ? ActorEntityId(EditorIsolatedActor(editor)) : ENTITY_ID_NONE;
}

#include "editor_mode.cpp"
#include "editor_select.cpp"
#include "editor_brush.cpp"

global_f void
EditorUpdate(editor_t *editor, editor_frame_t *frame)
{
	TRACE(EditorUpdate);
	editor->shared_data = frame->shared_data;
	editor->actor_manager = frame->actor_manager;
	editor->lighting = frame->lighting;
	editor->game_mode = frame->game_mode;
	u32 file_action = editor->file_action_asked;
	editor->file_action_asked = EditorFileAction_None;

	// F1 is not text: it works while typing too, and in Play. Not from another window, nor behind another tab.
	b32 b_drawer_keys = !frame->b_hidden && !(frame->ui_input && frame->ui_input->b_keyboard_elsewhere);
	if((b_drawer_keys && IsKeyJustPressed(InputKey_F1)) || frame->b_log_clicked)
	{
		editor->b_log_open = !editor->b_log_open || editor->browser.b_open; // in the browser's place
		editor->browser.b_open = false;
	}
	if((b_drawer_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_B)) || frame->b_browser_clicked)
	{
		editor->browser.b_open = !editor->browser.b_open;
		editor->b_log_open = false;
	}
	if(b_drawer_keys && editor->browser.b_open && !frame->b_ui_wants_keyboard && !NameIsNone(editor->selected_asset) && IsKeyPressed(InputKey_Ctrl) &&
	   IsKeyJustPressed(InputKey_R))
	{
		editor->browser.b_rename_asked = true;
	}
	if(!editor->browser.b_open)
	{
		EditorBrowserReleaseThumbnails(&editor->browser, frame->shared_data);
	}
	// F10 neither. Also in Play: when it is built, the new code stops the game (b_game_reloaded).
	frame->b_build_game_request = (IsKeyJustPressed(InputKey_F10) || frame->b_build_game_clicked) &&
		!frame->b_game_building;

	if(frame->b_level_changing)
	{
		EditorUpdateOutput(editor, frame);
		return;
	}

	// Behind another tab: everything waits as it is, but new game code ends Play also there.
	if(frame->b_hidden)
	{
		if(editor->b_playing && frame->b_game_reloaded)
		{
			EditorTogglePlay(editor, frame, false);
		}
		EditorUpdateOutput(editor, frame);
		return;
	}

	b32 b_has_window = (frame->window_width > 0) && (frame->window_height > 0);
	if(editor->b_mode_busy)
	{
		editor_mode_desc_t *busy_mode = EditorActiveMode(editor);
		EditorUpdateCamera(frame); // first: the mode works where the mouse is seen
		ray_t busy_ray = {};
		if(b_has_window)
		{
			busy_ray = EditorMouseRay(frame);
		}
		busy_mode->update(editor, frame, busy_ray);
		EditorDrawMarks(editor, frame);
		busy_mode->draw(editor, frame);
		EditorUpdateOutput(editor, frame);
		return;
	}

	b32 b_editing_type = !NameIsNone(editor->type_path);
	if(!editor->b_playing && !b_editing_type && ((editor->place_state != EditorPlace_None) || !NameIsNone(frame->asset_dragged)))
	{
		if(EditorUpdatePlacing(editor, frame))
		{
			EditorUpdateCamera(frame);
			EditorDrawMarks(editor, frame);
			EditorUpdateOutput(editor, frame);
			return;
		}
	}

	// The key and the button do the same; both in one frame toggle once.
	b32 b_keys = !frame->b_ui_wants_keyboard; // typing into the UI: the letters are text, not editor keys
	b32 b_toggle_play = !b_editing_type && ((b_keys && IsKeyJustPressed(InputKey_P)) || frame->b_play_stop_clicked || frame->b_play_cooked_clicked);
	if(editor->b_playing && (frame->b_game_reloaded || frame->b_game_quit))
	{
		b_toggle_play = true;
	}
	if(b_toggle_play)
	{
		EditorTogglePlay(editor, frame, !editor->b_playing && frame->b_play_cooked_clicked);
	}
	if(frame->b_restore_level_request)
	{
		return; // these actors go now
	}
	if(editor->b_playing)
	{
		// The game as the player sees it: no gizmo, no outline, no picking.
		frame->b_run_game = true;
		return;
	}

	EditorUpdateCamera(frame);

	if(!NameIsNone(frame->asset_clicked))
	{
		editor->selected_asset = frame->asset_clicked;
	}

	// The Actors panel and its keys. Not in the middle of a gizmo drag (the dragged actor must stay the selected one).
	if(frame->list_clicked && !b_editing_type)
	{
		EditorSelect(editor, frame->list_clicked);
	}
	if(editor->select.drag_axis == GizmoAxis_None)
	{
		if(frame->b_new_clicked && !b_editing_type)
		{
			EditorNewActor(editor, frame, ComponentType_None);
			if(EditorSelectedActor(editor))
			{
				EditorNotify(editor, LogVerbosity_Log, "A new actor is empty. To place one that is made, drag it from the browser (Ctrl+B)");
			}
		}
		if(frame->b_new_player_start_clicked && !b_editing_type)
		{
			EditorNewActor(editor, frame, ComponentType_PlayerStart);
		}
		if(frame->b_new_camera_clicked && !b_editing_type)
		{
			EditorNewActor(editor, frame, ComponentType_Camera);
		}
		if(EditorSelectedActor(editor) && frame->remove_component_plus_one)
		{
			LOG(LogEditor, Log, "Component %u of actor %u removed", frame->remove_component_plus_one - 1,
			             EditorSelectedActor(editor)->id);
			ActorManagerActorRemoveComponent(editor->actor_manager, editor->selected, frame->remove_component_plus_one - 1);
			editor->b_changed = true;
		}
		if(EditorSelectedActor(editor) && frame->put_back_component_plus_one && editor->b_inspected_type)
		{
			level_component_desc_t *component = &editor->inspected_type_desc.components[frame->put_back_component_plus_one - 1];
			EditorAddComponent(editor, component->type, component->data);
		}
		if(EditorSelectedActor(editor) && (frame->add_component_type != ComponentType_None))
		{
			EditorAddComponent(editor, frame->add_component_type);
		}
		if(!b_editing_type && (frame->b_delete_clicked || (b_keys && IsKeyJustPressed(InputKey_Backspace))))
		{
			EditorDeleteSelected(editor, frame);
		}
		if(!b_editing_type &&
		   (frame->b_duplicate_clicked || (b_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_D))))
		{
			EditorDuplicateSelected(editor, frame);
		}
	}

	// B or the Inspector's buttons: the mode. Not in the middle of a gizmo drag.
	if(!b_editing_type && (editor->select.drag_axis == GizmoAxis_None))
	{
		if(b_keys && !IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_B))
		{
			editor->mode = (editor->mode == EditorMode_Brush) ? EditorMode_Select : EditorMode_Brush;
		}
		else if(frame->mode_clicked_plus_one)
		{
			editor->mode = frame->mode_clicked_plus_one - 1;
		}
	}
	editor_mode_desc_t *mode = EditorActiveMode(editor);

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

	// The click's own answer (EditorClickSelect): select what was under the mouse when it was clicked.
	if(frame->b_pick_answer)
	{
		if(editor->pending_click_frame && (frame->picked_frame >= editor->pending_click_frame))
		{
			editor->pending_click_frame = 0;
			if(!EditorIsGizmoPickId(frame->picked_id) && !b_editing_type)
			{
				EditorSelect(editor, EditorFindActorByEntityId(frame->actor_manager, frame->picked_id));
			}
		}
	}

	ray_t mouse_ray = {};
	if(b_has_window)
	{
		mouse_ray = CameraScreenRay(frame->camera, mouse_x, mouse_y, frame->window_width, frame->window_height);
	}

	// The mode's clicks and keys. True: the frame is the mode's (a stroke started), nothing else touches the actor or the
	// history.
	if(mode->update(editor, frame, mouse_ray))
	{
		EditorDrawMarks(editor, frame);
		mode->draw(editor, frame);
		EditorUpdateOutput(editor, frame);
		return;
	}

	if(!b_editing_type && b_keys && IsKeyJustPressed(InputKey_Tab) && (editor->select.drag_axis == GizmoAxis_None))
	{
		EditorSelectNext(editor, frame->actor_manager, IsKeyPressed(InputKey_Shift));
	}

	b32 b_save = (b_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_S)) || // not in Play: returned above
		(file_action == EditorFileAction_Save);
	if(b_editing_type)
	{
		frame->b_save_edited_type_request = b_save || frame->b_save_edited_type_clicked;
	}
	else
	{
		frame->b_save_request = b_save;
	}

	// I or the Inspector's button: in or out of the isolated view.
	if(!b_editing_type && ((b_keys && IsKeyJustPressed(InputKey_I)) || frame->b_isolate_clicked) && (editor->select.drag_axis == GizmoAxis_None))
	{
		EditorIsolate(editor, frame, ActorHandleIsNone(editor->isolated));
	}

	// Undo / redo: not in the middle of a drag (the command is not finished).
	b32 b_idle = (editor->select.drag_axis == GizmoAxis_None) && (editor->ui.active_key == 0);
	if(b_keys && b_idle && IsKeyPressed(InputKey_Ctrl))
	{
		if(IsKeyJustPressed(InputKey_Z))
		{
			if(IsKeyPressed(InputKey_Shift))
			{
				EditorRedo(editor);
			}
			else
			{
				EditorUndo(editor);
			}
		}
		else if(IsKeyJustPressed(InputKey_Y))
		{
			EditorRedo(editor);
		}
	}
	else if(b_idle && (file_action == EditorFileAction_Undo))
	{
		EditorUndo(editor);
	}
	else if(b_idle && (file_action == EditorFileAction_Redo))
	{
		EditorRedo(editor);
	}

	// Where it is on the floor is not of the type (ActorAssetSave leaves it out): it stays in the middle.
	if(b_editing_type && ((EditorTypeActor(editor)->transform.position.x != 0.0f) ||
	                      (EditorTypeActor(editor)->transform.position.z != 0.0f)))
	{
		transform_t transform = EditorTypeActor(editor)->transform;
		transform.position.x = 0.0f;
		transform.position.z = 0.0f;
		ActorManagerActorSetTransform(frame->actor_manager, editor->type_actor, &transform);
	}

	// An edit that is over becomes a command.
	b_idle = (editor->select.drag_axis == GizmoAxis_None) && (editor->ui.active_key == 0);
	if(b_idle)
	{
		EditorHistoryFlush(editor);
	}

	EditorDrawMarks(editor, frame); // before the mode's (the gizmo), which goes on top
	mode->draw(editor, frame);
	// Another selection, or the actor gone (deleted, undone): the isolated view is over.
	if(!ActorHandleIsNone(editor->isolated) &&
	   (!ActorHandleEqual(editor->selected, editor->isolated) || !EditorIsolatedActor(editor)))
	{
		EditorIsolate(editor, frame, false);
	}
	if(!b_editing_type && (editor->select.drag_axis == GizmoAxis_None))
	{
		EditorUpdateLevelRequests(editor, frame);
	}
	frame->b_save_type_request = frame->b_save_type_clicked && EditorSelectedActor(editor) && (editor->select.drag_axis == GizmoAxis_None);
	frame->b_add_blueprint_request = frame->b_add_blueprint_clicked && EditorSelectedActor(editor) && (editor->select.drag_axis == GizmoAxis_None);
	EditorUpdateOutput(editor, frame);
}

/** The UI: atlas, fonts into it, then one upload. A font that fails falls back to the built in one (logged). False: no
 * memory for it. */
internal_f b32
EditorInitUI(engine_ui_t *engine_ui, editor_ui_resources_t *resources, ui_state_t *ui)
{
	arena_t *ui_memory = EngineRequestMemory(enum_memory_sandbox_ui);
	if(!engine_ui->b_ready)
	{
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_editor_fonts);
		++idx)
	{
		editor_font_desc_t *desc = (editor_font_desc_t*)&k_editor_fonts[idx];
		if(!desc->path)
		{
			resources->fonts[desc->font] = engine_ui->fonts[EngineFont_Mono];
			continue;
		}
		char path[PLATFORM_MAX_PATH];
		PathsJoin(path, sizeof(path), EditorContentDir(), desc->path);
		FontLoad(&resources->fonts[desc->font], &engine_ui->atlas, ui_memory, path, desc->family_name, desc->pixel_size);
	}
	return UIInit(ui, ui_memory);
}

/** A tool, in its own window: this same program in another process. Each one once at a time. */
internal_f void
EditorOpenTool(editor_t *editor, u32 tool)
{
	editor_tool_desc_t *desc = EditorToolDesc(tool);
	platform_process_t **process = &editor->tool_processes[tool];
	u32 exit_code = 0;
	if(*process && !PlatformProcessPoll(*process, &exit_code))
	{
		EditorNotify(editor, LogVerbosity_Log, "%s is already open, in its window", desc->title);
		return;
	}
	PlatformProcessClose(*process);
	*process = 0;

	// Its logs by its name.
	char path[PLATFORM_MAX_PATH];
	char command[PLATFORM_MAX_PATH * 2 + 128];
	char output[PLATFORM_MAX_PATH];
	if(PlatformExecutablePath(path, sizeof(path)))
	{
		text_format(command, sizeof(command), "\"%s\" --project %s --tool %s --log \"%s%s.log\"", path, PathsProjectFolder(), desc->name, LogsDir(), desc->name);
		text_format(output, sizeof(output), "%s%s_output.log", LogsDir(), desc->name);
		*process = PlatformProcessStart(command, BinDir(), output);
	}
	if(!*process)
	{
		EditorNotify(editor, LogVerbosity_Error, "%s could NOT be opened: see Log (F1)", desc->title);
	}
}

/** An animation is saved in its tab, or by another program: here it is seen by the time of the files, also in Play. */
internal_f void
EditorReloadAnimations(editor_t *editor, engine_t *engine, f32 dt)
{
	editor->animations_wait -= dt;
	if(editor->animations_wait > 0.0f)
	{
		return;
	}
	editor->animations_wait = EDITOR_ANIMATIONS_SECONDS;
	u32 failed = 0;
	u32 reloaded = EngineReloadAnimations(engine, &failed);
	if((reloaded > 0) && !editor->b_playing)
	{
		AnimationsManagerRestart(SUBSYSTEM(&engine->shared_data, AnimationsManager), SUBSYSTEM(&engine->shared_data, ActorManager)); // editing, they are in their initial state
	}
	if(failed > 0)
	{
		EditorNotify(editor, LogVerbosity_Error, "The animation that changed cannot be played, the one before stays: see Log (F1)");
	}
	else if(reloaded > 0)
	{
		EditorNotify(editor, LogVerbosity_Log, "Animation reloaded");
	}
}

/** The textures that do not fit in the memory they are read with (memory.renderer) are not drawn: Import says it, with the first one. */
internal_f void
EditorWarnBigTextures(editor_t *editor, engine_t *engine)
{
	asset_registry_t *asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	u32 megabytes = CONFIG(&engine->shared_data, Engine)->memory.renderer;
	u32 big_count = 0;
	char first[256] = {};
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		u32 width = 0;
		u32 height = 0;
		u64 needed = 0;
		if((asset->type != AssetType_Texture) ||
		   ImagePNGMemory(&g_memory.transient, NameText(asset->desc.texture.source), &width, &height, &needed) ||
		   (needed <= Megabyte((u64)megabytes)))
		{
			continue;
		}
		if(big_count == 0)
		{
			text_format(first, sizeof(first), "%s (%ux%u)", asset->name, width, height);
		}
		++big_count;
	}
	if(big_count > 0)
	{
		EditorNotify(editor, LogVerbosity_Error, "%u texture%s too big to be drawn: %s. Make it smaller, or raise memory.renderer in Settings", big_count,
		             (big_count == 1) ? " is" : "s are", first);
	}
}

/** The Data Assets that come from a text (editor_text_import.h): all of them (Import), or by itself the ones whose text has changed, also in Play.
 * True if there was any text to read. */
internal_f b32
EditorImportTexts(editor_t *editor, engine_t *engine, b32 b_changed_only)
{
	editor_text_import_result_t result;
	EditorTextImport(&editor->text_import, &engine->shared_data, AssetsDir(), GameModuleImportText, b_changed_only, &result);
	if(result.written_count > 0)
	{
		EngineScanAssets(engine);
	}

	// What it did, and what is wrong above it.
	if((result.asset_count > 0) && (!b_changed_only || (result.written_count > 0)))
	{
		EditorNotify(editor, LogVerbosity_Log, "From %u text%s: %u assets, %u new or changed", result.text_count - result.failed_count,
		             (result.text_count - result.failed_count == 1) ? "" : "s", result.asset_count, result.written_count);
	}
	if(result.warning[0])
	{
		EditorNotify(editor, LogVerbosity_Warning, "%s", result.warning);
	}
	if(result.failed_count > 0)
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT imported. %s", result.error);
	}
	return result.text_count > 0;
}

/** A text is written in another program: seen by its date. */
internal_f void
EditorReloadTexts(editor_t *editor, engine_t *engine, f32 dt)
{
	editor->text_import.wait -= dt;
	if(editor->text_import.wait > 0.0f)
	{
		return;
	}
	editor->text_import.wait = EDITOR_TEXT_IMPORT_SECONDS;
	EditorImportTexts(editor, engine, true);
}

/** A recording started, was saved or could not be (EngineStartTrace, EngineStopTrace): said on screen. */
internal_f void
EditorNotifyTrace(editor_t *editor, engine_trace_t *trace)
{
	if(editor->trace_started_seen != trace->started_count)
	{
		editor->trace_started_seen = trace->started_count;
		EditorNotify(editor, LogVerbosity_Log, "Recording telemetry: F9 stops");
	}
	if(editor->trace_saved_seen != trace->saved_count)
	{
		editor->trace_saved_seen = trace->saved_count;
		char *name = EditorFileName(trace->saved_path);
		if(trace->b_was_full)
		{
			EditorNotify(editor, LogVerbosity_Warning, "Telemetry stopped, no more room. Saved %s", name);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Log, "Telemetry saved: %s (Tools > Telemetry)", name);
		}
	}
	if(editor->trace_failed_seen != trace->failed_count)
	{
		editor->trace_failed_seen = trace->failed_count;
		EditorNotify(editor, LogVerbosity_Error, "Telemetry NOT saved: see Log (F1)");
	}
}

/** If what the files of the project say is what is on screen, and nobody plays with it. name, done: what is not going to be done, and to whom
 * ("renamed"), for the notice. */
internal_f b32
EditorMayUseFiles(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, char *name, char *done)
{
	if(editor->b_playing || SUBSYSTEM(&engine->shared_data, Level)->change.b_active)
	{
		EditorNotify(editor, LogVerbosity_Warning, "NOT %s, %s: stop the game first", done, name);
		return false;
	}

	// What is open and not saved is not in its file: a cook would not have it, and it may name an asset whatever its file says.
	char unsaved[EDITOR_NOTICE_MAX];
	u32 unsaved_count = EditorTabsWriteUnsaved(editor_tabs, unsaved, sizeof(unsaved));
	if(editor->b_dirty || (unsaved_count > 0))
	{
		EditorNotify(editor, LogVerbosity_Warning, "NOT %s, %s: save first %s%s%s", done, name, editor->b_dirty ? (char*)"the level" : (char*)"",
		             (editor->b_dirty && (unsaved_count > 0)) ? (char*)", " : (char*)"", unsaved);
		return false;
	}
	return true;
}

/** If the files of the assets may change now. done: what is not going to be ("renamed"), for the notice. */
internal_f b32
EditorMayChangeAssetFile(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t path, char *done)
{
	return EditorMayUseFiles(editor, engine, editor_tabs, EditorFileName(NameText(path)), done);
}

/** The asset to the trash, with its tab closed. */
internal_f void
EditorDeleteAsset(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t path)
{
	char *name = EditorFileName(NameText(path));
	char *level = SUBSYSTEM(&engine->shared_data, Level)->live.path;
	if(!EditorMayChangeAssetFile(editor, engine, editor_tabs, path, (char*)"deleted"))
	{
		return;
	}
	if(level && cstr_compare(level, NameText(path)))
	{
		EditorNotify(editor, LogVerbosity_Warning, "NOT deleted, %s: it is the level on screen, open another one first", name);
		return;
	}
	char reason[ASSET_FILES_REASON_MAX];
	name_t trash = AssetFilesDelete(&engine->shared_data, AssetsDir(), path, reason);
	if(NameIsNone(trash))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT deleted, %s: %s", name, reason);
		return;
	}
	editor_tab_t *tab = EditorTabsFind(editor_tabs, path);
	if(tab)
	{
		EditorTabsClose(editor_tabs, (u32)(tab - editor_tabs->tabs));
	}
	EngineScanAssets(engine);
	editor->selected_asset = NAME_NONE;
	editor->browser.deleted_path = path;
	editor->browser.deleted_trash = trash;
	EditorNotify(editor, LogVerbosity_Log, "%s deleted: Put back undoes it", name);
}

/** The last one deleted, back. */
internal_f void
EditorPutBackAsset(editor_t *editor, engine_t *engine)
{
	editor_browser_t *browser = &editor->browser;
	char *name = EditorFileName(NameText(browser->deleted_path));
	char reason[ASSET_FILES_REASON_MAX];
	if(!AssetFilesPutBack(browser->deleted_trash, browser->deleted_path, reason))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT put back, %s: %s", name, reason);
		return;
	}
	EngineScanAssets(engine);
	editor->selected_asset = browser->deleted_path;
	browser->deleted_path = NAME_NONE;
	EditorNotify(editor, LogVerbosity_Log, "%s is back", name);
}

/** The level on screen from its file, seen from the same place, if it is one of the files that changed (or b_changed). False if it could not be
 * read (said in the notice). */
internal_f b32
EditorReadLevelAgain(editor_t *editor, engine_t *engine, name_t level, asset_files_renamed_t *renamed, b32 b_changed)
{
	for(u32 idx = 0;
		idx < renamed->changed_count;
		++idx)
	{
		b_changed = b_changed || NameEquals(level, renamed->changed[idx]);
	}
	if(!b_changed || NameIsNone(level))
	{
		return true;
	}
	char *reason = 0;
	if(!EngineRequestLevel(engine, NameText(level), &reason))
	{
		EditorNotify(editor, LogVerbosity_Error, "%s could NOT be read again: %s", EditorFileName(NameText(level)), reason);
		return false;
	}
	SUBSYSTEM(&engine->shared_data, Level)->change.level->camera = *g_engine_camera;
	return true;
}

global_f name_t
EditorRenameTag(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t tag, char *new_text)
{
	if(!EditorMayUseFiles(editor, engine, editor_tabs, NameText(tag), (char*)"renamed"))
	{
		return NAME_NONE;
	}
	SCRATCH_ARENA(&g_memory.transient);
	asset_files_renamed_t renamed;
	if(!AssetFilesRenameTag(temp_arena, &engine->shared_data, AssetsDir(), SUBSYSTEM(&engine->shared_data, GameplayTags), tag, new_text, &renamed))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT renamed, %s: %s", NameText(tag), renamed.reason);
		return NAME_NONE;
	}

	// Whatever shows one of the files that changed.
	EngineScanAssets(engine);
	EditorTabsAssetRenamed(editor_tabs, engine, tag, &renamed);
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	name_t level = screen_level->live.path ? NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), screen_level->live.path) : NAME_NONE;
	if(EditorReadLevelAgain(editor, engine, level, &renamed, false))
	{
		EditorNotify(editor, LogVerbosity_Log, "%s is %s now, %u file%s changed with it", NameText(tag), new_text, renamed.changed_count,
		             (renamed.changed_count == 1) ? (char*)"" : (char*)"s");
	}
	return renamed.path;
}

global_f b32
EditorDeleteTag(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t tag)
{
	if(!EditorMayUseFiles(editor, engine, editor_tabs, NameText(tag), (char*)"deleted"))
	{
		return false;
	}
	SCRATCH_ARENA(&g_memory.transient);
	name_t *users = 0;
	u32 count = 0;
	if(!AssetFilesTagUsers(temp_arena, SUBSYSTEM(&engine->shared_data, AssetRegistry), SUBSYSTEM(&engine->shared_data, StringTable), AssetsDir(), tag,
	                       &users, &count))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT deleted, %s: some file could not be looked at, and it may say it", NameText(tag));
		return false;
	}
	if(count > 0)
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT deleted, %s: %u file%s it (%s%s)", NameText(tag), count, (count == 1) ? (char*)" says" : (char*)"s say",
		             EditorFileName(NameText(users[0])), (count > 1) ? (char*)"..." : (char*)"");
		return false;
	}
	gameplay_tags_t *gameplay_tags = SUBSYSTEM(&engine->shared_data, GameplayTags);
	char reason[GAMEPLAY_TAGS_REASON_MAX];
	if(!GameplayTagsRemove(gameplay_tags, tag, reason))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT deleted, %s: %s", NameText(tag), reason);
		return false;
	}
	if(!GameplayTagsSave(gameplay_tags))
	{
		EditorNotify(editor, LogVerbosity_Error, "%s could NOT be written: see Log (F1)", gameplay_tags->path);
		return false;
	}
	EditorNotify(editor, LogVerbosity_Log, "%s deleted", NameText(tag));
	return true;
}

/** The asset gets the name written in the browser, and everything that names it changes: files, tabs and the level. */
internal_f void
EditorRenameAsset(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs, name_t path)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	char *name = EditorFileName(NameText(path));
	if(!EditorMayChangeAssetFile(editor, engine, editor_tabs, path, (char*)"renamed"))
	{
		return;
	}
	SCRATCH_ARENA(&g_memory.transient);
	asset_files_renamed_t renamed;
	if(!AssetFilesRename(temp_arena, &engine->shared_data, AssetsDir(), path, editor->browser.rename_name, &renamed))
	{
		EditorNotify(editor, LogVerbosity_Error, "NOT renamed, %s: %s", name, renamed.reason);
		return;
	}	editor->cook.b_loaded = editor->b_settings_dirty[EDITOR_SETTINGS_COOK]; // its rules and its icon may name it: read again

	EngineScanAssets(engine);
	EditorTabsAssetRenamed(editor_tabs, engine, path, &renamed);
	editor->selected_asset = renamed.path;
	if(!EditorBrowserMatches(EditorFileName(NameText(renamed.path)), editor->browser.search))
	{
		EditorBrowserClearFilters(&editor->browser); // still seen, with its new name
	}

	// The level on screen, if it is it or names it.
	name_t level = screen_level->live.path ? NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), screen_level->live.path) : NAME_NONE;
	b32 b_itself = NameEquals(level, path);
	if(!EditorReadLevelAgain(editor, engine, b_itself ? renamed.path : level, &renamed, b_itself))
	{
		return;
	}
	EditorNotify(editor, LogVerbosity_Log, "%s is %s now, %u file%s changed with it", name, EditorFileName(NameText(renamed.path)), renamed.changed_count,
	             (renamed.changed_count == 1) ? (char*)"" : (char*)"s");
}

/** The game that is given to people, in the background, from what is in the files. */
internal_f void
EditorCookGame(editor_t *editor, engine_t *engine, editor_tabs_t *editor_tabs)
{
	char *name = NameText(engine->project->file.name);
	if(!EditorMayUseFiles(editor, engine, editor_tabs, name, (char*)"cooked"))
	{
		return;
	}
	for(u32 category = 0;
		category < EDITOR_SETTINGS_TABS;
		++category)
	{
		if(editor->b_settings_dirty[category])
		{
			EditorNotify(editor, LogVerbosity_Warning, "NOT cooked, %s: save first the Settings", name);
			return;
		}
	}
	if(EngineCookGame(engine))
	{
		EditorNotify(editor, LogVerbosity_Log, "Cooking %s: you can go on working", name);
	}
}

/** The cook ended: the game shown in its folder, or why not. */
internal_f void
EditorCookFinished(editor_t *editor, engine_t *engine)
{
	if(engine->game_build.result != GameBuild_Succeeded)
	{
		EditorNotify(editor, LogVerbosity_Error, "The cook failed: see Log (F1)");
		return;
	}

	// Called as Settings > Cook says, or as the project (CookWriteExecutable).
	SCRATCH_ARENA(&g_memory.transient);
	cook_settings_t *settings = push_struct_zeroed(temp_arena, cook_settings_t);
	char settings_path[PLATFORM_MAX_PATH];
	char error[SERIALIZER_ERROR_MAX];
	name_t name = engine->project->file.name;
	if(PathsJoin(settings_path, sizeof(settings_path), AssetsDir(), (char*)COOK_SETTINGS_FILE) &&
	   CookSettingsLoad(settings, &engine->shared_data, settings_path, error) && !NameIsNone(settings->executable.name))
	{
		name = settings->executable.name;
	}
	char file[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];
	text_format(file, sizeof(file), (char*)PLATFORM_COOKED_GAME, NameText(name));
	if(PathsJoin(path, sizeof(path), EngineDir(), file) && PlatformShowInFolder(path))
	{
		EditorNotify(editor, LogVerbosity_Log, "%s is cooked: %s", NameText(name), file);
	}
	else
	{
		EditorNotify(editor, LogVerbosity_Warning, "%s is cooked, but %s could not be shown", NameText(name), file);
	}
}

global_f EDITOR_LEVEL_CHANGING(EditorLevelChanging)
{
	EditorForgetLevel(&g_editor);
}

global_f void
EditorRunLevel(engine_t *engine, editor_tabs_t *editor_tabs, editor_tab_frame_t *tab_frame, b32 b_hidden)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	editor_t *editor = &g_editor;
	f32 dt = tab_frame->dt;

	editor_frame_t frame = {};
	frame.shared_data = &engine->shared_data;
	frame.actor_manager = SUBSYSTEM(&engine->shared_data, ActorManager);
	frame.camera = g_engine_camera;
	frame.lighting = &screen_level->lighting;
	frame.game_mode = &screen_level->game_mode;
	frame.window_width = tab_frame->window_width;
	frame.window_height = tab_frame->window_height;
	frame.ui_input = tab_frame->ui_input;
	frame.b_hidden = b_hidden;
	frame.frame_number = EngineFrameNumber(engine);
	frame.b_pick_answer = RendererGetPickResult(&frame.picked_id, &frame.picked_frame);
	frame.debug_draw = EngineDebugDraw(engine);
	frame.dt = dt;
	frame.string_table = SUBSYSTEM(&engine->shared_data, StringTable);
	frame.asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	frame.level = &screen_level->live;
	frame.b_level_changing = screen_level->change.b_emptied;
	frame.b_game_reloaded = engine->b_game_reloaded;
	frame.b_game_quit = SUBSYSTEM(&engine->shared_data, GameModule)->b_quit_asked;
	if(frame.b_game_reloaded)
	{
		editor->inspected_type = NAME_NONE; // its components were as the code before had them
	}
	frame.b_game_building = (engine->game_build.process != 0);

	if(!b_hidden)
	{
		EditorTabBuildEditorUI(tab_frame, editor, &frame);
	}
	// What was picked in the menu bar, that is there whatever is in front.
	frame.b_play_stop_clicked = frame.b_play_stop_clicked || editor_tabs->b_play_stop_clicked;
	frame.b_play_cooked_clicked = frame.b_play_cooked_clicked || editor_tabs->b_play_cooked_clicked;
	frame.b_build_game_clicked = editor_tabs->b_build_clicked;
	frame.b_cook_clicked = frame.b_cook_clicked || editor_tabs->b_cook_clicked;
	b32 b_was_playing = editor->b_playing;
	EditorUpdate(editor, &frame);
	if(editor->b_playing && !b_was_playing)
	{
		// The game reads the files: what is not saved in the other tabs is not in it.
		char unsaved[EDITOR_NOTICE_MAX];
		if(EditorTabsWriteUnsaved(editor_tabs, unsaved, sizeof(unsaved)) > 0)
		{
			EditorNotify(editor, LogVerbosity_Warning, "Not saved, so the game has it as it was: %s", unsaved);
		}
	}

	if(frame.b_run_game)
	{
		// The editor's panels are on top of the game's UI: where they have the mouse, the game does not.
		engine->ui.b_game_mouse_blocked = frame.b_ui_wants_mouse;
		engine->ui.game_top = EditorTabsBottom(WINDOW_MAIN); // the menu and the tabs are over it: what it shows begins under them
		EngineGameUpdate(engine, dt);
	}
	else if(editor->b_playing && frame.b_level_changing)
	{
		EngineGameBetweenLevels(engine);
	}
	if(!editor->b_playing)
	{
		EngineGameStop(engine);
	}
	if(frame.b_game_reloaded && !frame.b_level_changing) // between two levels EditorUpdate did not look at it: next frame
	{
		engine->b_game_reloaded = false;
		EditorNotify(editor, LogVerbosity_Log, b_was_playing ? (char*)"Game reloaded: press Play" : (char*)"Game reloaded");
	}
	if(editor->game_failed_seen != SUBSYSTEM(&engine->shared_data, GameModule)->failed_count)
	{
		editor->game_failed_seen = SUBSYSTEM(&engine->shared_data, GameModule)->failed_count;
		EditorNotify(editor, LogVerbosity_Error, "New game code NOT loaded: see Log (F1)");
	}
	char *reason = 0;
	if(frame.new_shape_request != EditorNewShape_None)
	{
		char name[PLATFORM_MAX_PATH / 2];
		addon_shape_t *copy_from = EditorBrushNewShape(editor, frame.new_shape_request, name, sizeof(name));
		name_t file = EngineNewAddonShape(engine, name, copy_from, &reason);
		if(!NameIsNone(file))
		{
			EditorBrushShapeReady(editor, frame.new_shape_request, file);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT painted: %s", reason);
		}
	}
	if(frame.b_save_request)
	{
		if(EngineSaveLevel(engine, &reason))
		{
			EditorMarkSaved(editor);
			EditorNotify(editor, LogVerbosity_Log, "Saved %s", EditorFileName(screen_level->live.path));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s", reason);
		}
	}
	if(frame.b_save_level_as_request)
	{
		if(EngineSaveLevelAs(engine, editor->level_name, &reason))
		{
			EditorMarkSaved(editor);
			EditorNotify(editor, LogVerbosity_Log, "Saved as %s", EditorFileName(screen_level->live.path));
			editor->level_name[0] = 0;
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s", reason);
		}
	}
	if(frame.b_restore_level_request)
	{
		EditorApplyPlayCooked(editor, engine);
	}
	// New game code with other types: its components in memory are bytes laid out as the old ones say. The level that stays (what
	// Stop puts back, or what is being edited) is read again with the new ones, and its history goes: its commands are bytes too.
	// Between two levels it waits: the new one is still read with the old types.
	b32 b_read_again = GameModuleHasPendingData(SUBSYSTEM(&engine->shared_data, GameModule)) && !frame.b_level_changing &&
	                   !screen_level->change.b_active;
	if(b_read_again)
	{
		SCRATCH_ARENA(&g_memory.transient);
		level_desc_t *level = editor->snapshot;
		live_level_t live = editor->play_level;
		if(!frame.b_restore_level_request)
		{
			level = LevelDescCreate(temp_arena, frame.actor_manager->max_actors);
			if(level)
			{
				EditorCaptureLevel(editor, &frame, level);
			}
			else
			{
				level = editor->snapshot; // no room: the one of Play
			}
			live = screen_level->live;
		}
		editor->b_level_restoring = false;
		editor->b_level_keeps_unsaved = editor->b_dirty;
		// What the tabs have open is bytes of the old types too: as text through the change, like the level.
		buffer_t *kept = EditorTabsWriteTexts(temp_arena, editor_tabs);
		b32 b_read = EngineReadLevelWithNewGameModuleData(engine, level, &live);
		EngineScanAssets(engine); // the actor assets with the new types too
		EditorTabsReadTexts(editor_tabs, engine, kept);
		if(b_read)
		{
			EditorNotify(editor, LogVerbosity_Warning, "The game's components changed: the level was read again, undo history cleared");
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "The game's components changed and the level could NOT be read again: its file is whole. Fix the game and open the level again (see the log)");
		}
	}
	else if(frame.b_restore_level_request)
	{
		EngineRestoreLevel(engine, editor->snapshot, &editor->play_level);
	}
	else if(frame.b_new_level_request)
	{
		EngineNewLevel(engine);
		EditorNotify(editor, LogVerbosity_Log, "New level");
	}
	else if(!NameIsNone(frame.open_level_request))
	{
		char *name = EditorFileName(NameText(frame.open_level_request));
		if(!EngineRequestLevel(engine, NameText(frame.open_level_request), &reason))
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT opened, %s: %s", name, reason);
		}
		else if(screen_level->change.level->warning_count > 0)
		{
			EditorNotify(editor, LogVerbosity_Warning, "%s has unknown keys (see the log): it cannot be saved over", name);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Log, "Opened %s", name);
		}
	}
	if(frame.b_save_type_request)
	{
		name_t type = EngineSaveActorAsset(engine, EditorSelectedActor(editor), &reason);
		if(!NameIsNone(type))
		{
			EditorSetType(editor, type);
			editor->selected_asset = type; // seen at once in the browser
			editor->b_dirty = true;
			EditorNotify(editor, LogVerbosity_Log, "Saved as the type %s", EditorFileName(NameText(type)));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved as a type: %s", reason);
		}
	}
	if(frame.b_add_blueprint_request)
	{
		EditorAddBlueprint(editor, &frame, engine);
	}
	if(frame.log_copy)
	{
		if(PlatformSetClipboardText(frame.log_copy, frame.log_copy_length))
		{
			EditorNotify(editor, LogVerbosity_Log, "Log lines copied: %u", frame.log_copy_lines);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT copied: another program is using the clipboard, try again");
		}
	}
	if(frame.b_import_assets)
	{
		u32 imported = EngineImportAssets(engine);
		if(imported > 0)
		{
			EditorNotify(editor, LogVerbosity_Log, "Imported assets: %u", imported);
		}
		if(!EditorImportTexts(editor, engine, false) && (imported == 0))
		{
			EditorNotify(editor, LogVerbosity_Log, "Nothing new to import");
		}
		EditorWarnBigTextures(editor, engine);
	}
	if(frame.b_refresh_assets)
	{
		EngineScanAssets(engine);
	}
	if(frame.new_asset_type != AssetType_None)
	{
		editor_browser_t *browser = &editor->browser;
		name_t path = EditorBrowserNewAsset(&engine->shared_data, NameText(browser->folder), browser->new_name, frame.new_asset_type, &reason);
		if(!NameIsNone(path))
		{
			// Seen at once: selected, and nothing in the way.
			EngineScanAssets(engine);
			EditorBrowserClearFilters(browser);
			editor->selected_asset = path;
			browser->new_name[0] = 0;
			EditorNotify(editor, LogVerbosity_Log, "New: %s", EditorFileName(NameText(path)));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT made: %s", reason);
		}
	}
	if(!NameIsNone(frame.asset_duplicated))
	{
		name_t copy = AssetFilesDuplicate(&engine->shared_data, frame.asset_duplicated, &reason);
		if(!NameIsNone(copy))
		{
			EngineScanAssets(engine);
			editor->selected_asset = copy;
			EditorNotify(editor, LogVerbosity_Log, "New: %s", EditorFileName(NameText(copy)));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT duplicated, %s: %s", EditorFileName(NameText(frame.asset_duplicated)), reason);
		}
	}
	if(!NameIsNone(frame.asset_renamed))
	{
		EditorRenameAsset(editor, engine, editor_tabs, frame.asset_renamed);
	}
	if(!NameIsNone(frame.asset_deleted))
	{
		EditorDeleteAsset(editor, engine, editor_tabs, frame.asset_deleted);
	}
	if(frame.b_put_back)
	{
		EditorPutBackAsset(editor, engine);
	}
	if(!NameIsNone(frame.path_copied))
	{
		b32 b_copied = PlatformSetClipboardText(NameText(frame.path_copied), NameSize(frame.path_copied));
		EditorNotify(editor, b_copied ? LogVerbosity_Log : LogVerbosity_Error, b_copied ? (char*)"Copied %s" : (char*)"NOT copied: %s", NameText(frame.path_copied));
	}
	if(!NameIsNone(frame.path_shown) && !PlatformShowInFolder(NameText(frame.path_shown)))
	{
		EditorNotify(editor, LogVerbosity_Error, "%s could NOT be shown in its folder", NameText(frame.path_shown));
	}
	if(!NameIsNone(frame.asset_opened) && !frame.b_open_level_clicked)
	{
		EditorTabsAskOpen(editor_tabs, frame.asset_opened, frame.b_open_in_window, frame.asset_opened_by, frame.asset_opened_node);
	}
	if(!NameIsNone(frame.references_asked))
	{
		EditorTabsAskReferences(editor_tabs, frame.references_asked);
	}
	EditorReloadAnimations(editor, engine, dt);
	EditorReloadTexts(editor, engine, dt);
	EditorNotifyTrace(editor, &engine->trace);
	if(frame.b_build_game_request && EngineBuildGame(engine))
	{
		EditorNotify(editor, LogVerbosity_Log, "Building the game...");
	}
	if(frame.b_cook_clicked)
	{
		EditorCookGame(editor, engine, editor_tabs);
	}
	// One finished (EngineBeginFrame looks every frame): its output is in the log. If it went well the reload says so,
	// when the new code is really in.
	if(editor->game_builds_seen != engine->game_build.finished_count)
	{
		editor->game_builds_seen = engine->game_build.finished_count;
		if(engine->game_build.b_cook)
		{
			EditorCookFinished(editor, engine);
		}
		else if(engine->game_build.result != GameBuild_Succeeded)
		{
			EditorNotify(editor, LogVerbosity_Error, "Game build failed: see Log (F1)");
		}
	}
	engine->quit.b_armed = EditorUpdateQuitWarning(editor, engine->quit.b_armed);
	engine->quit.b_unsaved_changes = editor->b_dirty;
	engine->quit.b_keyboard_captured = frame.b_ui_wants_keyboard || (editor->place_state != EditorPlace_None) || // Esc cancels
		editor->b_mode_busy; // and does not quit in the middle of what the mode does (a stroke)

	if(!b_hidden)
	{
		EditorTabShowEntities(tab_frame, &frame, frame.b_run_game ? 0 : frame.camera);
	}
}

#endif // WITH_EDITOR
