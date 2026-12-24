/* date = December 21st 2026 */

/* Who the player can talk to: the actors with a DialogTrigger (game_components.h). Explore asks for the nearest one when the interact
 * action is pressed, and says its dialog. */

/** The DialogTrigger of the nearest live actor (but `except`) whose radius reaches position, on the ground (x and z); 0 if none does.
 * scratch_arena: only during the call. */
internal_f dialog_trigger_component_t*
DialogTriggerNear(engine_shared_data_t *shared_data, arena_t *scratch_arena, vec3_t position, actor_handle_t except);
