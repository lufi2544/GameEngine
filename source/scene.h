/* date = February 24th 2026 6:04 pm */

////////////////////
//// This struct is owned by the render thread and severs us to take a look at the current scene
//// that is being renderered.

// TODO: Remove a specific scene proxy from the scene.

/* The renderer's copy of a sprite_component_t (sprite.h): where and how big to draw it. */
struct sprite_proxy_t
{
	vec3_t feet;      // the actor's position: the bottom centre of the billboard
	f32 height;       // world units
	u32 texture;      // renderer_t::textures (the asset manager's handle), shared
	animation_cell_t cell; // the piece of the texture that is drawn, width 0 = all of it
	b32 b_mirrored;   // its left drawn on its right
	u32 entity_id;    // who this sprite belongs to (ActorEntityId), ENTITY_ID_NONE if nobody
	b32 b_in_use;     // false: a free slot (its sprite was destroyed), skipped and taken by the next sprite
};

/* The renderer's copy of the light of a light_component_t (light.h), and where it is in the world. */
struct light_proxy_t
{
	light_t light;
	vec3_t position;
	u32 entity_id;    // who this light belongs to (ActorEntityId)
	b32 b_in_use;     // false: a free slot, as in sprite_proxy_t
};

/* The renderer's copy of an addon_component_t (addon.h). */
struct addon_proxy_t
{
	f32 row_x[4];     // AddonActorRows
	f32 row_z[4];
	u32 shape;        // the handle of its mask (RendererSetAddonMask)
	u32 effect;       // enum_addon_effect
	f32 strength;
	u32 entity_id;    // it is seen on the meshes of this actor (ActorEntityId)
	b32 b_in_use;     // false: a free slot, as in sprite_proxy_t
};

struct scene_t
{
	// Proxies live in fixed slots: current_* is how many slots were ever used (the loops stop there), a destroyed one
	// stays as a free slot (b_in_use false) until a new one takes it. What they
	// draw (mesh, texture) is shared: the proxy only has its handles.
	scene_proxy_t* scene_proxies;
	u32 current_scene_proxies;
	u32 max_scene_proxies;	

	sprite_proxy_t *sprite_proxies; // drawn in this order, after the meshes
	u32 current_sprite_proxies;
	u32 max_sprite_proxies;

	light_proxy_t *light_proxies; // MAX_LIGHTS at most: each pixel adds up all of them
	u32 current_light_proxies;
	u32 max_light_proxies;

	addon_proxy_t *addon_proxies;
	u32 current_addon_proxies;
	u32 max_addon_proxies;
};
