

#ifdef _WINDOWS
#include "renderer_windows.cpp"
#endif // _WINDOWS


#ifdef _APPLE
#include "renderer_macos.mm"
#endif // _APPLE


/////////////////////
//// Commands that only touch the render scene data (no graphics API): the same on every platform.

global_f void
RendererSetMeshTransform(mesh_component_t *component, transform_t *transform)
{
	struct set_mesh_transform_t
	{
		mesh_component_t *component;
		transform_t transform;
	};

	command_t command = [](void *data)
	{
		set_mesh_transform_t *args = (set_mesh_transform_t*)data;
		scene_proxy_t *proxy = args->component->scene_proxy;
		if(proxy)
		{
			proxy->transform = args->transform;
		}
	};

	if(set_mesh_transform_t *args = (set_mesh_transform_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_mesh_transform_t)))
	{
		args->component = component;
		args->transform = *transform;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererSetSpriteFeet(sprite_component_t *component, vec3_t feet)
{
	struct set_sprite_feet_t
	{
		sprite_component_t *component;
		vec3_t feet;
	};

	command_t command = [](void *data)
	{
		set_sprite_feet_t *args = (set_sprite_feet_t*)data;
		sprite_proxy_t *proxy = args->component->proxy;
		if(proxy)
		{
			proxy->feet = args->feet;
		}
	};

	if(set_sprite_feet_t *args = (set_sprite_feet_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_sprite_feet_t)))
	{
		args->component = component;
		args->feet = feet;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}