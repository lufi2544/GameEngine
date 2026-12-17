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

global_f void
ApplicationUpdate(engine_shared_data_t *engine_data, f32 dt)
{
	CameraControlUpdate(g_engine_camera, dt);
}

global_f void
ApplicationShutDown(engine_shared_data_t *engine_data)
{
	
}