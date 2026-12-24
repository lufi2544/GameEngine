/* date = February 22nd 2026 8:15 pm */



struct scene_proxy_t;
struct actor_manager_t;

/** The first component of this type (enum_component_type) the actor has, in order; 0 if it has none. */
MY_GAME_API()
global_f void*
ActorFindComponent(actor_t *actor, u8 type);

/** All the components of this type, in order, for the types an actor can have several of (Addon, Sprite, Light): an array of
 * exactly *out_count pointers pushed on arena (a temporary one: the engine's scratch, or the game's transient). 0 and 0 if it
 * has none, or (logged) if the arena has no room. The pointers stay good while the components exist: removing one while going
 * through them is safe (the data never moves). */
global_f void**
ActorFindComponents(arena_t *arena, actor_t *actor, u8 type, u32 *out_count);

/** Engine thread, once per frame (ActorManagerBeginFrame): removed components' slots count down to free. */
global_f void
ActorComponentSlotsBeginFrame(actor_t *actor);


