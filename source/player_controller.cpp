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

global_f void
PlayerControllerUnpossess(player_controller_t *player_controller)
{
	if(player_controller)
	{
		player_controller->possessed = ACTOR_HANDLE_NONE;
	}
}

global_f b32
PlayerControllerPossess(player_controller_t *player_controller, actor_manager_t *actors, actor_handle_t actor)
{
	if(!player_controller)
	{
		return false;
	}
	actor_t *found = ActorManagerFindActor(actors, actor);
	if(!found || !ACTOR_FIND_COMPONENT(found, Controllable))
	{
		LOG(LogInput, Error, "PlayerControllerPossess: actor %08x %s", actor.value, found ? "has no Controllable" : "does not exist");
		return false;
	}
	player_controller->possessed = actor;
	return true;
}

global_f actor_handle_t
PlayerControllerPossessed(player_controller_t *player_controller)
{
	return player_controller ? player_controller->possessed : ACTOR_HANDLE_NONE;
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
PlayerControllerActorGone(player_controller_t *player_controller, actor_handle_t actor)
{
	if(player_controller && (player_controller->possessed.value == actor.value))
	{
		player_controller->possessed = ACTOR_HANDLE_NONE;
	}
}
