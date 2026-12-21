/* date = December 18th 2026 */

static const addon_effect_desc_t k_addon_effects[] =
{
	{ AddonEffect_Water, "Water", true,  UI_COLOR(90, 190, 255, 255) },
	{ AddonEffect_Blood, "Blood", false, UI_COLOR(230, 40, 40, 255)  },
};
static_assert((ArrayCount(k_addon_effects)) == AddonEffect_Num, "Every addon effect has its row");

global_f addon_effect_desc_t*
AddonEffectDesc(u32 effect)
{
	if(effect >= AddonEffect_Num)
	{
		return 0;
	}
	// The table is const: the one cast for it.
	return (addon_effect_desc_t*)&k_addon_effects[effect];
}

global_f void
AddonActorRows(transform_t *transform, f32 *row_x, f32 *row_z)
{
	// The columns of a rotation are its axes: a dot product with one is how far the point is along it.
	transform_t unscaled = *transform;
	unscaled.scale = { 1.0f, 1.0f, 1.0f };
	mat4_t world;
	TransformToMatrix(&world, unscaled);
	vec3_t x = { world.d[0], world.d[1], world.d[2] };
	vec3_t z = { world.d[8], world.d[9], world.d[10] };
	row_x[0] = x.x;
	row_x[1] = x.y;
	row_x[2] = x.z;
	row_x[3] = -Vec3Dot(x, transform->position);
	row_z[0] = z.x;
	row_z[1] = z.y;
	row_z[2] = z.z;
	row_z[3] = -Vec3Dot(z, transform->position);
}

global_f addon_point_t
AddonActorPoint(transform_t *transform, vec3_t point)
{
	f32 row_x[4];
	f32 row_z[4];
	AddonActorRows(transform, row_x, row_z);
	addon_point_t result;
	result.x = row_x[0] * point.x + row_x[1] * point.y + row_x[2] * point.z + row_x[3];
	result.z = row_z[0] * point.x + row_z[1] * point.y + row_z[2] * point.z + row_z[3];
	return result;
}

global_f b32
AddonActorSurface(actor_t *actor, addon_surface_t *out_surface)
{
	b32 b_any = false;
	mat4_t world;
	TransformToMatrix(&world, actor->transform);
	SCRATCH_ARENA(&g_memory.transient);
	u32 mesh_count = 0;
	mesh_component_t **meshes = ACTOR_FIND_COMPONENTS(temp_arena, actor, Mesh, &mesh_count);
	for(u32 mesh_idx = 0;
		mesh_idx < mesh_count;
		++mesh_idx)
	{
		mesh_component_t *mesh = meshes[mesh_idx];
		if((mesh->min.x >= mesh->max.x) || (mesh->min.z >= mesh->max.z))
		{
			continue; // not drawn
		}
		for(u32 corner = 0;
			corner < 8;
			++corner)
		{
			vec3_t p = { (corner & 1) ? mesh->max.x : mesh->min.x, (corner & 2) ? mesh->max.y : mesh->min.y,
			             (corner & 4) ? mesh->max.z : mesh->min.z };
			f32 x = p.x * actor->transform.scale.x;
			f32 z = p.z * actor->transform.scale.z;
			f32 y = world.d[1] * p.x + world.d[5] * p.y + world.d[9] * p.z + world.d[13];
			if(!b_any)
			{
				*out_surface = { x, x, z, z, y };
				b_any = true;
			}
			out_surface->x0 = (x < out_surface->x0) ? x : out_surface->x0;
			out_surface->x1 = (x > out_surface->x1) ? x : out_surface->x1;
			out_surface->z0 = (z < out_surface->z0) ? z : out_surface->z0;
			out_surface->z1 = (z > out_surface->z1) ? z : out_surface->z1;
			out_surface->y = (y > out_surface->y) ? y : out_surface->y;
		}
	}
	return b_any;
}

global_f b32
AddonSurfaceContains(addon_surface_t *surface, addon_point_t point, f32 margin)
{
	return (point.x >= surface->x0 - margin) && (point.x <= surface->x1 + margin) &&
		(point.z >= surface->z0 - margin) && (point.z <= surface->z1 + margin);
}

global_f f32
AddonAt(addon_shapes_t *addon_shapes, actor_manager_t *actor_manager, vec3_t position, u32 effect)
{
	f32 most = 0.0f;
	if(!addon_shapes || !actor_manager)
	{
		return most; // nothing to ask (the game while it stops)
	}
	SCRATCH_ARENA(&g_memory.transient);
	u32 alive_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &alive_count);
	for(u32 actor_idx = 0;
		actor_idx < alive_count;
		++actor_idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[actor_idx]);
		SCRATCH_ARENA(&g_memory.transient);
		u32 addon_count = 0;
		addon_component_t **addons = ACTOR_FIND_COMPONENTS(temp_arena, actor, Addon, &addon_count);
		for(u32 addon_idx = 0;
			addon_idx < addon_count;
			++addon_idx)
		{
			addon_component_t *addon = addons[addon_idx];
			addon_shape_t *shape = AddonShapesShapeOf(addon_shapes, addon->shape_handle);
			addon_surface_t surface;
			if(((u32)addon->effect != effect) || !shape || !AddonActorSurface(actor, &surface) ||
			   (F32Abs(position.y - surface.y) > ADDON_AT_HEIGHT))
			{
				continue;
			}
			addon_point_t point = AddonActorPoint(&actor->transform, position);
			if(!AddonSurfaceContains(&surface, point, 0.0f))
			{
				continue;
			}
			f32 amount = AddonShapeSample(shape, point.x, point.z) * addon->strength;
			most = (amount > most) ? amount : most;
		}
	}
	return most;
}

global_f addon_component_t
AddonComponent()
{
	addon_component_t result = {};
	result.effect = AddonEffect_Water;
	result.strength = 1.0f;
	return result;
}

global_f void
AddonComponentInit(void *component)
{
	*(addon_component_t*)component = AddonComponent();
}

/** Takes its shape (`shape`), and lets go of the one it held. On attach and on change: not when it only moves. */
internal_f void
AddonComponentTake(engine_shared_data_t *shared_data, addon_component_t *component)
{
	u32 held = component->shape_handle;
	component->shape_handle = 0;
	if(!NameIsNone(component->shape))
	{
		asset_t *asset = SUBSYSTEM(shared_data, AssetRegistry) ? AssetRegistryFind(SUBSYSTEM(shared_data, AssetRegistry), component->shape) : 0;
		if(asset && (asset->type == AssetType_AddonShape))
		{
			component->shape_handle = AddonShapesGet(SUBSYSTEM(shared_data, AddonShapes), component->shape);
		}
		else
		{
			LOG(LogAddon, Warning, "%s is not an addon shape: it is not drawn", NameText(component->shape));
		}
	}
	AssetManagerRelease(shared_data, AssetType_AddonShape, held);
}

/** Gives the addon to the renderer, which makes its proxy or updates the one it has: the shape it holds. */
internal_f void
AddonComponentSendToRenderer(engine_shared_data_t *shared_data, actor_t *actor, addon_component_t *component)
{
	component->strength = AddonClamp(component->strength, 0.0f, 1.0f);
	if(component->effect >= AddonEffect_Num)
	{
		component->effect = AddonEffect_Water;
	}
	if(component->shape_handle == 0)
	{
		RendererDestroyAddon(component); // does nothing if it was not drawn
		return;
	}

	addon_proxy_t proxy = {};
	AddonActorRows(&actor->transform, proxy.row_x, proxy.row_z);
	proxy.shape = component->shape_handle;
	proxy.effect = component->effect;
	proxy.strength = component->strength;
	proxy.entity_id = ActorEntityId(actor);
	RendererSetAddon(component, &proxy);
}

callback_f void
addon_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	AddonComponentTake(shared_data, (addon_component_t*)component);
	AddonComponentSendToRenderer(shared_data, actor, (addon_component_t*)component);
}

callback_f void
addon_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	AddonComponentTake(shared_data, (addon_component_t*)component);
	AddonComponentSendToRenderer(shared_data, actor, (addon_component_t*)component);
}

callback_f void
addon_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	addon_component_t *addon = (addon_component_t*)component;
	if(addon->shape_handle != 0)
	{
		AddonComponentSendToRenderer(shared_data, actor, addon);
	}
}

callback_f void
addon_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	addon_component_t *addon = (addon_component_t*)component;
	RendererDestroyAddon(addon);
	AssetManagerRelease(shared_data, AssetType_AddonShape, addon->shape_handle);
	addon->shape_handle = 0;
}
