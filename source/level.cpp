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

global_f b32
LevelRequestChange(engine_shared_data_t *shared_data, char *name)
{
	asset_t *asset = name ? AssetRegistryFindByName(SUBSYSTEM(shared_data, AssetRegistry), AssetType_Level, name) : 0;
	if(!asset)
	{
		LOG(LogLevel, Error, "There is no level called \"%s\" to go to: the level does not change", name ? name : "");
		return false;
	}
	SUBSYSTEM(shared_data, Level)->change.requested = asset->path;
	return true;
}

global_f void
LevelForgetRequest(engine_shared_data_t *shared_data)
{
	level_t *level = SUBSYSTEM(shared_data, Level);
	if(level)
	{
		level->change.requested = NAME_NONE;
	}
}
