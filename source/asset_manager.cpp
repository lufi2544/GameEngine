/* date = December 18th 2026 */

global_f b32
AssetManagerInit(asset_manager_t *asset_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*asset_manager = {};
	asset_manager->shared_data = shared_data;
	asset_manager->mesh_count = 1; // 0 is "none"
	asset_manager->texture_count = 1;

	// The reflected assets' slots, each with its memory: only if it was given some (the tests that only load meshes give none).
	if(!memory)
	{
		return true;
	}
	u64 size = (u64)REFLECTED_ASSETS_MAX * REFLECTED_ASSET_SIZE_MAX;
	if(memory->used + size > memory->size)
	{
		LOG(LogAssetManager, Error, "The reflected assets do not fit in its sandbox (%u KB)", (u32)(size / 1024));
		return false;
	}
	for(u32 idx = 0;
		idx < REFLECTED_ASSETS_MAX;
		++idx)
	{
		asset_manager->reflected[idx].memory = push_arena(memory, REFLECTED_ASSET_SIZE_MAX);
	}
	return true;
}

global_f u32
AssetManagerMesh(asset_manager_t *asset_manager, name_t file)
{
	u32 handle = asset_manager->mesh_count; // the first free one
	for(u32 idx = 1;
		idx < asset_manager->mesh_count;
		++idx)
	{
		if(NameEquals(asset_manager->meshes[idx].file, file))
		{
			++asset_manager->meshes[idx].ref_count;
			return idx;
		}
		if(NameIsNone(asset_manager->meshes[idx].file) && (handle == asset_manager->mesh_count))
		{
			handle = idx;
		}
	}

	if(handle >= ASSET_MANAGER_MAX_MESHES)
	{
		LOG(LogAssetManager, Error, "No room for another mesh (%u), %s not loaded", ASSET_MANAGER_MAX_MESHES, NameText(file));
		return 0;
	}
	if(!PlatformFileExists(NameText(file)))
	{
		LOG(LogAssetManager, Error, "%s does not exist", NameText(file));
		return 0;
	}

	mesh_importer_data_t data = CreateMeshFromFile(asset_manager->shared_data, EngineRequestMemory(enum_memory_sandbox_geometry),
	                                               NameText(file));
	if(data.face_num == 0)
	{
		LOG(LogAssetManager, Error, "%s has no faces", NameText(file));
		return 0;
	}

	if(handle == asset_manager->mesh_count)
	{
		++asset_manager->mesh_count;
	}
	loaded_mesh_t *mesh = &asset_manager->meshes[handle];
	mesh->file = file;
	mesh->ref_count = 1;
	mesh->vertex_num = data.vertex_num;
	mesh->face_num = data.face_num;
	mesh->uv_coords_num = data.uv_coords_num;
	mesh->min = data.verteces[0];
	mesh->max = data.verteces[0];
	for(u32 idx = 1;
		idx < data.vertex_num;
		++idx)
	{
		vec3_t v = data.verteces[idx];
		mesh->min.x = (v.x < mesh->min.x) ? v.x : mesh->min.x;
		mesh->min.y = (v.y < mesh->min.y) ? v.y : mesh->min.y;
		mesh->min.z = (v.z < mesh->min.z) ? v.z : mesh->min.z;
		mesh->max.x = (v.x > mesh->max.x) ? v.x : mesh->max.x;
		mesh->max.y = (v.y > mesh->max.y) ? v.y : mesh->max.y;
		mesh->max.z = (v.z > mesh->max.z) ? v.z : mesh->max.z;
	}

	// The render thread reads the geometry memory: it is not freed until this is back to 0.
	volatile s32 *pending = &asset_manager->shared_data->mesh_import_data.pending_importing_meshes;
	PlatformAtomicIncrement(pending);
	RendererCreateMesh(handle, &data, pending);
	return handle;
}

global_f u32
AssetManagerTexture(asset_manager_t *asset_manager, name_t file)
{
	u32 handle = asset_manager->texture_count; // the first free one
	for(u32 idx = 1;
		idx < asset_manager->texture_count;
		++idx)
	{
		if(NameEquals(asset_manager->textures[idx].file, file))
		{
			++asset_manager->textures[idx].ref_count;
			return idx;
		}
		if(NameIsNone(asset_manager->textures[idx].file) && (handle == asset_manager->texture_count))
		{
			handle = idx;
		}
	}

	if(handle >= ASSET_MANAGER_MAX_TEXTURES)
	{
		LOG(LogAssetManager, Error, "No room for another texture (%u), %s not loaded", ASSET_MANAGER_MAX_TEXTURES,
		             NameText(file));
		return 0;
	}

	if(handle == asset_manager->texture_count)
	{
		++asset_manager->texture_count;
	}
	asset_manager->textures[handle].file = file;
	asset_manager->textures[handle].ref_count = 1;
	RendererCreateTexture(handle, file);
	return handle;
}

global_f u32
AssetManagerTextureFind(asset_manager_t *asset_manager, name_t file)
{
	for(u32 idx = 1;
		asset_manager && !NameIsNone(file) && (idx < asset_manager->texture_count);
		++idx)
	{
		if(NameEquals(asset_manager->textures[idx].file, file))
		{
			return idx;
		}
	}
	return 0;
}

global_f void
AssetManagerRelease(engine_shared_data_t *shared_data, u32 type, u32 handle)
{
	asset_type_desc_t *desc = AssetTypeDesc(type);
	if((handle == 0) || !desc || !desc->release)
	{
		return;
	}
	desc->release(shared_data, handle);
}

global_f u32
AssetManagerUnloadUnused(engine_shared_data_t *shared_data)
{
	u32 unloaded = 0;
	for(u32 type = 0;
		type < AssetType_Num;
		++type)
	{
		asset_type_desc_t *desc = AssetTypeDesc(type);
		if(desc->unload_unused)
		{
			unloaded += desc->unload_unused(shared_data);
		}
	}
	return unloaded;
}

/** One less who holds it; logged if nobody did. */
internal_f void
AssetManagerCountRelease(u32 *ref_count, name_t file, u32 handle)
{
	if(NameIsNone(file) || (*ref_count == 0))
	{
		LOG(LogAssetManager, Warning, "Let go of %u (%s) more times than it was taken", handle, !NameIsNone(file) ? NameText(file) : "free");
		return;
	}
	--*ref_count;
}

global_f void
MeshAssetRelease(engine_shared_data_t *shared_data, u32 handle)
{
	asset_manager_t *asset_manager = SUBSYSTEM(shared_data, AssetManager);
	if(asset_manager && (handle < asset_manager->mesh_count))
	{
		AssetManagerCountRelease(&asset_manager->meshes[handle].ref_count, asset_manager->meshes[handle].file, handle);
	}
}

global_f u32
MeshAssetUnloadUnused(engine_shared_data_t *shared_data)
{
	asset_manager_t *asset_manager = SUBSYSTEM(shared_data, AssetManager);
	u32 unloaded = 0;
	for(u32 handle = 1;
		asset_manager && (handle < asset_manager->mesh_count);
		++handle)
	{
		if(!NameIsNone(asset_manager->meshes[handle].file) && (asset_manager->meshes[handle].ref_count == 0))
		{
			asset_manager->meshes[handle] = {};
			RendererUnloadMesh(handle);
			++unloaded;
		}
	}
	return unloaded;
}

global_f void
TextureAssetRelease(engine_shared_data_t *shared_data, u32 handle)
{
	asset_manager_t *asset_manager = SUBSYSTEM(shared_data, AssetManager);
	if(asset_manager && (handle < asset_manager->texture_count))
	{
		AssetManagerCountRelease(&asset_manager->textures[handle].ref_count, asset_manager->textures[handle].file, handle);
	}
}

global_f u32
TextureAssetUnloadUnused(engine_shared_data_t *shared_data)
{
	asset_manager_t *asset_manager = SUBSYSTEM(shared_data, AssetManager);
	u32 unloaded = 0;
	for(u32 handle = 1;
		asset_manager && (handle < asset_manager->texture_count);
		++handle)
	{
		if(!NameIsNone(asset_manager->textures[handle].file) && (asset_manager->textures[handle].ref_count == 0))
		{
			asset_manager->textures[handle] = {};
			RendererUnloadTexture(handle);
			++unloaded;
		}
	}
	return unloaded;
}

/////////////
/// The assets of reflected classes (a dialog)

/** Reads the slot's file into its memory, from the start: its struct, then its lists. False (logged) if it cannot be read: its struct
 * is left zeroed (no lists). */
internal_f b32
AssetManagerLoadReflected(asset_manager_t *asset_manager, reflected_asset_slot_t *slot)
{
	// Its struct at the start of its memory.
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(slot->asset_type);
	type_definition *struct_type = asset_type_desc ? ReflectionFindType(asset_type_desc->meta_type) : 0;
	if(!struct_type || (struct_type->size > slot->memory.size))
	{
		LOG(LogAssetManager, Error, "%s: there is no such reflected class, or its struct does not fit (or no memory)", NameText(slot->path));
		return false;
	}
	reset_arena(&slot->memory);
	slot->data = push_size_zeroed(&slot->memory, struct_type->size);
	PlatformFileWriteTime(NameText(slot->path), &slot->write_time);

	// The file into it, its lists after it.
	char error[SERIALIZER_ERROR_MAX];
	if(!AssetFileLoadReflected(asset_manager->shared_data, NameText(slot->path),
	                           slot->asset_type, slot->data, &slot->memory, error))
	{
		LOG(LogAssetManager, Error, "%s: %s", NameText(slot->path), error);
		return false;
	}
	return true;
}

/** The slot of the asset at this path, 0 if it has not been read; the first free one in free_slot (0 if none). */
internal_f reflected_asset_slot_t*
AssetManagerFindReflected(asset_manager_t *asset_manager, name_t path, reflected_asset_slot_t **free_slot)
{
	*free_slot = 0;
	for(u32 idx = 0;
		idx < REFLECTED_ASSETS_MAX;
		++idx)
	{
		reflected_asset_slot_t *slot = &asset_manager->reflected[idx];
		if(NameEquals(slot->path, path))
		{
			return slot;
		}
		if(NameIsNone(slot->path) && !*free_slot)
		{
			*free_slot = slot;
		}
	}
	return 0;
}

global_f void*
AssetManagerGet(asset_manager_t *asset_manager, soft_asset_t soft, u32 asset_type)
{
	// Something of that class that names something.
	if(!asset_manager)
	{
		return 0;
	}
	if(NameIsNone(soft.path))
	{
		LOG(LogAssetManager, Warning, "Asked for an asset of class %u that names nothing", asset_type);
		return 0;
	}

	// Read already, as that class: the same struct. Asked every frame (a dialog that plays): no look at the registry.
	reflected_asset_slot_t *free_slot = 0;
	reflected_asset_slot_t *slot = AssetManagerFindReflected(asset_manager, soft.path, &free_slot);
	if(slot && (slot->asset_type == asset_type))
	{
		return slot->data;
	}

	// The first time (or asked as another class): an asset of that class in the registry, read into a free slot.
	if(!AssetRegistryIsOfType(SUBSYSTEM(asset_manager->shared_data, AssetRegistry), soft, asset_type)) // it says why
	{
		return 0;
	}
	if(!free_slot)
	{
		LOG(LogAssetManager, Error, "No room for %s: %u reflected assets are read (REFLECTED_ASSETS_MAX)", NameText(soft.path),
		    REFLECTED_ASSETS_MAX);
		return 0;
	}
	free_slot->path = soft.path;
	free_slot->asset_type = asset_type;
	if(!AssetManagerLoadReflected(asset_manager, free_slot))
	{
		free_slot->path = NAME_NONE;
		free_slot->data = 0;
		return 0;
	}
	return free_slot->data;
}

global_f void
AssetManagerUpdate(asset_manager_t *asset_manager, f32 dt)
{
	// Not every frame: a question to the OS per asset.
	if(!asset_manager)
	{
		return;
	}
	asset_manager->reflected_reload_seconds += dt;
	if(asset_manager->reflected_reload_seconds < REFLECTED_ASSET_RELOAD_SECONDS)
	{
		return;
	}
	asset_manager->reflected_reload_seconds = 0.0f;

	// Each one whose file changed, read again in place: the game's pointer to its struct stays good. Wrong now: empty, and it says why.
	for(u32 idx = 0;
		idx < REFLECTED_ASSETS_MAX;
		++idx)
	{
		reflected_asset_slot_t *slot = &asset_manager->reflected[idx];
		u64 write_time = 0;
		if(NameIsNone(slot->path) || !PlatformFileWriteTime(NameText(slot->path), &write_time) || (write_time == slot->write_time))
		{
			continue;
		}
		if(AssetManagerLoadReflected(asset_manager, slot))
		{
			LOG(LogAssetManager, Log, "Read again: %s", NameText(slot->path));
		}
		slot->write_time = write_time;
	}
}

global_f void
AssetManagerClearReflected(asset_manager_t *asset_manager)
{
	if(!asset_manager)
	{
		return;
	}
	for(u32 idx = 0;
		idx < REFLECTED_ASSETS_MAX;
		++idx)
	{
		reflected_asset_slot_t *slot = &asset_manager->reflected[idx];
		slot->path = NAME_NONE;
		slot->data = 0;
		reset_arena(&slot->memory);
	}
	asset_manager->reflected_reload_seconds = 0.0f;
}
