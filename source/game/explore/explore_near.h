/* date = December 23rd 2026 */
#pragma once

/* What the interact action would do where the player is: someone to talk to (DialogTrigger), a door to go through (Door) or a thing
 * to use (Interactable), the nearest one whose radius reaches the player. One actor may be several of them: the action reaches them all. */

struct explore_near_t
{
	actor_handle_t actor;                // none: nothing near
	dialog_trigger_component_t *trigger; // someone to talk to...
	door_component_t *door;              // ... a door...
	interactable_component_t *interactable; // ... something its blueprint hears about: each one 0 if it is not that
};

/** The nearest live actor (but `except`) to interact with from position, on the ground (x and z). arena: only during the call. */
internal_f explore_near_t
ExploreFindNear(engine_shared_data_t *shared_data, arena_t *arena, vec3_t position, actor_handle_t except);

/** The door of the level with that id: its actor, none if there is none. */
internal_f actor_handle_t
ExploreFindDoor(engine_shared_data_t *shared_data, arena_t *arena, u32 id);
