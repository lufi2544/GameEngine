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


typedef u32 color_t;

// We use the  UV coordinate method for mapping the texture to the faces.
struct texture_t
{
	color_t *buffer;
	s32 w;
	s32 h;	
};


/* Only the MY_PROPERTY members are saved in level files: the rest is filled at runtime when the mesh is loaded. */
MY_STRUCT()
struct mesh_component_t
{
	scene_proxy_t *scene_proxy;
	
	u32 vertex_num;
	u32 face_num;
	u32 uv_coords_num;
	u32 flags;
	
	MY_PROPERTY()
	string_t *file_name;
	
	MY_PROPERTY()
	string_t *texture_name;
};


global_f mesh_component_t
MeshComponent()
{
	mesh_component_t result;
	
	result. scene_proxy = 0;
	
	result.vertex_num = 0;
	result.face_num = 0;
	result.uv_coords_num = 0;
	result.flags = 0;
	
	result.file_name = 0;
	result.texture_name = 0;
	
	return result;
}

/** MeshComponent() for untyped memory: the component table (component.cpp) creates components without knowing their type. */
global_f void
MeshComponentInit(void *component)
{
	*(mesh_component_t*)component = MeshComponent();
}

callback_f void
mesh_component_t_OnAttached(actor_t *actor, void* data);

callback_f void
mesh_component_t_OnTransform(actor_t *actor, void* data);

callback_f void
mesh_component_t_OnDestroy(actor_t *actor, void* component);

/** Its file_name or texture_name changed (the editor): the GPU mesh is made again from them. */
callback_f void
mesh_component_t_OnChanged(actor_t *actor, void* component);