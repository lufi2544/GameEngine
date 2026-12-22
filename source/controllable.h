/* date = December 20th 2026 */

/* "Controllable" (in the levels: component Controllable): the player controller may possess this actor (player_controller.h).
 * Only a mark: possessing is the engine's, and the game moves whoever is possessed (PlayerControllerPossessed). */

MY_STRUCT(Component=Controllable)
struct controllable_component_t
{
	u32 unused; // a mark: nothing to keep (a struct needs a member)
};

/** The component by default, for the component table (component.cpp). */
global_f void
ControllableComponentInit(void *component);

global_f void
controllable_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

global_f void
controllable_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

/** Taken away, or its actor destroyed: if it was the one possessed, it is not any more. */
global_f void
controllable_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
