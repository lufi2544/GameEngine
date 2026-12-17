/** The game starts: the scene (actors and camera) is already loaded by the engine. */
global_f void
ApplicationInit(engine_shared_data_t *engine_data)
{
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