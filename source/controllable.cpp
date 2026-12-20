/* date = December 20th 2026 */

/* controllable.h. */

global_f void
ControllableComponentInit(void *component)
{
	controllable_component_t *controllable = (controllable_component_t*)component;
	*controllable = {};
}

global_f void
controllable_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing: it is possessed when the engine says (the player start) or the game asks.
}

global_f void
controllable_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

global_f void
controllable_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	PlayerControllerActorGone(SUBSYSTEM(shared_data, PlayerController), ActorHandleOf(actor));
}
