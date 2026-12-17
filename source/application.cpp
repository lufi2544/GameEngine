global_f b32
ApplicationInit(engine_shared_data_t *engine_data)
{
	char *scene_path = CommandLineGet("scene");

	CameraIsometricInit(g_engine_camera, { 0.0f, 0.0f, 0.0f });

	// scene_desc_t holds every actor slot: too big for the stack, and only needed until the actors exist.
	SCRATCH_ARENA(&engine_data->memory->transient);
	scene_desc_t *scene = push_struct(temp_arena, scene_desc_t);

	char error[SERIALIZER_ERROR_MAX];
	if(!SceneFileLoad(temp_arena, scene_path, &engine_data->string_table, scene, error))
	{
		// Nothing was created: the game starts with an empty map and the default camera, and says why.
		MAYORANA_LOG("ApplicationInit: could not load %s: %s", scene_path, error);
		return false;
	}

	if(!SceneInstantiate(scene, &g_engine->managers.actor_manager, g_engine_camera))
	{
		MAYORANA_LOG("ApplicationInit: %s has more actors than fit, some are missing", scene_path);
		return false;
	}
	return true;
}

#define CAMERA_PAN_SPEED  0.6f // screen heights per second, so panning feels the same at every zoom
#define CAMERA_ZOOM_SPEED 1.5f // relative zoom change per second (compounded: about x4.5 per second when held)

/** WASD / arrows move the camera over the map, Q / E zoom out / in. */
internal_f void
ApplicationUpdateCamera(camera_t *camera, f32 dt)
{
	f32 right = 0.0f;
	f32 forward = 0.0f;
	
	if(IsKeyPressed(InputKey_D) || IsKeyPressed(InputKey_Right))
	{
		right += 1.0f;
	}
	if(IsKeyPressed(InputKey_A) || IsKeyPressed(InputKey_Left))
	{
		right -= 1.0f;
	}
	if(IsKeyPressed(InputKey_W) || IsKeyPressed(InputKey_Up))
	{
		forward += 1.0f;
	}
	if(IsKeyPressed(InputKey_S) || IsKeyPressed(InputKey_Down))
	{
		forward -= 1.0f;
	}
	
	f32 pan = CAMERA_PAN_SPEED * camera->view_height * dt;
	CameraPan(camera, right * pan, forward * pan);
	
	if(IsKeyPressed(InputKey_Q))
	{
		CameraZoom(camera, 1.0f + CAMERA_ZOOM_SPEED * dt);
	}
	if(IsKeyPressed(InputKey_E))
	{
		CameraZoom(camera, 1.0f / (1.0f + CAMERA_ZOOM_SPEED * dt));
	}
}

global_f void
ApplicationUpdate(engine_shared_data_t *engine_data, f32 dt)
{
	ApplicationUpdateCamera(g_engine_camera, dt);
}

global_f void
ApplicationShutDown(engine_shared_data_t *engine_data)
{
	
}