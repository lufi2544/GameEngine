/* date = December 20th 2026 */

/* "Controllable" (in the levels: component Controllable): the player controller may possess this actor (player_controller.h),
 * and tells it, and only it: its two events. Whoever drives the actor (the game's player_t) listens to them, binds to the actions
 * when it is possessed and unbinds when it is not any more: only the one possessed hears the input.
 *
 *     on_possessed   (payload: the player_controller_t*) -> bind to the actions
 *     on_unpossessed (payload: the player_controller_t*) -> unbind them
 *
 * The events are made in its on_attached and destroyed in its on_destroy (with their listeners). The game gets them with
 * ActorManagerActorPossessionEvents. */

MY_STRUCT()
struct controllable_component_t
{
	MY_PROPERTY()
	bool b_possess_at_start; // PROVISIONAL (until the player start, ROADMAP): at start, the first one with it is possessed

	u32 on_possessed;        // its events (event_manager.h); 0 = none (a tool has no event manager)
	u32 on_unpossessed;
};

/** The events of the actor's Controllable, for whoever drives it (the game). False (both 0) if the handle names nobody or it has
 * no Controllable. */
global_f b32
ActorManagerActorPossessionEvents(actor_manager_t *actors, actor_handle_t handle, u32 *out_on_possessed, u32 *out_on_unpossessed);

/** The component by default, for the component table (component.cpp). */
global_f void
ControllableComponentInit(void *component);

global_f void
controllable_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

global_f void
controllable_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

/** Taken away, or its actor destroyed: if it was the one possessed, it is not any more (on_unpossessed), and its events go. */
global_f void
controllable_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
