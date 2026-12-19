/* date = February 22nd 2026 8:15 pm */



struct scene_proxy_t;
struct actor_manager_t;

/* Handles: how something that is kept (between frames, in the editor, in the renderer) names an actor. An actor lives in a
 * fixed slot of the actor manager that another one takes after it is destroyed: a pointer or a slot number kept from before
 * would name the new one without anyone noticing. A handle carries the slot's version too, and the version goes up when the
 * actor is destroyed: an old handle names nobody (ActorManagerFindActor gives 0). Keep a handle, never a pointer.
 *
 *     value = kind << 28 | version << 12 | slot
 *
 * What is in it never changes while the actor exists (kind, slot, version); its state (alive...) is in the manager's
 * slot table. 0 = nobody (ACTOR_HANDLE_NONE). The renderer's entity ids are these values (ActorEntityId). */
#define ACTOR_HANDLE_SLOT_BITS    12 // id_view_ps.hlsl / .metal colour by the slot: the low 12 bits
#define ACTOR_HANDLE_VERSION_BITS 16
#define ACTOR_HANDLE_KIND_SHIFT   (ACTOR_HANDLE_SLOT_BITS + ACTOR_HANDLE_VERSION_BITS)
#define ACTOR_HANDLE_SLOT_MASK    ((1u << ACTOR_HANDLE_SLOT_BITS) - 1u)
#define ACTOR_HANDLE_VERSION_MAX  ((1u << ACTOR_HANDLE_VERSION_BITS) - 1u)
static_assert(MAX_ACTORS <= (1u << ACTOR_HANDLE_SLOT_BITS), "MAX_ACTORS does not fit in the slot bits of a handle");

/* What a handle names. The same values for every kind of handle (lights, assets... one day): they never mix. */
enum enum_handle_kind
{
	HandleKind_None = 0,
	HandleKind_Actor = 1,
	// 2 - 14: free
	HandleKind_EditorPick = 15, // the editor's pick ids (gizmo handles, editor_select.h): drawn in the ID buffer like actors
};

struct actor_handle_t
{
	u32 value;
};

#define ACTOR_HANDLE_NONE (actor_handle_t{})

global_f actor_handle_t
ActorHandleMake(u32 kind, u32 version, u32 slot)
{
	actor_handle_t handle;
	handle.value = (kind << ACTOR_HANDLE_KIND_SHIFT) | (version << ACTOR_HANDLE_SLOT_BITS) | slot;
	return handle;
}

global_f u32
ActorHandleKind(actor_handle_t handle)
{
	return handle.value >> ACTOR_HANDLE_KIND_SHIFT;
}

global_f u32
ActorHandleVersion(actor_handle_t handle)
{
	return (handle.value >> ACTOR_HANDLE_SLOT_BITS) & ACTOR_HANDLE_VERSION_MAX;
}

global_f u32
ActorHandleSlot(actor_handle_t handle)
{
	return handle.value & ACTOR_HANDLE_SLOT_MASK;
}

global_f b32
ActorHandleEqual(actor_handle_t a, actor_handle_t b)
{
	return a.value == b.value;
}

global_f b32
ActorHandleIsNone(actor_handle_t handle)
{
	return handle.value == 0;
}

/* The state of an actor's slot (actor_manager.h). A new state = a flag. */
enum enum_actor_flag
{
	ActorFlag_Alive       = 1 << 0, // created and not destroyed
	ActorFlag_Quarantined = 1 << 1, // destroyed, its slot waits ACTOR_REUSE_DELAY_FRAMES to be taken again
};

// TODO review alingment
struct actor_t
{	
	
	u32 id;                 // its slot in the actor manager (the block of its components)
	actor_handle_t handle;  // how it is named from outside (ActorHandleOf); an old one stays here once it is destroyed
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


/** Its handle; ACTOR_HANDLE_NONE for no actor. */
global_f actor_handle_t
ActorHandleOf(actor_t *actor)
{
	actor_handle_t handle = {};
	if(actor)
	{
		handle = actor->handle;
	}
	return handle;
}

/** The id the renderer knows this actor by (proxies, ID buffer): its handle. Never ENTITY_ID_NONE (0). */
global_f u32
ActorEntityId(actor_t *actor)
{
	return actor->handle.value;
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


