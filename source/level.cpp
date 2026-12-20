/* date = December 19th 2026 */

/* level.h. */

global_f b32
LevelInit(level_t *level, arena_t *memory, engine_shared_data_t *shared_data)
{
	*level = {};
	level->lighting = LightingDefault();
	config_Engine_t *config = CONFIG(shared_data, Engine);
	level->change.level = config ? LevelDescCreate(memory, config->limits.max_actors) : 0;
	return level->change.level != 0; // it says why
}
