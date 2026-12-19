/* date = December 18th 2026 */

/* Addons: what is painted on the level (water, blood...). Only how a surface looks: they are not entities, nothing
 * collides with them. An addon is three things put together:
 *   - the shape: where there is something (addon_shape.h), an asset that several addons can share;
 *   - the effect: what it is, a row of k_addon_effects and its function in data/addons.hlsli;
 *   - this component, that puts them on an actor: it is seen on the faces of the actor's meshes that look up, and goes
 *     with it.
 *
 * A new effect = its enum (addon_effects.h) + its row + its number and its function in data/addons.hlsli. */

struct actor_t;
struct actor_manager_t;
struct addon_proxy_t;

#define ADDON_PROXIES_MAX 128 // in the level
#define ADDONS_PER_ACTOR  4   // shown on one actor: each pixel looks at all of them. Also in data/addons.hlsli

struct addon_effect_desc_t
{
	u32 effect;     // enum_addon_effect
	char *name;     // as people read it, and what its files are called after
	b32 b_reflects; // it shows the scene upside down (RenderReflection): that image has to be drawn
	u32 color;      // of the brush in the editor (UI_COLOR)
};

global_f addon_effect_desc_t*
AddonEffectDesc(u32 effect);

/* Only the MY_PROPERTY members are saved in level files. */
MY_STRUCT()
struct addon_component_t
{
	addon_proxy_t *proxy; // the renderer's copy, set by the render thread; 0 until then (or if it ran out of them)
	u32 shape_handle;     // of `shape` (AddonShapesGet), 0 = nothing is drawn

	MY_PROPERTY()
	string_t *shape;      // "../data/addons/floor_water.asset"

	MY_PROPERTY()
	enum_addon_effect effect;

	MY_PROPERTY()
	f32 strength;         // 0..1: how much of what is painted shows
};

/** The world seen from the actor: its position and its rotation, but not its scale. The x and z of a point there are its
 * dot products with these rows (and their fourth number added). */
global_f void
AddonActorRows(transform_t *transform, f32 *row_x, f32 *row_z);

/** Where a point of the world is in the actor's axes, which are the ones of its shapes. */
global_f addon_point_t
AddonActorPoint(transform_t *transform, vec3_t point);

/* What is painted of an actor: the top of its meshes. Its box, in the actor's axes (x and z) and the world's (y). */
struct addon_surface_t
{
	f32 x0;
	f32 x1;
	f32 z0;
	f32 z1;
	f32 y;
};

/** False if it has no mesh that is drawn. */
global_f b32
AddonActorSurface(actor_t *actor, addon_surface_t *out_surface);

/** If this point (in the actor's axes) is on it, or not further than margin. */
global_f b32
AddonSurfaceContains(addon_surface_t *surface, addon_point_t point, f32 margin);

#define ADDON_AT_HEIGHT 0.5f // how far above or below the surface a point can be and still be on it

/** How much of this effect there is at a point of the world, 0..1: the most of the actors whose surface it is on. What was
 * painted, with its strength; not the noise that the shader breaks its edges with. */
global_f f32
AddonAt(addon_shapes_t *shapes, actor_manager_t *actors, vec3_t position, u32 effect);

/** Lets go of the shapes that no live actor uses. */
global_f void
AddonShapesUnloadUnused(addon_shapes_t *shapes, actor_manager_t *actors);

global_f addon_component_t
AddonComponent();

/** AddonComponent() for untyped memory: the component table (component.cpp) creates components without knowing their type. */
global_f void
AddonComponentInit(void *component);

callback_f void
addon_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
addon_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
addon_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
addon_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
