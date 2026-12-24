/* date = December 17th 2026 */

/* A 2D sprite drawn in the 3D world: a billboard (a vertical quad that always faces the camera) standing on the
 * actor's position, for characters. Attaching one to an actor, from a level file or from code, is all it takes for it
 * to be drawn there. The actor's rotation and scale are not used: a billboard always faces the camera. */

struct sprite_proxy_t;

#define SPRITE_DEFAULT_HEIGHT 1.8f // world units: a person next to 0.9 crates and a 3 unit wall

/* Only the MY_PROPERTY members are saved in level files. */
MY_STRUCT(Component=Sprite)
struct sprite_component_t
{
	sprite_proxy_t *proxy; // the renderer's copy, set by the render thread; 0 until then (or if it ran out of them)
	u32 texture_handle;    // its own texture, taken (from texture_name); let go of when it changes or the sprite goes
	b32 b_mirrored;        // drawn with its left on its right (SpriteActorSetMirrored). Of the game being played: not saved

	MY_PROPERTY()
	name_t texture_name; // with an Animation in the actor, only seen while it has nothing to show

	MY_PROPERTY()
	f32 height; // world units, feet to head; the width follows the proportions of the drawing
};

global_f sprite_component_t
SpriteComponent()
{
	sprite_component_t result = {}; // every member, also the runtime ones (texture_handle)
	result.proxy = 0;
	result.texture_name = NAME_NONE;
	result.height = SPRITE_DEFAULT_HEIGHT;
	return result;
}

/** SpriteComponent() for untyped memory: the component table (component.cpp) creates components without knowing their type. */
global_f void
SpriteComponentInit(void *component)
{
	*(sprite_component_t*)component = SpriteComponent();
}

/** Engine thread, while it owns the mailbox: what the actor's sprites show has changed (its animation goes on, or it has no
 * animation any more). */
global_f void
SpritesRefresh(engine_shared_data_t *shared_data, actor_t *actor);

/** Engine thread, while it owns the mailbox: the actor's sprites are drawn mirrored, left to right, or as they are in their
 * file; also what its animation shows from now on. Called every frame with the same value it does nothing. False if the
 * handle names no actor, or it has no sprite. */
global_f b32
SpriteActorSetMirrored(actor_manager_t *actor_manager, actor_handle_t handle, b32 b_mirrored);

callback_f void
sprite_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
sprite_component_t_OnTransform(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
sprite_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
sprite_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
