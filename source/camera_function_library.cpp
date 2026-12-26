/* date = December 26th 2026 */

/* camera_function_library.h. */

global_f b32
CameraSet(blueprint_call_t *call, actor_handle_t camera, f32 seconds)
{
	player_controller_t *player_controller = SUBSYSTEM(call->shared_data, PlayerController);
	if(call->b_first && !PlayerControllerSetCamera(player_controller, SUBSYSTEM(call->shared_data, ActorManager), camera, seconds))
	{
		return true; // it said why: the one in use stays, and what comes after is done
	}
	return !ActorHandleEqual(PlayerControllerCamera(player_controller), camera) || (call->seconds >= seconds);
}

global_f actor_handle_t
CameraOfPlayer(engine_shared_data_t *shared_data)
{
	return PlayerControllerCamera(SUBSYSTEM(shared_data, PlayerController));
}

/** The one in use, 0 if there is none (nobody plays). */
internal_f camera_component_t*
CameraInUse(engine_shared_data_t *shared_data)
{
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), CameraOfPlayer(shared_data));
	return actor ? ACTOR_FIND_COMPONENT(actor, Camera) : 0;
}

global_f b32
CameraEffectApply(blueprint_call_t *call, soft_asset_t effect, actor_handle_t whom, f32 strength, f32 seconds, bool b_wait)
{
	blueprint_manager_t *blueprint_manager = SUBSYSTEM(call->shared_data, BlueprintManager);
	if(call->b_first)
	{
		if(!CameraInUse(call->shared_data))
		{
			LOG(LogBlueprint, Warning, "CameraEffectApply: there is no camera in use: %s does nothing", NameText(effect.path));
			return true;
		}
		function_OnCameraEffect_t parameters = {};
		parameters.whom = whom;
		parameters.strength = (strength != 0.0f) ? strength : 1.0f;
		parameters.seconds = (seconds != 0.0f) ? seconds : 1.0f;
		u32 started = BlueprintManagerSendEvent(blueprint_manager, CameraOfPlayer(call->shared_data), effect, (char*)"OnCameraEffect", &parameters);
		if(started == 0)
		{
			LOG(LogBlueprint, Warning, "CameraEffectApply: %s did not begin (it has no OnCameraEffect, or it is still going on)", NameText(effect.path));
		}
		return !b_wait || (started == 0);
	}

	// Until nothing of it is left.
	for(u32 idx = 0;
		idx < blueprint_manager->run_count;
		++idx)
	{
		if(NameEquals(blueprint_manager->runs[idx].blueprint, effect.path))
		{
			return false;
		}
	}
	return true;
}

global_f b32
CameraReset(blueprint_call_t *call, f32 seconds)
{
	camera_component_t *camera = CameraInUse(call->shared_data);
	if(call->b_first && camera)
	{
		CameraComponentReset(camera, seconds);
	}
	return !camera || (call->seconds >= seconds);
}

global_f void
CameraShake(camera_component_t *camera, f32 strength, f32 seconds)
{
	CameraComponentShake(camera, strength, seconds);
}

global_f b32
CameraZoomTo(blueprint_call_t *call, camera_component_t *camera, f32 view_height, f32 seconds)
{
	if(call->b_first)
	{
		CameraComponentZoomTo(camera, view_height, seconds);
	}
	return call->seconds >= seconds;
}

global_f b32
CameraLookAt(blueprint_call_t *call, camera_component_t *camera, actor_handle_t look_at, f32 seconds)
{
	if(call->b_first)
	{
		if(!ActorManagerActorIsAlive(SUBSYSTEM(call->shared_data, ActorManager), look_at))
		{
			LOG(LogBlueprint, Warning, "CameraLookAt: there is nobody to look at");
			return true;
		}
		CameraComponentLookAt(camera, look_at, seconds);
	}
	return call->seconds >= seconds;
}

global_f b32
CameraFadeOut(blueprint_call_t *call, light_color_t color, f32 seconds)
{
	if(call->b_first)
	{
		PlayerControllerFade(SUBSYSTEM(call->shared_data, PlayerController), { color.r, color.g, color.b }, 1.0f, seconds);
	}
	return call->seconds >= seconds;
}

global_f b32
CameraFadeIn(blueprint_call_t *call, f32 seconds)
{
	player_controller_t *player_controller = SUBSYSTEM(call->shared_data, PlayerController);
	if(call->b_first)
	{
		PlayerControllerFade(player_controller, player_controller->fade.color, 0.0f, seconds);
	}
	return call->seconds >= seconds;
}
