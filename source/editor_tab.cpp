/* date = December 23rd 2026 */

/* editor_tab.h. Included after the editors it opens (the animation tool...). */

#if WITH_EDITOR

global editor_tabs_t g_editor_tabs;

/////////////////////
//// What the kinds have in common

/** The UI of a tab, the first thing in its memory. */
internal_f b32
EditorTabInitUI(editor_tab_t *tab, ui_state_t *ui)
{
	if(!UIInit(ui, &tab->memory))
	{
		return false; // it says why
	}
	tab->ui = ui;
	tab->ui_memory_used = tab->memory.used;
	return true;
}

/* A world of its own, with what is looked at in it. */
struct editor_tab_world_t
{
	actor_manager_t actor_manager;
	camera_t camera;
};

internal_f b32
EditorTabInitWorld(editor_tab_t *tab, editor_tab_world_t *world, engine_t *engine)
{
	if(!ActorManagerInitWorld(&world->actor_manager, &tab->memory, &engine->shared_data, EDITOR_TAB_WORLD_ACTORS, tab->handle_kind))
	{
		return false; // it says why
	}
	CameraIsometricInit(&world->camera, { 0.0f, 0.0f, 0.0f });
	tab->world = &world->actor_manager;
	return true;
}

/** The camera on a mesh with this scale, all of it in sight. */
internal_f void
EditorTabLookAtMesh(camera_t *camera, mesh_component_t *mesh, transform_t *transform)
{
	vec3_t size = { (mesh->max.x - mesh->min.x) * transform->scale.x, (mesh->max.y - mesh->min.y) * transform->scale.y,
	                (mesh->max.z - mesh->min.z) * transform->scale.z };
	f32 biggest = (size.x > size.y) ? size.x : size.y;
	biggest = (biggest > size.z) ? biggest : size.z;
	if(biggest < 0.01f)
	{
		return; // it has nothing to be seen
	}
	camera->target.x = transform->position.x + (mesh->min.x + mesh->max.x) * 0.5f * transform->scale.x;
	camera->target.y = transform->position.y + (mesh->min.y + mesh->max.y) * 0.5f * transform->scale.y;
	camera->target.z = transform->position.z + (mesh->min.z + mesh->max.z) * 0.5f * transform->scale.z;
	camera->view_height = biggest * 2.5f;
	CameraUpdate(camera);
}

global_f void
EditorTabBuildEditorUI(editor_tab_frame_t *tab_frame, editor_t *editor, editor_frame_t *frame)
{
	// Its panels take what is under the tabs; what is in the world, the whole window.
	frame->window_height = (u32)tab_frame->ui_input->window_height;
	EditorBuildUI(editor, frame, tab_frame->draw, tab_frame->font);
	frame->window_height = tab_frame->window_height;
}

global_f void
EditorTabShowEntities(editor_tab_frame_t *tab_frame, editor_frame_t *frame, camera_t *camera)
{
	engine_t *engine = tab_frame->engine;
	frame_data_t *shown = EngineWindowFrame(engine, tab_frame->window);
	if(frame->b_pick_request)
	{
		shown->pick.b_enabled = true;
		shown->pick.x = frame->pick_x;
		shown->pick.y = frame->pick_y;
	}
	if(tab_frame->window == WINDOW_MAIN)
	{
		// The main window's goes to its frame when the engine closes it, with the hotkeys' (EngineCloseFrame).
		engine->view.camera = camera;
		engine->view.selected_entity_id = frame->selected_entity_id;
		engine->view.isolated_entity_id = camera ? frame->isolated_entity_id : ENTITY_ID_NONE;
		return;
	}
	shown->camera = *camera;
	shown->lighting = LightingDefault();
	shown->selected_entity_id = frame->selected_entity_id;
	shown->isolated_entity_id = frame->isolated_entity_id;
}

/////////////////////
//// The level: its editor is the editor (EditorRunLevel)

internal_f b32
EditorLevelTabIsDirty(editor_tab_t *tab)
{
	return g_editor.b_dirty;
}

/** The level's editor does it in its update, as the keys. */
internal_f void
EditorLevelTabFileAction(editor_tab_t *tab, u32 action)
{
	g_editor.file_action_asked = action;
}

/////////////////////
//// An actor type

/** What was asked with the Open of a tab's asset properties. */
internal_f void
EditorTabAskOpen(editor_open_asset_t *open_asset)
{
	if(!NameIsNone(open_asset->path))
	{
		EditorTabsAskOpen(&g_editor_tabs, open_asset->path, open_asset->b_window, open_asset->actor, open_asset->node, open_asset->button);
	}
}

struct editor_actor_tab_t
{
	editor_t editor;
	editor_tab_world_t world;
};

/** What its editor has of the engine in a frame. */
internal_f editor_frame_t
EditorActorTabFrame(editor_actor_tab_t *state, engine_t *engine)
{
	editor_frame_t frame = {};
	frame.shared_data = &engine->shared_data;
	frame.actor_manager = &state->world.actor_manager;
	frame.camera = &state->world.camera;
	frame.string_table = SUBSYSTEM(&engine->shared_data, StringTable);
	frame.asset_registry = SUBSYSTEM(&engine->shared_data, AssetRegistry);
	return frame;
}

internal_f b32
EditorActorTabOpen(editor_tab_t *tab, engine_t *engine)
{
	editor_actor_tab_t *state = push_struct_zeroed(&tab->memory, editor_actor_tab_t);
	editor_t *editor = &state->editor;
	EditorStateInit(editor, 0, push_array(&tab->memory, EDITOR_UNDO_MAX, editor_command_t));
	tab->state = state;
	tab->notice = &editor->notice;
	editor->b_ui_ready = EditorTabInitUI(tab, &editor->ui);
	if(!editor->b_ui_ready || !EditorTabInitWorld(tab, &state->world, engine))
	{
		return false;
	}
	editor_frame_t frame = EditorActorTabFrame(state, engine);
	if(!EditorTypeBegin(editor, &frame, tab->asset, 0))
	{
		return false;
	}
	// Close: its mesh, or somebody standing.
	actor_t *actor = EditorTypeActor(editor);
	state->world.camera.view_height = EDITOR_TAB_ACTOR_VIEW_HEIGHT;
	CameraUpdate(&state->world.camera);
	mesh_component_t *mesh = (mesh_component_t*)ACTOR_FIND_COMPONENT(actor, Mesh);
	if(mesh)
	{
		EditorTabLookAtMesh(&state->world.camera, mesh, &actor->transform);
	}
	return true;
}

internal_f void
EditorActorTabUpdate(editor_tab_t *tab, editor_tab_frame_t *tab_frame)
{
	engine_t *engine = tab_frame->engine;
	editor_actor_tab_t *state = (editor_actor_tab_t*)tab->state;
	editor_t *editor = &state->editor;

	editor_frame_t frame = EditorActorTabFrame(state, engine);
	frame.window_width = tab_frame->window_width;
	frame.window_height = tab_frame->window_height;
	frame.ui_input = tab_frame->ui_input;
	frame.frame_number = EngineFrameNumber(engine);
	frame.b_pick_answer = RendererGetPickResult(&frame.picked_id, &frame.picked_frame);
	frame.debug_draw = tab_frame->debug_draw;
	frame.dt = tab_frame->dt;

	EditorTabBuildEditorUI(tab_frame, editor, &frame);
	EditorUpdate(editor, &frame);
	if(frame.b_save_edited_type_request)
	{
		char *name = EditorFileName(NameText(editor->type_path));
		static level_actor_desc_t before; // big for the stack; engine thread only
		static level_actor_desc_t after;
		char error[SERIALIZER_ERROR_MAX];
		b32 b_before = ActorAssetLoad(&engine->shared_data, NameText(editor->type_path), &before, error);
		if(EngineUpdateActorAsset(engine, editor->type_path, EditorTypeActor(editor)))
		{
			EditorMarkSaved(editor);
			// The ones placed in the level follow it.
			u32 changed_count = 0;
			if(b_before && ActorAssetLoad(&engine->shared_data, NameText(editor->type_path), &after, error))
			{
				level_change_t *change = &SUBSYSTEM(&engine->shared_data, Level)->change;
				changed_count = EditorLevelFollowType(&g_editor, change->b_active ? change->level : 0, editor->type_path, &before, &after);
			}
			if(changed_count > 0)
			{
				EditorNotify(editor, LogVerbosity_Log, "Saved %s: %u in the level changed with it", name, changed_count);
			}
			else
			{
				EditorNotify(editor, LogVerbosity_Log, "Saved %s", name);
			}
		}
		else
		{
			EditorNotify(editor, LogVerbosity_Error, "NOT saved: %s could not be written (see the log)", name);
		}
	}
	if(frame.b_add_blueprint_request)
	{
		EditorAddBlueprint(editor, &frame, engine);
	}
	editor_open_asset_t open_asset = { frame.asset_opened, frame.b_open_in_window, frame.asset_opened_by };
	EditorTabAskOpen(&open_asset);
	EditorTabShowEntities(tab_frame, &frame, &state->world.camera);
}

internal_f b32
EditorActorTabIsDirty(editor_tab_t *tab)
{
	return ((editor_actor_tab_t*)tab->state)->editor.b_dirty;
}

internal_f void
EditorActorTabFileAction(editor_tab_t *tab, u32 action)
{
	((editor_actor_tab_t*)tab->state)->editor.file_action_asked = action;
}

internal_f void
EditorActorTabClose(editor_tab_t *tab)
{
	EditorTypeEnd(&((editor_actor_tab_t*)tab->state)->editor);
}

internal_f b32
EditorActorTabWriteText(editor_tab_t *tab, arena_t *arena, buffer_t *text)
{
	level_actor_desc_t *desc = push_struct_zeroed(arena, level_actor_desc_t);
	actor_t *actor = EditorTypeActor(&((editor_actor_tab_t*)tab->state)->editor);
	return actor && LevelActorCapture(actor, desc) && AssetFileWriteText(arena, AssetType_Actor, desc, text);
}

internal_f b32
EditorActorTabReadText(editor_tab_t *tab, engine_t *engine, buffer_t text)
{
	editor_actor_tab_t *state = (editor_actor_tab_t*)tab->state;
	editor_t *editor = &state->editor;
	SCRATCH_ARENA(&g_memory.transient);
	level_actor_desc_t *desc = push_struct_zeroed(temp_arena, level_actor_desc_t);
	char error[SERIALIZER_ERROR_MAX];
	if(!AssetFileReadText(&engine->shared_data, text, AssetType_Actor, desc, error))
	{
		LOG(LogEditor, Error, "%s could not be read with the game's new types: %s", NameText(tab->asset), error);
		return false;
	}

	// Made again, seen from the same place. Its history goes: it is bytes of the old types.
	camera_t camera = state->world.camera;
	b32 b_dirty = editor->b_dirty;
	editor_command_t *entries = editor->history.entries;
	EditorTypeEnd(editor);
	editor->history = {};
	editor->history.entries = entries;
	editor->history.saved = b_dirty ? -1 : 0;
	editor->b_changed = false;
	editor->select.drag_axis = GizmoAxis_None;
	editor->select.hot_axis = GizmoAxis_None;
	editor_frame_t frame = EditorActorTabFrame(state, engine);
	b32 b_begun = EditorTypeBegin(editor, &frame, tab->asset, desc);
	state->world.camera = camera;
	return b_begun;
}

internal_f b32
EditorActorTabReadFile(editor_tab_t *tab, engine_t *engine)
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	return PlatformReadFile(temp_arena, NameText(tab->asset), &text) && EditorActorTabReadText(tab, engine, text);
}

/////////////////////
//// An animation, a widget, a blueprint, a Data Asset: their tools

internal_f b32
EditorAnimationTabReadFile(editor_tab_t *tab, engine_t *engine)
{
	return AnimationToolOpen((animation_tool_t*)tab->state, tab->asset);
}

internal_f b32
EditorWidgetTabReadFile(editor_tab_t *tab, engine_t *engine)
{
	return WidgetToolOpen((widget_tool_t*)tab->state, tab->asset);
}

internal_f b32
EditorBlueprintTabReadFile(editor_tab_t *tab, engine_t *engine)
{
	return BlueprintEditorOpen((blueprint_editor_t*)tab->state, tab->asset);
}

internal_f b32
EditorDataAssetTabReadFile(editor_tab_t *tab, engine_t *engine)
{
	return DataAssetInspectorOpen((data_asset_inspector_t*)tab->state, tab->asset);
}

internal_f b32
EditorAnimationTabOpen(editor_tab_t *tab, engine_t *engine)
{
	if(!EditorTabInitUI(tab, push_struct_zeroed(&tab->memory, ui_state_t)))
	{
		return false;
	}
	animation_tool_t *tool = push_struct_zeroed(&tab->memory, animation_tool_t);
	AnimationToolInit(tool, &tab->memory, &engine->shared_data);
	tab->state = tool;
	tab->notice = &tool->notice;
	return AnimationToolOpen(tool, tab->asset);
}

internal_f void
EditorAnimationTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	AnimationToolUpdate((animation_tool_t*)tab->state, tab->ui, frame->ui_input, frame->draw, frame->font, frame->dt);
}

internal_f b32
EditorAnimationTabIsDirty(editor_tab_t *tab)
{
	return AnimationToolIsDirty((animation_tool_t*)tab->state);
}

internal_f void
EditorAnimationTabClose(editor_tab_t *tab)
{
	AnimationToolClose((animation_tool_t*)tab->state);
}

internal_f b32
EditorWidgetTabOpen(editor_tab_t *tab, engine_t *engine)
{
	if(!EditorTabInitUI(tab, push_struct_zeroed(&tab->memory, ui_state_t)))
	{
		return false;
	}
	widget_tool_t *tool = push_struct_zeroed(&tab->memory, widget_tool_t);
	WidgetToolInit(tool, &tab->memory, &engine->shared_data);
	tab->state = tool;
	tab->notice = &tool->notice;
	return WidgetToolOpen(tool, tab->asset);
}

internal_f void
EditorWidgetTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	WidgetToolUpdate((widget_tool_t*)tab->state, tab->ui, frame->ui_input, frame->draw, frame->font, frame->mono_font, frame->dt);
	EditorTabAskOpen(&((widget_tool_t*)tab->state)->open_asset);
}

internal_f b32
EditorWidgetTabIsDirty(editor_tab_t *tab)
{
	return WidgetToolIsDirty((widget_tool_t*)tab->state);
}

internal_f void
EditorWidgetTabClose(editor_tab_t *tab)
{
	WidgetToolClose((widget_tool_t*)tab->state);
}

internal_f b32
EditorBlueprintTabOpen(editor_tab_t *tab, engine_t *engine)
{
	if(!EditorTabInitUI(tab, push_struct_zeroed(&tab->memory, ui_state_t)))
	{
		return false;
	}
	blueprint_editor_t *blueprint_editor = push_struct_zeroed(&tab->memory, blueprint_editor_t);
	BlueprintEditorInit(blueprint_editor, &tab->memory, &engine->shared_data);
	tab->state = blueprint_editor;
	tab->notice = &blueprint_editor->notice;
	return BlueprintEditorOpen(blueprint_editor, tab->asset);
}

/** The actor this tab was opened from, of the level or of the world of another tab. 0 if there is none, or it is not there any more. */
internal_f actor_t*
EditorTabOpenedFrom(editor_tab_t *tab, engine_t *engine)
{
	u32 kind = ActorHandleKind(tab->opened_from);
	if(kind == HandleKind_Actor)
	{
		return ActorManagerFindActor(SUBSYSTEM(&engine->shared_data, ActorManager), tab->opened_from);
	}
	for(u32 idx = 1;
		idx < ArrayCount(g_editor_tabs.tabs);
		++idx)
	{
		editor_tab_t *other = &g_editor_tabs.tabs[idx];
		if(other->world && (other->handle_kind == kind))
		{
			return ActorManagerFindActor(other->world, tab->opened_from);
		}
	}
	return 0;
}

internal_f void
EditorBlueprintTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	blueprint_editor_t *blueprint_editor = (blueprint_editor_t*)tab->state;
	blueprint_editor->actor = EditorTabOpenedFrom(tab, frame->engine);
	blueprint_editor->b_playing = g_editor.b_playing;
	blueprint_editor->zoom_fonts[BlueprintEditorZoom_75] = &g_editor_ui.fonts[EditorFont_UI75];
	blueprint_editor->zoom_fonts[BlueprintEditorZoom_50] = &g_editor_ui.fonts[EditorFont_UI50];
	BlueprintEditorUpdate(blueprint_editor, tab->ui, frame->ui_input, frame->draw, frame->font, frame->dt);
	EditorTabAskOpen(&blueprint_editor->open_asset);

	// An actor of the level that lacks something was clicked: picked there, and the level in front.
	actor_t *asked = ActorManagerFindActor(SUBSYSTEM(&frame->engine->shared_data, ActorManager), blueprint_editor->ask_select);
	if(asked && g_editor.b_playing)
	{
		EditorNoticeSay(&blueprint_editor->notice, LogVerbosity_Warning, "Stop the game to pick it");
	}
	else if(asked)
	{
		EditorSelect(&g_editor, asked);
		g_editor_tabs.request.request = EditorTabRequest_Show;
		g_editor_tabs.request.tab = EDITOR_TAB_LEVEL;
		WindowBringToFront(&frame->engine->main_window);
	}
}

internal_f b32
EditorBlueprintTabIsDirty(editor_tab_t *tab)
{
	return BlueprintEditorIsDirty((blueprint_editor_t*)tab->state);
}

/** The inspector of its class, after the UI in the tab's memory. False if it cannot edit that class. */
internal_f b32
EditorDataAssetTabInit(editor_tab_t *tab, engine_t *engine)
{
	tab->memory.used = tab->ui_memory_used;
	data_asset_inspector_t *tool = push_struct_zeroed(&tab->memory, data_asset_inspector_t);
	DataAssetInspectorInit(tool, &tab->memory, &engine->shared_data, AssetTypeDesc(tab->asset_type));
	tab->state = tool;
	tab->notice = &tool->notice;
	return tool->asset_type_desc != 0;
}

internal_f b32
EditorDataAssetTabOpen(editor_tab_t *tab, engine_t *engine)
{
	return EditorTabInitUI(tab, push_struct_zeroed(&tab->memory, ui_state_t)) && EditorDataAssetTabInit(tab, engine) &&
	       DataAssetInspectorOpen((data_asset_inspector_t*)tab->state, tab->asset);
}

internal_f void
EditorDataAssetTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	DataAssetInspectorUpdate((data_asset_inspector_t*)tab->state, tab->ui, frame->ui_input, frame->draw, frame->font,
	                         frame->dt);
	EditorTabAskOpen(&((data_asset_inspector_t*)tab->state)->open_asset);
}

internal_f b32
EditorDataAssetTabIsDirty(editor_tab_t *tab)
{
	return DataAssetInspectorIsDirty((data_asset_inspector_t*)tab->state);
}

internal_f b32
EditorDataAssetTabWriteText(editor_tab_t *tab, arena_t *arena, buffer_t *text)
{
	return AssetFileWriteText(arena, tab->asset_type, ((data_asset_inspector_t*)tab->state)->working, text);
}

internal_f b32
EditorDataAssetTabReadText(editor_tab_t *tab, engine_t *engine, buffer_t text)
{
	// The class may have another number now, or be gone.
	b32 b_dirty = EditorDataAssetTabIsDirty(tab);
	asset_t *asset = AssetRegistryFind(SUBSYSTEM(&engine->shared_data, AssetRegistry), tab->asset);
	tab->asset_type = asset ? asset->type : AssetType_None;
	if(!asset || !EditorDataAssetTabInit(tab, engine) || !DataAssetInspectorOpen((data_asset_inspector_t*)tab->state, tab->asset))
	{
		return false;
	}
	data_asset_inspector_t *tool = (data_asset_inspector_t*)tab->state;
	char error[SERIALIZER_ERROR_MAX];
	bytes_set(tool->loading, 0, tool->block_size);
	if(!AssetFileReadText(&engine->shared_data, text, tab->asset_type, tool->loading, error))
	{
		LOG(LogEditor, Error, "%s could not be read with the game's new types: %s", NameText(tab->asset), error);
		return false;
	}
	bytes_copy(tool->working, tool->loading, tool->block_size);
	EditorCopiesStart(&tool->history, tool->working);
	tool->history.saved = b_dirty ? -1 : 0;
	return true;
}

/////////////////////
//// A mesh: seen with one of the textures

struct editor_mesh_tab_t
{
	ui_state_t ui;
	editor_notice_t notice;
	editor_tab_world_t world;
	actor_handle_t actor;
	b32 b_turning;  // with the left button
	s32 turn_mouse_x;
};

/** The texture it is most likely to go with: the one called like it, or the first one. */
internal_f name_t
EditorMeshTabFindTexture(asset_registry_t *asset_registry, name_t mesh)
{
	asset_t *mesh_asset = AssetRegistryFind(asset_registry, mesh);
	name_t first = NAME_NONE;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if(asset->type != AssetType_Texture)
		{
			continue;
		}
		if(mesh_asset && cstr_compare(asset->name, mesh_asset->name))
		{
			return asset->path;
		}
		first = NameIsNone(first) ? asset->path : first;
	}
	return first;
}

internal_f mesh_component_t*
EditorMeshTabComponent(editor_mesh_tab_t *state)
{
	actor_t *actor = ActorManagerFindActor(&state->world.actor_manager, state->actor);
	return actor ? (mesh_component_t*)actor->components[0].component : 0;
}

internal_f b32
EditorMeshTabOpen(editor_tab_t *tab, engine_t *engine)
{
	editor_mesh_tab_t *state = push_struct_zeroed(&tab->memory, editor_mesh_tab_t);
	tab->state = state;
	tab->notice = &state->notice;
	if(!EditorTabInitUI(tab, &state->ui) || !EditorTabInitWorld(tab, &state->world, engine))
	{
		return false;
	}
	mesh_component_t component = MeshComponent();
	component.file_name = tab->asset;
	component.texture_name = EditorMeshTabFindTexture(SUBSYSTEM(&engine->shared_data, AssetRegistry), tab->asset);
	transform_t transform = TransformIdentity();
	state->actor = ActorManagerCreateActor(&state->world.actor_manager, &transform);
	if(!ActorManagerActorAddComponent(&state->world.actor_manager, state->actor, ComponentType_Mesh, &component))
	{
		return false;
	}

	// Standing on the ground.
	transform.position.y = -EditorMeshTabComponent(state)->min.y;
	ActorManagerActorSetTransform(&state->world.actor_manager, state->actor, &transform);
	EditorTabLookAtMesh(&state->world.camera, EditorMeshTabComponent(state), &transform);
	return true;
}

internal_f void
EditorMeshTabBuildPanel(editor_tab_t *tab, editor_mesh_tab_t *state, engine_t *engine, ui_input_t *input)
{
	ui_state_t *ui = &state->ui;
	mesh_component_t *mesh = EditorMeshTabComponent(state);
	f32 right = input->window_width - EDITOR_UI_MARGIN;
	UIPanelBegin(ui, "Mesh", ui_rect_t{ right - EDITOR_UI_PANEL_WIDTH, EDITOR_UI_MARGIN, right, EDITOR_UI_MARGIN });
	char text[96];
	EditorDrawReadOnlyRow(ui, "File", EditorFileName(NameText(tab->asset)));
	text_format(text, sizeof(text), "%u", mesh->face_num);
	EditorDrawReadOnlyRow(ui, "Triangles", text);
	text_format(text, sizeof(text), "%u", mesh->vertex_num);
	EditorDrawReadOnlyRow(ui, "Vertices in the file", text);
	text_format(text, sizeof(text), "%.2f x %.2f x %.2f", mesh->max.x - mesh->min.x, mesh->max.y - mesh->min.y, mesh->max.z - mesh->min.z);
	EditorDrawReadOnlyRow(ui, "Size", text);

	// Only to look at it: which texture it has is said by each actor.
	char *current = !NameIsNone(mesh->texture_name) ? EditorFileName(NameText(mesh->texture_name)) : (char*)"(none)";
	if(UIDropdownBegin(ui, "Seen with###mesh_texture", current, cstr_size(current)))
	{
		name_t picked = EditorDrawAssetItems(ui, SUBSYSTEM(&engine->shared_data, AssetRegistry), AssetType_Texture, mesh->texture_name, 0);
		if(!NameIsNone(picked))
		{
			mesh->texture_name = picked;
			actor_t *actor = ActorManagerFindActor(&state->world.actor_manager, state->actor);
			ComponentFindType(ComponentType_Mesh)->on_changed(&engine->shared_data, actor, mesh);
		}
		UIDropdownEnd(ui);
	}
	UILabel(ui, "Drag to turn it, wheel to zoom");
	UIPanelEnd(ui);
}

internal_f void
EditorMeshTabUpdate(editor_tab_t *tab, editor_tab_frame_t *tab_frame)
{
	editor_mesh_tab_t *state = (editor_mesh_tab_t*)tab->state;
	ui_state_t *ui = &state->ui;
	UIBeginFrame(ui, tab_frame->ui_input, tab_frame->draw);
	UIPushFont(ui, tab_frame->font);
	UIPushTextPadding(ui, 4.0f);
	EditorMeshTabBuildPanel(tab, state, tab_frame->engine, tab_frame->ui_input);
	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);

	// Dragged from outside the panel, it turns.
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	if(IsMouseButtonJustPressed(MouseButton_Left) && !UIWantsMouse(ui))
	{
		state->b_turning = true;
		state->turn_mouse_x = mouse_x;
	}
	state->b_turning = state->b_turning && IsMouseButtonPressed(MouseButton_Left);
	if(state->b_turning && (mouse_x != state->turn_mouse_x))
	{
		transform_t transform = ActorManagerFindActor(&state->world.actor_manager, state->actor)->transform;
		transform.rotation.y -= (f32)(mouse_x - state->turn_mouse_x) * EDITOR_DEGREES_PER_PIXEL / EDITOR_DEGREES_PER_RADIAN;
		ActorManagerActorSetTransform(&state->world.actor_manager, state->actor, &transform);
		state->turn_mouse_x = mouse_x;
	}

	editor_frame_t frame = {};
	frame.camera = &state->world.camera;
	frame.shared_data = &tab_frame->engine->shared_data;
	frame.dt = tab_frame->dt;
	frame.b_ui_wants_mouse = UIWantsMouse(ui);
	frame.b_ui_wants_keyboard = UIWantsKeyboard(ui);
	EditorUpdateCamera(&frame);
	frame.isolated_entity_id = state->actor.value;
	EditorTabShowEntities(tab_frame, &frame, &state->world.camera);
}

internal_f void
EditorMeshTabClose(editor_tab_t *tab)
{
	editor_mesh_tab_t *state = (editor_mesh_tab_t*)tab->state;
	if(ActorManagerActorIsAlive(&state->world.actor_manager, state->actor))
	{
		ActorManagerDestroyActor(&state->world.actor_manager, state->actor);
	}
}

/////////////////////
//// A texture

struct editor_texture_tab_t
{
	ui_state_t ui;
	editor_notice_t notice;
	engine_shared_data_t *shared_data;
	u32 texture;  // the asset manager's
	u32 width;
	u32 height;
	f32 zoom;     // pixels of the screen for one of it, 0 = as big as it fits
};

internal_f b32
EditorTextureTabOpen(editor_tab_t *tab, engine_t *engine)
{
	editor_texture_tab_t *state = push_struct_zeroed(&tab->memory, editor_texture_tab_t);
	tab->state = state;
	tab->notice = &state->notice;
	name_t source = AssetRegistrySource(SUBSYSTEM(&engine->shared_data, AssetRegistry), tab->asset, AssetType_Texture);
	if(NameIsNone(source) || !EditorTabInitUI(tab, &state->ui))
	{
		return false;
	}
	char *why = ImagePNGSize(&g_memory.transient, NameText(source), &state->width, &state->height);
	if(why || !state->width || !state->height)
	{
		EditorNoticeSay(&state->notice, LogVerbosity_Error, "NOT opened, %s: %s", EditorFileName(NameText(source)), why ? why : (char*)"it is empty");
		return false;
	}
	state->shared_data = &engine->shared_data;
	state->texture = AssetManagerTexture(SUBSYSTEM(state->shared_data, AssetManager), source);
	return state->texture != 0;
}

internal_f void
EditorTextureTabUpdate(editor_tab_t *tab, editor_tab_frame_t *tab_frame)
{
	editor_texture_tab_t *state = (editor_texture_tab_t*)tab->state;
	ui_state_t *ui = &state->ui;
	ui_input_t *input = tab_frame->ui_input;
	f32 width = (f32)state->width;
	f32 height = (f32)state->height;

	// As big as it fits (whole steps from 1 up: its pixels stay square), until the wheel says something else.
	f32 across = (input->window_width - 2.0f * EDITOR_UI_MARGIN) / width;
	f32 down = (input->window_height - 2.0f * EDITOR_UI_MARGIN) / height;
	f32 fit = (across < down) ? across : down;
	fit = (fit >= 1.0f) ? F32Floor(fit) : fit;
	f32 zoom = (state->zoom > 0.0f) ? state->zoom : fit;
	if((input->wheel != 0.0f) && !input->b_mouse_elsewhere)
	{
		zoom *= (input->wheel > 0.0f) ? 1.25f : 0.8f;
		zoom = (zoom < 0.05f) ? 0.05f : ((zoom > 32.0f) ? 32.0f : zoom);
		state->zoom = zoom;
	}

	UIBeginFrame(ui, input, tab_frame->draw);
	UIPushFont(ui, tab_frame->font);
	UIPushTextPadding(ui, 4.0f);
	EditorToolBackground(ui, input);
	f32 left = F32Round((input->window_width - width * zoom) * 0.5f);
	f32 top = F32Round((input->window_height - height * zoom) * 0.5f);
	ui_box_t *image = UIBuildBoxAt(ui, UIBoxFlag_DrawImage | UIBoxFlag_DrawBorder, "", { left, top, left + width * zoom, top + height * zoom });
	image->border_color = ui->theme.border;
	UIBoxSetImage(image, state->texture, { 0.0f, 0.0f, 1.0f, 1.0f }, UI_COLOR(255, 255, 255, 255));

	f32 right = input->window_width - EDITOR_UI_MARGIN;
	UIPanelBegin(ui, "Texture", ui_rect_t{ right - EDITOR_UI_PANEL_WIDTH, EDITOR_UI_MARGIN, right, EDITOR_UI_MARGIN });
	char text[64];
	EditorDrawReadOnlyRow(ui, "File", EditorFileName(NameText(tab->asset)));
	text_format(text, sizeof(text), "%u x %u", state->width, state->height);
	EditorDrawReadOnlyRow(ui, "Size", text);
	text_format(text, sizeof(text), "%.0f %%", zoom * 100.0f);
	EditorDrawReadOnlyRow(ui, "Zoom (wheel)", text);
	if(UIButton(ui, "Fit###texture_fit").b_clicked)
	{
		state->zoom = 0.0f;
	}
	UIPanelEnd(ui);
	UIPopTextPadding(ui);
	UIPopFont(ui);
	UIEndFrame(ui);
}

internal_f void
EditorTextureTabClose(editor_tab_t *tab)
{
	editor_texture_tab_t *state = (editor_texture_tab_t*)tab->state;
	AssetManagerRelease(state->shared_data, AssetType_Texture, state->texture);
}

/////////////////////
//// The tabs

/////////////////////
//// The references

internal_f b32
EditorReferencesTabOpen(editor_tab_t *tab, engine_t *engine)
{
	editor_references_t *editor_references = push_struct_zeroed(&tab->memory, editor_references_t);
	tab->state = editor_references;
	tab->notice = &editor_references->notice;
	editor_references->shared_data = &engine->shared_data;
	return EditorTabInitUI(tab, &editor_references->ui);
}

internal_f void
EditorReferencesTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	// Back in front: something may have been saved meanwhile.
	editor_references_t *editor_references = (editor_references_t*)tab->state;
	u64 now = EngineFrameNumber(frame->engine);
	if(now > editor_references->seen_frame + 1)
	{
		AssetReferencesBegin(&editor_references->asset_references, SUBSYSTEM(editor_references->shared_data, AssetRegistry));
	}
	editor_references->seen_frame = now;
	EditorReferencesUpdate(editor_references, frame->ui_input, frame->draw, frame->font, EditorTabsAnyDirty(&g_editor_tabs));
	EditorNoticeDraw(&editor_references->notice, tab->ui, frame->dt, frame->draw, frame->font, 0.0f, frame->ui_input->window_width,
	                 frame->ui_input->window_height - EDITOR_UI_MARGIN);
	EditorTabAskOpen(&editor_references->open_asset);
}

/////////////////////
//// The gameplay tags

internal_f b32
EditorTagsTabOpen(editor_tab_t *tab, engine_t *engine)
{
	editor_tags_t *editor_tags = push_struct_zeroed(&tab->memory, editor_tags_t);
	tab->state = editor_tags;
	tab->notice = &editor_tags->notice;
	editor_tags->shared_data = &engine->shared_data;
	return EditorTabInitUI(tab, &editor_tags->ui);
}

internal_f void
EditorTagsTabUpdate(editor_tab_t *tab, editor_tab_frame_t *frame)
{
	// Back in front: some file may say others now.
	editor_tags_t *editor_tags = (editor_tags_t*)tab->state;
	u64 now = EngineFrameNumber(frame->engine);
	if(now > editor_tags->seen_frame + 1)
	{
		EditorTagsCountAgain(editor_tags);
	}
	editor_tags->seen_frame = now;
	EditorTagsUpdate(editor_tags, frame->ui_input, frame->draw, frame->font);
	EditorNoticeDraw(&editor_tags->notice, tab->ui, frame->dt, frame->draw, frame->font, 0.0f, frame->ui_input->window_width,
	                 frame->ui_input->window_height - EDITOR_UI_MARGIN);
}

/////////////////////
//// Save, undo and redo of each one, from the menu bar

internal_f void
EditorAnimationTabFileAction(editor_tab_t *tab, u32 action)
{
	animation_tool_t *tool = (animation_tool_t*)tab->state;
	if(action == EditorFileAction_Save)
	{
		AnimationToolSave(tool);
	}
	else if(action == EditorFileAction_Undo)
	{
		AnimationToolUndo(tool);
	}
	else if(action == EditorFileAction_Redo)
	{
		AnimationToolRedo(tool);
	}
}

internal_f void
EditorWidgetTabFileAction(editor_tab_t *tab, u32 action)
{
	widget_tool_t *tool = (widget_tool_t*)tab->state;
	if(action == EditorFileAction_Save)
	{
		WidgetToolSave(tool);
	}
	else if(action == EditorFileAction_Undo)
	{
		WidgetToolUndo(tool);
	}
	else if(action == EditorFileAction_Redo)
	{
		WidgetToolRedo(tool);
	}
}

internal_f void
EditorDataAssetTabFileAction(editor_tab_t *tab, u32 action)
{
	data_asset_inspector_t *tool = (data_asset_inspector_t*)tab->state;
	if(action == EditorFileAction_Save)
	{
		DataAssetInspectorSave(tool);
	}
	else if(action == EditorFileAction_Undo)
	{
		DataAssetInspectorUndo(tool);
	}
	else if(action == EditorFileAction_Redo)
	{
		DataAssetInspectorRedo(tool);
	}
}

internal_f void
EditorBlueprintTabFileAction(editor_tab_t *tab, u32 action)
{
	blueprint_editor_t *tool = (blueprint_editor_t*)tab->state;
	if(action == EditorFileAction_Save)
	{
		BlueprintEditorSave(tool);
	}
	else if(action == EditorFileAction_Undo)
	{
		BlueprintEditorUndo(tool);
	}
	else if(action == EditorFileAction_Redo)
	{
		BlueprintEditorRedo(tool);
	}
}

static const editor_tab_kind_desc_t k_editor_tab_kinds[] =
{
	{ EditorTab_None },
	{ EditorTab_Level,     true,  0, 0, EditorLevelTabIsDirty, 0, 0, 0, 0, EditorLevelTabFileAction },
	{ EditorTab_Actor,     true,  EditorActorTabOpen, EditorActorTabUpdate, EditorActorTabIsDirty, EditorActorTabClose,
	  EditorActorTabWriteText, EditorActorTabReadText, EditorActorTabReadFile, EditorActorTabFileAction },
	{ EditorTab_Animation, false, EditorAnimationTabOpen, EditorAnimationTabUpdate, EditorAnimationTabIsDirty, EditorAnimationTabClose, 0, 0,
	  EditorAnimationTabReadFile, EditorAnimationTabFileAction },
	{ EditorTab_Widget,    false, EditorWidgetTabOpen, EditorWidgetTabUpdate, EditorWidgetTabIsDirty, EditorWidgetTabClose, 0, 0,
	  EditorWidgetTabReadFile, EditorWidgetTabFileAction },
	{ EditorTab_DataAsset, false, EditorDataAssetTabOpen, EditorDataAssetTabUpdate, EditorDataAssetTabIsDirty, 0,
	  EditorDataAssetTabWriteText, EditorDataAssetTabReadText, EditorDataAssetTabReadFile, EditorDataAssetTabFileAction },
	{ EditorTab_Mesh,      true,  EditorMeshTabOpen, EditorMeshTabUpdate, 0, EditorMeshTabClose, 0, 0 },
	{ EditorTab_Texture,   false, EditorTextureTabOpen, EditorTextureTabUpdate, 0, EditorTextureTabClose, 0, 0 },
	{ EditorTab_Blueprint, false, EditorBlueprintTabOpen, EditorBlueprintTabUpdate, EditorBlueprintTabIsDirty, 0, 0, 0,
	  EditorBlueprintTabReadFile, EditorBlueprintTabFileAction },
	{ EditorTab_References, false, EditorReferencesTabOpen, EditorReferencesTabUpdate, 0, 0, 0, 0 },
	{ EditorTab_Tags,      false, EditorTagsTabOpen, EditorTagsTabUpdate, 0, 0, 0, 0 },
};
static_assert((ArrayCount(k_editor_tab_kinds)) == EditorTab_Num, "One row per kind of tab, in enum order");

internal_f editor_tab_kind_desc_t*
EditorTabKind(editor_tab_t *tab)
{
	return (editor_tab_kind_desc_t*)&k_editor_tab_kinds[tab->kind];
}

struct editor_tab_of_asset_t
{
	u32 asset_type;
	u32 kind;
};

/* The engine's classes. The ones added after them (what the game declares) are Data Assets. */
static const editor_tab_of_asset_t k_editor_tab_of_assets[] =
{
	{ AssetType_None,       EditorTab_None      },
	{ AssetType_Actor,      EditorTab_Actor     },
	{ AssetType_Mesh,       EditorTab_Mesh      },
	{ AssetType_Texture,    EditorTab_Texture   },
	{ AssetType_AddonShape, EditorTab_None      }, // what is painted: with the brush, on the level
	{ AssetType_Animation,  EditorTab_Animation },
	{ AssetType_Widget,     EditorTab_Widget    },
	{ AssetType_Level,      EditorTab_None      }, // it takes the place of the one on screen
	{ AssetType_Blueprint,  EditorTab_Blueprint },
	{ AssetType_InputAction, EditorTab_DataAsset },
	{ AssetType_ActionSet,  EditorTab_DataAsset },
	{ AssetType_GameMode,   EditorTab_DataAsset },
	{ AssetType_CameraEffect, EditorTab_DataAsset },
	{ AssetType_WidgetAnimation, EditorTab_DataAsset },
};
static_assert((ArrayCount(k_editor_tab_of_assets)) == AssetType_Num, "One row per class of asset of the engine, in enum order");

global_f u32
EditorTabKindOfAsset(u32 asset_type)
{
	if(asset_type < AssetType_Num)
	{
		return k_editor_tab_of_assets[asset_type].kind;
	}
	return AssetTypeIsDataAsset(asset_type) ? (u32)EditorTab_DataAsset : (u32)EditorTab_None;
}

global_f b32
EditorTabsInit(editor_tabs_t *editor_tabs, arena_t *memory)
{
	*editor_tabs = {};
	if(memory->used + EDITOR_TABS_MEMORY > memory->size)
	{
		LOG(LogEditor, Error, "The tabs do not fit in the editor's memory (memory.editor): %u KB", (u32)(EDITOR_TABS_MEMORY / 1024));
		return false;
	}
	for(u32 idx = 0;
		idx < EDITOR_TABS_MAX;
		++idx)
	{
		editor_tabs->tabs[1 + idx].memory = push_arena(memory, EDITOR_TAB_MEMORY);
	}
	b32 b_ok = true;
	for(u32 window = 0;
		window < WINDOWS_MAX;
		++window)
	{
		arena_t window_memory = push_arena(memory, EDITOR_TAB_WINDOW_MEMORY);
		b_ok = b_ok && UIInit(&editor_tabs->windows[window].ui, &window_memory);
	}
	editor_tab_t *level = &editor_tabs->tabs[EDITOR_TAB_LEVEL];
	level->kind = EditorTab_Level;
	level->ui = &g_editor.ui;
	level->notice = &g_editor.notice;
	return b_ok;
}

global_f void
EditorTabsAskOpen(editor_tabs_t *editor_tabs, name_t asset, b32 b_window, actor_handle_t actor, u32 node, name_t button)
{
	editor_tabs->ask_button = button;
	editor_tabs->ask_node = node;
	editor_tabs->ask_actor = actor;
	editor_tabs->ask_open = asset;
	editor_tabs->b_ask_window = b_window;
}

global_f void
EditorTabsAskReferences(editor_tabs_t *editor_tabs, name_t asset)
{
	editor_tabs->ask_references = asset;
}

global_f editor_tab_t*
EditorTabsFind(editor_tabs_t *editor_tabs, name_t asset)
{
	for(u32 idx = 1;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		if((tab->kind != EditorTab_None) && NameEquals(tab->asset, asset))
		{
			return tab;
		}
	}
	return 0;
}

global_f b32
EditorTabsAnyDirty(editor_tabs_t *editor_tabs)
{
	for(u32 idx = 1;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		editor_tab_is_dirty_t *is_dirty = EditorTabKind(tab)->is_dirty;
		if(is_dirty && is_dirty(tab))
		{
			return true;
		}
	}
	return false;
}

global_f void
EditorTabsAssetRenamed(editor_tabs_t *editor_tabs, engine_t *engine, name_t from, asset_files_renamed_t *renamed)
{
	for(u32 idx = EDITOR_TAB_LEVEL + 1;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		if(tab->kind == EditorTab_References)
		{
			// The names it keeps, and what it knows of the files.
			editor_references_t *editor_references = (editor_references_t*)tab->state;
			editor_references->center = NameEquals(editor_references->center, from) ? renamed->path : editor_references->center;
			for(u32 at = 0;
				at < editor_references->back_count;
				++at)
			{
				editor_references->back[at] = NameEquals(editor_references->back[at], from) ? renamed->path : editor_references->back[at];
			}
			AssetReferencesBegin(&editor_references->asset_references, SUBSYSTEM(&engine->shared_data, AssetRegistry));
			continue;
		}

		// Its own, or one of the files that changed.
		b32 b_changed = false;
		if((tab->kind != EditorTab_None) && NameEquals(tab->asset, from))
		{
			tab->asset = renamed->path;
			b_changed = true;
		}
		for(u32 at = 0;
			at < renamed->changed_count;
			++at)
		{
			b_changed = b_changed || ((tab->kind != EditorTab_None) && NameEquals(tab->asset, renamed->changed[at]));
		}
		editor_tab_read_file_t *read_file = EditorTabKind(tab)->read_file;
		if(b_changed && read_file && !read_file(tab, engine))
		{
			EditorNotify(&g_editor, LogVerbosity_Error, "%s closed: it could not be read again (see the log)", EditorFileName(NameText(tab->asset)));
			EditorTabsClose(editor_tabs, idx);
		}
	}
}

global_f u32
EditorTabsWriteUnsaved(editor_tabs_t *editor_tabs, char *text, u32 text_size)
{
	text[0] = 0;
	u32 count = 0;
	for(u32 idx = EDITOR_TAB_LEVEL + 1;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		editor_tab_is_dirty_t *is_dirty = EditorTabKind(tab)->is_dirty;
		if(!is_dirty || !is_dirty(tab))
		{
			continue;
		}
		u32 length = cstr_size(text);
		text_format(text + length, text_size - length, "%s%s", (char*)((count > 0) ? ", " : ""), EditorFileName(NameText(tab->asset)));
		++count;
	}
	return count;
}

global_f u32*
EditorTabsOfWindow(arena_t *arena, editor_tabs_t *editor_tabs, u32 window, u32 *out_count)
{
	u32 *tabs = push_array(arena, ArrayCount(editor_tabs->tabs), u32);
	u32 count = 0;
	for(u32 idx = 0;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		if((tab->kind == EditorTab_None) || (tab->window != window))
		{
			continue;
		}
		// In its place among the ones there are.
		u32 place = count++;
		while((place > 0) && (editor_tabs->tabs[tabs[place - 1]].order > tab->order))
		{
			tabs[place] = tabs[place - 1];
			--place;
		}
		tabs[place] = idx;
	}
	*out_count = count;
	return tabs;
}

/** The tab is not in its window any more (closed, or taken to another): the one on its left is in front, if it was it. */
internal_f void
EditorTabsLeaveWindow(editor_tabs_t *editor_tabs, u32 tab)
{
	editor_tab_window_t *window = &editor_tabs->windows[editor_tabs->tabs[tab].window];
	if(window->active != tab)
	{
		return;
	}
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	u32 *tabs = EditorTabsOfWindow(temp_arena, editor_tabs, editor_tabs->tabs[tab].window, &count);
	window->active = EDITOR_TAB_LEVEL; // the main window's first one; a child without tabs is closed
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		b32 b_only_left = (tabs[idx] == tab) && (idx > 0);
		if(b_only_left)
		{
			window->active = tabs[idx - 1];
			return;
		}
		if((tabs[idx] == tab) && (count > 1))
		{
			window->active = tabs[1];
			return;
		}
	}
}

internal_f void
EditorTabsMoveToWindow(editor_tabs_t *editor_tabs, u32 tab, u32 window)
{
	EditorTabsLeaveWindow(editor_tabs, tab);
	editor_tabs->tabs[tab].window = window;
	editor_tabs->tabs[tab].order = ++editor_tabs->opened_count;
	editor_tabs->windows[window].active = tab;
}

global_f void
EditorTabsClose(editor_tabs_t *editor_tabs, u32 tab_idx)
{
	editor_tab_t *tab = &editor_tabs->tabs[tab_idx];
	if((tab_idx == EDITOR_TAB_LEVEL) || (tab->kind == EditorTab_None))
	{
		return;
	}
	EditorTabsLeaveWindow(editor_tabs, tab_idx);
	if(EditorTabKind(tab)->close && tab->state)
	{
		EditorTabKind(tab)->close(tab);
	}
	// Its actors go with it: another tab here will have handles like theirs.
	for(u32 idx = 0;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		if(ActorHandleKind(editor_tabs->tabs[idx].opened_from) == tab->handle_kind)
		{
			editor_tabs->tabs[idx].opened_from = ACTOR_HANDLE_NONE;
		}
	}
	arena_t memory = tab->memory;
	*tab = {};
	tab->memory = memory;
	tab->closing_frames = EDITOR_TAB_CLOSE_FRAMES;
}

/** A new tab of this kind in the main window, in front. asset: what it is of, or its name. False with the reason, as EditorTabsOpen. */
internal_f b32
EditorTabsOpenKind(editor_tabs_t *editor_tabs, engine_t *engine, u32 kind, name_t asset, u32 asset_type, char **reason)
{
	u32 free_tab = 1;
	while((free_tab < ArrayCount(editor_tabs->tabs)) &&
	      ((editor_tabs->tabs[free_tab].kind != EditorTab_None) || (editor_tabs->tabs[free_tab].closing_frames > 0)))
	{
		++free_tab;
	}
	if(free_tab == ArrayCount(editor_tabs->tabs))
	{
		*reason = "there are too many tabs open, close one";
		return false;
	}

	editor_tab_t *tab = &editor_tabs->tabs[free_tab];
	tab->memory.used = 0;
	tab->memory.size = EDITOR_TAB_MEMORY; // the arenas taken from it made it smaller
	tab->kind = kind;
	tab->asset = asset;
	tab->asset_type = asset_type;
	tab->window = WINDOW_MAIN;
	tab->order = ++editor_tabs->opened_count;
	tab->handle_kind = HandleKind_PreviewFirst + free_tab - 1;
	if(!EditorTabKind(tab)->open(tab, engine))
	{
		// Its editor said why in its notice, which stays in the tab's memory until another one is opened there.
		*reason = (tab->notice && tab->notice->text[0]) ? tab->notice->text : (char*)"it could not be opened: see Log (F1)";
		EditorTabsClose(editor_tabs, free_tab);
		return false;
	}
	editor_tabs->windows[WINDOW_MAIN].active = free_tab;
	LOG(LogEditor, Log, "Opened %s", NameText(asset));
	return true;
}

global_f b32
EditorTabsOpen(editor_tabs_t *editor_tabs, engine_t *engine, asset_t *asset, char **reason)
{
	u32 kind = EditorTabKindOfAsset(asset->type);
	if(kind == EditorTab_None)
	{
		*reason = (asset->type == AssetType_AddonShape) ? (char*)"what is painted is edited on the level, with the brush (B)" :
			(char*)"its class has no editor of its own";
		return false;
	}
	return EditorTabsOpenKind(editor_tabs, engine, kind, asset->path, asset->type, reason);
}

global_f buffer_t*
EditorTabsWriteTexts(arena_t *arena, editor_tabs_t *editor_tabs)
{
	buffer_t *texts = push_array_zeroed(arena, ArrayCount(editor_tabs->tabs), buffer_t);
	for(u32 idx = 0;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		editor_tab_write_text_t *write_text = EditorTabKind(tab)->write_text;
		if(write_text && !write_text(tab, arena, &texts[idx]))
		{
			LOG(LogEditor, Error, "%s could not be kept to read it with the game's new types", NameText(tab->asset));
			texts[idx] = {};
		}
	}
	return texts;
}

global_f void
EditorTabsReadTexts(editor_tabs_t *editor_tabs, engine_t *engine, buffer_t *texts)
{
	for(u32 idx = 0;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		editor_tab_read_text_t *read_text = EditorTabKind(tab)->read_text;
		if(read_text && (!texts[idx].data || !read_text(tab, engine, texts[idx])))
		{
			EditorNotify(&g_editor, LogVerbosity_Error, "%s closed: it could not be read with the game's new types", EditorFileName(NameText(tab->asset)));
			EditorTabsClose(editor_tabs, idx);
		}
	}
}

/////////////////////
//// Their UI

/** A tab: the colour of its class, its name, a dot if it is not saved, and its x. */
internal_f void
EditorTabsBuildTab(editor_tabs_t *editor_tabs, u32 tab_idx, u32 window, ui_state_t *ui, ui_rect_t rect, char *name)
{
	editor_tab_t *tab = &editor_tabs->tabs[tab_idx];
	b32 b_level = (tab_idx == EDITOR_TAB_LEVEL);
	b32 b_active = (editor_tabs->windows[window].active == tab_idx);
	editor_tab_is_dirty_t *is_dirty = EditorTabKind(tab)->is_dirty;
	b32 b_dirty = is_dirty && is_dirty(tab);
	ui_color_t color = EditorAssetTypeColor(b_level ? (u32)AssetType_Level : tab->asset_type);

	// Keyed by its place: another asset there is another box after the frames its memory waits.
	char key[32];
	text_format(key, sizeof(key), "###tab_%u", tab_idx);
	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip;
	ui_box_t *box = UIBuildBoxAt(ui, flags, key, rect);
	box->background_color = b_active ? ui->theme.button_background : ui->theme.panel_background;
	ui_signal_t signal = UISignalFromBox(ui, box);

	f32 width = rect.x1 - rect.x0;
	f32 height = rect.y1 - rect.y0;
	f32 close_x = b_level ? width : (width - 22.0f);
	f32 name_right = close_x - (b_dirty ? 12.0f : 0.0f);
	UIPushParent(ui, box);
	ui_box_t *strip = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, "", { 0.0f, 0.0f, width, b_active ? 3.0f : 1.0f });
	strip->background_color = color;
	ui_box_t *label = EditorBrowserTextAt(ui, { 4.0f, 2.0f, name_right, height }, name, cstr_size(name),
	                                      b_active ? ui->theme.text : ui->theme.text_weak);
	label->flags |= UIBoxFlag_Clip;
	if(b_dirty)
	{
		f32 middle = F32Floor(height * 0.5f);
		ui_box_t *dot = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, "", { close_x - 8.0f, middle - 2.0f, close_x - 2.0f, middle + 4.0f });
		dot->background_color = ui->theme.accent;
	}
	b32 b_close = false;
	if(!b_level)
	{
		ui_box_t *close = UIBuildBoxAt(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText | UIBoxFlag_TextCenterX, "x###close", { close_x, 3.0f, width - 2.0f, height });
		ui_signal_t close_signal = UISignalFromBox(ui, close);
		close->text_color = close_signal.b_hovering ? ui->theme.accent : ui->theme.text_weak;
		b_close = close_signal.b_clicked;
	}
	UIPopParent(ui);

	editor_tab_request_t *request = &editor_tabs->request;
	if(signal.b_pressed)
	{
		*request = { EditorTabRequest_Show, tab_idx };
	}
	if(b_close)
	{
		*request = { EditorTabRequest_Close, tab_idx };
	}
	if(signal.b_right_clicked && !b_level)
	{
		editor_tabs->windows[window].menu_tab = tab_idx;
		UIPopupOpen(ui, UIKeyFromString(0, "###tab_menu"));
	}

	// Pulled out of the tabs: its name goes with the mouse, and where it is let go is its new place.
	ui_input_t *input = &ui->input;
	b32 b_outside = (input->mouse_y > rect.y1 + EDITOR_TABS_HEIGHT * 0.5f) || (input->mouse_y < -10.0f) || (input->mouse_x < 0.0f) ||
	                (input->mouse_x >= input->window_width);
	if(b_level || !signal.b_drag_started || !b_outside)
	{
		return;
	}
	if(signal.b_released)
	{
		*request = { EditorTabRequest_Move, tab_idx, (s32)input->mouse_x, (s32)input->mouse_y };
		return;
	}
	ui_box_t *dragged = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_NoMouse, "",
	                                 { input->mouse_x + 8.0f, input->mouse_y + 8.0f, input->mouse_x + 8.0f + width, input->mouse_y + 8.0f + height });
	dragged->border_color = color;
	UIPushParent(ui, dragged);
	EditorBrowserTextAt(ui, { 4.0f, 2.0f, width, height }, name, cstr_size(name), ui->theme.text);
	UIPopParent(ui);
}

/** The menu of the right button on a tab. */
internal_f void
EditorTabsBuildMenu(editor_tabs_t *editor_tabs, u32 window, ui_state_t *ui)
{
	if(!UIPopupBeginAtMouse(ui, UIKeyFromString(0, "###tab_menu"), EDITOR_TAB_MENU_WIDTH))
	{
		return;
	}
	u32 tab = editor_tabs->windows[window].menu_tab;
	if((editor_tabs->tabs[tab].kind != EditorTab_References) && UIDropdownItem(ui, "References###tab_references", false))
	{
		EditorTabsAskReferences(editor_tabs, editor_tabs->tabs[tab].asset);
	}
	if((window == WINDOW_MAIN) && UIDropdownItem(ui, "Move to a new window###tab_window", false))
	{
		editor_tabs->request = { EditorTabRequest_Move, tab, 60, 90 };
	}
	if((window != WINDOW_MAIN) && UIDropdownItem(ui, "Move to the main window###tab_main", false))
	{
		EditorTabsMoveToWindow(editor_tabs, tab, WINDOW_MAIN);
	}
	if(UIDropdownItem(ui, "Close (Ctrl+W)###tab_close", false))
	{
		editor_tabs->request = { EditorTabRequest_Close, tab };
	}
	UIDropdownEnd(ui);
}

global_f f32
EditorTabsBottom(u32 window)
{
	return ((window == WINDOW_MAIN) ? EDITOR_MENU_HEIGHT : 0.0f) + EDITOR_TABS_HEIGHT;
}

/** While the game plays, at the right of the tabs: Stop. Here it covers nothing of the game, and it is there with any tab in front. */
internal_f void
EditorTabsBuildStop(editor_tabs_t *editor_tabs, ui_state_t *ui, f32 window_width)
{
	if(!g_editor.b_playing)
	{
		return;
	}
	f32 bottom = EditorTabsBottom(WINDOW_MAIN);
	ui_box_t *row = UIBuildBoxAt(ui, 0, "###play_buttons", { window_width - EDITOR_TABS_PLAY_WIDTH, bottom - EDITOR_TABS_HEIGHT + 3.0f, window_width, bottom });
	row->child_layout_axis = UIAxis_X;
	UIPushParent(ui, row);
	ui_signal_t stop = UIButton(ui, "Stop###play_stop");
	stop.box->text_color = ui->theme.accent;
	if(stop.b_clicked)
	{
		editor_tabs->menu_asked.item = EditorMenuItem_Play;
	}
	UIPopParent(ui);
}

/** What was picked in the menu bar, before anything of this frame is built. What is of the level brings it to the front. */
internal_f void
EditorTabsApplyMenu(editor_tabs_t *editor_tabs)
{
	editor_menu_asked_t asked = editor_tabs->menu_asked;
	editor_tabs->menu_asked = {};
	editor_tabs->b_play_stop_clicked = (asked.item == EditorMenuItem_Play);
	editor_tabs->b_play_cooked_clicked = (asked.item == EditorMenuItem_PlayCooked);
	editor_tabs->b_build_clicked = (asked.item == EditorMenuItem_BuildGame);
	editor_tabs->b_cook_clicked = (asked.item == EditorMenuItem_Cook);
	if(editor_tabs->b_play_stop_clicked || editor_tabs->b_play_cooked_clicked)
	{
		editor_tabs->windows[WINDOW_MAIN].active = EDITOR_TAB_LEVEL;
	}

	switch(asked.item)
	{
		case EditorMenuItem_Save:
		case EditorMenuItem_Undo:
		case EditorMenuItem_Redo:
		{
			editor_tab_t *tab = &editor_tabs->tabs[editor_tabs->windows[WINDOW_MAIN].active];
			editor_tab_file_action_t *file_action = EditorTabKind(tab)->file_action;
			if(file_action)
			{
				file_action(tab, (asked.item == EditorMenuItem_Save) ? EditorFileAction_Save :
				            ((asked.item == EditorMenuItem_Undo) ? EditorFileAction_Undo : EditorFileAction_Redo));
			}
		}break;

		case EditorMenuItem_Tool:
		{
			EditorOpenTool(&g_editor, asked.tool);
		}break;

		case EditorMenuItem_Tags:
		{
			editor_tabs->b_ask_tags = true;
		}break;

		// The panel of the level, with that one in front; if it already was, it closes.
		case EditorMenuItem_SettingsEngine:
		case EditorMenuItem_SettingsGame:
		case EditorMenuItem_SettingsCook:
		{
			u32 category = (asked.item == EditorMenuItem_SettingsEngine) ? (u32)ConfigCategory_Engine :
				((asked.item == EditorMenuItem_SettingsGame) ? (u32)ConfigCategory_Game : (u32)EDITOR_SETTINGS_COOK);
			b32 b_shown = g_editor.b_settings_open && (g_editor.settings_category == category) &&
				(editor_tabs->windows[WINDOW_MAIN].active == EDITOR_TAB_LEVEL);
			editor_tabs->windows[WINDOW_MAIN].active = EDITOR_TAB_LEVEL;
			g_editor.b_settings_open = !b_shown;
			g_editor.settings_category = category;
		}break;
	}
}

global_f void
EditorTabsBuild(editor_tabs_t *editor_tabs, u32 window, ui_input_t *input, ui_draw_list_t *draw, font_t *font, name_t level_path)
{
	SCRATCH_ARENA(&g_memory.transient);
	ui_state_t *ui = &editor_tabs->windows[window].ui;
	UIBeginFrame(ui, input, draw);
	UIPushFont(ui, font);
	UIPushTextPadding(ui, 4.0f);
	f32 bottom = EditorTabsBottom(window);
	f32 top = bottom - EDITOR_TABS_HEIGHT;
	ui_box_t *back = UIBuildBoxAt(ui, UIBoxFlag_DrawBackground, "###tabs", { 0.0f, top, input->window_width, bottom });
	back->background_color = ui->theme.background;

	// Each one as wide as its name; when they do not fit, all narrower.
	u32 count = 0;
	u32 *tabs = EditorTabsOfWindow(temp_arena, editor_tabs, window, &count);
	f32 *widths = push_array(temp_arena, count + 1, f32);
	char **names = push_array(temp_arena, count + 1, char*);
	f32 total = 0.0f;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[tabs[idx]];
		names[idx] = !NameIsNone(tab->asset) ? EditorFileName(NameText(tab->asset)) :
			(!NameIsNone(level_path) ? EditorFileName(NameText(level_path)) : (char*)"New level");
		f32 width = F32Round(FontTextWidth(font, names[idx], cstr_size(names[idx]))) + 54.0f;
		widths[idx] = (width < EDITOR_TAB_WIDTH_MAX) ? width : EDITOR_TAB_WIDTH_MAX;
		total += widths[idx] + 2.0f;
	}
	f32 room = input->window_width - (((window == WINDOW_MAIN) && g_editor.b_playing) ? EDITOR_TABS_PLAY_WIDTH : 0.0f);
	f32 shrink = (total > room) ? (room / total) : 1.0f;
	f32 x = 0.0f;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		f32 width = F32Floor(widths[idx] * shrink);
		EditorTabsBuildTab(editor_tabs, tabs[idx], window, ui, { x, top + 2.0f, x + width, bottom }, names[idx]);
		x += width + 2.0f;
	}
	EditorTabsBuildMenu(editor_tabs, window, ui);
	if(window == WINDOW_MAIN)
	{
		EditorTabsBuildStop(editor_tabs, ui, input->window_width);
		editor_menu_asked_t asked = EditorMenuBuild(ui, input->window_width, &editor_tabs->menu_state);
		if(asked.item != EditorMenuItem_None)
		{
			editor_tabs->menu_asked = asked;
		}
	}
	UIPopTextPadding(ui);
	UIPopFont(ui);
}

/////////////////////
//// A frame

/** The mouse is not over this UI: far from everything. What was pressed elsewhere in the same window still is a press outside (it closes
 * a list); in another window it is nothing. */
internal_f void
EditorTabsTakeMouse(ui_input_t *input, b32 b_other_window)
{
	input->mouse_x = -100000.0f;
	input->mouse_y = -100000.0f;
	input->wheel = 0.0f;
	input->b_mouse_elsewhere = true;
	if(b_other_window)
	{
		input->b_left_down = false;
		input->b_left_pressed = false;
		input->b_left_released = false;
		input->b_right_pressed = false;
	}
}

internal_f void
EditorTabsTakeKeyboard(ui_input_t *input)
{
	input->text = 0;
	input->text_count = 0;
	input->b_enter_pressed = false;
	input->b_escape_pressed = false;
	input->b_keyboard_elsewhere = true;
}

/** One window: its tabs, and under them the one in front. The level also runs behind another one. */
internal_f void
EditorTabsRunWindow(editor_tabs_t *editor_tabs, engine_t *engine, u32 window_idx, f32 dt)
{
	window_manager_t *window_manager = &engine->window_manager;
	if(window_idx == WINDOW_MAIN)
	{
		EditorTabsApplyMenu(editor_tabs);
	}
	f32 top = EditorTabsBottom(window_idx);
	editor_tab_window_t *window = &editor_tabs->windows[window_idx];
	editor_tab_t *tab = &editor_tabs->tabs[window->active];
	b32 b_main = (window_idx == WINDOW_MAIN);
	b32 b_level = (window->active == EDITOR_TAB_LEVEL);
	frame_data_t *shown = EngineWindowFrame(engine, window_idx);

	editor_tab_frame_t frame = {};
	frame.engine = engine;
	frame.window = window_idx;
	WindowGetClientSize(WindowManagerGet(window_manager, window_idx), &frame.window_width, &frame.window_height);
	frame.draw = &shown->ui_draw;
	frame.debug_draw = &shown->debug_draw;
	frame.font = &g_editor_ui.fonts[EditorFont_UI];
	frame.mono_font = &g_editor_ui.fonts[EditorFont_Mono];
	frame.dt = dt;

	// Whose the mouse and the keys are: this window's?
	ui_input_t input = EditorUIInput(frame.window_width, frame.window_height);
	if(window_manager->mouse_window != window_idx)
	{
		EditorTabsTakeMouse(&input, true);
	}
	b32 b_keys_here = (window_manager->focus_window == window_idx) || (b_main && (window_manager->focus_window == WINDOW_NONE));
	if(!b_keys_here)
	{
		EditorTabsTakeKeyboard(&input);
	}

	// Minimized: there is nothing to build (the level still runs).
	b32 b_visible = (frame.window_width > 0) && ((f32)frame.window_height > top);
	ui_input_t content_input = input;
	if(b_visible)
	{
		// The tabs. Not in the middle of a drag of what is under them.
		ui_input_t tabs_input = input;
		b32 b_content_busy = (tab->ui->active_key != 0);
		if(b_content_busy)
		{
			EditorTabsTakeMouse(&tabs_input, true);
		}
		live_level_t *level = &SUBSYSTEM(&engine->shared_data, Level)->live;
		name_t level_path = level->path ? NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), level->path) : NAME_NONE;
		editor_menu_state_t *menu_state = &editor_tabs->menu_state;
		menu_state->b_playing = g_editor.b_playing;
		menu_state->b_file = EditorTabKind(tab)->file_action && !(b_level && g_editor.b_playing);
		menu_state->b_building = (engine->game_build.process != 0) && !engine->game_build.b_cook;
		menu_state->b_cooking = (engine->game_build.process != 0) && engine->game_build.b_cook;
		EditorTabsBuild(editor_tabs, window_idx, &tabs_input, frame.draw, frame.font, level_path);
		if(b_keys_here && !b_level && input.b_ctrl && IsKeyJustPressed(InputKey_W) && !UIWantsKeyboard(tab->ui))
		{
			editor_tabs->request = { EditorTabRequest_Close, window->active };
		}

		// What is left for the one in front.
		content_input.mouse_y -= top;
		content_input.window_height -= top;
		if(!b_content_busy && !content_input.b_mouse_elsewhere && UIWantsMouse(&window->ui))
		{
			EditorTabsTakeMouse(&content_input, false);
		}
		if(b_keys_here && UIWantsKeyboard(&window->ui))
		{
			EditorTabsTakeKeyboard(&content_input);
		}
	}
	frame.ui_input = &content_input;

	if(b_main)
	{
		if(!b_level)
		{
			engine->view.camera = 0;
			engine->view.selected_entity_id = ENTITY_ID_NONE;
			engine->view.isolated_entity_id = ENTITY_ID_NONE;
			shown->b_scene = EditorTabKind(tab)->b_scene;
		}
		EditorRunLevel(engine, editor_tabs, &frame, !b_level);
	}
	else
	{
		shown->b_shown = b_visible;
		shown->b_scene = EditorTabKind(tab)->b_scene;
	}
	if(!b_visible)
	{
		return;
	}
	if(!b_level)
	{
		EditorTabKind(tab)->update(tab, &frame);
	}

	// Under the tabs, and then the tabs.
	UIDrawMoveDown(frame.draw, top);
	UIEndFrame(&window->ui);
	if(b_main && !b_level)
	{
		// What the level's editor says is for whoever is looking.
		EditorNoticeDraw(&g_editor.notice, &window->ui, dt, frame.draw, frame.font, 0.0f, input.window_width, input.window_height - EDITOR_UI_MARGIN);
	}
}

/** The tab may go: nothing to save in it, or it was asked twice. If not, it is brought to the front, saying so. */
internal_f b32
EditorTabsMayClose(editor_tabs_t *editor_tabs, u32 tab_idx)
{
	editor_tab_t *tab = &editor_tabs->tabs[tab_idx];
	editor_tab_is_dirty_t *is_dirty = EditorTabKind(tab)->is_dirty;
	if(EditorNoticeMayClose(tab->notice, is_dirty && is_dirty(tab)))
	{
		return true;
	}
	editor_tabs->windows[tab->window].active = tab_idx;
	return false;
}

/** The tab to the window whose tabs are at this point of the screen, or to a new one there. */
internal_f void
EditorTabsMoveToScreen(editor_tabs_t *editor_tabs, engine_t *engine, u32 tab_idx, s32 screen_x, s32 screen_y)
{
	window_manager_t *window_manager = &engine->window_manager;
	editor_tab_t *tab = &editor_tabs->tabs[tab_idx];
	for(u32 window_idx = 0;
		window_idx < WINDOWS_MAX;
		++window_idx)
	{
		window_t *window = WindowManagerGet(window_manager, window_idx);
		if(!window || (window_idx == tab->window))
		{
			continue;
		}
		s32 left = 0;
		s32 top = 0;
		u32 width = 0;
		u32 height = 0;
		WindowClientToScreen(window, 0, 0, &left, &top);
		WindowGetClientSize(window, &width, &height);
		if((screen_x >= left) && (screen_x < left + (s32)width) && (screen_y >= top) && (screen_y < top + (s32)EditorTabsBottom(window_idx)))
		{
			EditorTabsMoveToWindow(editor_tabs, tab_idx, window_idx);
			WindowBringToFront(window);
			return;
		}
	}

	// Alone in a child, it already has its own.
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	EditorTabsOfWindow(temp_arena, editor_tabs, tab->window, &count);
	if((tab->window != WINDOW_MAIN) && (count == 1))
	{
		return;
	}
	u32 window_idx = WindowManagerOpen(window_manager, EditorFileName(NameText(tab->asset)), screen_x - 40, screen_y - 10, EDITOR_TAB_WINDOW_WIDTH,
	                                   EDITOR_TAB_WINDOW_HEIGHT);
	if(window_idx == WINDOW_NONE)
	{
		EditorNotify(&g_editor, LogVerbosity_Warning, "No more windows (%u at most): it stays in its tab", WINDOW_CHILDREN_MAX);
		return;
	}
	editor_tabs->windows[window_idx].titled = tab->asset;
	EditorTabsMoveToWindow(editor_tabs, tab_idx, window_idx);
}

/** Of the tab of a blueprint, this box in the middle; 0 = as it is. */
internal_f void
EditorTabShowNode(editor_tab_t *tab, u32 node, name_t button)
{
	if((tab->kind == EditorTab_Blueprint) && !NameIsNone(button))
	{
		((blueprint_editor_t*)tab->state)->ask_button = button;
	}
	if((tab->kind == EditorTab_Blueprint) && (node != 0))
	{
		((blueprint_editor_t*)tab->state)->ask_show = node;
	}
}

/** The asset to a tab (or the one it has to the front), and to a window if it was asked so. */
internal_f void
EditorTabsApplyOpen(editor_tabs_t *editor_tabs, engine_t *engine)
{
	name_t path = editor_tabs->ask_open;
	editor_tabs->ask_open = NAME_NONE;
	editor_tab_t *tab = EditorTabsFind(editor_tabs, path);
	if(tab)
	{
		tab->opened_from = editor_tabs->ask_actor;
		EditorTabShowNode(tab, editor_tabs->ask_node, editor_tabs->ask_button);
		editor_tabs->windows[tab->window].active = (u32)(tab - editor_tabs->tabs);
		if(tab->window != WINDOW_MAIN)
		{
			WindowBringToFront(WindowManagerGet(&engine->window_manager, tab->window));
		}
		return;
	}
	asset_t *asset = AssetRegistryFind(SUBSYSTEM(&engine->shared_data, AssetRegistry), path);
	char *reason = "there is no such asset";
	if(!asset || !EditorTabsOpen(editor_tabs, engine, asset, &reason))
	{
		LOG(LogEditor, Warning, "%s not opened: %s", NameText(path), reason);
		EditorNotify(&g_editor, LogVerbosity_Warning, "%s: %s", EditorFileName(NameText(path)), reason);
		return;
	}
	tab = &editor_tabs->tabs[editor_tabs->windows[WINDOW_MAIN].active];
	tab->opened_from = editor_tabs->ask_actor;
	EditorTabShowNode(tab, editor_tabs->ask_node, editor_tabs->ask_button);
	if(!editor_tabs->b_ask_window)
	{
		WindowBringToFront(&engine->main_window); // it may have been asked from another one
	}
	else
	{
		s32 x = 0;
		s32 y = 0;
		WindowClientToScreen(&engine->main_window, 100, 100, &x, &y);
		EditorTabsMoveToScreen(editor_tabs, engine, editor_tabs->windows[WINDOW_MAIN].active, x, y);
	}
}

/** The references of an asset, in the tab there is for them or a new one. */
internal_f void
EditorTabsApplyReferences(editor_tabs_t *editor_tabs, engine_t *engine)
{
	name_t asset = editor_tabs->ask_references;
	editor_tabs->ask_references = NAME_NONE;
	name_t name = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)EDITOR_REFERENCES_TAB);
	editor_tab_t *tab = EditorTabsFind(editor_tabs, name);
	char *reason = 0;
	if(!tab && !EditorTabsOpenKind(editor_tabs, engine, EditorTab_References, name, AssetType_None, &reason))
	{
		EditorNotify(&g_editor, LogVerbosity_Warning, "References: %s", reason);
		return;
	}
	tab = EditorTabsFind(editor_tabs, name);
	EditorReferencesShow((editor_references_t*)tab->state, asset);
	editor_tabs->windows[tab->window].active = (u32)(tab - editor_tabs->tabs);
	WindowBringToFront(WindowManagerGet(&engine->window_manager, tab->window));
}

/** The tab of the gameplay tags, the one there is or a new one, to the front. */
internal_f void
EditorTabsApplyTags(editor_tabs_t *editor_tabs, engine_t *engine)
{
	editor_tabs->b_ask_tags = false;
	name_t name = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)EDITOR_TAGS_TAB);
	char *reason = 0;
	if(!EditorTabsFind(editor_tabs, name) && !EditorTabsOpenKind(editor_tabs, engine, EditorTab_Tags, name, AssetType_None, &reason))
	{
		EditorNotify(&g_editor, LogVerbosity_Warning, "Tags: %s", reason);
		return;
	}
	editor_tab_t *tab = EditorTabsFind(editor_tabs, name);
	editor_tabs->windows[tab->window].active = (u32)(tab - editor_tabs->tabs);
	WindowBringToFront(WindowManagerGet(&engine->window_manager, tab->window));
}

/** What was asked in the tab of the tags that changes files: the editor does it, and it is said there. */
internal_f void
EditorTabsApplyTagChange(editor_tabs_t *editor_tabs, engine_t *engine)
{
	editor_tab_t *tab = EditorTabsFind(editor_tabs, NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)EDITOR_TAGS_TAB));
	editor_tags_t *editor_tags = tab ? (editor_tags_t*)tab->state : 0;
	if(!editor_tags || (editor_tags->asked == EditorTagsAsked_None))
	{
		return;
	}
	u32 asked = editor_tags->asked;
	editor_tags->asked = EditorTagsAsked_None;
	if(asked == EditorTagsAsked_Rename)
	{
		name_t renamed = EditorRenameTag(&g_editor, engine, editor_tabs, editor_tags->selected, editor_tags->asked_text);
		editor_tags->selected = NameIsNone(renamed) ? editor_tags->selected : renamed;
	}
	else if(EditorDeleteTag(&g_editor, engine, editor_tabs, editor_tags->selected))
	{
		editor_tags->selected = NAME_NONE;
	}
	EditorTagsCountAgain(editor_tags);
	editor_tags->notice = g_editor.notice;
	g_editor.notice = {};
}

/** What was asked while the windows were built. */
internal_f void
EditorTabsApplyRequests(editor_tabs_t *editor_tabs, engine_t *engine)
{
	editor_tab_request_t request = editor_tabs->request;
	editor_tabs->request = {};
	editor_tab_t *tab = &editor_tabs->tabs[request.tab];
	if((request.request == EditorTabRequest_Show) && (tab->kind != EditorTab_None))
	{
		editor_tabs->windows[tab->window].active = request.tab;
	}
	else if((request.request == EditorTabRequest_Close) && (tab->kind != EditorTab_None) && EditorTabsMayClose(editor_tabs, request.tab))
	{
		EditorTabsClose(editor_tabs, request.tab);
	}
	else if((request.request == EditorTabRequest_Move) && (tab->kind != EditorTab_None))
	{
		s32 x = 0;
		s32 y = 0;
		WindowClientToScreen(WindowManagerGet(&engine->window_manager, tab->window), request.x, request.y, &x, &y);
		EditorTabsMoveToScreen(editor_tabs, engine, request.tab, x, y);
	}
	if(!NameIsNone(editor_tabs->ask_references))
	{
		EditorTabsApplyReferences(editor_tabs, engine);
	}
	if(!NameIsNone(editor_tabs->ask_open))
	{
		EditorTabsApplyOpen(editor_tabs, engine);
	}
	if(editor_tabs->b_ask_tags)
	{
		EditorTabsApplyTags(editor_tabs, engine);
	}
	EditorTabsApplyTagChange(editor_tabs, engine);
}

/** The children: the one whose x was pressed closes with its tabs, one left without them too; and each has the name of what it shows. */
internal_f void
EditorTabsUpdateWindows(editor_tabs_t *editor_tabs, engine_t *engine)
{
	SCRATCH_ARENA(&g_memory.transient);
	for(u32 window_idx = 1;
		window_idx < WINDOWS_MAX;
		++window_idx)
	{
		window_t *window = WindowManagerGet(&engine->window_manager, window_idx);
		if(!window)
		{
			continue;
		}
		u32 count = 0;
		u32 *tabs = EditorTabsOfWindow(temp_arena, editor_tabs, window_idx, &count);
		if(window->b_close_asked)
		{
			window->b_close_asked = false;
			for(u32 idx = 0;
				idx < count;
				++idx)
			{
				if(EditorTabsMayClose(editor_tabs, tabs[idx]))
				{
					EditorTabsClose(editor_tabs, tabs[idx]);
				}
			}
			tabs = EditorTabsOfWindow(temp_arena, editor_tabs, window_idx, &count);
		}
		if(count == 0)
		{
			WindowManagerClose(&engine->window_manager, window_idx);
			continue;
		}
		editor_tab_window_t *tab_window = &editor_tabs->windows[window_idx];
		name_t asset = editor_tabs->tabs[tab_window->active].asset;
		if(!NameEquals(asset, tab_window->titled))
		{
			tab_window->titled = asset;
			WindowSetTitle(window, EditorFileName(NameText(asset)));
		}
	}
}

global_f EDITOR_INIT(EditorInit)
{
	arena_t *memory = EngineRequestMemory(enum_memory_sandbox_editor);
	level_desc_t *snapshot = LevelDescCreate(memory, CONFIG(&engine->shared_data, Engine)->limits.max_actors);
	editor_command_t *history = push_array(memory, EDITOR_UNDO_MAX, editor_command_t);
	EditorStateInit(&g_editor, snapshot, history);
	g_editor.shared_data = &engine->shared_data;
	b32 b_ui = EditorInitUI(&engine->ui, &g_editor_ui, &g_editor.ui);
	g_editor.b_ui_ready = EditorTabsInit(&g_editor_tabs, memory) && b_ui;
	EditorScriptStart(engine);
}

global_f EDITOR_RUN_FRAME(EditorRunFrame)
{
	editor_tabs_t *editor_tabs = &g_editor_tabs;
	window_manager_t *window_manager = &engine->window_manager;
	if(!g_editor.b_ui_ready)
	{
		return false; // logged when it started: without its UI there is no editor
	}

	// --asset: this one opens with the editor.
	if(!editor_tabs->b_start_done)
	{
		editor_tabs->b_start_done = true;
		if(CommandLineHas("asset"))
		{
			EditorTabsAskOpen(editor_tabs, NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), CommandLineGet("asset")), false, ACTOR_HANDLE_NONE);
		}
	}

	for(u32 idx = 1;
		idx < ArrayCount(editor_tabs->tabs);
		++idx)
	{
		editor_tab_t *tab = &editor_tabs->tabs[idx];
		tab->closing_frames -= (tab->closing_frames > 0) ? 1 : 0;
		if(tab->world)
		{
			ActorManagerBeginFrame(tab->world);
		}
	}

	for(u32 window_idx = 0;
		window_idx < WINDOWS_MAX;
		++window_idx)
	{
		if(WindowManagerGet(window_manager, window_idx))
		{
			EditorTabsRunWindow(editor_tabs, engine, window_idx, dt);
		}
	}
	EditorTabsApplyRequests(editor_tabs, engine);
	EditorTabsUpdateWindows(editor_tabs, engine);

	// Quitting loses what the tabs have too. Esc and the engine's letters are only for the level, in front and with the keyboard.
	b32 b_other_window = (window_manager->focus_window != WINDOW_MAIN) && (window_manager->focus_window != WINDOW_NONE);
	engine->quit.b_unsaved_changes = engine->quit.b_unsaved_changes || EditorTabsAnyDirty(editor_tabs);
	engine->quit.b_keyboard_captured = engine->quit.b_keyboard_captured || b_other_window ||
		(editor_tabs->windows[WINDOW_MAIN].active != EDITOR_TAB_LEVEL);
	return true;
}

#endif // WITH_EDITOR
