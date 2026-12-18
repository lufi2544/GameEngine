

#ifdef _WINDOWS
#include "renderer_windows.cpp"
#endif // _WINDOWS


#ifdef _APPLE
#include "renderer_macos.mm"
#endif // _APPLE


static const render_view_desc_t k_render_views[] =
{
	{ RenderView_Normal, "normal" },
	{ RenderView_Ids,    "ids"    },
};
static_assert((ArrayCount(k_render_views)) == RenderView_Num, "One entry per render view, in enum order");

global_f b32
RenderViewFindByName(char *name, u32 *out_view)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_render_views);
		++idx)
	{
		if(cstr_compare(k_render_views[idx].name, name))
		{
			*out_view = k_render_views[idx].view;
			return true;
		}
	}
	return false;
}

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
RendererDestroySprite(sprite_component_t *component)
{
	struct destroy_sprite_t
	{
		sprite_component_t *component;
	};

	command_t command = [](void *data)
	{
		destroy_sprite_t *args = (destroy_sprite_t*)data;
		sprite_proxy_t *proxy = args->component->proxy;
		if(proxy)
		{
			proxy->b_in_use = false;
			args->component->proxy = 0;
		}
	};

	if(destroy_sprite_t *args = (destroy_sprite_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(destroy_sprite_t)))
	{
		args->component = component;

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