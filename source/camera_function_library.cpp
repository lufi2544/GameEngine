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

global_f void
CameraEffectApply(engine_shared_data_t *shared_data, camera_effect_t *effect)
{
	actor_t *camera = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), CameraOfPlayer(shared_data));
	if(!effect || !camera)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "there is no %s: nothing is done", (char*)(effect ? "camera in use" : "effect"));
		return;
	}
	if(OnCameraEffect(shared_data, camera, effect) == 0)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "%s did not begin (it has no \"When the effect starts\", or that object is still going on)",
		                       NameIsNone(effect->blueprint.path) ? (char*)"an effect without a blueprint" : NameText(effect->blueprint.path));
	}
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
			BlueprintManagerReport(SUBSYSTEM(call->shared_data, BlueprintManager), LogVerbosity_Warning, "there is nobody to look at");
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
