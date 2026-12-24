/* date = December 20th 2026 */

/* controllable.h. */

internal_f void
ControllableOnChanged(engine_shared_data_t *shared_data, actor_t *actor, controllable_component_t *controllable)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

internal_f void
ControllableOnDestroy(engine_shared_data_t *shared_data, actor_t *actor, controllable_component_t *controllable)
{
	PlayerControllerActorGone(SUBSYSTEM(shared_data, PlayerController), ActorHandleOf(actor));
}
