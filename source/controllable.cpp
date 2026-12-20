/* date = December 20th 2026 */

/* controllable.h. */

global_f b32
ActorManagerActorPossessionEvents(actor_manager_t *actors, actor_handle_t handle, u32 *out_on_possessed, u32 *out_on_unpossessed)
{
	actor_t *actor = ActorManagerFindActor(actors, handle);
	controllable_component_t *controllable = actor ? ACTOR_FIND_COMPONENT(actor, Controllable) : 0;
	*out_on_possessed = controllable ? controllable->on_possessed : 0;
	*out_on_unpossessed = controllable ? controllable->on_unpossessed : 0;
	return controllable != 0;
}

global_f void
ControllableComponentInit(void *component)
{
	controllable_component_t *controllable = (controllable_component_t*)component;
	*controllable = {};
}

global_f void
controllable_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Its events: whoever drives the actor binds to them. It is possessed when the game starts or asks.
	controllable_component_t *controllable = (controllable_component_t*)component;
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	controllable->on_possessed = EventManagerCreateEvent(event_manager, (char*)"possessed");
	controllable->on_unpossessed = EventManagerCreateEvent(event_manager, (char*)"unpossessed");
}

global_f void
controllable_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Nothing to show: it is read when the game starts. Not 0, so the editor lets it be edited.
}

global_f void
controllable_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	controllable_component_t *controllable = (controllable_component_t*)component;
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	PlayerControllerActorGone(SUBSYSTEM(shared_data, PlayerController), event_manager, ActorHandleOf(actor), controllable);
	EventManagerDestroyEvent(event_manager, controllable->on_possessed);
	EventManagerDestroyEvent(event_manager, controllable->on_unpossessed);
	controllable->on_possessed = 0;
	controllable->on_unpossessed = 0;
}
