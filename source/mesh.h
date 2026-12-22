/* date = January 26th 2026 0:13 pm */


#include "mesh_importer.h"

struct texture_uv_t
{
	f32 u;
	f32 v;
};

struct face_t
{
	s32 a;
	s32 b;
	s32 c;
	
	texture_uv_t a_uv;
	texture_uv_t b_uv;
	texture_uv_t c_uv;
	
};


// We use the  UV coordinate method for mapping the texture to the faces.
struct texture_t
{
	u32 *buffer; // RGBA8 pixels
	s32 w;
	s32 h;	
};


/* Only the MY_PROPERTY members are saved in level files: the rest is filled at runtime when the mesh is loaded. */
MY_STRUCT(Component=Mesh)
struct mesh_component_t
{
	scene_proxy_t *scene_proxy;
	u32 mesh_handle;    // the mesh and the texture it draws with, taken from the asset manager; let go of when they change
	u32 texture_handle; // or the component goes
	
	u32 vertex_num;
	u32 face_num;
	u32 uv_coords_num;
	u32 flags;
	vec3_t min; // the box around the mesh, in its own coordinates; all 0 if it is not drawn
	vec3_t max;
	
	MY_PROPERTY()
	name_t file_name;
	
	MY_PROPERTY()
	name_t texture_name;

	// The light it gives off by itself, times its texture: 0 = a normal surface, 1 = its colours even in the dark, more =
	// brighter than white, and it glows (a neon). Only where the texture's alpha says so: its frame does not shine.
	MY_PROPERTY()
	f32 emissive;

	// How wet its ground is: 0 = dry, 1 = all water. Between them puddles, more and bigger. Only what faces up at the
	// height of the mirror (y = 0) gets wet: see WetSurface in data/triangle_ps.hlsl.
	MY_PROPERTY()
	f32 wetness;
};


global_f mesh_component_t
MeshComponent()
{
	mesh_component_t result = {}; // every member, also the runtime ones (mesh_handle, texture_handle)
	
	result. scene_proxy = 0;
	
	result.vertex_num = 0;
	result.face_num = 0;
	result.uv_coords_num = 0;
	result.flags = 0;
	result.min = {};
	result.max = {};
	
	result.file_name = NAME_NONE;
	result.texture_name = NAME_NONE;
	result.emissive = 0.0f;
	result.wetness = 0.0f;
	
	return result;
}

/** MeshComponent() for untyped memory: the component table (component.cpp) creates components without knowing their type. */
global_f void
MeshComponentInit(void *component)
{
	*(mesh_component_t*)component = MeshComponent();
}

callback_f void
mesh_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *data);

callback_f void
mesh_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *data);

callback_f void
mesh_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);

/** Its file_name or texture_name changed (the editor): it is drawn with them from now on. */
callback_f void
mesh_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);