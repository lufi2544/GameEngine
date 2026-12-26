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

internal_f void
PlayerControllerOnChanged(engine_shared_data_t *shared_data, actor_t *actor, player_controller_component_t *component)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

global_f void
PlayerControllerEnsureActor(player_controller_t *player_controller, actor_manager_t *actor_manager, name_t asset)
{
	if(!player_controller || !actor_manager || ActorManagerFindActor(actor_manager, player_controller->actor))
	{
		return;
	}

	// As its asset says; without one, an actor with nothing.
	transform_t transform = TransformIdentity();
	actor_handle_t made = NameIsNone(asset) ? ACTOR_HANDLE_NONE : ActorManagerSpawnActor(actor_manager, NameText(asset), &transform);
	if(ActorHandleIsNone(made))
	{
		made = ActorManagerCreateActor(actor_manager, &transform);
	}
	actor_t *actor = ActorManagerFindActor(actor_manager, made);
	if(!actor)
	{
		LOG(LogInput, Error, "There is no room for the player controller's actor: its blueprint does not run");
		return;
	}
	if(!ACTOR_FIND_COMPONENT(actor, PlayerController) && !ActorManagerActorAddComponent(actor_manager, made, ComponentType_PlayerController, 0))
	{
		LOG(LogInput, Warning, "%s has no room for its PlayerController", NameText(asset));
	}

	// The game's, never saved, and of no level.
	ActorManagerActorAddFlags(actor_manager, made, ActorFlag_Spawned | ActorFlag_Persistent);
	player_controller->actor = made;
}

global_f actor_handle_t
PlayerControllerActor(player_controller_t *player_controller)
{
	return player_controller ? player_controller->actor : ACTOR_HANDLE_NONE;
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
PlayerControllerPossess(player_controller_t *player_controller, actor_manager_t *actor_manager, actor_handle_t actor)
{
	if(!player_controller)
	{
		return false;
	}
	actor_t *found = ActorManagerFindActor(actor_manager, actor);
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

/** The component of this camera, 0 if it is not one. */
internal_f camera_component_t*
PlayerControllerFindCamera(actor_manager_t *actor_manager, actor_handle_t camera, actor_t **out_actor)
{
	*out_actor = ActorManagerFindActor(actor_manager, camera);
	return *out_actor ? ACTOR_FIND_COMPONENT(*out_actor, Camera) : 0;
}

global_f b32
PlayerControllerSetCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, actor_handle_t camera, f32 seconds)
{
	if(!player_controller)
	{
		return false;
	}
	actor_t *actor = 0;
	camera_component_t *component = PlayerControllerFindCamera(actor_manager, camera, &actor);
	if(!component)
	{
		LOG(LogInput, Warning, "PlayerControllerSetCamera: %s: the one in use stays", actor ? "the actor has no Camera" : "there is no such actor");
		return false;
	}
	player_controller->camera = camera;
	component->live = {}; // from its start, in its next update

	// From what is seen now. Nothing was seen yet: at once.
	player_camera_blend_t *blend = &player_controller->camera_blend;
	*blend = {};
	blend->b_active = (seconds > 0.0f) && (player_controller->camera_height > 0.0f);
	blend->from_target = player_controller->camera_target;
	blend->from_view_height = player_controller->camera_height;
	blend->seconds = seconds;
	return true;
}

global_f actor_handle_t
PlayerControllerCamera(player_controller_t *player_controller)
{
	return player_controller ? player_controller->camera : ACTOR_HANDLE_NONE;
}

global_f void
PlayerControllerFade(player_controller_t *player_controller, vec3_t color, f32 amount, f32 seconds)
{
	if(!player_controller)
	{
		return;
	}
	player_fade_t *fade = &player_controller->fade;
	fade->color = color;
	fade->from = fade->amount;
	fade->to = amount;
	fade->time = 0.0f;
	fade->seconds = seconds;
	if(seconds <= 0.0f)
	{
		fade->amount = amount;
	}
}

global_f void
PlayerControllerForgetCamera(player_controller_t *player_controller)
{
	if(player_controller)
	{
		player_controller->camera = ACTOR_HANDLE_NONE;
		player_controller->camera_default = ACTOR_HANDLE_NONE;
		player_controller->camera_blend = {};
		player_controller->camera_height = 0.0f;
		player_controller->fade = {};
	}
}

global_f void
PlayerControllerEnsureCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, camera_t *seen)
{
	if(!player_controller)
	{
		return;
	}
	actor_t *actor = 0;
	if(!PlayerControllerFindCamera(actor_manager, player_controller->camera_default, &actor))
	{
		// The game starts, or another level is there. If the game asked for a camera already, that one is still in use.
		actor_handle_t in_use = player_controller->camera;
		PlayerControllerForgetCamera(player_controller);
		transform_t transform = TransformIdentity();
		transform.position = seen->target;
		camera_component_t camera = {};
		camera.view_height = seen->view_height;
		camera.mode = CameraMode_FollowPlayer;

		// It begins where the level says: it goes after the player from there.
		camera.live.b_begun = true;
		camera.live.target = seen->target;
		camera.live.view_height = seen->view_height;
		actor_handle_t made = ActorManagerCreateActor(actor_manager, &transform);
		if(ActorHandleIsNone(made) || !ActorManagerActorAddComponent(actor_manager, made, ComponentType_Camera, &camera))
		{
			LOG(LogInput, Error, "There is no room for the camera of the level: the view does not move");
			return;
		}
		ActorManagerActorAddFlags(actor_manager, made, ActorFlag_Spawned); // the game's: never saved, and it goes with it
		player_controller->camera_default = made;
		player_controller->camera_view_height = seen->view_height;
		player_controller->camera_target = seen->target;
		player_controller->camera_height = seen->view_height;
		player_controller->camera = PlayerControllerFindCamera(actor_manager, in_use, &actor) ? in_use : made;
	}
	if(!PlayerControllerFindCamera(actor_manager, player_controller->camera, &actor))
	{
		PlayerControllerSetCamera(player_controller, actor_manager, player_controller->camera_default, 0.0f);
	}
}

global_f void
PlayerControllerUpdateCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, engine_config_camera_t *config, input_t *input,
                             b32 b_allow_mouse, f32 dt, camera_t *seen)
{
	if(!player_controller)
	{
		return;
	}
	player_fade_t *fade = &player_controller->fade;
	fade->time += dt;
	fade->amount = fade->from + (fade->to - fade->from) * CameraEase(fade->time, fade->seconds);
	actor_t *actor = 0;
	camera_component_t *camera = PlayerControllerFindCamera(actor_manager, player_controller->camera, &actor);
	if(!camera)
	{
		return; // it went in this frame: the next one has another
	}
	camera_frame_t frame = {};
	frame.actor_manager = actor_manager;
	frame.player = ActorManagerFindActor(actor_manager, player_controller->possessed);
	frame.view_height = player_controller->camera_view_height;
	frame.config = config;
	frame.input = input;
	frame.b_allow_mouse = b_allow_mouse;
	frame.seen = seen;
	frame.dt = dt;
	CameraComponentUpdate(camera, actor, &frame);

	// What is seen: it, or on the way to it.
	vec3_t target = camera->live.target;
	f32 view_height = camera->live.view_height;
	player_camera_blend_t *blend = &player_controller->camera_blend;
	if(blend->b_active)
	{
		blend->time += dt;
		f32 done = CameraEase(blend->time, blend->seconds);
		target.x = blend->from_target.x + (target.x - blend->from_target.x) * done;
		target.y = blend->from_target.y + (target.y - blend->from_target.y) * done;
		target.z = blend->from_target.z + (target.z - blend->from_target.z) * done;
		view_height = blend->from_view_height + (view_height - blend->from_view_height) * done;
		blend->b_active = blend->time < blend->seconds;
	}
	player_controller->camera_target = target;
	player_controller->camera_height = view_height;
	seen->target = target;
	Vec3Add(seen->target, CameraComponentShakeOffset(camera, seen), &seen->target);
	seen->view_height = view_height;
	CameraUpdate(seen);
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
PlayerControllerSetView(player_controller_t *player_controller, camera_t *camera, u32 view_width, u32 view_height, s32 mouse_x,
                        s32 mouse_y)
{
	if(player_controller && camera)
	{
		CameraGroundAxes(camera, &player_controller->view_right, &player_controller->view_up);
		player_controller->b_has_view = true;
		player_controller->view = *camera;
		player_controller->view_width = view_width;
		player_controller->view_height = view_height;
		player_controller->mouse_x = mouse_x;
		player_controller->mouse_y = mouse_y;
	}
}

global_f b32
PlayerControllerCursorGround(player_controller_t *player_controller, vec3_t *out_point)
{
	if(!player_controller || !player_controller->b_has_view)
	{
		return false;
	}
	s32 x = player_controller->mouse_x;
	s32 y = player_controller->mouse_y;
	if((x < 0) || (y < 0) || ((u32)x >= player_controller->view_width) || ((u32)y >= player_controller->view_height))
	{
		return false;
	}
	ray_t ray = CameraScreenRay(&player_controller->view, x, y, player_controller->view_width, player_controller->view_height);
	if(ray.direction.y > -0.0001f)
	{
		return false; // it does not go down to the ground
	}
	f32 t = -ray.origin.y / ray.direction.y;
	if(t < 0.0f)
	{
		return false; // the ground is behind the eye
	}
	out_point->x = ray.origin.x + ray.direction.x * t;
	out_point->y = 0.0f;
	out_point->z = ray.origin.z + ray.direction.z * t;
	return true;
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
