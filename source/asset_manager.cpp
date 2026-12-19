/* date = December 18th 2026 */

global_f b32
AssetManagerInit(asset_manager_t *manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*manager = {};
	manager->shared_data = shared_data;
	manager->mesh_count = 1; // 0 is "none"
	manager->texture_count = 1;
	return true;
}

global_f u32
AssetManagerMesh(asset_manager_t *manager, string_t *file)
{
	u32 handle = manager->mesh_count; // the first free one
	for(u32 idx = 1;
		idx < manager->mesh_count;
		++idx)
	{
		if(manager->meshes[idx].file == file)
		{
			return idx;
		}
		if((manager->meshes[idx].file == 0) && (handle == manager->mesh_count))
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

	mesh_importer_data_t data = CreateMeshFromFile(manager->shared_data, EngineRequestMemory(enum_memory_sandbox_geometry),
	                                               file->to_cstr());
	if(data.face_num == 0)
	{
		LOG(LogAssetManager, Error, "%s has no faces", file->to_cstr());
		return 0;
	}

	if(handle == manager->mesh_count)
	{
		++manager->mesh_count;
	}
	loaded_mesh_t *mesh = &manager->meshes[handle];
	mesh->file = file;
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
	volatile s32 *pending = &manager->shared_data->mesh_import_data.pending_importing_meshes;
	PlatformAtomicIncrement(pending);
	RendererCreateMesh(handle, &data, pending);
	return handle;
}

global_f u32
AssetManagerTexture(asset_manager_t *manager, string_t *file)
{
	u32 handle = manager->texture_count; // the first free one
	for(u32 idx = 1;
		idx < manager->texture_count;
		++idx)
	{
		if(manager->textures[idx].file == file)
		{
			return idx;
		}
		if((manager->textures[idx].file == 0) && (handle == manager->texture_count))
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

	if(handle == manager->texture_count)
	{
		++manager->texture_count;
	}
	manager->textures[handle].file = file;
	RendererCreateTexture(handle, file);
	return handle;
}

global_f u32
AssetManagerUnloadUnused(asset_manager_t *manager, engine_shared_data_t *shared_data)
{
	asset_registry_t *registry = SUBSYSTEM(shared_data, AssetRegistry);
	actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
	animations_manager_t *animations = SUBSYSTEM(shared_data, AnimationsManager);
	b32 mesh_used[ASSET_MANAGER_MAX_MESHES] = {};
	b32 texture_used[ASSET_MANAGER_MAX_TEXTURES] = {};

	u32 actor_count = ActorManagerLiveCount(actors);
	for(u32 actor_idx = 0;
		actor_idx < actor_count;
		++actor_idx)
	{
		actor_t *actor = ActorManagerLiveActor(actors, actor_idx);
		animation_component_t *playing = ACTOR_FIND_COMPONENT(actor, Animation);
		animation_t *animation = playing ? AnimationsManagerAnimationOf(animations, playing->handle) : 0;
		for(u32 state_idx = 0;
			animation && (state_idx < animation->state_count);
			++state_idx)
		{
			// No component names them: all its states, also the ones not seen yet.
			for(u32 handle = 1;
				handle < manager->texture_count;
				++handle)
			{
				texture_used[handle] = texture_used[handle] ||
					(manager->textures[handle].file && (manager->textures[handle].file == animation->states[state_idx].source));
			}
		}
		for(u32 component_idx = 0;
			component_idx < actor->components_num;
			++component_idx)
		{
			for(u32 property_idx = 0;
				property_idx < ComponentAssetPropertyCount();
				++property_idx)
			{
				component_asset_property_desc_t *property = ComponentAssetProperty(property_idx);
				string_t *path = ComponentAssetPath(&actor->components[component_idx], property);
				asset_t *asset = path ? AssetRegistryFind(registry, path) : 0;
				string_t *file = asset ? AssetFileSource(&asset->desc) : 0;
				if(!file)
				{
					continue;
				}
				for(u32 handle = 1;
					handle < manager->mesh_count;
					++handle)
				{
					mesh_used[handle] = mesh_used[handle] || (manager->meshes[handle].file == file);
				}
				for(u32 handle = 1;
					handle < manager->texture_count;
					++handle)
				{
					texture_used[handle] = texture_used[handle] || (manager->textures[handle].file == file);
				}
			}
		}
	}

	u32 unloaded = 0;
	for(u32 handle = 1;
		handle < manager->mesh_count;
		++handle)
	{
		if(manager->meshes[handle].file && !mesh_used[handle])
		{
			manager->meshes[handle] = {};
			RendererUnloadMesh(handle);
			++unloaded;
		}
	}
	for(u32 handle = 1;
		handle < manager->texture_count;
		++handle)
	{
		if(manager->textures[handle].file && !texture_used[handle])
		{
			manager->textures[handle] = {};
			RendererUnloadTexture(handle);
			++unloaded;
		}
	}
	return unloaded;
}
