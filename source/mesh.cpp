/** The files the mesh is imported from, through its assets. False (logged) if something is missing: then it is not
 * imported. A missing file used to be imported as nothing and still sent to the renderer: the import counter went to -1
 * (geometry memory never freed, --screenshot waiting for imports forever). */
internal_f b32
MeshComponentFindSources(mesh_component_t *mesh_component, string_t **out_mesh_file, string_t **out_texture_file)
{
	if(!mesh_component->file_name || !mesh_component->texture_name)
	{
		MAYORANA_LOG("Mesh: without a mesh or a texture, it is not drawn");
		return false;
	}

	string_t *mesh_file = AssetSource(mesh_component->file_name, AssetType_Mesh);
	string_t *texture_file = AssetSource(mesh_component->texture_name, AssetType_Texture);
	if(!mesh_file || !texture_file)
	{
		MAYORANA_LOG("Mesh: %s with %s is not drawn", mesh_component->file_name->to_cstr(),
		             mesh_component->texture_name->to_cstr());
		return false;
	}
	if(!PlatformFileExists(mesh_file->to_cstr()))
	{
		MAYORANA_LOG("Mesh: %s does not exist, it is not drawn", mesh_file->to_cstr());
		return false;
	}

	*out_mesh_file = mesh_file;
	*out_texture_file = texture_file;
	return true;
}

callback_f void
mesh_component_t_OnAttached(actor_t *actor, void* component)
{
	mesh_component_t *mesh_component = (mesh_component_t*)component;
	string_t *mesh_file = 0;
	string_t *texture_file = 0;
	if(!MeshComponentFindSources(mesh_component, &mesh_file, &texture_file))
	{
		return;
	}
	arena_t *geometry_memory = EngineRequestMemory(enum_memory_sandbox_geometry);
	
	transform_t transform = actor->transform;
	mesh_importer_data_t mesh = 
		CreateMeshFromFile(
					   &g_engine->shared_data, 
					   geometry_memory, 
					   transform.position, 
					   transform.rotation, 
					   mesh_file->to_cstr(), 
					   texture_file->to_cstr(), 
					   &ActorOnProxySet);
	
	mesh_component->vertex_num = mesh.vertex_num;
	mesh_component->face_num = mesh.face_num;
	mesh_component->uv_coords_num = mesh.uv_coords_num;
			
	RendererComputeImportedMesh(&mesh, mesh_component, &transform, **texture_file, ActorEntityId(actor), &ActorOnProxySet);
	
}

callback_f void
mesh_component_t_OnTransform(actor_t *actor, void* component)
{
	RendererSetMeshTransform((mesh_component_t*)component, &actor->transform);
}

callback_f void
mesh_component_t_OnDestroy(actor_t *actor, void* component)
{
	RendererDestroyMesh((mesh_component_t*)component);
}

callback_f void
mesh_component_t_OnChanged(actor_t *actor, void* component)
{
	// Another .obj or texture: the old GPU mesh goes and the new one is imported. The mailbox runs the destroy before
	// the import (same order), and the import takes the slot the destroy just freed.
	RendererDestroyMesh((mesh_component_t*)component);
	mesh_component_t_OnAttached(actor, component);
}