/* date = December 24th 2026 */

/* The components' callbacks while the game runs (engine_context.h), subsystem ComponentManager: the game registers its table when it starts
 * and the engine calls it. It knows who has begun, so each Begin has one End, whoever destroys the actor (the actor manager asks it).
 *
 * The engine's own components are apart (component.cpp): what they do is showing themselves, in the editor too. */

#define COMPONENT_TYPES_MAX 256 // a component's number is a u8

struct component_manager_begun_t
{
	actor_handle_t actor; // who was in this slot when it began: another handle = another actor, that has not
	u32 components;       // a bit per component slot of the actor
};
static_assert(MAX_COMPONENTS_PER_ACTOR <= 32, "A bit per component slot");

struct component_manager_t
{
	engine_shared_data_t *shared_data;

	// Only while the game runs (ComponentManagerClear).
	game_memory_t *memory;
	u32 registered_count;
	component_play_callbacks_t callbacks[COMPONENT_TYPES_MAX]; // by component type, copied

	component_manager_begun_t begun[1 << ACTOR_HANDLE_SLOT_BITS]; // by the actor's slot
};

/** A subsystem (subsystem.h): everything is in its struct. */
global_f b32
ComponentManagerInit(component_manager_t *component_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** What the engine calls of the game's components, until ComponentManagerClear, and the memory they get. How many rows were taken: one of a
 * component that does not exist is left out (logged). */
MY_GAME_API()
global_f u32
ComponentManagerRegister(component_manager_t *component_manager, component_play_callbacks_t *callbacks, u32 count, game_memory_t *memory);

/** Begin of every component that has not had it: when the level is there, and before each update. An actor born in one of them has its own
 * the next time. Engine thread, while it owns the mailbox. */
global_f void
ComponentManagerBeginNew(component_manager_t *component_manager);

/** A frame of the game: Begin of the new ones, then Update of all. */
global_f void
ComponentManagerUpdate(component_manager_t *component_manager, f32 dt);

/** End of the components of an actor that is going, those that began. An End may destroy the actor itself: look for it again. */
global_f void
ComponentManagerEndActor(component_manager_t *component_manager, actor_t *actor);

/** The same with one of them, that is being removed. */
global_f void
ComponentManagerEndComponent(component_manager_t *component_manager, actor_t *actor, component_memory_t *component);

/** The game stops: End of all, and its table (code of the DLL) is forgotten. */
global_f void
ComponentManagerClear(component_manager_t *component_manager);
