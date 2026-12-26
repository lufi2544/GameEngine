/* date = December 26th 2026 */

/* camera_component.h. */

#define CAMERA_SHAKE_SIZE    0.02f // of the view height, with strength 1
#define CAMERA_LOST_SECONDS  0.5f  // back to its place when whoever it looked at is not there any more
#define CAMERA_ZOOM_LEAST    1.0f  // world units: less than this is nothing to see

internal_f void
CameraOnChanged(engine_shared_data_t *shared_data, actor_t *actor, camera_component_t *camera)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

global_f f32
CameraEase(f32 time, f32 seconds)
{
	f32 t = (seconds > 0.0f) ? F32Clamp(time / seconds, 0.0f, 1.0f) : 1.0f;
	return t * t * (3.0f - 2.0f * t);
}

/** Its own zoom: the component's, or the level's. */
internal_f f32
CameraComponentViewHeight(camera_component_t *camera, camera_frame_t *frame)
{
	return (camera->view_height > 0.0f) ? camera->view_height : frame->view_height;
}

/** Where it should be looking. False if it has no place of its own: it follows, and there is nobody to follow. */
internal_f b32
CameraComponentPlace(camera_component_t *camera, actor_t *actor, camera_frame_t *frame, vec3_t *place)
{
	// Always at its own height: who it follows may jump.
	*place = actor->transform.position;
	actor_t *followed = ActorManagerFindActor(frame->actor_manager, camera->live.look_at);
	if(!followed && (camera->mode == CameraMode_FollowPlayer))
	{
		followed = frame->player;
	}
	if(followed)
	{
		place->x = followed->transform.position.x;
		place->z = followed->transform.position.z;
	}
	Vec3Add(*place, camera->offset, place);
	return followed || (camera->mode != CameraMode_FollowPlayer);
}

/** On its way from where it is to where it should be. */
internal_f void
CameraComponentMove(camera_component_t *camera, f32 seconds)
{
	camera->live.b_moving = true;
	camera->live.move_from = camera->live.target;
	camera->live.move_time = 0.0f;
	camera->live.move_seconds = seconds;
}

global_f void
CameraComponentBegin(camera_component_t *camera, actor_t *actor, camera_frame_t *frame)
{
	camera->live = {};
	camera->live.b_begun = true;
	camera->live.view_height = CameraComponentViewHeight(camera, frame);
	CameraComponentPlace(camera, actor, frame, &camera->live.target);
}

global_f void
CameraComponentUpdate(camera_component_t *camera, actor_t *actor, camera_frame_t *frame)
{
	camera_live_t *live = &camera->live;
	if(!live->b_begun)
	{
		CameraComponentBegin(camera, actor, frame);
	}
	if(!ActorHandleIsNone(live->look_at) && !ActorManagerActorIsAlive(frame->actor_manager, live->look_at))
	{
		live->look_at = ACTOR_HANDLE_NONE;
		CameraComponentMove(camera, CAMERA_LOST_SECONDS);
	}

	// The functions that move a camera (camera.h), over this one.
	camera_t view = *frame->seen;
	view.target = live->target;
	view.view_height = live->view_height;
	engine_config_camera_t config = *frame->config;
	config.follow_speed = (camera->follow_speed > 0.0f) ? camera->follow_speed : config.follow_speed;
	config.follow_deadzone = (camera->follow_deadzone > 0.0f) ? camera->follow_deadzone : config.follow_deadzone;

	// Where it looks.
	vec3_t place;
	b32 b_place = CameraComponentPlace(camera, actor, frame, &place);
	b32 b_looks = !ActorHandleIsNone(live->look_at);
	b32 b_free = !b_place; // the keys move it
	if(b_free && live->b_moving && live->b_home)
	{
		place = live->home; // back to where it was
		b_place = true;
		b_free = false;
	}
	live->b_home = live->b_home && (b_looks || live->b_moving);
	if(live->b_moving)
	{
		live->move_time += frame->dt;
		f32 done = CameraEase(live->move_time, live->move_seconds);
		live->b_moving = b_place && (live->move_time < live->move_seconds);
		if(b_place)
		{
			view.target.x = live->move_from.x + (place.x - live->move_from.x) * done;
			view.target.y = live->move_from.y + (place.y - live->move_from.y) * done;
			view.target.z = live->move_from.z + (place.z - live->move_from.z) * done;
		}
	}
	else if(b_place && (b_looks || (camera->mode == CameraMode_Fixed)))
	{
		view.target = place;
	}
	else if(b_place)
	{
		CameraFollow(&view, &config, place, frame->dt);
	}

	// How much is seen.
	b32 b_keys_zoom = frame->input && !live->b_zooming && !live->b_zoom_held && !b_looks;
	if(live->b_zooming)
	{
		live->zoom_time += frame->dt;
		f32 to = (live->zoom_to > 0.0f) ? live->zoom_to : CameraComponentViewHeight(camera, frame);
		view.view_height = live->zoom_from + (to - live->zoom_from) * CameraEase(live->zoom_time, live->zoom_seconds);
		live->b_zooming = live->zoom_time < live->zoom_seconds;
	}
	if(b_free && b_keys_zoom)
	{
		CameraControlUpdateWithMouse(&view, &config, frame->input, frame->dt, frame->b_allow_mouse);
	}
	else if(b_keys_zoom)
	{
		CameraControlZoomUpdate(&view, &config, frame->input, frame->dt, frame->b_allow_mouse);
	}
	live->target = view.target;
	live->view_height = view.view_height;

	if(live->shake_strength > 0.0f)
	{
		live->shake_time += frame->dt;
		if(live->shake_time >= live->shake_seconds)
		{
			live->shake_strength = 0.0f;
		}
	}
}

global_f vec3_t
CameraComponentShakeOffset(camera_component_t *camera, camera_t *seen)
{
	camera_live_t *live = &camera->live;
	if((live->shake_strength <= 0.0f) || (live->shake_seconds <= 0.0f))
	{
		return { 0.0f, 0.0f, 0.0f };
	}

	// Two waves that do not go together, across and up the screen, smaller and smaller.
	f32 size = live->shake_strength * CAMERA_SHAKE_SIZE * live->view_height * F32Clamp(1.0f - live->shake_time / live->shake_seconds, 0.0f, 1.0f);
	f32 across = F32Sin(live->shake_time * 61.0f + 1.0f) * size;
	f32 up = F32Sin(live->shake_time * 83.0f) * size;
	vec3_t right;
	vec3_t forward;
	CameraGroundAxes(seen, &right, &forward);
	return { right.x * across, up, right.z * across };
}

global_f void
CameraComponentShake(camera_component_t *camera, f32 strength, f32 seconds)
{
	camera->live.shake_strength = strength;
	camera->live.shake_time = 0.0f;
	camera->live.shake_seconds = seconds;
}

global_f void
CameraComponentZoomTo(camera_component_t *camera, f32 view_height, f32 seconds)
{
	camera_live_t *live = &camera->live;
	live->b_zooming = true;
	live->b_zoom_held = (view_height > 0.0f);
	live->zoom_from = live->view_height;
	live->zoom_to = (view_height > 0.0f) ? F32Clamp(view_height, CAMERA_ZOOM_LEAST, 1000.0f) : 0.0f;
	live->zoom_time = 0.0f;
	live->zoom_seconds = seconds;
}

global_f void
CameraComponentLookAt(camera_component_t *camera, actor_handle_t actor, f32 seconds)
{
	// From one to another one, home is the first place.
	if(!camera->live.b_home)
	{
		camera->live.b_home = true;
		camera->live.home = camera->live.target;
	}
	camera->live.look_at = actor;
	CameraComponentMove(camera, seconds);
}

global_f void
CameraComponentReset(camera_component_t *camera, f32 seconds)
{
	camera->live.look_at = ACTOR_HANDLE_NONE;
	camera->live.shake_strength = 0.0f;
	CameraComponentMove(camera, seconds);
	CameraComponentZoomTo(camera, 0.0f, seconds);
}
