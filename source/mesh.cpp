/** Takes what the component is drawn with, from its assets. False (logged) if something is missing: then nothing is taken and
 * it is not drawn. */
internal_f b32
MeshComponentFind(engine_shared_data_t *shared_data, mesh_component_t *mesh_component, u32 *out_mesh, u32 *out_texture)
{
	if(NameIsNone(mesh_component->file_name) || NameIsNone(mesh_component->texture_name))
	{
		LOG(LogMesh, Warning, "Without a mesh or a texture, it is not drawn");
		return false;
	}

	name_t mesh_file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), mesh_component->file_name, AssetType_Mesh);
	name_t texture_file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), mesh_component->texture_name, AssetType_Texture);
	*out_mesh = (!NameIsNone(mesh_file) && !NameIsNone(texture_file)) ? AssetManagerMesh(SUBSYSTEM(shared_data, AssetManager), mesh_file) : 0;
	if(*out_mesh == 0)
	{
		LOG(LogMesh, Warning, "%s with %s is not drawn", NameText(mesh_component->file_name),
		             NameText(mesh_component->texture_name));
		return false;
	}
	*out_texture = AssetManagerTexture(SUBSYSTEM(shared_data, AssetManager), texture_file);
	return true;
}

/** Drawn with what its assets say now: its proxy is made, or changed if it has one. Gone if they are not right. */
internal_f void
MeshComponentSendToRenderer(engine_shared_data_t *shared_data, actor_t *actor, mesh_component_t *mesh_component)
{
	if(!(mesh_component->emissive > 0.0f)) // light cannot be negative
	{
		mesh_component->emissive = 0.0f;
	}
	if(!(mesh_component->wetness > 0.0f))
	{
		mesh_component->wetness = 0.0f;
	}
	if(mesh_component->wetness > 1.0f)
	{
		mesh_component->wetness = 1.0f;
	}

	// What it held goes after taking the new ones: the same files do not drop to 0 in between.
	u32 held_mesh = mesh_component->mesh_handle;
	u32 held_texture = mesh_component->texture_handle;
	u32 mesh = 0;
	u32 texture = 0;
	b32 b_found = MeshComponentFind(shared_data, mesh_component, &mesh, &texture);
	mesh_component->mesh_handle = mesh;
	mesh_component->texture_handle = texture;
	AssetManagerRelease(shared_data, AssetType_Mesh, held_mesh);
	AssetManagerRelease(shared_data, AssetType_Texture, held_texture);
	if(!b_found)
	{
		RendererDestroyMesh(mesh_component); // does nothing if it was not drawn
		mesh_component->min = {};
		mesh_component->max = {};
		return;
	}

	loaded_mesh_t *loaded = &SUBSYSTEM(shared_data, AssetManager)->meshes[mesh];
	mesh_component->vertex_num = loaded->vertex_num;
	mesh_component->face_num = loaded->face_num;
	mesh_component->uv_coords_num = loaded->uv_coords_num;
	mesh_component->min = loaded->min;
	mesh_component->max = loaded->max;
	RendererSetMesh(mesh_component, mesh, texture, mesh_component->emissive, mesh_component->wetness, &actor->transform,
	                ActorEntityId(actor));
}

callback_f void
mesh_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	MeshComponentSendToRenderer(shared_data, actor, (mesh_component_t*)component);
}

callback_f void
mesh_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	RendererSetMeshTransform((mesh_component_t*)component, &actor->transform);
}

callback_f void
mesh_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	mesh_component_t *mesh = (mesh_component_t*)component;
	RendererDestroyMesh(mesh);
	AssetManagerRelease(shared_data, AssetType_Mesh, mesh->mesh_handle);
	AssetManagerRelease(shared_data, AssetType_Texture, mesh->texture_handle);
	mesh->mesh_handle = 0;
	mesh->texture_handle = 0;
}

callback_f void
mesh_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	MeshComponentSendToRenderer(shared_data, actor, (mesh_component_t*)component);
}
