/* date = December 20th 2026 */

/* player_controller.h. */

global_f b32
PlayerControllerInit(player_controller_t *player_controller, arena_t *memory, engine_shared_data_t *shared_data)
{
	// The default view, until the first frame writes the camera's: x right, z up.
	player_controller->view_right = { 1.0f, 0.0f, 0.0f };
	player_controller->view_up = { 0.0f, 0.0f, 1.0f };
	return true;
}

/** The possessed actor's Controllable, 0 if nobody or it is gone. */
internal_f controllable_component_t*
PlayerControllerControllable(actor_manager_t *actors, actor_handle_t actor)
{
	actor_t *found = ActorManagerFindActor(actors, actor);
	return found ? ACTOR_FIND_COMPONENT(found, Controllable) : 0;
}

global_f void
PlayerControllerUnpossess(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors)
{
	if(!player_controller || ActorHandleIsNone(player_controller->possessed))
	{
		return;
	}
	// Nobody first: whoever listens may ask, and must hear the truth.
	controllable_component_t *controllable = PlayerControllerControllable(actors, player_controller->possessed);
	player_controller->possessed = ACTOR_HANDLE_NONE;
	if(controllable)
	{
		EventManagerBroadcast(event_manager, controllable->on_unpossessed, player_controller);
	}
}

global_f b32
PlayerControllerPossess(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors, actor_handle_t actor)
{
	if(!player_controller)
	{
		return false;
	}
	controllable_component_t *controllable = PlayerControllerControllable(actors, actor);
	if(!controllable)
	{
		LOG(LogInput, Error, "PlayerControllerPossess: actor %08x %s", actor.value,
		    ActorManagerFindActor(actors, actor) ? "has no Controllable" : "does not exist");
		return false;
	}
	if(player_controller->possessed.value == actor.value)
	{
		return true;
	}
	PlayerControllerUnpossess(player_controller, event_manager, actors);
	player_controller->possessed = actor;
	EventManagerBroadcast(event_manager, controllable->on_possessed, player_controller);
	return true;
}

global_f actor_handle_t
PlayerControllerPossessed(player_controller_t *player_controller)
{
	return player_controller ? player_controller->possessed : ACTOR_HANDLE_NONE;
}

global_f b32
PlayerControllerPossessAtStart(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors)
{
	u32 count = ActorManagerLiveCount(actors);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerLiveActor(actors, idx);
		controllable_component_t *controllable = ACTOR_FIND_COMPONENT(actor, Controllable);
		if(controllable && controllable->b_possess_at_start)
		{
			return PlayerControllerPossess(player_controller, event_manager, actors, ActorHandleOf(actor));
		}
	}
	return false;
}

global_f void
PlayerControllerSetActionSet(player_controller_t *player_controller, action_manager_t *action_manager, event_manager_t *event_manager,
                             input_manager_t *input_manager, action_set_t *set)
{
	if(!player_controller)
	{
		return;
	}
	player_controller->action_set = set;
	ActionManagerActivateSet(action_manager, event_manager, input_manager, set);
}

global_f void
PlayerControllerSetView(player_controller_t *player_controller, camera_t *camera)
{
	if(player_controller && camera)
	{
		CameraGroundAxes(camera, &player_controller->view_right, &player_controller->view_up);
	}
}

global_f void
PlayerControllerScreenAxes(player_controller_t *player_controller, vec3_t *out_right, vec3_t *out_up)
{
	*out_right = player_controller ? player_controller->view_right : vec3_t{ 1.0f, 0.0f, 0.0f };
	*out_up = player_controller ? player_controller->view_up : vec3_t{ 0.0f, 0.0f, 1.0f };
}

global_f void
PlayerControllerActorGone(player_controller_t *player_controller, event_manager_t *event_manager, actor_handle_t actor,
                          controllable_component_t *controllable)
{
	if(!player_controller || (player_controller->possessed.value != actor.value))
	{
		return;
	}
	player_controller->possessed = ACTOR_HANDLE_NONE;
	EventManagerBroadcast(event_manager, controllable->on_unpossessed, player_controller);
}
