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
	{ LogVerbosity_Error,   7.0f, UI_COLOR(255, 95, 95, 255)   },
	{ LogVerbosity_Warning, 5.0f, UI_COLOR(255, 210, 90, 255)  },
	{ LogVerbosity_Log,     2.0f, UI_COLOR(110, 200, 120, 255) },
	{ LogVerbosity_Verbose, 2.0f, UI_COLOR(150, 150, 160, 255) },
};
static_assert((ArrayCount(k_editor_notices)) == LogVerbosity_Num, "One entry per verbosity, in enum order");

global_f void
EditorNoticeSet(editor_notice_t *notice, u32 verbosity, char *format, va_list args)
{
	text_format_args(notice->text, sizeof(notice->text), format, args);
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

global_f void
EditorNoticeDraw(editor_notice_t *notice, ui_state_t *ui, f32 dt, ui_draw_list_t *draw, font_t *font, f32 left, f32 right,
                 f32 bottom)
{
	if(notice->seconds_left <= 0.0f)
	{
		return;
	}

	f32 fade = notice->seconds_left / EDITOR_NOTICE_FADE_SECONDS;
	fade = (fade < 1.0f) ? fade : 1.0f;
	// A slow frame (saving, loading) does not take the notice's time with it.
	notice->seconds_left -= (dt < 0.1f) ? dt : 0.1f;

	u32 length = cstr_size(notice->text);
	f32 padding = 10.0f;
	f32 width = FontTextWidth(font, notice->text, length) + 2.0f * padding;
	f32 height = FontLineHeight(font) + padding;
	if(right - left < width)
	{
		left = 0.0f;
		right = ui->input.window_width;
	}
	f32 x = F32Floor((left + right - width) * 0.5f);
	x = (x > 0.0f) ? x : 0.0f; // wider than the window: the end is what is cut
	f32 y = F32Floor(bottom - height);

	ui_theme_t *theme = &ui->theme;
	ui_rect_t window = { 0.0f, 0.0f, ui->input.window_width, ui->input.window_height };
	ui_rect_t border = { x, y, x + width, y + height };
	ui_rect_t inside = { border.x0 + 1.0f, border.y0 + 1.0f, border.x1 - 1.0f, border.y1 - 1.0f };
	UIDrawSetClip(draw, window);
	UIDrawRect(draw, border, EditorFadeColor(k_editor_notices[notice->verbosity].color, fade));
	UIDrawRect(draw, inside, EditorFadeColor(theme->title_background | 0xFF000000, fade));
	FontEmit(draw, font, x + padding, y + padding * 0.5f, notice->text, length, EditorFadeColor(theme->text, fade));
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

	editor->b_type_discard_armed = false; // there is something new to lose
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
	editor->b_type_discard_armed = false;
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

internal_f f32
EditorSnap(f32 value)
{
	return F32Floor(value / EDITOR_SNAP + 0.5f) * EDITOR_SNAP;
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
EditorStateInit(editor_t *editor, level_desc_t *snapshot, editor_command_t *history, editor_command_t *type_history)
{
	editor->b_changed = false;
	editor->shared_data = 0;
	editor->actor_manager = 0;
	editor->lighting = 0;
	editor->b_lighting_changed = false;
	editor->lighting_before = LightingDefault();
	editor->game_mode = 0;
	editor->b_game_mode_changed = false;
	editor->game_mode_before = NAME_NONE;
	editor->history = {};
	editor->history.entries = history;
	editor->level_history = {};
	editor->type_commands = type_history;
	editor->type_path = NAME_NONE;
	editor->type_actor = ACTOR_HANDLE_NONE;
	editor->type_previous_selected = ACTOR_HANDLE_NONE;
	editor->notice = {};
	editor->b_quit_warned = false;
	editor->b_log_open = false;
	editor->b_settings_open = false;
	editor->settings_category = ConfigCategory_Engine;
	editor->b_settings_dirty = false;
	editor->b_log_follow = true;
	editor->log_last_line = 0;
	editor->log_first_line = 0;
	editor->b_log_selected = false;
	editor->log_select_from = 0;
	editor->log_select_to = 0;
	editor->log_category = LogCategory_EngineNum;
	editor->log_verbosity = LogVerbosity_Verbose;
	editor->b_type_discard_armed = false;
	editor->b_dirty = false;
	editor->ui = {};
	editor->b_ui_ready = false;
	editor->b_playing = false;
	editor->snapshot = snapshot;
	editor->play_level = {};
	editor->b_level_changed_in_play = false;
	editor->b_level_restoring = false;
	editor->b_level_keeps_unsaved = false;
	editor->level_name[0] = 0;
	editor->selected = ACTOR_HANDLE_NONE;
	editor->isolated = ACTOR_HANDLE_NONE;
	editor->selected_asset = NAME_NONE;
	for(u32 idx = 0;
		idx < AssetType_Num;
		++idx)
	{
		editor->asset_category_open[idx] = (idx == AssetType_Actor); // the ones that are placed; the rest, folded
	}
	editor->pending_click_frame = 0;
	editor->place_state = EditorPlace_None;
	editor->place_actor = ACTOR_HANDLE_NONE;
	editor->mode = EditorMode_Select;
	editor->b_mode_busy = false;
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

/** P: Play saves the level as it is and hands the frames to the game; Stop puts it back: each actor as it
 * was (LevelActorApply) and the camera. If the game went to another level, or created or destroyed actors, the engine makes
 * them all again from the copy (b_restore_level_request). */
internal_f void
EditorTogglePlay(editor_t *editor, editor_frame_t *frame)
{
	if(!editor->b_playing)
	{
		EditorIsolate(editor, frame, false); // the game sees the whole level
		EditorHistoryFlush(editor); // an edit in progress is recorded before the game runs
		if(!LevelCapture(frame->actor_manager, frame->camera, frame->lighting, frame->game_mode ? *frame->game_mode : NAME_NONE, editor->snapshot))
		{
			LOG(LogEditor, Error, "Could not save the level for Play, still editing");
			EditorNotify(editor, LogVerbosity_Error, "Cannot play: the level could not be kept to restore it (see the log)");
			return;
		}
		editor->play_level = frame->level ? *frame->level : live_level_t{};
		editor->b_level_changed_in_play = false;
		editor->b_playing = true;
		editor->select.drag_axis = GizmoAxis_None;
		editor->pending_click_frame = 0;
		editor->select.hot_axis = GizmoAxis_None;
		LOG(LogEditor, Log, "Play");
		return;
	}

	editor->b_playing = false;
	// The ones the game spawned are not the level's: not in the copy, and destroyed when the game stops, right after this.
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
	if(editor->b_level_changed_in_play || (count != editor->snapshot->actor_count))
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
	EditorDrawText(ui, name, cstr_size(name));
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
		if((member->meta_type == MetaType_name_t) || (member->meta_type == MetaType_soft_asset_t))
		{
			name_t name = *(name_t*)value; // a soft asset is its path
			EditorDrawReadOnlyRow(ui, member->name, NameIsNone(name) ? (char*)"(none)" : NameText(name));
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
			type_definition *member_type = ReflectionFindType(member->meta_type);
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


/** The "<" button next to an asset property: assigns the asset selected in the Assets panel, if it is of the type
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
	u32 length = EditorAppend(key, 0, sizeof(key), "<###use_");
	length = EditorAppend(key, length, sizeof(key), member_name);
	key[length] = 0;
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

/** An asset property as a dropdown: shows the current asset's file name (the whole path if it is not a known asset)
 * and lists the assets of its type by file name. Returns true if another one was picked (*slot = its path). */
internal_f b32
EditorDrawAssetDropdown(ui_state_t *ui, char *member_name, u32 asset_type, editor_property_context_t *context,
                        name_t *slot)
{
	asset_t *current = context->asset_registry ? AssetRegistryFind(context->asset_registry, *slot) : 0;
	char *shown = current ? current->name : (NameIsNone(*slot) ? (char*)"(none)" : NameText(*slot));
	if(!UIDropdownBegin(ui, member_name, shown, cstr_size(shown)))
	{
		return false;
	}

	b32 b_changed = false;
	b32 b_any = false;
	if(context->asset_registry)
	{
		for(u32 idx = 0;
			idx < context->asset_registry->count;
			++idx)
		{
			asset_t *asset = &context->asset_registry->assets[idx];
			if(asset->type != asset_type)
			{
				continue;
			}
			b_any = true;
			// "name###path": shown by file name, keyed by path (two folders can have the same file name).
			char item[PLATFORM_MAX_PATH * 2];
			u32 length = EditorAppend(item, 0, sizeof(item), asset->name);
			length = EditorAppend(item, length, sizeof(item), "###");
			length = EditorAppend(item, length, sizeof(item), NameText(asset->path));
			item[length] = 0;
			if(UIDropdownItem(ui, item, NameEquals(asset->path, *slot)) && !NameEquals(asset->path, *slot))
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

/** A soft asset (asset_types.h) as a dropdown: it does not know its class (whoever loads it does), so it lists every asset of the
 * project, a title for each class (the registry is sorted by class). Shows the current one's file name (the whole path if it is not a
 * known asset). Returns true if another one was picked, or (none). */
internal_f b32
EditorDrawSoftAssetDropdown(ui_state_t *ui, char *member_name, editor_property_context_t *context, soft_asset_t *slot)
{
	asset_t *current = context->asset_registry ? AssetRegistryFind(context->asset_registry, slot->path) : 0;
	char *shown = current ? current->name : (NameIsNone(slot->path) ? (char*)"(none)" : NameText(slot->path));
	if(!UIDropdownBegin(ui, member_name, shown, cstr_size(shown)))
	{
		return false;
	}

	b32 b_changed = false;
	if(UIDropdownItem(ui, "(none)###none", NameIsNone(slot->path)) && !NameIsNone(slot->path))
	{
		slot->path = NAME_NONE;
		b_changed = true;
	}
	u32 last_type = AssetType_None;
	for(u32 idx = 0;
		context->asset_registry && (idx < context->asset_registry->count);
		++idx)
	{
		asset_t *asset = &context->asset_registry->assets[idx];
		asset_type_desc_t *type = AssetTypeDesc(asset->type);
		if(!type || (asset->type == AssetType_None))
		{
			continue;
		}
		if(asset->type != last_type)
		{
			last_type = asset->type;
			ui_box_t *title = UIBuildBox(ui, UIBoxFlag_DrawText, "");
			UIBoxSetText(ui, title, type->name, cstr_size(type->name));
			title->text_color = ui->theme.text_weak;
		}
		// "name###path": shown by file name, keyed by path (two folders can have the same file name).
		char item[PLATFORM_MAX_PATH * 2];
		u32 length = EditorAppend(item, 0, sizeof(item), "   ");
		length = EditorAppend(item, length, sizeof(item), asset->name);
		length = EditorAppend(item, length, sizeof(item), "###");
		length = EditorAppend(item, length, sizeof(item), NameText(asset->path));
		item[length] = 0;
		if(UIDropdownItem(ui, item, NameEquals(asset->path, slot->path)) && !NameEquals(asset->path, slot->path))
		{
			slot->path = asset->path;
			b_changed = true;
		}
	}
	UIDropdownEnd(ui);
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

/** A reflected enum as a dropdown of its names. Returns true if another one was picked. */
internal_f b32
EditorDrawEnumDropdown(ui_state_t *ui, char *member_name, type_definition *type, u32 *value)
{
	static_assert(sizeof(enum_addon_effect) == sizeof(u32), "The enums reflected in components are u32");
	char *shown = "?";
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx); // in an enum, its offset is the value
		if((u32)member->offset == *value)
		{
			shown = EditorEnumShownName(member->name);
		}
	}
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
		b32 b_current = ((u32)member->offset == *value);
		if(UIDropdownItem(ui, name, b_current) && !b_current)
		{
			*value = (u32)member->offset;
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

/** Edits the reflected properties of a struct in place: f32 with UIDragNumber (drag or type), integers the same way (kept
 * whole and inside their type), name_t with
 * UITextField (typed; the accepted text goes through the string table, empty is refused: every string property
 * today is a file) and, if the property is an asset, a "<" button that assigns the selected asset; nested structs
 * recursively; a soft asset as a dropdown of every asset. Returns true if something changed this frame. */
global_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data, font_t *mono_font, editor_property_context_t *context);

/** One value of a reflected type, editable in place: a member, or an element of an array. label: what it is called on screen (and its key);
 * property_name: the member it is (an element: its array's), for the asset properties of a component. True if it changed. */
internal_f b32
EditorDrawEditableValue(ui_state_t *ui, char *label, char *property_name, u32 meta_type, void *value, font_t *mono_font,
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
				// exist gets in), or the "<" button with the one selected in the Assets panel.
				UIRowBegin(ui, "");
				if(EditorDrawAssetDropdown(ui, label, asset_type, context, slot))
				{
					b_changed = true;
				}
				if(EditorDrawUseAssetButton(ui, label, asset_type, context, slot))
				{
					b_changed = true;
				}
				UIRowEnd(ui);
				return b_changed;
			}

			char *text = NameText(*slot);
			ui_signal_t signal = UITextField(ui, label, text, cstr_size(text));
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
		UIPushFont(ui, mono_font);
		UIDragNumber(ui, label, (f32*)value, EDITOR_UI_VALUE_PER_PIXEL, EDITOR_SNAP);
		UIPopFont(ui);
		if(before != *(f32*)value)
		{
			b_changed = true;
		}
	}
	else if(EditorFindIntegerType(meta_type))
	{
		UIPushFont(ui, mono_font);
		if(EditorDragInteger(ui, label, EditorFindIntegerType(meta_type), value))
		{
			b_changed = true;
		}
		UIPopFont(ui);
	}
	else
	{
		type_definition *member_type = ReflectionFindType(meta_type);
		if(meta_type == MetaType_soft_asset_t)
		{
			if(EditorDrawSoftAssetDropdown(ui, label, context, (soft_asset_t*)value))
			{
				b_changed = true;
			}
		}
		else if(meta_type == MetaType_buffer_t)
		{
			// Raw memory (a list of an asset of the game: its tool edits it as a list), not a field.
		}
		else if(member_type && (member_type->flags & TypeFlag_IsStruct))
		{
			UIColumnBegin(ui, label);
			EditorDrawText(ui, label, cstr_size(label));
			if(meta_type == MetaType_light_color_t)
			{
				// Seen, not only its numbers; a click opens the picker.
				static_assert(sizeof(light_color_t) == 3 * sizeof(f32), "r, g, b: what UIColorButton takes");
				UIRowBegin(ui, "");
				UISpacer(ui, 4.0f); // in line with the labels
				if(UIColorButton(ui, "###color_picker", (f32*)value))
				{
					b_changed = true;
				}
				UIRowEnd(ui);
			}
			if(EditorDrawEditableProperties(ui, meta_type, value, mono_font, context))
			{
				b_changed = true;
			}
			UIColumnEnd(ui);
		}
		else if(member_type && (member_type->flags & TypeFlag_IsEnum))
		{
			if(EditorDrawEnumDropdown(ui, label, member_type, (u32*)value))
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
EditorDrawEditableArray(ui_state_t *ui, member_definition *member, void *struct_data, font_t *mono_font, editor_property_context_t *context)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!element_type)
	{
		return false;
	}
	u8 *elements = (u8*)struct_data + member->offset;
	u32 used = SerializerArrayUsed(member, struct_data);

	// Its name and how full it is.
	b32 b_changed = false;
	UIColumnBegin(ui, member->name);
	char title[128];
	text_format(title, sizeof(title), (char*)"%s (%u/%u)", member->name, used, member->array_count);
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
		if(EditorDrawEditableValue(ui, label, member->name, member->meta_type, element, mono_font, context))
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
	SCRATCH_ARENA(&g_memory.transient);
	u8 *held = (u8*)push_size(temp_arena, element_type->size);
	u32 swap_a = (move_up < used) ? (move_up - 1) : move_down;
	if(swap_a < used)
	{
		u8 *a = elements + (u64)swap_a * element_type->size;
		u8 *b = a + element_type->size;
		bytes_copy(held, a, element_type->size);
		bytes_copy(a, b, element_type->size);
		bytes_copy(b, held, element_type->size);
		b_changed = true;
	}
	if(remove < used)
	{
		for(u32 idx = remove;
			idx + 1 < used;
			++idx)
		{
			bytes_copy(elements + (u64)idx * element_type->size, elements + (u64)(idx + 1) * element_type->size, element_type->size);
		}
		bytes_set(elements + (u64)(used - 1) * element_type->size, 0, element_type->size);
		b_changed = true;
	}
	return b_changed;
}

global_f b32
EditorDrawEditableProperties(ui_state_t *ui, u32 meta_type, void *data, font_t *mono_font,
                             editor_property_context_t *context)
{
	type_definition *type = ReflectionFindType(meta_type);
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

		// An array, as a list (unless whoever draws edits them elsewhere: the Data Asset Inspector, on its left). Pointers are not edited.
		if(member->flags & MemberFlag_IsArray)
		{
			if(!context->b_skip_arrays && EditorDrawEditableArray(ui, member, data, mono_font, context))
			{
				b_changed = true;
			}
			continue;
		}
		if(member->flags & MemberFlag_IsPointer)
		{
			continue;
		}
		if(EditorDrawEditableValue(ui, member->name, member->name, member->meta_type, value, mono_font, context))
		{
			b_changed = true;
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
	char *name = NameIsNone(actor->name) ? 0 : NameText(actor->name);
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
		char *separator = (idx == 0) ? (char*)"  " : (char*)", ";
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
	// At most EDITOR_UI_LIST_MAX_SHARE of the window: the Assets panel goes below it.
	f32 bottom = EDITOR_UI_MARGIN + (f32)frame->window_height * EDITOR_UI_LIST_MAX_SHARE;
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
	UIRowEnd(ui);
	UISeparator(ui);

	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, frame->actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(frame->actor_manager, alive[idx]);
		char key[32];
		EditorNumberedKey(key, sizeof(key), "list_actor_", actor->id);
		u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
		ui_box_t *row = UIBuildBox(ui, flags, key);
		row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);

		char label[128];
		u32 length = EditorActorLabel(actor, label, sizeof(label));
		UIBoxSetText(ui, row, label, length);

		b32 b_selected = (actor == EditorSelectedActor(editor));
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

global_f void
EditorForgetLevel(editor_t *editor)
{
	if(!NameIsNone(editor->type_path))
	{
		editor->history = editor->level_history;
		editor->type_path = NAME_NONE;
		editor->type_actor = ACTOR_HANDLE_NONE;
		editor->type_previous_selected = ACTOR_HANDLE_NONE;
		editor->b_type_discard_armed = false;
	}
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

/* The Settings panel (config.h): a tab per category, its file copy edited with its reflection (in its range), what waits for a
 * restart, and Save (the file, and its Live fields at once). */
internal_f void
EditorBuildSettings(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, font_t *mono_font)
{
	config_t *config = SUBSYSTEM(frame->shared_data, Config);
	if(!config)
	{
		UILabel(ui, "No configuration");
		return;
	}
	UIRowBegin(ui, "");
	for(u32 category = 0;
		category < ConfigCategory_Num;
		++category)
	{
		char key[48];
		text_format(key, sizeof(key), (char*)"%s###settings_tab_%u", config->categories[category].name, category);
		ui_signal_t tab = UIButton(ui, key);
		if(category == editor->settings_category)
		{
			tab.box->text_color = ui->theme.accent;
		}
		if(tab.b_clicked && (category != editor->settings_category))
		{
			editor->settings_category = category;
			editor->b_settings_dirty = false;
		}
	}
	UIRowEnd(ui);

	config_category_t *it = &config->categories[editor->settings_category];
	if(!it->running || !it->file)
	{
		UILabel(ui, "The game declares no settings (GameConfig)");
		return;
	}
	// Save and what waits for a restart first: seen without scrolling down the fields.
	b32 b_can_save = editor->b_settings_dirty && (it->path[0] != 0);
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
	else if(editor->b_settings_dirty)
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
	editor_property_context_t context = {};
	context.string_table = &config->string_table; // its texts are the config's
	if(EditorDrawEditableProperties(ui, it->meta_type, it->file, mono_font, &context))
	{
		ConfigClamp(config, editor->settings_category, it->file);
		editor->b_settings_dirty = true;
	}
	UIColumnEnd(ui);
	if(save.b_clicked && b_can_save)
	{
		if(ConfigSave(config, editor->settings_category, &g_memory.transient))
		{
			ConfigApplyLive(config, editor->settings_category);
			editor->b_settings_dirty = false;
			EditorNotify(editor, LogVerbosity_Log, "Saved %s", it->path);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s could not be written", it->path);
		}
	}
}

/* What the Assets panel's Edit does with an asset of each class. */
enum enum_editor_asset_edit
{
	EditorAssetEdit_None,      // nothing: it is not edited from here (a mesh or a texture: from its file; what is painted: with the brush)
	EditorAssetEdit_ActorType, // the actor's edit view: a temporary actor, alone (EditorTypeBegin)
	EditorAssetEdit_OpenLevel, // opened as the level (Open)
	EditorAssetEdit_Tool,      // in its tool: another window and process (EditorOpenTool)
};

struct editor_asset_edit_desc_t
{
	u32 asset_type; // enum_asset_type
	u32 edit;       // enum_editor_asset_edit
	u32 tool;       // enum_editor_tool, with EditorAssetEdit_Tool
};

/* The engine's classes. The ones added after them (what the game declares) are Data Assets: the Data Asset Inspector (EditorAssetEdit). */
static const editor_asset_edit_desc_t k_editor_asset_edits[] =
{
	{ AssetType_None,       EditorAssetEdit_None,      EditorTool_None      },
	{ AssetType_Actor,      EditorAssetEdit_ActorType, EditorTool_None      },
	{ AssetType_Mesh,       EditorAssetEdit_None,      EditorTool_None      },
	{ AssetType_Texture,    EditorAssetEdit_None,      EditorTool_None      },
	{ AssetType_AddonShape, EditorAssetEdit_None,      EditorTool_None      },
	{ AssetType_Animation,  EditorAssetEdit_Tool,      EditorTool_Animation },
	{ AssetType_Widget,     EditorAssetEdit_Tool,      EditorTool_Widget    },
	{ AssetType_Level,      EditorAssetEdit_OpenLevel, EditorTool_None      },
};
static_assert((ArrayCount(k_editor_asset_edits)) == AssetType_Num, "One row per class of asset of the engine, in enum order");

/** What Edit does with an asset of this class: its row, or for a Data Asset (b_data_asset) the Data Asset Inspector. */
internal_f editor_asset_edit_desc_t
EditorAssetEdit(u32 asset_type)
{
	if(asset_type < AssetType_Num)
	{
		return k_editor_asset_edits[asset_type];
	}
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	editor_asset_edit_desc_t asset_edit = { asset_type, EditorAssetEdit_None, EditorTool_None };
	if(asset_type_desc && asset_type_desc->b_data_asset)
	{
		asset_edit.edit = EditorAssetEdit_Tool;
		asset_edit.tool = EditorTool_DataAsset;
	}
	return asset_edit;
}

/** The Assets panel, below the Actors one (top = where that one ended last frame): one foldable header per asset type
 * ("> Meshes (12)"), its assets by file name; a click selects one. Refresh scans again. What
 * does not fit scrolls. Returns the panel box. */
internal_f ui_box_t*
EditorBuildAssetsPanel(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, f32 top)
{
	// Down to the bottom of the window at most.
	f32 bottom = (f32)frame->window_height - EDITOR_UI_MARGIN;
	if(bottom < top + 1.0f)
	{
		bottom = top + 1.0f;
	}
	ui_rect_t rect = { EDITOR_UI_MARGIN, top, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, bottom };
	ui_box_t *contents = UIPanelBegin(ui, "Assets", rect);

	UIRowBegin(ui, "");
	if(UIButton(ui, "Refresh").b_clicked)
	{
		frame->b_refresh_assets = true;
	}
	UISpacer(ui, 4.0f);
	if(UIButton(ui, "Import").b_clicked)
	{
		frame->b_import_assets = true;
	}
	UISpacer(ui, 4.0f);
	// What Edit does with the selected one: its class says (k_editor_asset_edits). While a type is edited, nothing else opens in this
	// window (a tool is a window of its own: it can).
	asset_t *selected_asset = !NameIsNone(editor->selected_asset) ? AssetRegistryFind(frame->asset_registry, editor->selected_asset) : 0;
	editor_asset_edit_desc_t asset_edit = EditorAssetEdit(selected_asset ? selected_asset->type : AssetType_None);
	b32 b_editing_type = !NameIsNone(editor->type_path);
	b32 b_can_edit = (asset_edit.edit == EditorAssetEdit_Tool) || ((asset_edit.edit != EditorAssetEdit_None) && !b_editing_type);
	b32 b_open = (asset_edit.edit == EditorAssetEdit_OpenLevel);
	ui_signal_t edit = UIButton(ui, b_open ? (char*)"Open###asset_open" : (char*)"Edit###asset_open");
	if(!b_can_edit)
	{
		edit.box->text_color = ui->theme.text_weak;
	}

	// Clicked: what EditorUpdate and EditorRunFrame do with it.
	if(edit.b_clicked && b_can_edit)
	{
		if(asset_edit.edit == EditorAssetEdit_ActorType)
		{
			frame->b_edit_type_clicked = true;
		}
		else if(asset_edit.edit == EditorAssetEdit_OpenLevel)
		{
			frame->b_open_level_clicked = true;
		}
		else
		{
			frame->edit_in_tool = selected_asset->path;
		}
	}
	UIRowEnd(ui);
	UISeparator(ui);

	asset_registry_t *asset_registry = frame->asset_registry;
	u32 first = 0;
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		// The assets are sorted by type: this type's are [first, end).
		u32 end = first;
		while((end < asset_registry->count) && (asset_registry->assets[end].type == type))
		{
			++end;
		}

		// Two parts: the kinds of actor, which are placed in the level, and what they are made of.
		if(type == AssetType_Actor + 1)
		{
			UISeparator(ui);
			UILabel(ui, "Resources");
		}

		asset_type_desc_t *desc = AssetTypeDesc(type);
		b32 b_open = editor->asset_category_open[type];
		char header[64];
		u32 length = EditorAppend(header, 0, sizeof(header), b_open ? (char*)"v " : (char*)"> ");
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
				asset_t *asset = &asset_registry->assets[idx];
				// Keyed by the path: the same row after a Refresh, whatever its index.
				char row_key[PLATFORM_MAX_PATH + 16];
				u32 key_length = EditorAppend(row_key, 0, sizeof(row_key), "###asset_");
				key_length = EditorAppend(row_key, key_length, sizeof(row_key), NameText(asset->path));
				row_key[key_length] = 0;
				ui_box_t *row = UIBuildBox(ui, flags, row_key);
				row->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
				char label[PLATFORM_MAX_PATH];
				u32 label_length = EditorAppend(label, 0, sizeof(label), "  ");
				label_length = EditorAppend(label, label_length, sizeof(label), asset->name);
				UIBoxSetText(ui, row, label, label_length);

				b32 b_selected = (NameEquals(asset->path, editor->selected_asset));
				row->background_color = b_selected ? ui->theme.title_background : ui->theme.panel_background;
				row->text_color = b_selected ? ui->theme.accent : ui->theme.text;
				ui_signal_t signal = UISignalFromBox(ui, row);
				if(signal.b_clicked)
				{
					frame->asset_clicked = asset->path;
				}
				if(signal.b_drag_started && (type == AssetType_Actor))
				{
					frame->asset_dragged = asset->path;
				}
			}
		}
		first = end;
	}

	UIPanelEnd(ui);
	return contents->parent;
}

struct editor_log_verbosity_desc_t
{
	u32 verbosity;
	char *filter_name;  // in the Show list: this one and the more serious ones
	u32 color;          // 0 = the theme's text
};

static const editor_log_verbosity_desc_t k_editor_log_verbosities[] =
{
	{ LogVerbosity_Error,   "Errors",            UI_COLOR(255, 95, 95, 255)   },
	{ LogVerbosity_Warning, "Errors, warnings",  UI_COLOR(255, 210, 90, 255)  },
	{ LogVerbosity_Log,     "All but verbose",   0                            },
	{ LogVerbosity_Verbose, "All",               UI_COLOR(150, 150, 160, 255) },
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
	char *category = b_all ? (char*)"All" : LogCategoryDesc(editor->log_category)->name;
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
			if(UIDropdownItem(ui, LogCategoryDesc(idx)->name, idx == editor->log_category))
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
		EditorNumberedKey(key, sizeof(key), "log_row_", row);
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
			length = text_format(text, sizeof(text), "[%s] %s", LogCategoryDesc(line.category)->name, line.text);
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
/** The rules the level is played with: one of the game's modes (GameModuleData, game_mode.h), by name, or the game's default. A name
 * the game does not have (it was renamed) is shown as it is: Play uses the default then. */
internal_f void
EditorBuildGameModeDropdown(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	if(!frame->game_mode)
	{
		return;
	}
	UISeparator(ui);
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(frame->shared_data, GameModeManager);
	char *default_name = GameModeManagerModeName(game_mode_manager, GameModeManagerDefaultMode(game_mode_manager));
	char default_text[64];
	text_format(default_text, sizeof(default_text), "Default (%s)", default_name ? default_name : "none");
	name_t now = *frame->game_mode;
	char *shown = !NameIsNone(now) ? NameText(now) : default_text;
	if(!UIDropdownBegin(ui, "Game mode###level_game_mode", shown, cstr_size(shown)))
	{
		return;
	}
	b32 b_chosen = false;
	name_t chosen = now;
	if(UIDropdownItem(ui, default_text, NameIsNone(now)))
	{
		chosen = NAME_NONE;
		b_chosen = true;
	}
	for(u32 idx = 0;
		idx < GameModeManagerModeCount(game_mode_manager);
		++idx)
	{
		char *name = GameModeManagerModeName(game_mode_manager, GameModeManagerModeAt(game_mode_manager, idx));
		b32 b_now = !NameIsNone(now) && cstr_compare(NameText(now), name);
		if(UIDropdownItem(ui, name, b_now) && frame->string_table)
		{
			chosen = NameFromText(frame->string_table, name);
			b_chosen = true;
		}
	}
	UIDropdownEnd(ui);
	if(b_chosen && (!NameEquals(chosen, now)))
	{
		if(!editor->b_game_mode_changed)
		{
			editor->game_mode_before = now;
			editor->b_game_mode_changed = true;
		}
		*frame->game_mode = chosen;
	}
}

/** With nothing selected the Inspector shows the level: its file, New level, and a name to save it as another one. */
internal_f void
EditorBuildLevelInspector(editor_t *editor, editor_frame_t *frame, ui_state_t *ui, font_t *mono_font)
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
	// The light of the level that comes from nowhere: at 1 1 1 everything is seen as it is painted.
	UISeparator(ui);
	UILabel(ui, "Lighting");
	lighting_t before = *frame->lighting;
	editor_property_context_t context = {};
	UIColumnBegin(ui, "level_lighting");
	if(EditorDrawEditableProperties(ui, MetaType_lighting_t, frame->lighting, mono_font, &context))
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
internal_f ui_input_t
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
	input.b_ctrl = IsKeyPressed(InputKey_Ctrl);
	input.text = InputText(&input.text_count);
	input.b_enter_pressed = IsKeyJustPressed(InputKey_Enter);
	input.b_escape_pressed = IsKeyJustPressed(InputKey_Escape);
	input.window_width = (f32)window_width;
	input.window_height = (f32)window_height;
	input.wheel = InputMouseWheel();
	return input;
}

global_f void
EditorBuildUI(editor_t *editor, editor_frame_t *frame, ui_draw_list_t *draw, font_t *font, font_t *mono_font)
{
	TRACE(EditorBuildUI);
	frame->b_ui_wants_mouse = false;
	frame->b_play_stop_clicked = false;
	frame->b_isolate_clicked = false;
	frame->b_save_type_clicked = false;
	frame->b_ui_wants_keyboard = false;
	frame->list_clicked = 0;
	frame->b_duplicate_clicked = false;
	frame->b_delete_clicked = false;
	frame->asset_clicked = NAME_NONE;
	frame->asset_dragged = NAME_NONE;
	frame->b_log_clicked = false;
	frame->open_tool = EditorTool_None;
	frame->edit_in_tool = NAME_NONE;
	frame->open_data_asset_type = AssetType_None;
	frame->b_build_game_clicked = false;
	frame->log_copy = 0;
	frame->log_copy_length = 0;
	frame->log_copy_lines = 0;
	frame->b_edit_type_clicked = false;
	frame->b_open_level_clicked = false;
	frame->b_new_level_clicked = false;
	frame->b_save_level_as_clicked = false;
	frame->b_save_edited_type_clicked = false;
	frame->b_leave_type_clicked = false;
	frame->b_ui_had_keyboard = false;
	frame->b_mouse_over_panels = false;
	frame->b_refresh_assets = false;
	frame->b_import_assets = false;
	frame->b_new_clicked = false;
	frame->b_new_player_start_clicked = false;
	frame->remove_component_plus_one = 0;
	frame->add_component_type = ComponentType_None;
	frame->mode_clicked_plus_one = 0;
	frame->b_unique_shape_clicked = false;
	if(!editor->b_ui_ready || !draw || !font || !mono_font || (frame->window_width == 0) ||
		(frame->window_height == 0))
	{
		return;
	}

	ui_input_t input = EditorUIInput(frame->window_width, frame->window_height);

	ui_state_t *ui = &editor->ui;
	frame->b_ui_had_keyboard = UIWantsKeyboard(ui);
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
	ui_box_t *contents = UIPanelBegin(ui, "Inspector", panel_rect);
	ui_box_t *panel = contents->parent;
	UIRowBegin(ui, "");
	if(editor->b_playing)
	{
		frame->b_play_stop_clicked = UIButton(ui, "Stop###play_stop").b_clicked;
	}
	else
	{
		ui_signal_t play = UIButton(ui, "Play###play_stop");
		if(!NameIsNone(editor->type_path))
		{
			play.box->text_color = ui->theme.text_weak;
		}
		frame->b_play_stop_clicked = play.b_clicked && NameIsNone(editor->type_path);
	}
	UISpacer(ui, 4.0f);
	frame->b_log_clicked = UIButton(ui, "Log (F1)###log_toggle").b_clicked;
	UISpacer(ui, 4.0f);
	if(frame->b_game_building)
	{
		ui_signal_t building = UIButton(ui, "Building...###build_game");
		building.box->text_color = ui->theme.text_weak;
	}
	else
	{
		frame->b_build_game_clicked = UIButton(ui, "Build game (F10)###build_game").b_clicked;
	}
	UISpacer(ui, 4.0f);
	ui_signal_t tools = UIButton(ui, "Tools###tools");
	if(tools.b_clicked)
	{
		UIPopupOpen(ui, tools.box->key);
	}
	UIRowEnd(ui);
	// Wider than its button, to the left: on the right the window ends.
	ui_rect_t tools_anchor = tools.box->rect;
	tools_anchor.x0 = tools_anchor.x1 - EDITOR_UI_TOOLS_WIDTH;
	if(UIPopupBegin(ui, tools.box->key, tools_anchor))
	{
		// The configuration, here in the editor (it changes the engine that runs); the tools below, each a window of its own.
		if(UIDropdownItem(ui, editor->b_settings_open ? (char*)"Close settings###settings" : (char*)"Settings###settings", false))
		{
			editor->b_settings_open = !editor->b_settings_open;
		}
		for(u32 tool = EditorTool_None + 1;
			tool < EditorTool_Num;
			++tool)
		{
			if(tool == EditorTool_DataAsset)
			{
				continue; // one entry per class of Data Asset, below
			}
			if(UIDropdownItem(ui, EditorToolDesc(tool)->title, false))
			{
				frame->open_tool = tool;
			}
		}
		for(u32 idx = 0;
			idx < AssetTypeCount();
			++idx)
		{
			// One entry per class of Data Asset, whoever's it is.
			asset_type_desc_t *asset_type_desc = AssetTypeAt(idx);
			if(!asset_type_desc->b_data_asset)
			{
				continue;
			}
			char item[96];
			text_format(item, sizeof(item), (char*)"%s###data_asset_%u", asset_type_desc->name, asset_type_desc->asset_type);
			if(UIDropdownItem(ui, item, false))
			{
				frame->open_data_asset_type = asset_type_desc->asset_type;
			}
		}
		UIDropdownEnd(ui);
	}

	if(editor->b_settings_open)
	{
		UISeparator(ui);
		EditorBuildSettings(editor, frame, ui, mono_font);
	}
	else if(!editor->b_playing)
	{
		UISeparator(ui);
		if(NameIsNone(editor->type_path))
		{
			EditorBuildModeUI(editor, frame, ui);
			EditorBuildBrushUI(editor, frame, ui, mono_font);
		}
		if(EditorSelectedActor(editor))
		{
			char actor_id[16];
			u32 actor_id_length = TextWriteU32(actor_id, sizeof(actor_id) - 1, EditorSelectedActor(editor)->id);
			actor_id[actor_id_length] = 0;

			// Everything of the actor hangs from a key with its id: another selection is other boxes, so a value
			// being dragged or typed is let go instead of being written into the newly selected actor.
			char actor_key[32];
			EditorNumberedKey(actor_key, sizeof(actor_key), "actor_", EditorSelectedActor(editor)->id);
			UIColumnBegin(ui, actor_key);
			if(!NameIsNone(editor->type_path))
			{
				// A type has no name or id: it is its file.
				EditorDrawReadOnlyRow(ui, "Editing type", EditorFileName(NameText(editor->type_path)));
				UIRowBegin(ui, "");
				frame->b_save_edited_type_clicked = UIButton(ui, "Save (Ctrl+S)###type_save").b_clicked;
				UISpacer(ui, 4.0f);
				char *leave_text = editor->b_type_discard_armed ? (char*)"Discard changes (Esc)###type_leave" :
					(char*)"Back to level (Esc)###type_leave";
				ui_signal_t leave = UIButton(ui, leave_text);
				if(editor->b_type_discard_armed)
				{
					leave.box->text_color = ui->theme.accent;
				}
				frame->b_leave_type_clicked = leave.b_clicked;
				UIRowEnd(ui);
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
				EditorDrawReadOnlyRow(ui, "Type", !NameIsNone(actor_type) ? EditorFileName(NameText(actor_type)) : (char*)"(none)");
				ui_signal_t save_type = UIButton(ui, "Save as type");
				if(NameIsNone(EditorSelectedActor(editor)->name))
				{
					save_type.box->text_color = ui->theme.text_weak;
				}
				frame->b_save_type_clicked = save_type.b_clicked && !NameIsNone(EditorSelectedActor(editor)->name);
			}

			UISeparator(ui);
			UILabel(ui, "Transform");
			if(!EditorBrushIsOn(editor)) // the brush has no gizmo
			{
				char gizmo_text[48];
				u32 gizmo_length = EditorAppend(gizmo_text, 0, sizeof(gizmo_text), "Gizmo: ");
				gizmo_length = EditorAppend(gizmo_text, gizmo_length, sizeof(gizmo_text), EditorGizmoModeName(editor->select.gizmo_mode));
				gizmo_length = EditorAppend(gizmo_text, gizmo_length, sizeof(gizmo_text), " (Space)");
				gizmo_text[gizmo_length] = 0;
				EditorDrawReadOnlyRow(ui, "", gizmo_text);
			}
			transform_t edited_transform = EditorSelectedActor(editor)->transform;
			if(EditorDrawTransform(ui, &edited_transform, mono_font))
			{
				ActorManagerActorSetTransform(editor->actor_manager, editor->selected, &edited_transform);
				editor->b_changed = true;
			}

			UISeparator(ui);
			UILabel(ui, "Components");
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
				EditorNumberedKey(component_key, sizeof(component_key), "component_", idx);
				UIColumnBegin(ui, component_key);
				UIRowBegin(ui, "");
				EditorDrawText(ui, component_type->name, cstr_size(component_type->name));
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
					if(EditorDrawEditableProperties(ui, component_type->meta_type, component->component, mono_font,
					                                &context))
					{
						component_type->on_changed(editor->shared_data, EditorSelectedActor(editor), component->component);
						editor->b_changed = true;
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
			EditorBuildLevelInspector(editor, frame, ui, mono_font);
		}
	}

	UIPanelEnd(ui);

	ui_box_t *list_panel = 0;
	ui_box_t *assets_panel = 0;
	if(!editor->b_playing)
	{
		if(NameIsNone(editor->type_path)) // editing a type, the level's actors are out of reach
		{
			list_panel = EditorBuildActorList(editor, frame, ui);
		}
		if(frame->asset_registry)
		{
			// Below the Actors panel as it was laid out last frame (its height changes with the actors).
			f32 top = EDITOR_UI_MARGIN;
			if(list_panel && (list_panel->rect.y1 > list_panel->rect.y0)) // first frame: no layout yet
			{
				top = list_panel->rect.y1 + EDITOR_UI_MARGIN;
			}
			assets_panel = EditorBuildAssetsPanel(editor, frame, ui, top);
		}
	}

	// Between the side panels, in Play too.
	ui_box_t *log_panel = 0;
	if(editor->b_log_open)
	{
		f32 log_left = EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH + EDITOR_UI_MARGIN;
		log_panel = EditorBuildLogPanel(editor, frame, ui, log_left, panel_x - EDITOR_UI_MARGIN, panel_bottom);
	}

	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);

	f32 notice_bottom = panel_bottom;
	if(log_panel)
	{
		notice_bottom = log_panel->rect.y0 - EDITOR_UI_MARGIN;
	}
	EditorNoticeDraw(&editor->notice, ui, frame->dt, draw, font, EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH, panel_x, notice_bottom);

	// UIWantsMouse uses the previous layout for hit testing. The panels are stationary, so include their new rects
	// too; on the first frame this prevents a click through a panel while its first layout is being built.
	ui_box_t *panels[4] = { panel, list_panel, assets_panel, log_panel };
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
	CameraControlUpdateWithMouse(frame->camera, &g_input, frame->dt, !frame->b_ui_wants_mouse);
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

/** The marks of what cannot be seen by itself: lights and player starts. */
internal_f void
EditorDrawMarks(editor_t *editor, editor_frame_t *frame)
{
	EditorDrawLights(editor, frame);
	EditorDrawPlayerStarts(editor, frame);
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
EditorAddComponent(editor_t *editor, u32 type)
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
	if(ActorManagerActorAttachComponent(editor->actor_manager, ActorHandleOf(actor), data, desc->size, desc->type, desc->on_attached))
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

/** Something to save: an edit in progress, or a history that is not where it was saved. The level too, while a type is
 * being edited: quitting would lose it just the same. */
internal_f void
EditorUpdateDirty(editor_t *editor)
{
	editor->b_dirty = editor->b_changed || editor->b_lighting_changed || editor->b_game_mode_changed ||
		(editor->history.saved != (s32)editor->history.position) ||
		(!NameIsNone(editor->type_path) && (editor->level_history.saved != (s32)editor->level_history.position));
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

/** Edit: the selected actor type is opened (see editor.h). The level stays as it is, its history aside. */
internal_f void
EditorTypeBegin(editor_t *editor, editor_frame_t *frame)
{
	static level_actor_desc_t desc; // big for the stack; engine thread only
	if(!EditorLoadType(editor, frame, editor->selected_asset, &desc))
	{
		return;
	}
	actor_t *actor = ActorManagerFindActor(frame->actor_manager, ActorManagerCreateActor(frame->actor_manager, &desc.transform));
	if(!actor)
	{
		LOG(LogEditor, Warning, "No free actor to edit a type with (limits.max_actors %u)", frame->actor_manager->max_actors);
		EditorNotify(editor, LogVerbosity_Warning, "The level is full: %u actors at most", frame->actor_manager->max_actors);
		return;
	}
	LevelActorApply(frame->actor_manager, ActorHandleOf(actor), &desc);

	EditorHistoryFlush(editor); // the edit in progress is the level's
	EditorIsolate(editor, frame, false);
	editor->type_previous_selected = editor->selected;
	editor->level_history = editor->history;
	editor->history = {};
	editor->history.entries = editor->type_commands;
	editor->type_path = editor->selected_asset;
	editor->type_actor = ActorHandleOf(actor);
	editor->b_type_discard_armed = false;
	editor->pending_click_frame = 0;
	editor->select.hot_axis = GizmoAxis_None;
	EditorSelect(editor, actor);
	EditorIsolate(editor, frame, true);
	LOG(LogEditor, Log, "Editing the type %s", NameText(editor->type_path));
}

/** Back to the level. With changes not saved, the first time only warns. */
internal_f void
EditorTypeLeave(editor_t *editor, editor_frame_t *frame)
{
	EditorHistoryFlush(editor);
	if((editor->history.saved != (s32)editor->history.position) && !editor->b_type_discard_armed)
	{
		editor->b_type_discard_armed = true;
		LOG(LogEditor, Warning, "The type has unsaved changes: again leaves WITHOUT saving them (Ctrl+S saves)");
		EditorNotify(editor, LogVerbosity_Warning, "Unsaved changes: again leaves WITHOUT saving them (Ctrl+S saves)");
		return;
	}

	LOG(LogEditor, Log, "Done with the type %s", NameText(editor->type_path));
	EditorIsolate(editor, frame, false);
	EditorSelect(editor, 0);
	ActorManagerDestroyActor(frame->actor_manager, editor->type_actor);
	editor->history = editor->level_history;
	editor->type_path = NAME_NONE;
	editor->type_actor = ACTOR_HANDLE_NONE;
	editor->b_type_discard_armed = false;
	editor->pending_click_frame = 0;
	editor->select.hot_axis = GizmoAxis_None;
	EditorSelect(editor, EditorActor(editor, editor->type_previous_selected)); // nothing could delete it meanwhile
	editor->type_previous_selected = ACTOR_HANDLE_NONE;
}

global_f void
EditorMarkSaved(editor_t *editor)
{
	editor->history.saved = (s32)editor->history.position;
	editor->b_type_discard_armed = false;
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
		floor_point.x = EditorSnap(floor_point.x);
		floor_point.z = EditorSnap(floor_point.z);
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
	frame->b_run_game = false;
	frame->b_build_game_request = false;
	frame->b_save_request = false;
	frame->b_save_level_as_request = false;
	frame->open_level_request = NAME_NONE;
	frame->b_new_level_request = false;
	frame->b_restore_level_request = false;
	frame->b_save_type_request = false;
	frame->b_save_edited_type_request = false;
	frame->new_shape_request = EditorNewShape_None;
	frame->b_pick_request = false;
	frame->pick_x = 0;
	frame->pick_y = 0;
	frame->selected_entity_id = ENTITY_ID_NONE;
	frame->isolated_entity_id = ENTITY_ID_NONE;

	// F1 is not text: it works while typing too, and in Play.
	if(IsKeyJustPressed(InputKey_F1) || frame->b_log_clicked)
	{
		editor->b_log_open = !editor->b_log_open;
	}
	// F10 neither. Also in Play: when it is built, the new code stops the game (b_game_reloaded).
	frame->b_build_game_request = (IsKeyJustPressed(InputKey_F10) || frame->b_build_game_clicked) &&
		!frame->b_game_building;

	if(frame->b_level_changing)
	{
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
	b32 b_toggle_play = !b_editing_type && ((b_keys && IsKeyJustPressed(InputKey_P)) || frame->b_play_stop_clicked);
	if(editor->b_playing && frame->b_game_reloaded)
	{
		b_toggle_play = true;
	}
	if(b_toggle_play)
	{
		EditorTogglePlay(editor, frame);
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
		}
		if(frame->b_new_player_start_clicked && !b_editing_type)
		{
			EditorNewActor(editor, frame, ComponentType_PlayerStart);
		}
		if(EditorSelectedActor(editor) && frame->remove_component_plus_one)
		{
			LOG(LogEditor, Log, "Component %u of actor %u removed", frame->remove_component_plus_one - 1,
			             EditorSelectedActor(editor)->id);
			ActorManagerActorRemoveComponent(editor->actor_manager, editor->selected, frame->remove_component_plus_one - 1);
			editor->b_changed = true;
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

		// Into an actor type, and back (the Esc that cancels typing or closes a list is not for leaving).
		b32 b_escape = IsKeyJustPressed(InputKey_Escape) && b_keys && !frame->b_ui_had_keyboard;
		if(!b_editing_type && frame->b_edit_type_clicked)
		{
			EditorTypeBegin(editor, frame);
		}
		else if(b_editing_type && (frame->b_leave_type_clicked || b_escape))
		{
			EditorTypeLeave(editor, frame);
		}
		b_editing_type = !NameIsNone(editor->type_path);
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

	b32 b_save = b_keys && IsKeyPressed(InputKey_Ctrl) && IsKeyJustPressed(InputKey_S); // not in Play: returned above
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

/** A tool, in its own window: this same program in another process. Each one once at a time; the Data Asset Inspector once per
 * class (data_asset_type), so a dialog's window and a card's can be open together. asset: what it starts with, 0 = what it wants. */
internal_f void
EditorOpenTool(editor_t *editor, u32 tool, name_t asset, u32 data_asset_type)
{
	// Its window: the tool's, or the one of that class of Data Asset.
	editor_tool_desc_t *desc = EditorToolDesc(tool);
	platform_process_t **process = &editor->tool_processes[tool];
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(data_asset_type);
	b32 b_data_asset = asset_type_desc && asset_type_desc->b_data_asset && (data_asset_type >= GAME_TYPE_FIRST) &&
	                   (data_asset_type < GAME_TYPE_FIRST + GAME_TYPES_MAX);
	if(b_data_asset)
	{
		process = &editor->data_asset_processes[data_asset_type - GAME_TYPE_FIRST];
	}
	u32 exit_code = 0;
	if(*process && !PlatformProcessPoll(*process, &exit_code))
	{
		EditorNotify(editor, LogVerbosity_Log, "%s is already open, in its window", b_data_asset ? asset_type_desc->name : desc->title);
		return;
	}
	PlatformProcessClose(*process);
	*process = 0;

	// Its logs by its name: a Data Asset Inspector's with its class, two windows never write the same file.
	char log_name[64];
	text_format(log_name, sizeof(log_name), b_data_asset ? (char*)"%s_%s" : (char*)"%s", desc->name,
	            b_data_asset ? asset_type_desc->file_name : (char*)"");
	char path[PLATFORM_MAX_PATH];
	char command[PLATFORM_MAX_PATH * 2 + 128];
	char output[PLATFORM_MAX_PATH];
	if(PlatformExecutablePath(path, sizeof(path)))
	{
		text_format(command, sizeof(command), "\"%s\" --tool %s --log \"%s%s.log\"", path, desc->name, LogsDir(), log_name);
		if(!NameIsNone(asset))
		{
			u32 length = cstr_size(command);
			text_format(command + length, sizeof(command) - length, " --asset \"%s\"", NameText(asset));
		}
		if(b_data_asset)
		{
			u32 length = cstr_size(command);
			text_format(command + length, sizeof(command) - length, " --type %s", asset_type_desc->file_name);
		}
		text_format(output, sizeof(output), "%s%s_output.log", LogsDir(), log_name);
		*process = PlatformProcessStart(command, BinDir(), output);
	}
	if(!*process)
	{
		EditorNotify(editor, LogVerbosity_Error, "%s could NOT be opened: see Log (F1)", b_data_asset ? asset_type_desc->name : desc->title);
	}
}

/** The animation tool saves in its own process: here it is seen by the time of the files, also in Play. */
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

global_f EDITOR_INIT(EditorInit)
{
	arena_t *memory = EngineRequestMemory(enum_memory_sandbox_editor);
	level_desc_t *snapshot = LevelDescCreate(memory, CONFIG(&engine->shared_data, Engine)->limits.max_actors);
	editor_command_t *history = push_array(memory, EDITOR_UNDO_MAX, editor_command_t);
	editor_command_t *type_history = push_array(memory, EDITOR_UNDO_MAX, editor_command_t);
	EditorStateInit(&g_editor, snapshot, history, type_history);
	g_editor.b_ui_ready = EditorInitUI(&engine->ui, &g_editor_ui, &g_editor.ui);
}

global_f EDITOR_LEVEL_CHANGING(EditorLevelChanging)
{
	EditorForgetLevel(&g_editor);
}

global_f EDITOR_RUN_FRAME(EditorRunFrame)
{
	level_t *screen_level = SUBSYSTEM(&engine->shared_data, Level);
	editor_t *editor = &g_editor;

	editor_frame_t frame = {};
	frame.shared_data = &engine->shared_data;
	frame.actor_manager = SUBSYSTEM(&engine->shared_data, ActorManager);
	frame.camera = g_engine_camera;
	frame.lighting = &screen_level->lighting;
	frame.game_mode = &screen_level->game_mode;
	WindowGetClientSize(&engine->main_window, &frame.window_width, &frame.window_height);
	frame.frame_number = EngineFrameNumber(engine);
	frame.b_pick_answer = RendererGetPickResult(&frame.picked_id, &frame.picked_frame);
	frame.debug_draw = EngineDebugDraw(engine);
	frame.dt = dt;
	frame.string_table = SUBSYSTEM(&engine->shared_data, StringTable);
	frame.asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	frame.level = &screen_level->live;
	frame.b_level_changing = screen_level->change.b_emptied;
	frame.b_game_reloaded = engine->b_game_reloaded;
	frame.b_game_building = (engine->game_build.process != 0);

	EditorBuildUI(editor, &frame, EngineUIDraw(engine), &g_editor_ui.fonts[EditorFont_UI],
	              &g_editor_ui.fonts[EditorFont_Mono]);
	b32 b_was_playing = editor->b_playing;
	EditorUpdate(editor, &frame);

	if(frame.b_run_game)
	{
		// The editor's panels are on top of the game's UI: where they have the mouse, the game does not.
		engine->ui.b_game_mouse_blocked = frame.b_ui_wants_mouse;
		EngineGameUpdate(engine, dt);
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
				LevelCapture(frame.actor_manager, g_engine_camera, &screen_level->lighting, screen_level->game_mode, level);
			}
			else
			{
				level = editor->snapshot; // no room: the one of Play
			}
			live = screen_level->live;
		}
		editor->b_level_restoring = false;
		editor->b_level_keeps_unsaved = editor->b_dirty;
		b32 b_read = EngineReadLevelWithNewGameModuleData(engine, level, &live);
		EngineScanAssets(engine); // the actor assets with the new types too
		if(b_read)
		{
			EditorNotify(editor, LogVerbosity_Warning, "The game's components changed: the level was read again, undo history cleared");
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "The game's components changed and the level could NOT be read again (see the log)");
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
	if(frame.b_save_edited_type_request)
	{
		char *name = EditorFileName(NameText(editor->type_path));
		if(EngineUpdateActorAsset(engine, editor->type_path, EditorTypeActor(editor)))
		{
			EditorMarkSaved(editor);
			EditorNotify(editor, LogVerbosity_Log, "Saved %s", name);
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s could not be written (see the log)", name);
		}
	}
	if(frame.b_save_type_request)
	{
		name_t type = EngineSaveActorAsset(engine, EditorSelectedActor(editor), &reason);
		if(!NameIsNone(type))
		{
			EditorSetType(editor, type);
			editor->selected_asset = type; // seen at once in the Assets panel
			editor->b_dirty = true;
			EditorNotify(editor, LogVerbosity_Log, "Saved as the type %s", EditorFileName(NameText(type)));
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved as a type: %s", reason);
		}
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
		else
		{
			EditorNotify(editor, LogVerbosity_Log, "Nothing new to import");
		}
	}
	if(frame.b_refresh_assets)
	{
		EngineScanAssets(engine);
	}
	if(frame.open_tool != EditorTool_None)
	{
		EditorOpenTool(editor, frame.open_tool, NAME_NONE, AssetType_None);
	}
	if(frame.open_data_asset_type != AssetType_None)
	{
		EditorOpenTool(editor, EditorTool_DataAsset, NAME_NONE, frame.open_data_asset_type);
	}
	if(!NameIsNone(frame.edit_in_tool))
	{
		asset_t *asset = AssetRegistryFind(SUBSYSTEM(&engine->shared_data, AssetRegistry), frame.edit_in_tool);
		u32 asset_type = asset ? asset->type : AssetType_None;
		EditorOpenTool(editor, EditorAssetEdit(asset_type).tool, frame.edit_in_tool, asset_type); // its tool: k_editor_asset_edits
	}
	EditorReloadAnimations(editor, engine, dt);
	EditorNotifyTrace(editor, &engine->trace);
	if(frame.b_build_game_request && EngineBuildGame(engine))
	{
		EditorNotify(editor, LogVerbosity_Log, "Building game.dll...");
	}
	// One finished (EngineBeginFrame looks every frame): its output is in the log. If it went well the reload says so,
	// when the new code is really in.
	if(editor->game_builds_seen != engine->game_build.finished_count)
	{
		editor->game_builds_seen = engine->game_build.finished_count;
		if(engine->game_build.result != GameBuild_Succeeded)
		{
			EditorNotify(editor, LogVerbosity_Error, "Game build failed: see Log (F1)");
		}
	}
	engine->quit.b_armed = EditorUpdateQuitWarning(editor, engine->quit.b_armed);
	engine->quit.b_unsaved_changes = editor->b_dirty;
	engine->quit.b_keyboard_captured = frame.b_ui_wants_keyboard ||
		(editor->place_state != EditorPlace_None) || !NameIsNone(editor->type_path) || // Esc cancels, or leaves the type
		editor->b_mode_busy; // and does not quit in the middle of what the mode does (a stroke)

	if(frame.b_pick_request)
	{
		EngineRequestPick(engine, frame.pick_x, frame.pick_y);
	}
	engine->view.selected_entity_id = frame.selected_entity_id;
	engine->view.isolated_entity_id = frame.b_run_game ? ENTITY_ID_NONE : frame.isolated_entity_id;
	return true;
}

#endif // WITH_EDITOR
