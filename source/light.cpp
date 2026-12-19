/* date = December 18th 2026 */

internal_f f32
LightClampF32(f32 value, f32 min, f32 max)
{
	if(!(value > min)) // also what is not a number
	{
		return min;
	}
	return (value < max) ? value : max;
}

internal_f void
LightClampColor(light_color_t *color)
{
	color->r = LightClampF32(color->r, 0.0f, 1.0f);
	color->g = LightClampF32(color->g, 0.0f, 1.0f);
	color->b = LightClampF32(color->b, 0.0f, 1.0f);
}

global_f lighting_t
LightingDefault()
{
	lighting_t result;
	result.ambient = { 1.0f, 1.0f, 1.0f };
	return result;
}

global_f b32
LightingIsDefault(lighting_t *lighting)
{
	return (lighting->ambient.r == 1.0f) && (lighting->ambient.g == 1.0f) && (lighting->ambient.b == 1.0f);
}

global_f void
LightingClamp(lighting_t *lighting)
{
	LightClampColor(&lighting->ambient);
}

global_f void
LightClamp(light_t *light)
{
	LightClampColor(&light->color);
	light->intensity = LightClampF32(light->intensity, 0.0f, LIGHT_INTENSITY_MAX);
	light->radius = LightClampF32(light->radius, LIGHT_RADIUS_MIN, LIGHT_RADIUS_MAX);
}

/** sRGB -> linear, close enough for a light's colour (the real curve needs a power) and exact at 0 and at 1. */
internal_f f32
LightChannelLinear(f32 c)
{
	return c * (c * (c * 0.305306011f + 0.682171111f) + 0.012522878f);
}

global_f vec3_t
LightColorLinear(light_color_t color)
{
	vec3_t result;
	result.x = (color.r == 1.0f) ? 1.0f : LightChannelLinear(color.r);
	result.y = (color.g == 1.0f) ? 1.0f : LightChannelLinear(color.g);
	result.z = (color.b == 1.0f) ? 1.0f : LightChannelLinear(color.b);
	return result;
}

global_f vec3_t
LightWorldPosition(light_t *light, transform_t *transform)
{
	// The world matrix with the offset as its position is the offset's point: T * R * S * offset. Column major.
	mat4_t world;
	TransformToMatrix(&world, *transform);
	vec3_t o = light->offset;
	vec3_t result;
	result.x = world.d[0] * o.x + world.d[4] * o.y + world.d[8]  * o.z + world.d[12];
	result.y = world.d[1] * o.x + world.d[5] * o.y + world.d[9]  * o.z + world.d[13];
	result.z = world.d[2] * o.x + world.d[6] * o.y + world.d[10] * o.z + world.d[14];
	return result;
}

global_f f32
LightFalloff(f32 distance, f32 radius)
{
	f32 share = distance / radius;
	f32 left = 1.0f - share * share;
	return (left > 0.0f) ? (left * left) : 0.0f;
}

global_f vec3_t
LightOnSprite(light_t *light, vec3_t light_position, vec3_t point)
{
	vec3_t to_light = Vec3Sub(light_position, point);
	f32 distance = F32Sqrt(Vec3Dot(to_light, to_light));
	vec3_t result = LightColorLinear(light->color);
	Vec3MultiplyF32(&result, light->intensity * LightFalloff(distance, light->radius) * LIGHT_SPRITE_SHARE);
	return result;
}

struct light_shadow_face_t
{
	vec3_t forward;
	vec3_t up;
};

static const light_shadow_face_t k_light_shadow_faces[] =
{
	{ {  1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
	{ { -1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
	{ {  0.0f,  1.0f,  0.0f }, { 0.0f, 0.0f, -1.0f } },
	{ {  0.0f, -1.0f,  0.0f }, { 0.0f, 0.0f,  1.0f } },
	{ {  0.0f,  0.0f,  1.0f }, { 0.0f, 1.0f,  0.0f } },
	{ {  0.0f,  0.0f, -1.0f }, { 0.0f, 1.0f,  0.0f } },
};
static_assert((ArrayCount(k_light_shadow_faces)) == LIGHT_SHADOW_FACES, "One entry per face of a cube");

global_f void
LightShadowFace(u32 face, vec3_t *forward, vec3_t *up)
{
	*forward = k_light_shadow_faces[face].forward;
	*up = k_light_shadow_faces[face].up;
}

global_f b32
LightShadowFaceSees(u32 face, vec3_t light_position, f32 light_radius, vec3_t centre, f32 radius)
{
	vec3_t to_centre = Vec3Sub(centre, light_position);
	f32 reach = light_radius + radius;
	if(Vec3Dot(to_centre, to_centre) >= reach * reach)
	{
		return false;
	}

	// A face sees a pyramid with sides at 45 degrees: a point is in it if it is further forward than to the sides. A
	// sphere, if it sticks into it: its centre can be outside by radius * sqrt(2).
	vec3_t forward = k_light_shadow_faces[face].forward;
	vec3_t up = k_light_shadow_faces[face].up;
	vec3_t right = Vec3Cross(up, forward);
	f32 ahead = Vec3Dot(to_centre, forward) + radius * 1.41421356f;
	return (F32Abs(Vec3Dot(to_centre, up)) <= ahead) && (F32Abs(Vec3Dot(to_centre, right)) <= ahead);
}

global_f light_component_t
LightComponent()
{
	light_component_t result;
	result.proxy = 0;
	result.light.color = { 1.0f, 1.0f, 1.0f };
	result.light.intensity = LIGHT_DEFAULT_INTENSITY;
	result.light.radius = LIGHT_DEFAULT_RADIUS;
	result.light.offset = { 0.0f, 1.0f, 0.0f }; // not on the floor: it would not light it (it would be edge on)
	result.light.b_shadows = false;
	return result;
}

global_f void
LightComponentInit(void *component)
{
	*(light_component_t*)component = LightComponent();
}

/** Gives the light to the renderer, which makes its proxy or updates the one it has. */
internal_f void
LightComponentSend(actor_t *actor, light_component_t *component)
{
	LightClamp(&component->light);
	RendererSetLight(component, LightWorldPosition(&component->light, &actor->transform), ActorEntityId(actor));
}

callback_f void
light_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	LightComponentSend(actor, (light_component_t*)component);
}

callback_f void
light_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	LightComponentSend(actor, (light_component_t*)component);
}

callback_f void
light_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	light_component_t *light = (light_component_t*)component;
	RendererSetLightPosition(light, LightWorldPosition(&light->light, &actor->transform));
}

callback_f void
light_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	RendererDestroyLight((light_component_t*)component);
}
