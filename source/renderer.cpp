/* What is the same on every platform: the constants the shaders take, the commands to the render thread and the logic that does not
 * call the graphics API. Each backend (renderer_windows.cpp, renderer_macos.mm) is included in the middle: it uses what is above, and
 * what is below uses its renderer_t. */

struct gpu_vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
	f32 u, v;
};

struct renderer_gpu_scope_times_t
{
	u32 name;
	char *text;
	u32 depth;
	u32 begin; // in the times of the backend's renderer_gpu_frame_t
	u32 end;
};

// buffer model - view - projection
struct constant_buffer_mvp
{
	float mvp[16]; // first: the id shader only reads this one
	float world[16];
	float clip_under_ground; // 1 = what is not over y = 0 is cut (the reflection)
	float padding[3];
};

struct constant_buffer_debug
{
	f32 debugColor[4];
	int useDebugColor;
	f32 emissive;   // scene_proxy_t::emissive
	f32 wetness;    // scene_proxy_t::wetness, 0 if there is no reflection
	u32 addon_count; // in constant_buffer_addons
};

/* What is painted on the mesh being drawn (data/addons.hlsli, data/metal/addons.metali). */
struct constant_buffer_addon
{
	f32 row_x[4];
	f32 row_z[4];
	f32 half_size;
	f32 strength;
	u32 effect;
	u32 mask;
};

struct constant_buffer_addons
{
	constant_buffer_addon addons[ADDONS_PER_ACTOR];
};

struct constant_buffer_sprite
{
	float view_projection[16];
	float corners[enum_billboard_corner_num][4]; // xyz + padding, a float4 per corner in the shader
	float light[4]; // rgb, linear: what gets to it for sure
	float shadow_light[MAX_SHADOW_LIGHTS][4];    // rgb of each light with shadows, if nothing is in the way
	float shadow_position[MAX_SHADOW_LIGHTS][4]; // xyz + radius of that light
	float shadow_points[4];                      // feet xyz + height: where it is looked at
	float uv[4];        // the piece of the texture: left, top, right, bottom
	float uv_limits[4]; // the same, half a texel inside: what is read never goes past it
	u32 shadow_count;
	float clip_under_ground; // as in constant_buffer_mvp
	u32 padding[2];
};

struct constant_buffer_light // light_t in triangle_ps (packed_float3 in Metal: the same bytes as HLSL's)
{
	float position[3];
	float radius;
	float color[3]; // linear, times the intensity
	float padding;
};

struct constant_buffer_lighting
{
	float ambient[3];
	u32 light_count;
	float camera_forward[3];
	u32 shadow_count; // the first ones have a cube of renderer_t::shadow_maps, in the same order
	float one_over_window[2];       // from a pixel to 0..1
	float one_over_view_height;     // from world units to 0..1 of the height of the window
	float reflection_pixels;        // of the reflection, in a world unit
	constant_buffer_light lights[MAX_LIGHTS];
};

struct constant_buffer_bloom
{
	float texel[2];
	s32 mode; // enum_bloom_mode
	float strength;
};

struct constant_buffer_debug_draw
{
	float view_projection[16];
};

struct constant_buffer_ui
{
	float screen_size[2];
	float padding[2];
};

struct constant_buffer_id
{
	u32 entity_id;
	u32 padding[3]; // constant buffers are made of 16 byte registers
};

struct constant_buffer_outline
{
	f32 radius;          // pixels
	f32 depth_tolerance; // in depth buffer units (0..1 between near and far)
	u32 width;           // size of the images, to not read outside them
	u32 height;
	f32 color[4];        // sRGB 0..1, the shader converts it
};

struct constant_buffer_grid
{
	float inv_vp[16];
	float vp[16];
	float cam_pos[4];    // xyz + padding
	float cam_target[4]; // xyz + padding
};

struct renderer_t;

// Below, after the backend, which uses them.
internal_f s32
RendererShadowOf(renderer_t *renderer, light_proxy_t *light);

internal_f void
RendererChooseShadowLights(renderer_t *renderer, b32 b_shadow_maps);

struct gpu_mesh_t;

/* A mesh that can throw a shadow, in the world. The same for the 6 faces of every light: worked out once per frame. */
struct renderer_shadow_caster_t
{
	gpu_mesh_t *mesh;
	mat4_t world;
	vec3_t centre; // the sphere around it
	f32 radius;
};

/** Every mesh in view of this frame, in arena. 0 and none if there is none, or no room (logged). */
internal_f renderer_shadow_caster_t*
RendererFindShadowCasters(arena_t *arena, renderer_t *renderer, u32 *out_count);

internal_f void
RendererFillLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera, constant_buffer_lighting *cb);

internal_f vec3_t
RendererSpriteLight(renderer_t *renderer, frame_data_t *frame, sprite_proxy_t *sprite, constant_buffer_sprite *cb);

internal_f void
RendererPublishPick(renderer_t *renderer, u32 frame_number, u32 entity_id);

internal_f void
RendererCountDraw(renderer_t *renderer, u32 triangles);

internal_f void
RendererTraceCounters(renderer_t *renderer);

/** Whether what belongs to this actor is drawn: only only_entity_id, if there is one. If not, the level: everything except the actors of
 * the editor's own worlds (HandleKind_PreviewFirst...), which are only seen alone, in their tab. */
internal_f b32
RendererIsEntityInView(u32 entity_id, u32 only_entity_id)
{
	if(only_entity_id != ENTITY_ID_NONE)
	{
		return entity_id == only_entity_id;
	}
	u32 kind = ActorHandleKind({ entity_id });
	return (kind < HandleKind_PreviewFirst) || (kind > HandleKind_PreviewLast);
}

/////////////////////
//// Meshes: from what a .obj says to what the GPU draws.

/** FNV-1a of the bytes of a vertex: the ones that are equal are the same vertex (MeshBuildVertices). */
internal_f u32
MeshVertexHash(void *key, u32 size)
{
	u8 *bytes = (u8*)key;
	u32 hash = 2166136261u;
	for(u32 idx = 0;
		idx < size;
		++idx)
	{
		hash ^= bytes[idx];
		hash *= 16777619u;
	}
	return hash;
}

/** What the GPU draws of an imported mesh, in arena: each different corner (position and uv) once, and the triangles as indexes to
 * them. With the sphere around it. */
struct mesh_vertices_t
{
	gpu_vertex_t *vertices;
	u32 *indexes;
	u32 vertex_count;
	u32 index_count;
	vec3_t centre;
	f32 radius;
};

internal_f mesh_vertices_t
MeshBuildVertices(arena_t *arena, mesh_importer_data_t *importer_data)
{
	// At most three vertices per face, if none is shared.
	u32 vertices_max = importer_data->face_num * 3;
	mesh_vertices_t result = {};
	result.vertices = push_array(arena, vertices_max, gpu_vertex_t);
	result.indexes = push_array(arena, vertices_max, u32);
	hash_map_t vertex_to_index = HASH_MAP(arena, vertices_max, gpu_vertex_t, u32, MeshVertexHash);
	for(u32 face_idx = 0;
		face_idx < importer_data->face_num;
		++face_idx)
	{
		face_t *face = &importer_data->faces[face_idx];
		s32 corners[3] = { face->a, face->b, face->c };
		texture_uv_t uvs[3] = { face->a_uv, face->b_uv, face->c_uv };
		for(u32 corner = 0;
			corner < 3;
			++corner)
		{
			vec3_t position = importer_data->verteces[corners[corner]];
			gpu_vertex_t vertex = { position.x, position.y, position.z, 1.0f, 1.0f, 1.0f, 1.0f, uvs[corner].u, uvs[corner].v };

			// The same vertex as one before: its index. Otherwise a new one.
			u32 *found = (u32*)hash_map_find(&vertex_to_index, &vertex, sizeof(vertex));
			u32 index = found ? *found : result.vertex_count;
			if(!found)
			{
				HASH_MAP_ADD(vertex_to_index, gpu_vertex_t, u32, vertex, index);
				result.vertices[result.vertex_count++] = vertex;
			}
			result.indexes[result.index_count++] = index;
		}
	}

	// The sphere around its box.
	vec3_t min = {};
	vec3_t max = {};
	for(u32 idx = 0;
		idx < result.vertex_count;
		++idx)
	{
		gpu_vertex_t *v = &result.vertices[idx];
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

	LOG(LogRenderer, Verbose, "Mesh: %u vertices, %u indexes", result.vertex_count, result.index_count);
	return result;
}

#define RENDERER_SHADER_SOURCE_MAX Kilobyte(256) // a shader with its includes

/** The text of a shader with its includes put in place ('#include "x"' lines), for both renderers: the
 * compilers get one text and never look for files, which may be in the game's pack (content.h). Returns the length written, 0 on failure. */
internal_f u32
RendererShaderExpand(arena_t *arena, char *file, char *out, u32 capacity, u32 depth)
{
	if(depth > 4)
	{
		LOG(LogRenderer, Error, "Shader %s: includes inside includes too deep", file);
		return 0;
	}
	char path[PLATFORM_MAX_PATH];
	PathsJoin(path, sizeof(path), ShadersDir(), file);
	buffer_t source = {};
	if(!ContentRead(arena, path, &source))
	{
		LOG(LogRenderer, Error, "Shader %s could not be read", path);
		return 0;
	}

	u32 length = 0;
	char *text = (char*)source.data;
	u64 at = 0;
	while(at < source.size)
	{
		u64 line_end = at;
		while((line_end < source.size) && (text[line_end] != '\n'))
		{
			++line_end;
		}
		// '#include "name"': the name between the quotes.
		char *line = text + at;
		u32 line_length = (u32)(line_end - at);
		u32 first = 0;
		while((first < line_length) && ((line[first] == ' ') || (line[first] == '\t')))
		{
			++first;
		}
		b32 b_include = (line_length - first > 10) && bytes_compare(line + first, (char*)"#include \"", 10);
		if(b_include)
		{
			char name[PLATFORM_MAX_PATH];
			u32 name_length = 0;
			for(u32 idx = first + 10;
				(idx < line_length) && (line[idx] != '"') && (name_length + 1 < sizeof(name));
				++idx)
			{
				name[name_length++] = line[idx];
			}
			name[name_length] = 0;
			u32 written = RendererShaderExpand(arena, name, out + length, capacity - length, depth + 1);
			if(written == 0)
			{
				return 0;
			}
			length += written;
		}
		else
		{
			if(length + line_length + 1 > capacity)
			{
				LOG(LogRenderer, Error, "Shader %s: more than %u bytes with its includes", file, capacity);
				return 0;
			}
			bytes_copy(out + length, line, line_length);
			length += line_length;
		}
		if(length + 1 > capacity)
		{
			return 0;
		}
		out[length++] = '\n';
		at = line_end + 1;
	}
	return length;
}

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

	set_mesh_transform_t args = {};
	args.component = component;
	args.transform = *transform;
	RendererSendCommand(command, &args, sizeof(args));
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

	set_mesh_t args = {};
	args.component = component;
	args.mesh = mesh;
	args.texture = texture;
	args.emissive = emissive;
	args.wetness = wetness;
	args.transform = *transform;
	args.entity_id = entity_id;
	RendererSendCommand(command, &args, sizeof(args));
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

	destroy_mesh_t args = {};
	args.component = component;
	RendererSendCommand(command, &args, sizeof(args));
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

	destroy_sprite_t args = {};
	args.component = component;
	RendererSendCommand(command, &args, sizeof(args));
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

	set_sprite_feet_t args = {};
	args.component = component;
	args.feet = feet;
	RendererSendCommand(command, &args, sizeof(args));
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

	set_light_t args = {};
	args.component = component;
	args.light = component->light;
	args.position = position;
	args.entity_id = entity_id;
	RendererSendCommand(command, &args, sizeof(args));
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

	set_light_position_t args = {};
	args.component = component;
	args.position = position;
	RendererSendCommand(command, &args, sizeof(args));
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

	destroy_light_t args = {};
	args.component = component;
	RendererSendCommand(command, &args, sizeof(args));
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

	set_addon_t args = {};
	args.component = component;
	args.values = *values;
	RendererSendCommand(command, &args, sizeof(args));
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

	destroy_addon_t args = {};
	args.component = component;
	RendererSendCommand(command, &args, sizeof(args));
}

/////////////////////
//// Logic of the frame that does not call the graphics API.

global_f void
RendererRequestScreenshot(screenshot_callback_t callback, void *user_data, u32 window)
{
	struct request_screenshot_t
	{
		screenshot_callback_t callback;
		void *user_data;
		u32 window;
	};

	// Runs on the render thread before the frame is drawn, the capture itself happens at the end of the frame.
	command_t command = [](void *data)
	{
		request_screenshot_t *args = (request_screenshot_t*)data;
		g_renderer.screenshot_pending = true;
		g_renderer.screenshot_callback = args->callback;
		g_renderer.screenshot_user_data = args->user_data;
		g_renderer.screenshot_window = args->window;
	};

	request_screenshot_t args = {};
	args.callback = callback;
	args.user_data = user_data;
	args.window = window;
	RendererSendCommand(command, &args, sizeof(args));
}

global_f renderer_view_t*
RendererScreenshotView(renderer_t *renderer)
{
	renderer_view_t *view = &renderer->views[renderer->screenshot_window];
	return view->window ? view : &renderer->views[WINDOW_MAIN];
}

global_f void
RendererSetSprite(sprite_component_t *component, u32 texture, animation_cell_t cell, b32 b_mirrored, vec3_t feet, u32 entity_id)
{
	struct create_sprite_t
	{
		sprite_component_t *component;
		u32 texture;
		animation_cell_t cell;
		b32 b_mirrored;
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
			existing->b_mirrored = args->b_mirrored;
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
		proxy->b_mirrored = args->b_mirrored;
		proxy->entity_id = args->entity_id;

		args->component->proxy = proxy;
	};

	create_sprite_t args = {};
	args.component = component;
	args.texture = texture;
	args.cell = cell;
	args.b_mirrored = b_mirrored;
	args.height = component->height;
	args.feet = feet;
	args.entity_id = entity_id;
	RendererSendCommand(command, &args, sizeof(args));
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

	create_mesh_t args = {};
	args.mesh = mesh;
	args.data = *data;
	args.pending = pending;
	if(!RendererSendCommand(command, &args, sizeof(args)))
	{
		PlatformAtomicDecrement(pending); // nobody will read its arrays
	}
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
RendererChooseShadowLights(renderer_t *renderer, b32 b_shadow_maps)
{
	b32 b_full = false;
	renderer->shadow_light_count = 0;
	for(u32 idx = 0;
		b_shadow_maps && (idx < g_scene->current_light_proxies);
		++idx)
	{
		light_proxy_t *light = &g_scene->light_proxies[idx];
		if(!light->b_in_use || !light->light.b_shadows || !RendererIsEntityInView(light->entity_id, ENTITY_ID_NONE))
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

internal_f renderer_shadow_caster_t*
RendererFindShadowCasters(arena_t *arena, renderer_t *renderer, u32 *out_count)
{
	*out_count = 0;
	u32 proxy_count = g_scene->current_scene_proxies;
	if(proxy_count == 0)
	{
		return 0;
	}
	if(arena->used + proxy_count * sizeof(renderer_shadow_caster_t) + 64 > arena->size)
	{
		LOG(LogRenderer, Error, "No room for the %u meshes that throw shadows: none does", proxy_count);
		return 0;
	}
	renderer_shadow_caster_t *casters = push_array(arena, proxy_count, renderer_shadow_caster_t);
	for(u32 slot = 0;
		slot < proxy_count;
		++slot)
	{
		scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
		gpu_mesh_t *mesh = &renderer->meshes[proxy->mesh];
		if(!proxy->b_in_use || (mesh->indexes_count == 0) || !RendererIsEntityInView(proxy->entity_id, ENTITY_ID_NONE))
		{
			continue;
		}

		// Its matrix and the sphere around it: as big as its longest side makes it.
		renderer_shadow_caster_t *caster = &casters[(*out_count)++];
		transform_t transform = proxy->transform;
		caster->mesh = mesh;
		TransformToMatrix(&caster->world, transform);
		caster->centre = Mat4TransformPoint(&caster->world, mesh->centre);
		f32 scale = F32Abs(transform.scale.x);
		scale = (F32Abs(transform.scale.y) > scale) ? F32Abs(transform.scale.y) : scale;
		scale = (F32Abs(transform.scale.z) > scale) ? F32Abs(transform.scale.z) : scale;
		caster->radius = mesh->radius * scale;
	}
	return casters;
}

/** The light of this frame, for the meshes. The isolated view (editor) is at full light: it is for looking at the thing, and the
 * lights are not there. */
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
	cb->one_over_window[0] = 1.0f / (f32)renderer->view->backbuffer_width;
	cb->one_over_window[1] = 1.0f / (f32)renderer->view->backbuffer_height;
	cb->one_over_view_height = 1.0f / camera->view_height;
	cb->reflection_pixels = renderer->b_reflection ? ((f32)renderer->view->reflection_height / camera->view_height) : 0.0f;

	// Those with shadows first (the isolated view has none), then the rest.
	u32 count = renderer->shadow_light_count;
	for(u32 idx = 0;
		!b_isolated && (idx < g_scene->current_light_proxies);
		++idx)
	{
		light_proxy_t *proxy = &g_scene->light_proxies[idx];
		if(!proxy->b_in_use || !RendererIsEntityInView(proxy->entity_id, ENTITY_ID_NONE))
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
 * goes apart into cb: whether it arrives is in the GPU (sprite_vs). */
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
		if(!proxy->b_in_use || !RendererIsEntityInView(proxy->entity_id, ENTITY_ID_NONE))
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

global_f f32
RendererFrameWaitMs()
{
	return g_renderer.frame_wait_ms;
}

global_f f32
RendererGPUFrameMs()
{
	u32 us = PlatformLoadAcquire(&g_renderer.gpu_frame_us);
	return us ? ((f32)(us - 1) / 1000.0f) : -1.0f;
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

global_f arena_t*
RendererGetMemory()
{
	return g_renderer.memory;
}
