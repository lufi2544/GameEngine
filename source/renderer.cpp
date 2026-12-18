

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
RendererSetMesh(mesh_component_t *component, u32 mesh, u32 texture, f32 emissive, f32 wetness, transform_t *transform,
                u32 entity_id)
{
	struct set_mesh_t
	{
		mesh_component_t *component;
		u32 mesh;
		u32 texture;
		f32 emissive;
		f32 wetness;
		transform_t transform;
		u32 entity_id;
	};

	command_t command = [](void *data)
	{
		set_mesh_t *args = (set_mesh_t*)data;
		scene_proxy_t *proxy = args->component->scene_proxy;
		if(!proxy)
		{
			proxy = RendererCreateSceneProxy();
			if(!proxy)
			{
				return; // out of proxies (logged): not drawn
			}
			args->component->scene_proxy = proxy;
		}
		proxy->mesh = args->mesh;
		proxy->texture = args->texture;
		proxy->emissive = args->emissive;
		proxy->wetness = args->wetness;
		proxy->transform = args->transform;
		proxy->entity_id = args->entity_id;
	};

	if(set_mesh_t *args = (set_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_mesh_t)))
	{
		args->component = component;
		args->mesh = mesh;
		args->texture = texture;
		args->emissive = emissive;
		args->wetness = wetness;
		args->transform = *transform;
		args->entity_id = entity_id;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererDestroyMesh(mesh_component_t *component)
{
	struct destroy_mesh_t
	{
		mesh_component_t *component;
	};

	command_t command = [](void *data)
	{
		destroy_mesh_t *args = (destroy_mesh_t*)data;
		scene_proxy_t *proxy = args->component->scene_proxy;
		if(proxy)
		{
			proxy->b_in_use = false;
			args->component->scene_proxy = 0;
		}
	};

	if(destroy_mesh_t *args = (destroy_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(destroy_mesh_t)))
	{
		args->component = component;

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

global_f void
RendererSetLight(light_component_t *component, vec3_t position, u32 entity_id)
{
	struct set_light_t
	{
		light_component_t *component;
		light_t light;
		vec3_t position;
		u32 entity_id;
	};

	command_t command = [](void *data)
	{
		set_light_t *args = (set_light_t*)data;
		light_proxy_t *proxy = args->component->proxy;

		// Its first time: the first free slot (a destroyed light's), else a new one.
		for(u32 idx = 0;
			!proxy && (idx < g_scene->current_light_proxies);
			++idx)
		{
			if(!g_scene->light_proxies[idx].b_in_use)
			{
				proxy = &g_scene->light_proxies[idx];
			}
		}
		if(!proxy)
		{
			if(g_scene->current_light_proxies >= g_scene->max_light_proxies)
			{
				LOG(LogRenderer, Warning, "Too many lights (%u at most): one of them lights nothing", g_scene->max_light_proxies);
				return;
			}
			proxy = &g_scene->light_proxies[g_scene->current_light_proxies++];
		}

		proxy->b_in_use = true;
		proxy->light = args->light;
		proxy->position = args->position;
		proxy->entity_id = args->entity_id;
		args->component->proxy = proxy;
	};

	if(set_light_t *args = (set_light_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_light_t)))
	{
		args->component = component;
		args->light = component->light;
		args->position = position;
		args->entity_id = entity_id;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererSetLightPosition(light_component_t *component, vec3_t position)
{
	struct set_light_position_t
	{
		light_component_t *component;
		vec3_t position;
	};

	command_t command = [](void *data)
	{
		set_light_position_t *args = (set_light_position_t*)data;
		light_proxy_t *proxy = args->component->proxy;
		if(proxy)
		{
			proxy->position = args->position;
		}
	};

	if(set_light_position_t *args = (set_light_position_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_light_position_t)))
	{
		args->component = component;
		args->position = position;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererDestroyLight(light_component_t *component)
{
	struct destroy_light_t
	{
		light_component_t *component;
	};

	command_t command = [](void *data)
	{
		destroy_light_t *args = (destroy_light_t*)data;
		light_proxy_t *proxy = args->component->proxy;
		if(proxy)
		{
			proxy->b_in_use = false;
			args->component->proxy = 0;
		}
	};

	if(destroy_light_t *args = (destroy_light_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(destroy_light_t)))
	{
		args->component = component;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererSetAddon(addon_component_t *component, addon_proxy_t *values)
{
	struct set_addon_t
	{
		addon_component_t *component;
		addon_proxy_t values;
	};

	command_t command = [](void *data)
	{
		set_addon_t *args = (set_addon_t*)data;
		addon_proxy_t *proxy = args->component->proxy;

		// Its first time: the first free slot (a destroyed addon's), else a new one.
		for(u32 idx = 0;
			!proxy && (idx < g_scene->current_addon_proxies);
			++idx)
		{
			if(!g_scene->addon_proxies[idx].b_in_use)
			{
				proxy = &g_scene->addon_proxies[idx];
			}
		}
		if(!proxy)
		{
			if(g_scene->current_addon_proxies >= g_scene->max_addon_proxies)
			{
				LOG(LogRenderer, Warning, "Too many addons (%u at most): one of them is not drawn", g_scene->max_addon_proxies);
				return;
			}
			proxy = &g_scene->addon_proxies[g_scene->current_addon_proxies++];
		}

		*proxy = args->values;
		proxy->b_in_use = true;
		args->component->proxy = proxy;
	};

	if(set_addon_t *args = (set_addon_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_addon_t)))
	{
		args->component = component;
		args->values = *values;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererDestroyAddon(addon_component_t *component)
{
	struct destroy_addon_t
	{
		addon_component_t *component;
	};

	command_t command = [](void *data)
	{
		destroy_addon_t *args = (destroy_addon_t*)data;
		addon_proxy_t *proxy = args->component->proxy;
		if(proxy)
		{
			proxy->b_in_use = false;
			args->component->proxy = 0;
		}
	};

	if(destroy_addon_t *args = (destroy_addon_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(destroy_addon_t)))
	{
		args->component = component;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}
