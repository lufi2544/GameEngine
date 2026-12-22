/* date = December 18th 2026 */

/* Lights. light_t is a point light as data (it knows nothing of actors); light_component_t puts one on an actor. What
 * a surface shows is its texture times the light that reaches it: the ambient of the level (lighting_t, the same
 * everywhere) plus every light within reach. A light goes through walls unless it has b_shadows.
 *
 * Colours are the ones you see in a colour picker (sRGB, 0..1). The renderer works in linear: LightColorLinear. */

struct actor_t;
struct light_proxy_t;

#define MAX_LIGHTS 64 // in the level at once: each pixel looks at all of them (see LightBuffer in data/triangle_ps.hlsl)

// Lights with b_shadows that cast them at once: each one is the scene drawn up to 6 more times. Also in data/sprite_vs.hlsl.
#define MAX_SHADOW_LIGHTS 8
#define LIGHT_SHADOW_FACES 6
#define LIGHT_SHADOW_NEAR_SHARE 0.01f // of the radius: what is nearer than this to the light casts no shadow (data/shadows.hlsli)

#define LIGHT_DEFAULT_INTENSITY 3.0f
#define LIGHT_DEFAULT_RADIUS    5.0f
#define LIGHT_RADIUS_MIN        0.01f
#define LIGHT_RADIUS_MAX        1000.0f
#define LIGHT_INTENSITY_MAX     1000.0f

// What a character gets of a light. A wall gets from nothing to all of it, depending on where it faces; a sprite faces
// nowhere (it is a drawing), so it gets this much from every side.
#define LIGHT_SPRITE_SHARE 0.6f

MY_STRUCT()
struct light_color_t
{
	MY_PROPERTY()
	f32 r, g, b;
};

MY_STRUCT()
struct light_t
{
	MY_PROPERTY()
	light_color_t color;

	MY_PROPERTY()
	f32 intensity; // how strong, at the light itself

	MY_PROPERTY()
	f32 radius;    // world units: nothing further away is lit. It fades to 0 on the way

	MY_PROPERTY()
	vec3_t offset; // from the actor, in its own axes (it turns and scales with it): the bulb of a lamp post

	MY_PROPERTY()
	bool b_shadows; // the meshes cast shadows from it (MAX_SHADOW_LIGHTS); the sprites do not, but they are in them
};

/** The light of the level that does not come from any light. */
MY_STRUCT()
struct lighting_t
{
	MY_PROPERTY()
	light_color_t ambient; // white (1 1 1): everything as it is painted, as if there were no lights
};

/** Full ambient: what a level without a lighting block has. */
global_f lighting_t
LightingDefault();

global_f b32
LightingIsDefault(lighting_t *lighting);

/** What cannot be (negative, colours out of 0..1, a radius of 0), to the nearest that can. */
global_f void
LightingClamp(lighting_t *lighting);

global_f void
LightClamp(light_t *light);

/** Colour as it is seen -> what the GPU adds up (linear). x y z = r g b. */
global_f vec3_t
LightColorLinear(light_color_t color);

/** Where the light of an actor with this transform is, in the world. */
global_f vec3_t
LightWorldPosition(light_t *light, transform_t *transform);

/** How much of a light arrives at this distance, 1..0: smooth, and exactly 0 at the radius. The same formula as
 * data/triangle_ps.hlsl. */
global_f f32
LightFalloff(f32 distance, f32 radius);

/** What a sprite standing at this point gets of a light that is at light_position: one value for the whole drawing (it
 * stays flat), in linear. */
global_f vec3_t
LightOnSprite(light_t *light, vec3_t light_position, vec3_t point);

/** A light's shadows are the scene seen from it in the 6 directions of a cube. Where face 0..5 looks and what is up in it,
 * in the order and with the orientation D3D11 gives to the images of a cube. */
global_f void
LightShadowFace(u32 face, vec3_t *forward, vec3_t *up);

/** If a sphere (what is around a mesh) can be seen in that face: otherwise it is not drawn there. */
global_f b32
LightShadowFaceSees(u32 face, vec3_t light_position, f32 light_radius, vec3_t centre, f32 radius);

/* Only the MY_PROPERTY members are saved in level files. */
MY_STRUCT(Component=Light)
struct light_component_t
{
	light_proxy_t *proxy; // the renderer's copy, set by the render thread; 0 until then (or if it ran out of them)

	MY_PROPERTY()
	light_t light;
};

global_f light_component_t
LightComponent();

/** LightComponent() for untyped memory: the component table (component.cpp) creates components without knowing their type. */
global_f void
LightComponentInit(void *component);

callback_f void
light_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
light_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
light_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
light_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
