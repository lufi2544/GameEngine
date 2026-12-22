/* date = December 20th 2026 */

global_f b32
GameModeManagerInit(game_mode_manager_t *game_mode_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*game_mode_manager = {};
	game_mode_manager->shared_data = shared_data;
	return true;
}

internal_f game_mode_t*
GameModeManagerMode(game_mode_manager_t *game_mode_manager, u32 type)
{
	if((type == 0) || (type >= GAME_MODE_TYPES_MAX) || !game_mode_manager->modes[type].b_registered)
	{
		return 0;
	}
	return &game_mode_manager->modes[type];
}

global_f u32
GameModeManagerRegister(game_mode_manager_t *game_mode_manager, game_mode_callbacks_desc_t *callbacks, u32 count,
                        void *state_memory, u32 state_size, arena_t *scratch, void *context)
{
	if(!game_mode_manager)
	{
		return 0;
	}
	game_mode_manager->context = context;
	game_mode_manager->state_memory = (u8*)state_memory;
	game_mode_manager->state_size = state_memory ? state_size : 0;
	game_mode_manager->scratch = scratch;
	u32 registered = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		game_mode_callbacks_desc_t *desc = &callbacks[idx];
		char *name = GameModuleDataGameModeName(desc->type);
		if(!name)
		{
			LOG(LogGameModule, Error, "GameModeManagerRegister: the game declares no game mode %u (GameModuleData)", desc->type);
			continue;
		}
		if(desc->state_size > game_mode_manager->state_size)
		{
			LOG(LogGameModule, Error, "GameModeManagerRegister: the state of %s takes %u bytes and its block has %u", name,
			    desc->state_size, game_mode_manager->state_size);
			continue;
		}
		game_mode_t *game_mode = &game_mode_manager->modes[desc->type];
		game_mode->b_registered = true;
		game_mode->state_size = desc->state_size;
		game_mode->begin = desc->begin;
		game_mode->update = desc->update;
		game_mode->end = desc->end;
		++registered;
	}
	return registered;
}

/* What its callbacks get. input 0 and dt 0 outside update. */
internal_f game_mode_frame_t
GameModeManagerFrame(game_mode_manager_t *game_mode_manager, u32 type, input_t *input, f32 dt)
{
	game_mode_frame_t frame = {};
	frame.shared_data = game_mode_manager->shared_data;
	frame.input = input;
	frame.dt = dt;
	frame.type = type;
	frame.state = game_mode_manager->state_memory;
	frame.state_size = game_mode_manager->modes[type].state_size;
	frame.scratch = game_mode_manager->scratch;
	frame.camera = game_mode_manager->camera;
	frame.world_overlay = game_mode_manager->world_overlay;
	frame.debug_draw = game_mode_manager->debug_draw;
	frame.b_ui_has_mouse = game_mode_manager->b_ui_has_mouse;
	return frame;
}

global_f void
GameModeManagerSetUIHasMouse(game_mode_manager_t *game_mode_manager, b32 b_ui_has_mouse)
{
	if(game_mode_manager)
	{
		game_mode_manager->b_ui_has_mouse = b_ui_has_mouse;
	}
}

global_f void
GameModeManagerSetDraw(game_mode_manager_t *game_mode_manager, camera_t *camera, debug_draw_list_t *world_overlay,
                       debug_draw_list_t *debug_draw)
{
	if(game_mode_manager)
	{
		game_mode_manager->camera = camera;
		game_mode_manager->world_overlay = world_overlay;
		game_mode_manager->debug_draw = debug_draw;
	}
}

/* It is in use from now on: its state zero, then its begin. */
internal_f void
GameModeManagerBegin(game_mode_manager_t *game_mode_manager, u32 type)
{
	game_mode_t *game_mode = &game_mode_manager->modes[type];
	if(game_mode->state_size > 0)
	{
		bytes_set(game_mode_manager->state_memory, 0, game_mode->state_size); // nothing of the last mode
	}
	game_mode_manager->active = type;
	LOG(LogGameModule, Log, "Game mode %s begins", GameModuleDataGameModeName(type));
	if(game_mode->begin)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, type, 0, 0.0f);
		game_mode->begin(game_mode_manager->context, &frame);
	}
}

global_f b32
GameModeManagerRequest(game_mode_manager_t *game_mode_manager, u32 type)
{
	if(!game_mode_manager)
	{
		return false;
	}
	if(!GameModeManagerMode(game_mode_manager, type))
	{
		LOG(LogGameModule, Error, "GameModeManagerRequest: the game mode %u is not registered", type);
		return false;
	}
	game_mode_manager->requested = type;
	return true;
}

global_f u32
GameModeManagerActive(game_mode_manager_t *game_mode_manager)
{
	return game_mode_manager ? game_mode_manager->active : 0;
}

global_f void
GameModeManagerStart(game_mode_manager_t *game_mode_manager, name_t level_game_mode)
{
	if(!game_mode_manager)
	{
		return;
	}
	GameModeManagerStop(game_mode_manager);
	game_mode_manager->requested = 0;
	u32 type = GameModuleDataGameModeDefault();
	if(!NameIsNone(level_game_mode))
	{
		u32 named = GameModuleDataFindGameModeByName(NameText(level_game_mode), NameSize(level_game_mode));
		if(named)
		{
			type = named;
		}
		else
		{
			LOG(LogGameModule, Warning, "The level's game mode %s is not one of the game's: the default one", NameText(level_game_mode));
		}
	}
	if(!type)
	{
		return; // the game has no game modes
	}
	if(!GameModeManagerMode(game_mode_manager, type))
	{
		LOG(LogGameModule, Warning, "The game mode %s has nothing registered: nothing runs for it", GameModuleDataGameModeName(type));
		return;
	}
	GameModeManagerBegin(game_mode_manager, type);
}

global_f void
GameModeManagerUpdate(game_mode_manager_t *game_mode_manager, input_t *input, f32 dt)
{
	if(!game_mode_manager)
	{
		return;
	}
	if(game_mode_manager->requested)
	{
		u32 type = game_mode_manager->requested;
		game_mode_manager->requested = 0;
		GameModeManagerStop(game_mode_manager);
		if(GameModeManagerMode(game_mode_manager, type))
		{
			GameModeManagerBegin(game_mode_manager, type);
		}
	}
	game_mode_t *game_mode = GameModeManagerMode(game_mode_manager, game_mode_manager->active);
	if(game_mode && game_mode->update)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, game_mode_manager->active, input, dt);
		game_mode->update(game_mode_manager->context, &frame);
	}
}

global_f void
GameModeManagerStop(game_mode_manager_t *game_mode_manager)
{
	if(!game_mode_manager)
	{
		return;
	}
	u32 type = game_mode_manager->active;
	game_mode_manager->active = 0;
	game_mode_t *game_mode = GameModeManagerMode(game_mode_manager, type);
	if(game_mode && game_mode->end)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, type, 0, 0.0f);
		game_mode->end(game_mode_manager->context, &frame);
	}
}

global_f void
GameModeManagerForget(game_mode_manager_t *game_mode_manager)
{
	if(!game_mode_manager)
	{
		return;
	}
	engine_shared_data_t *shared_data = game_mode_manager->shared_data;
	camera_t *camera = game_mode_manager->camera;
	debug_draw_list_t *world_overlay = game_mode_manager->world_overlay;
	debug_draw_list_t *debug_draw = game_mode_manager->debug_draw;
	*game_mode_manager = {};
	game_mode_manager->shared_data = shared_data;
	GameModeManagerSetDraw(game_mode_manager, camera, world_overlay, debug_draw); // the engine's, not the game's
}
