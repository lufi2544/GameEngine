/* date = February 22nd 2026 8:06 pm */


/// Data structure that is handled by the render thread so we can manage the scene data and render it.
/// Engine code never writes it: it sends mailbox commands (RendererSetMeshTransform...) that the render thread runs.
struct scene_proxy_t
{			
	transform_t transform;	
	u32 mesh;      // renderer_t::meshes (the asset manager's handle): shared, many proxies draw the same one
	u32 texture;   // renderer_t::textures
	u32 render_flags;
	f32 emissive;  // mesh_component_t::emissive: the light it gives off by itself, 0 = none
	f32 wetness;   // mesh_component_t::wetness: puddles that reflect the scene, 0 = dry
	u32 entity_id; // who this mesh belongs to (ActorEntityId), ENTITY_ID_NONE if nobody
	b32 b_in_use;  // false: a free slot (its mesh was destroyed), skipped and taken by the next mesh
};
