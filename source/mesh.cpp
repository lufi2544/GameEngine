


/** A mesh is only imported if its .obj exists and it has a texture name. A missing file used to be imported as nothing
 * and still sent to the renderer: the import counter went to -1 (geometry memory never freed, --screenshot waiting
 * for imports forever). */
internal_f b32
MeshComponentCanImport(mesh_component_t *mesh_component)
{
	if(!mesh_component->file_name || !mesh_component->texture_name)
	{
		MAYORANA_LOG("Mesh: without a file or a texture, it is not drawn");
		return false;
	}
	char *file_name = mesh_component->file_name->to_cstr();
	if(!PlatformFileExists(file_name))
	{
		MAYORANA_LOG("Mesh: %s does not exist, it is not drawn", file_name);
		return false;
	}
	return true;
}

callback_f void
mesh_component_t_OnAttached(actor_t *actor, void* component)
{
	mesh_component_t *mesh_component = (mesh_component_t*)component;
	if(!MeshComponentCanImport(mesh_component))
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
					   mesh_component->file_name->to_cstr(), 
					   mesh_component->texture_name->to_cstr(), 
					   &ActorOnProxySet);
	
	mesh_component->vertex_num = mesh.vertex_num;
	mesh_component->face_num = mesh.face_num;
	mesh_component->uv_coords_num = mesh.uv_coords_num;
			
	RendererComputeImportedMesh(&mesh, mesh_component, &transform, **mesh_component->texture_name, ActorEntityId(actor), &ActorOnProxySet);
	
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