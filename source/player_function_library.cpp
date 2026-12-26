/* date = December 26th 2026 */

/* player_function_library.h. */

global_f void
LevelLoad(engine_shared_data_t *shared_data)
{
	if(!PlayerControllerLoadAskedLevel(shared_data))
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning,
		                       "no level was asked for: this box goes after \"When a level is asked for\"");
	}
}
