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
	if((type == 0) || (type >= GAME_MODE_TYPES_MAX) || !game_mode_manager->registered.modes[type].b_registered)
	{
		return 0;
	}
	return &game_mode_manager->registered.modes[type];
}

global_f u32
GameModeManagerRegister(game_mode_manager_t *game_mode_manager, game_mode_callbacks_desc_t *callbacks, u32 count,
                        void *state_memory, u32 state_size, game_memory_t *memory)
{
	if(!game_mode_manager)
	{
		return 0;
	}
	game_mode_manager->registered.state_memory = (u8*)state_memory;
	game_mode_manager->registered.state_size = state_memory ? state_size : 0;
	game_mode_manager->registered.memory = memory;
	u32 registered = 0;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		game_mode_callbacks_desc_t *desc = &callbacks[idx];
		char *name = GameModeManagerModeName(game_mode_manager, desc->type);
		if(!name)
		{
			LOG(LogGameModule, Error, "GameModeManagerRegister: there is no game mode %u (GameModeManagerAddModes)", desc->type);
			continue;
		}
		if(desc->state_size > game_mode_manager->registered.state_size)
		{
			LOG(LogGameModule, Error, "GameModeManagerRegister: the state of %s takes %u bytes and its block has %u", name,
			    desc->state_size, game_mode_manager->registered.state_size);
			continue;
		}
		game_mode_t *game_mode = &game_mode_manager->registered.modes[desc->type];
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
	frame.memory = game_mode_manager->registered.memory;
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

/* The rules of a GameMode asset, 0 (logged) if it cannot be read or the game does not have them. */
internal_f u32
GameModeManagerModeOfAsset(game_mode_manager_t *game_mode_manager, soft_asset_t soft)
{
	game_mode_asset_t *asset = (game_mode_asset_t*)AssetManagerGet(SUBSYSTEM(game_mode_manager->shared_data, AssetManager), soft, AssetType_GameMode);
	if(!asset)
	{
		LOG(LogGameModule, Warning, "The game mode %s could not be read", NameIsNone(soft.path) ? (char*)"(none)" : NameText(soft.path));
		return 0;
	}
	u32 type = GameModeManagerFindModeByName(game_mode_manager, asset->mode);
	if(!type)
	{
		LOG(LogGameModule, Warning, "%s: its mode, %s, is not one of the game's", NameText(soft.path),
		    NameIsNone(asset->mode) ? (char*)"(none)" : NameText(asset->mode));
	}
	return type;
}

/* Said once, when it begins: an event of its blueprint that this mode never says. */
internal_f void
GameModeManagerWarnBlueprint(game_mode_manager_t *game_mode_manager)
{
	soft_asset_t soft = GameModeManagerActiveBlueprint(game_mode_manager, 0);
	asset_manager_t *asset_manager = SUBSYSTEM(game_mode_manager->shared_data, AssetManager);
	blueprint_asset_t *blueprint = NameIsNone(soft.path) ? 0 : (blueprint_asset_t*)AssetManagerGet(asset_manager, soft, AssetType_Blueprint);
	char *event = blueprint ? BlueprintFindEventNotOfMode(blueprint, game_mode_manager->registered.active) : 0;
	if(event)
	{
		LOG(LogGameModule, Warning, "%s: the game mode %s never says %s", NameText(soft.path),
		    GameModeManagerModeName(game_mode_manager, game_mode_manager->registered.active), event);
	}
}

/* It is in use from now on: its state zero, then its begin, and its blueprint is told. asset: the one it is in use by, or none. */
internal_f void
GameModeManagerBegin(game_mode_manager_t *game_mode_manager, u32 type, soft_asset_t asset)
{
	game_mode_t *game_mode = &game_mode_manager->registered.modes[type];
	if(game_mode->state_size > 0)
	{
		bytes_set(game_mode_manager->registered.state_memory, 0, game_mode->state_size); // nothing of the last mode
	}
	game_mode_manager->registered.active = type;
	game_mode_manager->registered.active_asset = asset;
	LOG(LogGameModule, Log, "Game mode %s begins (%s)", GameModeManagerModeName(game_mode_manager, type),
	    NameIsNone(asset.path) ? (char*)"no asset" : NameText(asset.path));
	if(game_mode->begin)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, type, 0, 0.0f);
		game_mode->begin(&frame, game_mode_manager->registered.state_memory);
	}
	GameModeManagerWarnBlueprint(game_mode_manager);
	OnModeBegin(game_mode_manager->shared_data);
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
	game_mode_manager->registered.requested = type;
	game_mode_manager->registered.requested_asset = SOFT_ASSET_NONE;
	return true;
}

global_f b32
GameModeManagerRequestAsset(game_mode_manager_t *game_mode_manager, soft_asset_t asset)
{
	u32 type = game_mode_manager ? GameModeManagerModeOfAsset(game_mode_manager, asset) : 0;
	if(!type || !GameModeManagerRequest(game_mode_manager, type))
	{
		return false; // it says why
	}
	game_mode_manager->registered.requested_asset = asset;
	return true;
}

global_f u32
GameModeManagerActive(game_mode_manager_t *game_mode_manager)
{
	return game_mode_manager ? game_mode_manager->registered.active : 0;
}

global_f soft_asset_t
GameModeManagerActiveAsset(game_mode_manager_t *game_mode_manager)
{
	return game_mode_manager ? game_mode_manager->registered.active_asset : SOFT_ASSET_NONE;
}

global_f soft_asset_t
GameModeManagerActiveBlueprint(game_mode_manager_t *game_mode_manager, u32 type)
{
	u32 active = GameModeManagerActive(game_mode_manager);
	soft_asset_t soft = GameModeManagerActiveAsset(game_mode_manager);
	if((active == 0) || ((type != 0) && (type != active)) || NameIsNone(soft.path))
	{
		return SOFT_ASSET_NONE;
	}
	game_mode_asset_t *asset = (game_mode_asset_t*)AssetManagerGet(SUBSYSTEM(game_mode_manager->shared_data, AssetManager), soft, AssetType_GameMode);
	return asset ? asset->blueprint : SOFT_ASSET_NONE;
}

global_f void*
GameModeManagerActiveState(game_mode_manager_t *game_mode_manager, u32 type)
{
	if((type == 0) || (GameModeManagerActive(game_mode_manager) != type) || (game_mode_manager->registered.modes[type].state_size == 0))
	{
		return 0;
	}
	return game_mode_manager->registered.state_memory;
}

global_f void
GameModeManagerStart(game_mode_manager_t *game_mode_manager, name_t level_game_mode)
{
	if(!game_mode_manager)
	{
		return;
	}
	GameModeManagerStop(game_mode_manager);
	game_mode_manager->registered.requested = 0;
	game_mode_manager->registered.requested_asset = SOFT_ASSET_NONE;

	// The level's asset.
	soft_asset_t asset = { level_game_mode };
	u32 type = NameIsNone(asset.path) ? 0 : GameModeManagerModeOfAsset(game_mode_manager, asset);

	// Else the configuration's: its texts are of another table.
	engine_config_t *config = CONFIG(game_mode_manager->shared_data, Engine);
	if(!type && config && !NameIsNone(config->game.game_mode))
	{
		asset.path = NameFromText(SUBSYSTEM(game_mode_manager->shared_data, StringTable), NameText(config->game.game_mode));
		type = GameModeManagerModeOfAsset(game_mode_manager, asset);
	}

	// Else the game's default rules, by no asset.
	if(!type)
	{
		asset = SOFT_ASSET_NONE;
		type = GameModeManagerDefaultMode(game_mode_manager);
	}
	if(!type)
	{
		return; // the game has no game modes
	}
	if(!GameModeManagerMode(game_mode_manager, type))
	{
		LOG(LogGameModule, Warning, "The game mode %s has nothing registered: nothing runs for it", GameModeManagerModeName(game_mode_manager, type));
		return;
	}
	GameModeManagerBegin(game_mode_manager, type, asset);
}

global_f void
GameModeManagerUpdate(game_mode_manager_t *game_mode_manager, input_t *input, f32 dt)
{
	if(!game_mode_manager)
	{
		return;
	}
	if(game_mode_manager->registered.requested)
	{
		u32 type = game_mode_manager->registered.requested;
		soft_asset_t asset = game_mode_manager->registered.requested_asset;
		game_mode_manager->registered.requested = 0;
		game_mode_manager->registered.requested_asset = SOFT_ASSET_NONE;
		GameModeManagerStop(game_mode_manager);
		if(GameModeManagerMode(game_mode_manager, type))
		{
			GameModeManagerBegin(game_mode_manager, type, asset);
		}
	}
	game_mode_t *game_mode = GameModeManagerMode(game_mode_manager, game_mode_manager->registered.active);
	if(game_mode && game_mode->update)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, game_mode_manager->registered.active, input, dt);
		game_mode->update(&frame, game_mode_manager->registered.state_memory);
	}
}

global_f void
GameModeManagerStop(game_mode_manager_t *game_mode_manager)
{
	if(!game_mode_manager)
	{
		return;
	}
	// Its blueprint first, while its state is still there: it is told, does what it can without waiting, and is over.
	soft_asset_t blueprint = GameModeManagerActiveBlueprint(game_mode_manager, 0);
	if(!NameIsNone(blueprint.path))
	{
		OnModeEnd(game_mode_manager->shared_data);
		BlueprintManagerEnd(SUBSYSTEM(game_mode_manager->shared_data, BlueprintManager), blueprint);
	}

	u32 type = game_mode_manager->registered.active;
	game_mode_manager->registered.active = 0;
	game_mode_manager->registered.active_asset = SOFT_ASSET_NONE;
	game_mode_t *game_mode = GameModeManagerMode(game_mode_manager, type);
	if(game_mode && game_mode->end)
	{
		game_mode_frame_t frame = GameModeManagerFrame(game_mode_manager, type, 0, 0.0f);
		game_mode->end(&frame, game_mode_manager->registered.state_memory);
	}
}

global_f void
GameModeManagerForget(game_mode_manager_t *game_mode_manager)
{
	if(!game_mode_manager)
	{
		return;
	}
	// What the game registered when it started goes. The rest stays: the engine's draw lists, and the modes there are (added when its
	// code was loaded).
	game_mode_manager->registered = {};
}

global_f void
GameModeManagerAddModes(game_mode_manager_t *game_mode_manager, game_mode_type_desc_t *mode_types, u32 count, u32 default_mode)
{
	if(!game_mode_manager)
	{
		return;
	}
	MAYORANA_ASSERT(mode_types || (count == 0));
	game_mode_manager->mode_types = mode_types;
	game_mode_manager->mode_count = count;
	game_mode_manager->mode_default = default_mode;
}

global_f void
GameModeManagerRemoveAddedModes(game_mode_manager_t *game_mode_manager)
{
	GameModeManagerAddModes(game_mode_manager, 0, 0, 0);
}

global_f char*
GameModeManagerModeName(game_mode_manager_t *game_mode_manager, u32 type)
{
	for(u32 idx = 0;
		game_mode_manager && (idx < game_mode_manager->mode_count);
		++idx)
	{
		if(game_mode_manager->mode_types[idx].type == type)
		{
			return game_mode_manager->mode_types[idx].name;
		}
	}
	return 0;
}

global_f u32
GameModeManagerFindModeByName(game_mode_manager_t *game_mode_manager, name_t name)
{
	for(u32 idx = 0;
		game_mode_manager && !NameIsNone(name) && (idx < game_mode_manager->mode_count);
		++idx)
	{
		if(cstr_compare(game_mode_manager->mode_types[idx].name, NameText(name)))
		{
			return game_mode_manager->mode_types[idx].type;
		}
	}
	return 0;
}

global_f u32
GameModeManagerDefaultMode(game_mode_manager_t *game_mode_manager)
{
	return game_mode_manager ? game_mode_manager->mode_default : 0;
}

global_f u32
GameModeManagerModeCount(game_mode_manager_t *game_mode_manager)
{
	return game_mode_manager ? game_mode_manager->mode_count : 0;
}

global_f u32
GameModeManagerModeAt(game_mode_manager_t *game_mode_manager, u32 idx)
{
	if(!game_mode_manager || (idx >= game_mode_manager->mode_count))
	{
		return 0;
	}
	return game_mode_manager->mode_types[idx].type;
}
