/* date = December 21st 2026 */

global_f b32
GameAssetManagerInit(game_asset_manager_t *game_asset_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	game_asset_manager->shared_data = shared_data;
	u64 size = (u64)GAME_ASSETS_MAX * GAME_ASSET_SIZE_MAX;
	if(!memory || (memory->used + size > memory->size))
	{
		LOG(LogGameAsset, Error, "The game's assets do not fit in their sandbox (%u KB)", (u32)(size / 1024));
		return false;
	}
	for(u32 idx = 0;
		idx < GAME_ASSETS_MAX;
		++idx)
	{
		game_asset_slot_t *slot = &game_asset_manager->slots[idx];
		*slot = {};
		slot->memory = push_arena(memory, GAME_ASSET_SIZE_MAX);
	}
	return true;
}

/** Reads the slot's file into its memory, from the start: its struct, then its lists. False (logged) if it cannot be read: its struct
 * is left zeroed (no lists). */
internal_f b32
GameAssetManagerRead(game_asset_manager_t *game_asset_manager, game_asset_slot_t *slot)
{
	game_asset_type_t *game_type = GameTypesFindAssetType(slot->type);
	type_definition *struct_type = game_type ? SerializerFindType(game_type->desc.meta_type) : 0;
	if(!struct_type || (struct_type->size > slot->memory.size))
	{
		LOG(LogGameAsset, Error, "%s: the game has no such class of asset, or its struct does not fit", NameText(slot->path));
		return false;
	}
	reset_arena(&slot->memory);
	slot->data = push_size_zeroed(&slot->memory, struct_type->size);
	PlatformFileWriteTime(NameText(slot->path), &slot->write_time);

	char error[SERIALIZER_ERROR_MAX];
	if(!GameAssetLoad(&g_memory.transient, NameText(slot->path), SUBSYSTEM(game_asset_manager->shared_data, StringTable), slot->type,
	                  slot->data, &slot->memory, error))
	{
		LOG(LogGameAsset, Error, "%s: %s", NameText(slot->path), error);
		return false;
	}
	return true;
}

global_f void*
GameAssetGet(game_asset_manager_t *game_asset_manager, soft_asset_t soft, u32 type)
{
	if(!game_asset_manager)
	{
		return 0;
	}
	if(NameIsNone(soft.path))
	{
		LOG(LogGameAsset, Warning, "Asked for an asset of class %u that names nothing", type);
		return 0;
	}
	if(!AssetRegistryIsOfType(SUBSYSTEM(game_asset_manager->shared_data, AssetRegistry), soft, type)) // it says why
	{
		return 0;
	}

	game_asset_slot_t *free_slot = 0;
	for(u32 idx = 0;
		idx < GAME_ASSETS_MAX;
		++idx)
	{
		game_asset_slot_t *slot = &game_asset_manager->slots[idx];
		if(NameEquals(slot->path, soft.path))
		{
			return slot->data;
		}
		if(NameIsNone(slot->path) && !free_slot)
		{
			free_slot = slot;
		}
	}
	if(!free_slot)
	{
		LOG(LogGameAsset, Error, "No room for %s: the game has %u assets read (GAME_ASSETS_MAX)", NameText(soft.path), GAME_ASSETS_MAX);
		return 0;
	}

	free_slot->path = soft.path;
	free_slot->type = type;
	if(!GameAssetManagerRead(game_asset_manager, free_slot))
	{
		free_slot->path = NAME_NONE;
		free_slot->data = 0;
		return 0;
	}
	return free_slot->data;
}

global_f void
GameAssetManagerUpdate(game_asset_manager_t *game_asset_manager, f32 dt)
{
	if(!game_asset_manager)
	{
		return;
	}
	game_asset_manager->reload_seconds += dt;
	if(game_asset_manager->reload_seconds < GAME_ASSET_RELOAD_SECONDS)
	{
		return;
	}
	game_asset_manager->reload_seconds = 0.0f;
	for(u32 idx = 0;
		idx < GAME_ASSETS_MAX;
		++idx)
	{
		game_asset_slot_t *slot = &game_asset_manager->slots[idx];
		u64 write_time = 0;
		if(NameIsNone(slot->path) || !PlatformFileWriteTime(NameText(slot->path), &write_time) || (write_time == slot->write_time))
		{
			continue;
		}
		// In place: the game's pointer to its struct stays good. Wrong now: empty, and it says why.
		if(GameAssetManagerRead(game_asset_manager, slot))
		{
			LOG(LogGameAsset, Log, "Read again: %s", NameText(slot->path));
		}
		slot->write_time = write_time;
	}
}

global_f void
GameAssetManagerClear(game_asset_manager_t *game_asset_manager)
{
	if(!game_asset_manager)
	{
		return;
	}
	for(u32 idx = 0;
		idx < GAME_ASSETS_MAX;
		++idx)
	{
		game_asset_slot_t *slot = &game_asset_manager->slots[idx];
		slot->path = NAME_NONE;
		slot->data = 0;
		reset_arena(&slot->memory);
	}
	game_asset_manager->reload_seconds = 0.0f;
}
