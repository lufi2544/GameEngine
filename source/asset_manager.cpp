/* date = December 18th 2026 */

global_f b32
AssetManagerInit(asset_manager_t *asset_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*asset_manager = {};
	asset_manager->shared_data = shared_data;
	asset_manager->mesh_count = 1; // 0 is "none"
	asset_manager->texture_count = 1;
	return true;
}

global_f u32
AssetManagerMesh(asset_manager_t *asset_manager, string_t *file)
{
	u32 handle = asset_manager->mesh_count; // the first free one
	for(u32 idx = 1;
		idx < asset_manager->mesh_count;
		++idx)
	{
		if(asset_manager->meshes[idx].file == file)
		{
			++asset_manager->meshes[idx].ref_count;
			return idx;
		}
		if((asset_manager->meshes[idx].file == 0) && (handle == asset_manager->mesh_count))
		{
			handle = idx;
		}
	}

	if(handle >= ASSET_MANAGER_MAX_MESHES)
	{
		LOG(LogAssetManager, Error, "No room for another mesh (%u), %s not loaded", ASSET_MANAGER_MAX_MESHES, file->to_cstr());
		return 0;
	}
	if(!PlatformFileExists(file->to_cstr()))
	{
		LOG(LogAssetManager, Error, "%s does not exist", file->to_cstr());
		return 0;
	}

	mesh_importer_data_t data = CreateMeshFromFile(asset_manager->shared_data, EngineRequestMemory(enum_memory_sandbox_geometry),
	                                               file->to_cstr());
	if(data.face_num == 0)
	{
		LOG(LogAssetManager, Error, "%s has no faces", file->to_cstr());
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
AssetManagerTexture(asset_manager_t *asset_manager, string_t *file)
{
	u32 handle = asset_manager->texture_count; // the first free one
	for(u32 idx = 1;
		idx < asset_manager->texture_count;
		++idx)
	{
		if(asset_manager->textures[idx].file == file)
		{
			++asset_manager->textures[idx].ref_count;
			return idx;
		}
		if((asset_manager->textures[idx].file == 0) && (handle == asset_manager->texture_count))
		{
			handle = idx;
		}
	}

	if(handle >= ASSET_MANAGER_MAX_TEXTURES)
	{
		LOG(LogAssetManager, Error, "No room for another texture (%u), %s not loaded", ASSET_MANAGER_MAX_TEXTURES,
		             file->to_cstr());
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
AssetManagerTextureFind(asset_manager_t *asset_manager, string_t *file)
{
	for(u32 idx = 1;
		asset_manager && file && (idx < asset_manager->texture_count);
		++idx)
	{
		if(asset_manager->textures[idx].file == file)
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
AssetManagerCountRelease(u32 *ref_count, string_t *file, u32 handle)
{
	if(!file || (*ref_count == 0))
	{
		LOG(LogAssetManager, Warning, "Let go of %u (%s) more times than it was taken", handle, file ? file->to_cstr() : "free");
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
		if(asset_manager->meshes[handle].file && (asset_manager->meshes[handle].ref_count == 0))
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
		if(asset_manager->textures[handle].file && (asset_manager->textures[handle].ref_count == 0))
		{
			asset_manager->textures[handle] = {};
			RendererUnloadTexture(handle);
			++unloaded;
		}
	}
	return unloaded;
}
