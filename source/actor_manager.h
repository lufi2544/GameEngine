/* date = May 14th 2026 7:02 pm */

/* The actors of the world: at most MAX_ACTORS alive. Each actor id owns a fixed block of component slots and of
 * component memory (MAX_COMPONENTS_PER_ACTOR of them), so destroying an actor and creating another one in its id
 * reuses that block: nothing grows.
 *
 * Destroyed ids are not given out again at once: the render thread processes the commands of a frame while the
 * engine already writes the next one, so a "destroy" sent in frame N may still be reading the old components when
 * frame N+1 runs. An id waits ACTOR_REUSE_DELAY_FRAMES (ActorManagerBeginFrame counts them) before it is free again:
 * by then the render thread is done with it (the engine is never more than one frame ahead). */

#define ACTOR_REUSE_DELAY_FRAMES 2

struct actor_manager_t
{
	actor_t *actors;                 // MAX_ACTORS, indexed by id

	u32 *free_actors;                // stack of ids that can be created (the top one is taken)
	u32 current_free_actors;
	u32 max_actors;

	u32 *live_ids;                   // alive ids in creation order (what levels are saved in)
	u32 live_count;

	u32 *quarantine_ids;             // destroyed, waiting to be free again
	u32 *quarantine_frames;          // frames still to wait, per entry
	u32 quarantine_count;

	component_memory_t *components;  // MAX_COMPONENTS_PER_ACTOR slots per id
	u8 *components_memory;           // MAX_COMPONENTS_PER_ACTOR * MAX_COMPONENT_SIZE bytes per id
};


struct engine_t;

/** A subsystem (subsystem.h): the actors and their components go in memory. engine: not used. */
global_f b32
ActorManagerInit(actor_manager_t *manager, arena_t *memory, engine_t *engine);

/** A new actor at transform, without components, with all its component slots (MAX_COMPONENTS_PER_ACTOR). 0 if
 * every id is alive or waiting to be reused. */
global_f actor_t*
ActorManagerCreateActor(actor_manager_t *manager, transform_t *transform);

/** Engine thread, while it owns the mailbox: each component lets go of what it made (on_destroy: proxies, GPU
 * meshes), the actor stops being alive and its id waits ACTOR_REUSE_DELAY_FRAMES to be reused. The actor_t stays
 * readable (not alive) until then; nobody must keep using the pointer. */
global_f void
ActorManagerDestroyActor(actor_manager_t *manager, actor_t *actor);

/** A new actor with source's transform and a copy of each of its components (only what is saved, ComponentCopySaved),
 * attached with their on_attached: it gets meshes and sprites of its own. Engine thread, while it owns the mailbox.
 * 0 if there is no free actor. */
global_f actor_t*
ActorManagerDuplicateActor(actor_manager_t *manager, actor_t *source);

/** Engine thread, at the start of every frame: ids that waited long enough are free again. */
global_f void
ActorManagerBeginFrame(actor_manager_t *manager);

/** Number of actors alive. */
global_f u32
ActorManagerLiveCount(actor_manager_t *manager);

/** Moves a live actor to position index of the creation order (the others keep their order): the editor's undo puts
 * a deleted actor back where it was. */
global_f void
ActorManagerMoveLive(actor_manager_t *manager, actor_t *actor, u32 index);

/** The position of a live actor in the creation order, or the live count if it is not alive. */
global_f u32
ActorManagerLiveIndex(actor_manager_t *manager, actor_t *actor);

/** The idx-th alive actor in creation order (0 = the oldest), idx < ActorManagerLiveCount. */
global_f actor_t*
ActorManagerLiveActor(actor_manager_t *manager, u32 idx);
