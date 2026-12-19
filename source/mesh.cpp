/** What the component is drawn with, from its assets. False (logged) if something is missing: then it is not drawn. */
internal_f b32
MeshComponentFind(engine_shared_data_t *shared_data, mesh_component_t *mesh_component, u32 *out_mesh, u32 *out_texture)
{
	if(!mesh_component->file_name || !mesh_component->texture_name)
	{
		LOG(LogMesh, Warning, "Without a mesh or a texture, it is not drawn");
		return false;
	}

	string_t *mesh_file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), mesh_component->file_name, AssetType_Mesh);
	string_t *texture_file = AssetRegistrySource(SUBSYSTEM(shared_data, AssetRegistry), mesh_component->texture_name, AssetType_Texture);
	*out_mesh = (mesh_file && texture_file) ? AssetManagerMesh(SUBSYSTEM(shared_data, AssetManager), mesh_file) : 0;
	if(*out_mesh == 0)
	{
		LOG(LogMesh, Warning, "%s with %s is not drawn", mesh_component->file_name->to_cstr(),
		             mesh_component->texture_name->to_cstr());
		return false;
	}
	*out_texture = AssetManagerTexture(SUBSYSTEM(shared_data, AssetManager), texture_file);
	return true;
}

/** Drawn with what its assets say now: its proxy is made, or changed if it has one. Gone if they are not right. */
internal_f void
MeshComponentSend(engine_shared_data_t *shared_data, actor_t *actor, mesh_component_t *mesh_component)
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

	u32 mesh = 0;
	u32 texture = 0;
	if(!MeshComponentFind(shared_data, mesh_component, &mesh, &texture))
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
	MeshComponentSend(shared_data, actor, (mesh_component_t*)component);
}

callback_f void
mesh_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	RendererSetMeshTransform((mesh_component_t*)component, &actor->transform);
}

callback_f void
mesh_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	RendererDestroyMesh((mesh_component_t*)component);
}

callback_f void
mesh_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	MeshComponentSend(shared_data, actor, (mesh_component_t*)component);
}
