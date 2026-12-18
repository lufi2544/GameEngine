/* date = December 18th 2026 */

/** The engine's (engine_t::asset_manager), set by EngineInit. Engine thread only. */
global asset_manager_t *g_asset_manager = 0;

global_f void
AssetManagerInit(asset_manager_t *manager, engine_shared_data_t *shared_data)
{
	*manager = {};
	manager->shared_data = shared_data;
	manager->mesh_count = 1; // 0 is "none"
	manager->texture_count = 1;
}

global_f u32
AssetManagerMesh(asset_manager_t *manager, string_t *file)
{
	for(u32 handle = 1;
		handle < manager->mesh_count;
		++handle)
	{
		if(manager->meshes[handle].file == file)
		{
			return handle;
		}
	}

	if(manager->mesh_count >= ASSET_MANAGER_MAX_MESHES)
	{
		LOG(LogAssetManager, Error, "No room for another mesh (%u), %s not loaded", ASSET_MANAGER_MAX_MESHES, file->to_cstr());
		return 0;
	}
	if(!PlatformFileExists(file->to_cstr()))
	{
		LOG(LogAssetManager, Error, "%s does not exist", file->to_cstr());
		return 0;
	}

	mesh_importer_data_t data = CreateMeshFromFile(manager->shared_data, EngineRequestMemory(enum_memory_sandbox_geometry),
	                                               file->to_cstr());
	if(data.face_num == 0)
	{
		LOG(LogAssetManager, Error, "%s has no faces", file->to_cstr());
		return 0;
	}

	u32 handle = manager->mesh_count++;
	loaded_mesh_t *mesh = &manager->meshes[handle];
	mesh->file = file;
	mesh->vertex_num = data.vertex_num;
	mesh->face_num = data.face_num;
	mesh->uv_coords_num = data.uv_coords_num;

	// The render thread reads the geometry memory: it is not freed until this is back to 0.
	volatile s32 *pending = &manager->shared_data->mesh_import_data.pending_importing_meshes;
	PlatformAtomicIncrement(pending);
	RendererCreateMesh(handle, &data, pending);
	return handle;
}

global_f u32
AssetManagerTexture(asset_manager_t *manager, string_t *file)
{
	for(u32 handle = 1;
		handle < manager->texture_count;
		++handle)
	{
		if(manager->textures[handle].file == file)
		{
			return handle;
		}
	}

	if(manager->texture_count >= ASSET_MANAGER_MAX_TEXTURES)
	{
		LOG(LogAssetManager, Error, "No room for another texture (%u), %s not loaded", ASSET_MANAGER_MAX_TEXTURES,
		             file->to_cstr());
		return 0;
	}

	u32 handle = manager->texture_count++;
	manager->textures[handle].file = file;
	RendererCreateTexture(handle, file);
	return handle;
}
