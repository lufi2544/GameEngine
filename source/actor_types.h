/* date = December 19th 2026 */

/* The actor as data: handles, the state of a slot, actor_t and the inline functions that only read it. game.dll includes it
 * (with mayorana.h, math_lib.h and engine_config.h before): what changes an actor is in actor_manager.h, and the game calls it
 * through engine_api_t. */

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
// limits.max_actors of the configuration has to fit in the slot bits: its range says so (config.cpp, k_engine_config_fields).

/* What a handle names. The same values for every kind of handle (lights, assets... one day): they never mix. */
enum enum_handle_kind
{
	HandleKind_None = 0,
	HandleKind_Actor = 1,
	// The worlds of the editor's own (a tab with an actor), one kind for each: so two of them never mix, nor with the level, where they are
	// not drawn (RendererIsEntityInView).
	HandleKind_PreviewFirst = 2,
	HandleKind_PreviewLast = 9,
	// 10 - 14: free
	HandleKind_EditorPick = 15, // the editor's pick ids (gizmo handles, editor_select.h): drawn in the ID buffer like actors
};

/* Reflected so a blueprint can carry one from box to box by a wire. It is good only while the game runs: it is never written in a file. */
MY_STRUCT()
struct actor_handle_t
{
	MY_PROPERTY()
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
	ActorFlag_Spawned     = 1 << 2, // made from an actor asset while the game runs (ActorManagerSpawnActor): the game's, not the
	                                // level's. Never saved (LevelCapture leaves it out): it is made again each time
	ActorFlag_Persistent  = 1 << 3, // another level does not destroy it: the same actor goes on, with its handle and its blueprint where it was
	                                // (the player controller's, player_controller.h)
};

struct component_memory_t
{
	void* component;
	u8 type;
};

// TODO review alingment
struct actor_t
{	
	
	u32 id;                 // its slot in the actor manager (the block of its components)
	actor_handle_t handle;  // how it is named from outside (ActorHandleOf); an old one stays here once it is destroyed
	name_t name;         // optional label for people (editor, level file); none = none. Not an identity: can repeat
	name_t type;         // the actor asset it was made from ("../data/actors/crate.asset", interned), none = none. In the level file it is
	                     // that asset plus what it has different (actor_difference.h); here, whole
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

