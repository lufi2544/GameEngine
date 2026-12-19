#include "renderer_shared.h"

#ifdef _WINDOWS
#include "renderer_windows.cpp"
#endif // _WINDOWS


#ifdef _APPLE
#include "renderer_macos.mm"
#endif // _APPLE


#ifdef _LINUX
#include "renderer_linux.cpp"
#endif // _LINUX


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

/////////////////////
//// The pieces without a graphics API of drawing a frame (renderer_shared.h).

global_f arena_t* 
RendererGetMemory()
{
	return g_renderer.memory;
}

internal_f void
RendererCountDraw(renderer_t *renderer, u32 triangles)
{
	++renderer->draw_calls;
	renderer->triangles += triangles;
}

/** What this frame had, for the telemetry. */
internal_f void
RendererTraceCounters(renderer_t *renderer)
{
	if(!g_trace.recording)
	{
		return;
	}
	u32 lights = 0;
	for(u32 idx = 0;
		idx < g_scene->current_light_proxies;
		++idx)
	{
		lights += g_scene->light_proxies[idx].b_in_use ? 1 : 0;
	}
	TRACE_COUNTER(Draw calls, renderer->draw_calls);
	TRACE_COUNTER(Triangles, renderer->triangles);
	TRACE_COUNTER(Lights, lights);
	TRACE_COUNTER(Lights with shadows, renderer->shadow_light_count);
}

internal_f u32
hash_function_gpu_vertex(void *key, u32 key_size)
{
	gpu_vertex_t *vertex = (gpu_vertex_t*)key;	
	return vertex->u + vertex->v  + vertex->x + vertex->y + vertex->z;
}

/** The vertices and indexes of an imported mesh, ready for the GPU (corners that are the same are one vertex), and the sphere
 * around it. They live in temp_arena. */
internal_f renderer_mesh_geometry_t
RendererBuildMeshGeometry(arena_t *temp_arena, mesh_importer_data_t *importer_data)
{
	u32 asset_max_verteces = importer_data->face_num * 3;
	renderer_mesh_geometry_t result = {};
	
	hash_map_t vertex_to_index_map /*gpu_vertex - u32*/ = HASH_MAP(temp_arena, asset_max_verteces, gpu_vertex_t, u32, hash_function_gpu_vertex);
	
	// Crating a buffer with the max verteces as the faces * 3, if none of the of the verteces are shared.
	gpu_vertex_t *temp_verteces = push_array(temp_arena, asset_max_verteces, gpu_vertex_t);
	u32 unique_verteces = 0;
	
	u32 *index_buffer = push_array(temp_arena, asset_max_verteces, u32);
	u32 indexes_num = 0;
	
	for(u32 face_idx = 0; face_idx < importer_data->face_num; ++face_idx)
	{
		face_t *face = &importer_data->faces[face_idx];
        
		{
			// VERTEX A
            vec3_t vertex = importer_data->verteces[face->a];
			gpu_vertex_t gpu_vertex_a = { };
			gpu_vertex_a.u = face->a_uv.u;
			gpu_vertex_a.v = face->a_uv.v;
			gpu_vertex_a.x = vertex.x;
			gpu_vertex_a.y = vertex.y;
			gpu_vertex_a.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			
			// we have found the vertex, that means we have already the vertex for it, find in the map and store in the index buffer,
			// if now found, add to the hash_map for later check and add the added index to the index buffer.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_a, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_a.r = 1;
				gpu_vertex_a.g = 1;
				gpu_vertex_a.b = 1;
				gpu_vertex_a.a = 1;
                
				temp_verteces[unique_verteces] = gpu_vertex_a;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_a, unique_verteces);
				
				// index buffer addition
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
            
		}
		
		
		{
			// VERTEX B
            vec3_t vertex = importer_data->verteces[face->b];
			gpu_vertex_t gpu_vertex_b = { };
			gpu_vertex_b.u = face->b_uv.u;
			gpu_vertex_b.v = face->b_uv.v;
			gpu_vertex_b.x = vertex.x;
			gpu_vertex_b.y = vertex.y;
			gpu_vertex_b.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_b, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_b.r = 1;
				gpu_vertex_b.g = 1;
				gpu_vertex_b.b = 1;
				gpu_vertex_b.a = 1;
				
				
				temp_verteces[unique_verteces] = gpu_vertex_b;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_b, unique_verteces);
				
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
			
		}
		
		
		{
			// VERTEX A
            vec3_t vertex = importer_data->verteces[face->c];			
			gpu_vertex_t gpu_vertex_c = { };
			gpu_vertex_c.u = face->c_uv.u;
			gpu_vertex_c.v = face->c_uv.v;
			gpu_vertex_c.x = vertex.x;
			gpu_vertex_c.y = vertex.y;
			gpu_vertex_c.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_c, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_c.r = 1;
				gpu_vertex_c.g = 1;
				gpu_vertex_c.b = 1;
				gpu_vertex_c.a = 1;
				
				
				temp_verteces[unique_verteces] = gpu_vertex_c;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_c, unique_verteces);
				
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
			
		}
		
	}

	result.verteces = temp_verteces;
	result.indexes = index_buffer;
	result.vertex_count = unique_verteces;
	result.indexes_count = indexes_num;

	// The sphere around its box.
	vec3_t min = {};
	vec3_t max = {};
	for(u32 idx = 0;
		idx < unique_verteces;
		++idx)
	{
		gpu_vertex_t *v = &temp_verteces[idx];
		min.x = ((idx == 0) || (v->x < min.x)) ? v->x : min.x;
		min.y = ((idx == 0) || (v->y < min.y)) ? v->y : min.y;
		min.z = ((idx == 0) || (v->z < min.z)) ? v->z : min.z;
		max.x = ((idx == 0) || (v->x > max.x)) ? v->x : max.x;
		max.y = ((idx == 0) || (v->y > max.y)) ? v->y : max.y;
		max.z = ((idx == 0) || (v->z > max.z)) ? v->z : max.z;
	}
	vec3_t half = Vec3Sub(max, min);
	Vec3MultiplyF32(&half, 0.5f);
	Vec3Add(min, half, &result.centre);
	result.radius = F32Sqrt(Vec3Dot(half, half));
	return result;
}

/** A command whose only argument is a handle. */
internal_f void
RendererSendHandleCommand(command_t command, u32 handle)
{
	if(u32 *args = (u32*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(u32)))
	{
		*args = handle;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f scene_proxy_t*
RendererCreateSceneProxy()
{
	// The first free slot (a destroyed mesh's), else a new one.
	scene_proxy_t *scene_proxy = 0;
	for(u32 idx = 0;
		idx < g_scene->current_scene_proxies;
		++idx)
	{
		if(!g_scene->scene_proxies[idx].b_in_use)
		{
			scene_proxy = &g_scene->scene_proxies[idx];
			break;
		}
	}
	if(!scene_proxy)
	{
		if(g_scene->current_scene_proxies >= g_scene->max_scene_proxies)
		{
			LOG(LogRenderer, Warning, "RendererCreateSceneProxy: out of scene proxies (%u)", g_scene->max_scene_proxies);
			return 0;
		}
		scene_proxy = g_scene->scene_proxies + (g_scene->current_scene_proxies++);
	}

	// The proxy array comes from the renderer arena, which is used as scratch before: whatever was there must not
	// leak in (a garbage render_flags used to switch on the wireframe overlay on random meshes).
	scene_proxy->transform = TransformIdentity();
	scene_proxy->mesh = 0;
	scene_proxy->texture = 0;
	scene_proxy->render_flags = 0;
	scene_proxy->entity_id = ENTITY_ID_NONE;
	scene_proxy->b_in_use = true;
	return scene_proxy;
}

global_f void
RendererCreateMesh(u32 mesh, mesh_importer_data_t *data, volatile s32 *pending)
{
	struct create_mesh_t
	{
		u32 mesh;
		mesh_importer_data_t data; // a copy; its arrays are in the geometry memory
		volatile s32 *pending;
	};
	static_assert(sizeof(create_mesh_t) <= RENDER_COMMAND_ARGS_MAX_SIZE, "The args of a command");

	command_t command = [](void *user_data)
	{
		create_mesh_t *args = (create_mesh_t*)user_data;
		g_renderer.meshes[args->mesh] = RendererCreateMeshFromasset(&g_renderer, &args->data);
		PlatformAtomicDecrement(args->pending);
	};

	if(create_mesh_t *args = (create_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_mesh_t)))
	{
		args->mesh = mesh;
		args->data = *data;
		args->pending = pending;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererSetSprite(sprite_component_t *component, u32 texture, animation_cell_t cell, vec3_t feet, u32 entity_id)
{
	struct create_sprite_t
	{
		sprite_component_t *component;
		u32 texture;
		animation_cell_t cell;
		f32 height;
		vec3_t feet;
		u32 entity_id;
	};

	command_t command = [](void *data)
	{
		create_sprite_t *args = (create_sprite_t*)data;

		// Already has a proxy (the component was edited): the same proxy, with what the component says now.
		// component->proxy is written and read here only.
		sprite_proxy_t *existing = args->component->proxy;
		if(existing)
		{
			existing->texture = args->texture;
			existing->cell = args->cell;
			existing->feet = args->feet;
			existing->height = args->height;
			existing->entity_id = args->entity_id;
			return;
		}

		// The first free slot (a destroyed sprite's), else a new one.
		sprite_proxy_t *proxy = 0;
		for(u32 idx = 0;
			idx < g_scene->current_sprite_proxies;
			++idx)
		{
			if(!g_scene->sprite_proxies[idx].b_in_use)
			{
				proxy = &g_scene->sprite_proxies[idx];
				break;
			}
		}
		if(!proxy && (g_scene->current_sprite_proxies >= g_scene->max_sprite_proxies))
		{
			LOG(LogRenderer, Error, "RendererSetSprite: out of sprite proxies (%u), a sprite will not be drawn", g_scene->max_sprite_proxies);
			return;
		}

		if(!proxy)
		{
			proxy = &g_scene->sprite_proxies[g_scene->current_sprite_proxies++];
		}
		proxy->b_in_use = true;
		proxy->feet = args->feet;
		proxy->height = args->height;
		proxy->texture = args->texture;
		proxy->cell = args->cell;
		proxy->entity_id = args->entity_id;

		args->component->proxy = proxy;
	};

	if(create_sprite_t *args = (create_sprite_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_sprite_t)))
	{
		args->component = component;
		args->texture = texture;
		args->cell = cell;
		args->height = component->height;
		args->feet = feet;
		args->entity_id = entity_id;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererRequestScreenshot(screenshot_callback_t callback, void *user_data)
{
	struct request_screenshot_t
	{
		screenshot_callback_t callback;
		void *user_data;
	};

	// Runs on the render thread before the frame is drawn, the capture itself happens at the end of the frame.
	command_t command = [](void *data)
	{
		request_screenshot_t *args = (request_screenshot_t*)data;
		g_renderer.screenshot_pending = true;
		g_renderer.screenshot_callback = args->callback;
		g_renderer.screenshot_user_data = args->user_data;
	};

	request_screenshot_t *args = (request_screenshot_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(request_screenshot_t));
	if(!args)
	{
		LOG(LogRenderer, Warning, "RendererRequestScreenshot: no mailbox memory, screenshot ignored");
		return;
	}

	args->callback = callback;
	args->user_data = user_data;

	render_command_t render_command;
	render_command.command = command;
	render_command.user_data = args;

	RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
}

/** The cube of this light in the shadow maps, -1 = it casts no shadows. */
internal_f s32
RendererShadowOf(renderer_t *renderer, light_proxy_t *light)
{
	for(u32 idx = 0;
		idx < renderer->shadow_light_count;
		++idx)
	{
		if(renderer->shadow_lights[idx] == light)
		{
			return (s32)idx;
		}
	}
	return -1;
}

/** Render thread, every frame: the first MAX_SHADOW_LIGHTS lights that want shadows get a cube. */
internal_f void
RendererChooseShadowLights(renderer_t *renderer)
{
	b32 b_full = false;
	renderer->shadow_light_count = 0;
	for(u32 idx = 0;
		idx < g_scene->current_light_proxies;
		++idx)
	{
		light_proxy_t *light = &g_scene->light_proxies[idx];
		if(!light->b_in_use || !light->light.b_shadows)
		{
			continue;
		}
		if(renderer->shadow_light_count == MAX_SHADOW_LIGHTS)
		{
			b_full = true;
			break;
		}
		renderer->shadow_lights[renderer->shadow_light_count++] = light;
	}
	if(b_full && !renderer->b_shadow_lights_full)
	{
		LOG(LogRenderer, Warning, "Too many lights with shadows (%u at most): the rest go through everything", MAX_SHADOW_LIGHTS);
	}
	renderer->b_shadow_lights_full = b_full;
}

/** What this light sees through one face of its cube. */
internal_f mat4_t
RendererShadowFaceViewProjection(light_proxy_t *light, u32 face)
{
	f32 radius = light->light.radius;
	mat4_t projection;
	Mat4PerspectiveLH(&projection, 3.14159265f * 0.5f, 1.0f, radius * LIGHT_SHADOW_NEAR_SHARE, radius);

	vec3_t at = {};
	vec3_t up = {};
	LightShadowFace(face, &at, &up);
	Vec3Add(light->position, at, &at);
	mat4_t view;
	mat4_t view_projection;
	Mat4LookAtLH(&view, light->position, at, up);
	Mat4Mul(&view_projection, &projection, &view);
	return view_projection;
}

/** Whether a mesh at transform, with this sphere around it (its own units), can be seen through that face. */
internal_f b32
RendererShadowFaceSees(light_proxy_t *light, u32 face, transform_t *transform, vec3_t mesh_centre, f32 mesh_radius)
{
	light_t at_centre = {};
	at_centre.offset = mesh_centre;
	vec3_t centre = LightWorldPosition(&at_centre, transform);
	f32 scale = F32Abs(transform->scale.x);
	scale = (F32Abs(transform->scale.y) > scale) ? F32Abs(transform->scale.y) : scale;
	scale = (F32Abs(transform->scale.z) > scale) ? F32Abs(transform->scale.z) : scale;
	return LightShadowFaceSees(face, light->position, light->light.radius, centre, mesh_radius * scale);
}

/** The ambient light, the lights and the reflection of this frame, as the shader of the meshes wants them. */
internal_f void
RendererFillLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera, constant_buffer_lighting *cb)
{
	b32 b_isolated = (frame->isolated_entity_id != ENTITY_ID_NONE);
	lighting_t lighting = b_isolated ? LightingDefault() : frame->lighting;
	vec3_t ambient = LightColorLinear(lighting.ambient);
	cb->ambient[0] = ambient.x;
	cb->ambient[1] = ambient.y;
	cb->ambient[2] = ambient.z;
	vec3_t forward = CameraViewDirection(camera);
	cb->camera_forward[0] = forward.x;
	cb->camera_forward[1] = forward.y;
	cb->camera_forward[2] = forward.z;
	cb->one_over_window[0] = 1.0f / (f32)renderer->backbuffer_width;
	cb->one_over_window[1] = 1.0f / (f32)renderer->backbuffer_height;
	cb->one_over_view_height = 1.0f / camera->view_height;
	cb->reflection_pixels = renderer->b_reflection ? ((f32)renderer->reflection_height / camera->view_height) : 0.0f;

	// Those with shadows first (the isolated view has none), then the rest.
	u32 count = renderer->shadow_light_count;
	for(u32 idx = 0;
		!b_isolated && (idx < g_scene->current_light_proxies);
		++idx)
	{
		light_proxy_t *proxy = &g_scene->light_proxies[idx];
		if(!proxy->b_in_use)
		{
			continue;
		}
		s32 shadow = RendererShadowOf(renderer, proxy);
		constant_buffer_light *light = (shadow >= 0) ? &cb->lights[shadow] : &cb->lights[count++];
		vec3_t color = LightColorLinear(proxy->light.color);
		light->position[0] = proxy->position.x;
		light->position[1] = proxy->position.y;
		light->position[2] = proxy->position.z;
		light->radius = proxy->light.radius;
		light->color[0] = color.x * proxy->light.intensity;
		light->color[1] = color.y * proxy->light.intensity;
		light->color[2] = color.z * proxy->light.intensity;
	}
	cb->light_count = count;
	cb->shadow_count = renderer->shadow_light_count;
}

/** All the light a sprite gets (linear): one value, taken at the middle of its height. What comes from lights with shadows
 * goes apart into cb: whether it arrives is in the GPU (sprite_vs.hlsl). */
internal_f vec3_t
RendererSpriteLight(renderer_t *renderer, frame_data_t *frame, sprite_proxy_t *sprite, constant_buffer_sprite *cb)
{
	cb->shadow_count = renderer->shadow_light_count;
	cb->shadow_points[0] = sprite->feet.x;
	cb->shadow_points[1] = sprite->feet.y;
	cb->shadow_points[2] = sprite->feet.z;
	cb->shadow_points[3] = sprite->height;
	if(frame->isolated_entity_id != ENTITY_ID_NONE)
	{
		return { 1.0f, 1.0f, 1.0f };
	}
	vec3_t middle = sprite->feet;
	middle.y += sprite->height * 0.5f;
	vec3_t result = LightColorLinear(frame->lighting.ambient);
	for(u32 idx = 0;
		idx < g_scene->current_light_proxies;
		++idx)
	{
		light_proxy_t *proxy = &g_scene->light_proxies[idx];
		if(!proxy->b_in_use)
		{
			continue;
		}
		vec3_t light = LightOnSprite(&proxy->light, proxy->position, middle);
		s32 shadow = RendererShadowOf(renderer, proxy);
		if(shadow < 0)
		{
			Vec3Add(result, light, &result);
			continue;
		}
		cb->shadow_light[shadow][0] = light.x;
		cb->shadow_light[shadow][1] = light.y;
		cb->shadow_light[shadow][2] = light.z;
		cb->shadow_light[shadow][3] = 0.0f;
		cb->shadow_position[shadow][0] = proxy->position.x;
		cb->shadow_position[shadow][1] = proxy->position.y;
		cb->shadow_position[shadow][2] = proxy->position.z;
		cb->shadow_position[shadow][3] = proxy->light.radius;
	}
	return result;
}

/** The quad, the piece of the texture and the light of a sprite. camera: the one it is moved towards (SPRITE_DEPTH_BIAS), from
 * under the ground in the reflection. */
internal_f void
RendererFillSprite(renderer_t *renderer, frame_data_t *frame, camera_t *camera, mat4_t *view_projection, sprite_proxy_t *sprite,
                   u32 texture_width, u32 texture_height, b32 b_reflection, constant_buffer_sprite *cb)
{
	// One drawing of a sheet, or the whole picture. The width comes from the drawing: a sheet is as wide as all of them.
	animation_cell_t cell = sprite->cell;
	if(cell.width == 0)
	{
		cell = { 0, 0, texture_width, texture_height };
	}
	f32 width = CameraBillboardWidth(camera, sprite->height, cell.width, cell.height);
	billboard_quad_t quad = CameraComputeBillboard(camera, sprite->feet, width, sprite->height, SPRITE_DEPTH_BIAS);

	bytes_copy(cb->view_projection, view_projection->d, sizeof(view_projection->d));
	for(u32 corner = 0;
		corner < enum_billboard_corner_num;
		++corner)
	{
		cb->corners[corner][0] = quad.corners[corner].x;
		cb->corners[corner][1] = quad.corners[corner].y;
		cb->corners[corner][2] = quad.corners[corner].z;
		cb->corners[corner][3] = 1.0f;
	}
	vec3_t light = RendererSpriteLight(renderer, frame, sprite, cb);
	cb->light[0] = light.x;
	cb->light[1] = light.y;
	cb->light[2] = light.z;
	cb->light[3] = 1.0f;
	cb->clip_under_ground = b_reflection ? 1.0f : 0.0f;
	f32 texel_u = 1.0f / (f32)texture_width;
	f32 texel_v = 1.0f / (f32)texture_height;
	cb->uv[0] = (f32)cell.x * texel_u;
	cb->uv[1] = (f32)cell.y * texel_v;
	cb->uv[2] = (f32)(cell.x + cell.width) * texel_u;
	cb->uv[3] = (f32)(cell.y + cell.height) * texel_v;
	cb->uv_limits[0] = cb->uv[0] + texel_u * 0.5f;
	cb->uv_limits[1] = cb->uv[1] + texel_v * 0.5f;
	cb->uv_limits[2] = cb->uv[2] - texel_u * 0.5f;
	cb->uv_limits[3] = cb->uv[3] - texel_v * 0.5f;
}

/** What is painted on this entity. Returns how many addons. */
internal_f u32
RendererFillAddons(renderer_t *renderer, u32 entity_id, constant_buffer_addons *cb)
{
	u32 count = 0;
	for(u32 idx = 0;
		(entity_id != ENTITY_ID_NONE) && (idx < g_scene->current_addon_proxies) && (count < ADDONS_PER_ACTOR);
		++idx)
	{
		addon_proxy_t *proxy = &g_scene->addon_proxies[idx];
		if(!proxy->b_in_use || (proxy->entity_id != entity_id) || !(renderer->addon_half_size[proxy->shape] > 0.0f))
		{
			continue;
		}
		constant_buffer_addon *addon = &cb->addons[count++];
		bytes_copy(addon->row_x, proxy->row_x, sizeof(addon->row_x));
		bytes_copy(addon->row_z, proxy->row_z, sizeof(addon->row_z));
		addon->half_size = renderer->addon_half_size[proxy->shape];
		addon->strength = proxy->strength;
		addon->effect = proxy->effect;
		addon->mask = proxy->shape - 1;
	}
	return count;
}

internal_f void
RendererFillOutline(renderer_t *renderer, camera_t *camera, constant_buffer_outline *cb)
{
	// Tolerance from pixels to depth units: the orthographic depth is (distance - near) / (far - near).
	f32 tolerance_world = RENDERER_SELECTION_OUTLINE_DEPTH_TOLERANCE_PIXELS *
		CameraWorldUnitsPerPixel(camera, renderer->backbuffer_height);

	debug_color_t color = RENDERER_SELECTION_OUTLINE_COLOR;
	cb->radius = RENDERER_SELECTION_OUTLINE_RADIUS;
	cb->depth_tolerance = tolerance_world / (camera->far_z - camera->near_z);
	cb->width = renderer->backbuffer_width;
	cb->height = renderer->backbuffer_height;
	for(u32 channel = 0;
		channel < 4;
		++channel)
	{
		cb->color[channel] = (f32)((color >> (channel * 8)) & 0xFF) / 255.0f;
	}
}

internal_f void
RendererFillGrid(camera_t *camera, mat4_t *vp, constant_buffer_grid *cb)
{
	mat4_t inv_vp;
	Mat4Inverse(&inv_vp, vp);
	bytes_copy(cb->inv_vp, inv_vp.d, sizeof(inv_vp.d));
	bytes_copy(cb->vp,     vp->d,    sizeof(vp->d));
	cb->cam_pos[0] = camera->position.x;
	cb->cam_pos[1] = camera->position.y;
	cb->cam_pos[2] = camera->position.z;
	cb->cam_pos[3] = 0.0f;
	cb->cam_target[0] = camera->target.x;
	cb->cam_target[1] = camera->target.y;
	cb->cam_target[2] = camera->target.z;
	cb->cam_target[3] = 0.0f;
}

/** Clip rectangle -> whole pixels inside the image. Fractions round outwards: never cut a pixel the UI meant to show.
 * False: empty after clamping, nothing of it is on screen. */
internal_f b32
RendererClipToPixels(renderer_t *renderer, ui_rect_t clip, renderer_pixels_t *pixels)
{
	f32 width = (f32)renderer->backbuffer_width;
	f32 height = (f32)renderer->backbuffer_height;
	f32 x0 = (clip.x0 > 0.0f) ? clip.x0 : 0.0f;
	f32 y0 = (clip.y0 > 0.0f) ? clip.y0 : 0.0f;
	f32 x1 = (clip.x1 < width) ? clip.x1 : width;
	f32 y1 = (clip.y1 < height) ? clip.y1 : height;
	if((x1 <= x0) || (y1 <= y0))
	{
		return false;
	}
	pixels->left   = (s32)x0;
	pixels->top    = (s32)y0;
	pixels->right  = (s32)x1 + (((f32)(s32)x1 < x1) ? 1 : 0);
	pixels->bottom = (s32)y1 + (((f32)(s32)y1 < y1) ? 1 : 0);
	return true;
}

/** Whether anything in the scene reflects it: a wet mesh, or painted water. */
internal_f b32
RendererSceneIsWet()
{
	b32 b_wet = false;
	for(u32 slot = 0;
		(slot < g_scene->current_scene_proxies) && !b_wet;
		++slot)
	{
		scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
		b_wet = proxy->b_in_use && (proxy->wetness > 0.0f);
	}
	for(u32 idx = 0;
		(idx < g_scene->current_addon_proxies) && !b_wet;
		++idx)
	{
		addon_proxy_t *addon = &g_scene->addon_proxies[idx];
		b_wet = addon->b_in_use && AddonEffectDesc(addon->effect)->b_reflects;
	}
	return b_wet;
}

/** Render thread: makes an answer visible to the engine. Older than the last one published = dropped. */
internal_f void
RendererPublishPick(renderer_t *renderer, u32 frame_number, u32 entity_id)
{
	if(frame_number <= renderer->pick_last_frame)
	{
		return;
	}
	renderer->pick_last_frame = frame_number;
	PlatformAtomicExchange64(&renderer->pick_result, (s64)(((u64)frame_number << 32) | (u64)entity_id));
}

global_f b32
RendererGetPickResult(u32 *entity_id, u32 *frame_number)
{
	u64 packed = (u64)PlatformAtomicLoad64(&g_renderer.pick_result);
	if(packed == 0)
	{
		return false; // frame numbers start at 1: a real answer is never 0
	}
	*entity_id = (u32)(packed & 0xFFFFFFFF);
	*frame_number = (u32)(packed >> 32);
	return true;
}

global_f void
RendererGPUScopeBegin(u32 name, char *text)
{
	renderer_gpu_timer_t *timer = &g_renderer.gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!frame)
	{
		return;
	}
	u32 depth = timer->open_count++;
	if(depth >= RENDERER_GPU_TIMER_DEPTH)
	{
		return;
	}
	// Room for its two times and for the ends of the ones that are open, the frame's too.
	renderer_gpu_scope_times_t *scope = &timer->open[depth];
	*scope = {};
	if(frame->time_count + 2 + depth + 1 <= (ArrayCount(frame->times)))
	{
		scope->name = name;
		scope->text = text;
		scope->depth = depth + 1; // inside the frame
		scope->begin = RendererGPUTimestamp(&g_renderer, frame);
	}
}

global_f void
RendererGPUScopeEnd()
{
	renderer_gpu_timer_t *timer = &g_renderer.gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!frame || (timer->open_count == 0))
	{
		return;
	}
	u32 depth = --timer->open_count;
	if((depth >= RENDERER_GPU_TIMER_DEPTH) || !timer->open[depth].text)
	{
		return; // it did not fit
	}
	renderer_gpu_scope_times_t *scope = &frame->scopes[frame->scope_count++];
	*scope = timer->open[depth];
	scope->end = RendererGPUTimestamp(&g_renderer, frame);
}

/** A frame the GPU has measured goes to the trace, in the clock of the CPU. How long things took is what the GPU says (with
 * what other programs took from it in between); when they began is not: D3D11 does not say how one clock goes with the other. The frame is put where the CPU began to send it,
 * or after the one before it if the GPU was still at that. */
internal_f void
RendererGPUFrameToTrace(renderer_gpu_timer_t *timer, renderer_gpu_frame_t *frame, u64 *times, u64 gpu_frequency)
{
	f64 scale = TraceCPUFrequencySoFar() / (f64)gpu_frequency;
	if(timer->last_session != frame->session)
	{
		timer->last_session = frame->session;
		timer->last_end = 0;
	}
	u64 begin = (frame->cpu_begin > timer->last_end) ? frame->cpu_begin : timer->last_end;
	u64 first = times[0];
	for(u32 idx = 0;
		idx < frame->time_count;
		++idx)
	{
		times[idx] = (times[idx] > first) ? (times[idx] - first) : 0;
	}
	for(u32 idx = 0;
		idx < frame->scope_count;
		++idx)
	{
		renderer_gpu_scope_times_t *scope = &frame->scopes[idx];
		trace_event_t event = {};
		event.begin = begin + (u64)((f64)times[scope->begin] * scale);
		event.end = begin + (u64)((f64)times[scope->end] * scale);
		event.depth = (u8)scope->depth;
		event.kind = TraceKind_Work;
		TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, frame->session, scope->name, scope->text, event);
	}
	trace_event_t whole = {};
	whole.begin = begin;
	whole.end = begin + (u64)((f64)times[frame->time_count - 1] * scale);
	whole.value = frame->frame_number;
	whole.kind = TraceKind_Frame;
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, frame->session, TRACE_NAME("Frame"), whole);
	timer->last_end = whole.end;
}
