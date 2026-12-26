/* date = May 14th 2026 7:02 pm */

/* The actors of the world: at most max_actors alive (limits.max_actors of the configuration, config.h). Each actor id owns a fixed block of component slots and of
 * component memory (MAX_COMPONENTS_PER_ACTOR of them), so destroying an actor and creating another one in its id
 * reuses that block: nothing grows.
 *
 * Destroyed ids are not given out again at once: the render thread processes the commands of a frame while the
 * engine already writes the next one, so a "destroy" sent in frame N may still be reading the old components when
 * frame N+1 runs. An id waits ACTOR_REUSE_DELAY_FRAMES (ActorManagerBeginFrame counts them) before it is free again:
 * by then the render thread is done with it (the engine is never more than one frame ahead).
 *
 * Each id (slot) has its row in the slot table: its version and its state (enum_actor_flag). The version goes up when its
 * actor is destroyed, so the handles of that actor (actor.h) stop naming anyone at once, also while it waits. What is kept is
 * a handle; the functions that take an actor from outside take a handle and find it (0 if it is gone). */

#define ACTOR_REUSE_DELAY_FRAMES 2

struct actor_slot_t
{
	actor_t *actor;
	u32 version; // of the handles that name its actor now: 1 at first, + 1 when it is destroyed (after the max, 1 again)
	u32 flags;   // enum_actor_flag
};

struct actor_manager_t
{
	actor_t *actors;                 // max_actors, indexed by id
	actor_slot_t *slots;             // max_actors, indexed by id: version and state

	u32 *free_actors;                // stack of ids that can be created (the top one is taken)
	u32 current_free_actors;
	u32 max_actors;
	u32 handle_kind;                 // enum_handle_kind of its actors' handles: Actor in the engine's, one of the Preview ones in a world of the editor's

	u32 *live_ids;                   // alive ids in creation order (what levels are saved in)
	u32 live_count;

	u32 *quarantine_ids;             // destroyed, waiting to be free again
	u32 *quarantine_frames;          // frames still to wait, per entry
	u32 quarantine_count;

	engine_shared_data_t *shared_data; // what its components' callbacks get (the subsystems), from its init
	component_memory_t *components;  // MAX_COMPONENTS_PER_ACTOR slots per id
	u8 *components_memory;           // MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE bytes per id
};


struct engine_shared_data_t;

/** The memory its arrays take for that many actors (its sandbox needs at least this: config.h, ConfigSandboxes). */
global_f u64
ActorManagerMemoryFor(u32 max_actors);

/** A subsystem (subsystem.h): the actors and their components go in memory, as many as limits.max_actors of the configuration says
 * (CONFIG). shared_data: what the components' callbacks get. False (logged) without a configuration or without room. */
global_f b32
ActorManagerInit(actor_manager_t *actor_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** Another one, not the engine's: a world apart for max_actors (ActorManagerMemoryFor), whose handles are of handle_kind. */
global_f b32
ActorManagerInitWorld(actor_manager_t *actor_manager, arena_t *memory, engine_shared_data_t *shared_data, u32 max_actors, u32 handle_kind);

/** A new actor at transform, without components, with all its component slots (MAX_COMPONENTS_PER_ACTOR). Its handle;
 * ACTOR_HANDLE_NONE if every id is alive or waiting to be reused. */
MY_GAME_API()
global_f actor_handle_t
ActorManagerCreateActor(actor_manager_t *actor_manager, transform_t *transform);

/** The actor the handle names, 0 if it names nobody: not an actor's handle, or its actor was destroyed (even if another one
 * has its slot now). Valid until the actor is destroyed: keep the handle, not the pointer. */
MY_GAME_API()
global_f actor_t*
ActorManagerFindActor(actor_manager_t *actor_manager, actor_handle_t handle);

/** Its state (enum_actor_flag); 0 if the handle names nobody: never the state of another actor. */
global_f u32
ActorManagerActorFlags(actor_manager_t *actor_manager, actor_handle_t handle);

global_f b32
ActorManagerActorIsAlive(actor_manager_t *actor_manager, actor_handle_t handle);

/** Destroys every live actor spawned while the game ran (ActorFlag_Spawned): they go with the game (GameModuleStop). How many.
 * Engine thread, with the mailbox. */
global_f u32
ActorManagerDestroySpawned(actor_manager_t *actor_manager);

/** These flags (enum_actor_flag) added to the live actor's. False if the handle names nobody. */
global_f b32
ActorManagerActorAddFlags(actor_manager_t *actor_manager, actor_handle_t handle, u32 flags);

/** Engine thread, while it owns the mailbox: each component lets go of what it made (on_destroy: proxies, GPU
 * meshes), the actor stops being alive, its handles stop naming it and its id waits ACTOR_REUSE_DELAY_FRAMES to be
 * reused. A handle that names nobody: logged, nothing. */
MY_GAME_API()
global_f void
ActorManagerDestroyActor(actor_manager_t *actor_manager, actor_handle_t handle);

/** A new actor with source's transform and a copy of each of its components (only what is saved, ComponentCopySaved),
 * attached with their on_attached: it gets meshes and sprites of its own. Engine thread, while it owns the mailbox.
 * ACTOR_HANDLE_NONE if there is no free actor or source names nobody. */
global_f actor_handle_t
ActorManagerDuplicateActor(actor_manager_t *actor_manager, actor_handle_t source);

/** Engine thread, at the start of every frame: ids that waited long enough are free again. */
global_f void
ActorManagerBeginFrame(actor_manager_t *actor_manager);

/** Number of actors alive. */
MY_GAME_API()
global_f u32
ActorManagerLiveCount(actor_manager_t *actor_manager);

/** Moves a live actor to position index of the creation order (the others keep their order): the editor's undo puts
 * a deleted actor back where it was. */
global_f void
ActorManagerMoveLive(actor_manager_t *actor_manager, actor_t *actor, u32 index);

/** The position of a live actor in the creation order, or the live count if it is not alive. */
global_f u32
ActorManagerLiveIndex(actor_manager_t *actor_manager, actor_t *actor);

/** The live actors, in creation order (the oldest first), as handles: an array of exactly count in the arena (the scratch one,
 * usually). Destroying some while going through it is safe (a handle of one destroyed names nobody). 0 (count 0) if there are
 * none, or no room in the arena (logged). A manager of 0 (the game while it stops) has no actors: every function here says 0,
 * false or nothing. */
MY_GAME_API()
global_f actor_handle_t*
ActorManagerAliveActors(arena_t *arena, actor_manager_t *actor_manager, u32 *out_count);

/** The first live actor with this name, in creation order: names can repeat. ACTOR_HANDLE_NONE if nobody is called that. */
MY_GAME_API()
global_f actor_handle_t
ActorManagerFindActorByName(actor_manager_t *actor_manager, name_t name);

/** Moves the actor and everything drawn for it: each component reacts through its on_transform (component.cpp), e.g.
 * the mesh and sprite proxies of the render thread follow. Engine thread, while it owns the mailbox. False (logged) if the
 * handle names nobody. The engine and the game move actors with this one. */
MY_GAME_API()
global_f b32
ActorManagerActorSetTransform(actor_manager_t *actor_manager, actor_handle_t handle, transform_t *transform);

/** A component of this type (enum_component_type) to the actor: data is the whole struct of that type, or 0 for its defaults.
 * Its size and on_attached come from the component table: what the game calls (it knows neither). False (logged) as
 * ActorManagerActorAttachComponent, or if the type does not exist. */
MY_GAME_API()
global_f b32
ActorManagerActorAddComponent(actor_manager_t *actor_manager, actor_handle_t handle, u32 type, void *data);

/** Copies the component into a free slot, adds it at the end and calls callback (its on_attached). False (logged) if the
 * handle names nobody, it is too big or the actor has no free slot (MAX_COMPONENTS_PER_ACTOR, or slots still waiting after a
 * remove). */
global_f b32
ActorManagerActorAttachComponent(actor_manager_t *actor_manager, actor_handle_t handle, void *to_add_component, u32 size, u8 type,
                                 component_attached_callback_t callback);

/** Engine thread, while it owns the mailbox: the component at idx lets go of what it made (on_destroy) and leaves the
 * actor; the ones after it move up one (their data does not move). Its slot waits ACTOR_REUSE_DELAY_FRAMES. False if the
 * handle names nobody (logged) or there is no such component. */
global_f b32
ActorManagerActorRemoveComponent(actor_manager_t *actor_manager, actor_handle_t handle, u32 idx);
