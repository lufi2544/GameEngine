/* date = February 22nd 2026 8:15 pm */



struct scene_proxy_t;
struct actor_manager_t;

// TODO review alingment
struct actor_t
{	
	
	u32 id;
	b32 b_alive;            // created and not destroyed (actor_manager.h)
	string_t *name;         // optional label for people (editor, level file); 0 = none. Not an identity: can repeat
	string_t *type;         // the actor asset it was made from ("../data/actors/crate.asset", interned), 0 = none. Where it
	                        // comes from, nothing else: changing that asset does not change this actor
	transform_t transform;	
	
	component_memory_t *components; // in order (what the level file saves), components_num of them
	u32 components_num;

	/* The components' data: MAX_COMPONENTS_PER_ACTOR fixed slots of MAX_COMPONENT_SIZE bytes (the id's block, see
	 * actor_manager.h). A component's data never moves while it exists: the render thread keeps pointers to it (the
	 * commands carry the component). A removed component's slot waits ACTOR_REUSE_DELAY_FRAMES before it is used
	 * again, for the same reason as destroyed actors. */
	u8 *component_slots;
	u8 component_slot_state[MAX_COMPONENTS_PER_ACTOR]; // ACTOR_COMPONENT_SLOT_FREE, _USED, or frames left to wait
};

#define ACTOR_COMPONENT_SLOT_FREE 0
#define ACTOR_COMPONENT_SLOT_USED 0xFF

transform_t GetActorTransform(actor_t *actor)
{
	return actor->transform;
}


/** The id the renderer knows this actor by (proxies, ID buffer). Never ENTITY_ID_NONE (0): actor ids start at 0. */
global_f u32
ActorEntityId(actor_t *actor)
{
	return actor->id + 1;
}

/** Moves the actor and everything drawn for it: each component reacts through its on_transform
 * (k_component_types), e.g. the mesh and sprite proxies of the render thread follow. Engine thread, while it owns
 * the mailbox. */
global_f void
ActorSetTransform(actor_t *actor, transform_t *transform);

/** Copies the component into a free slot, adds it at the end and calls callback (its on_attached). False (logged) if
 * it is too big or the actor has no free slot (MAX_COMPONENTS_PER_ACTOR, or slots still waiting after a remove). */
global_f b32
ActorAttachComponent(actor_t *actor, void* to_add_component, u32 size, u8 type, component_attached_callback_t callback);

/** Engine thread, while it owns the mailbox: the component at idx lets go of what it made (on_destroy) and leaves the
 * actor; the ones after it move up one (their data does not move). Its slot waits ACTOR_REUSE_DELAY_FRAMES. */
global_f void
ActorRemoveComponent(actor_t *actor, u32 idx);

/** The first component of this type (enum_game_components) the actor has, in order; 0 if it has none. */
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


