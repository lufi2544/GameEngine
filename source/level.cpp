/* date = December 19th 2026 */

/* level.h. */

global_f b32
LevelInit(level_t *level, arena_t *memory, engine_shared_data_t *shared_data)
{
	*level = {};
	level->lighting = LightingDefault();
	if(memory->used + sizeof(level_desc_t) > memory->size)
	{
		LOG(LogLevel, Error, "No memory for a level: %u bytes needed", (u32)sizeof(level_desc_t));
		return false;
	}
	level->change.level = push_struct(memory, level_desc_t);
	return true;
}
