/* date = December 19th 2026 */

/* subsystem.h. */

struct subsystem_desc_t
{
	u32 type;               // enum_subsystem
	char *name;             // for the log
	u32 size;               // of its struct
	u32 sandbox;            // enum_memory_sandbox: its own
	subsystem_init_t *init; // 0: not started here, the engine gives it (SubsystemCollectionInit)
};

#include "generated/subsystem_table_generated.cpp" // k_subsystems, from enum_subsystem
static_assert((ArrayCount(k_subsystems)) == Subsystem_Num, "Every subsystem has its row in k_subsystems, in enum order");

/* The ones a tool (editor_tool.h) starts too. */
static const u32 k_tool_subsystems[] =
{
	Subsystem_StringTable,
	Subsystem_AssetRegistry,
	Subsystem_AssetManager,
	Subsystem_GameModule, // it reads what the game declares too (GameModuleReadTypes)
	Subsystem_Level,      // it draws an empty world: its frame takes the light from here
	Subsystem_Config,
};

internal_f b32
SubsystemIsForTools(u32 type)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_tool_subsystems);
		++idx)
	{
		if(k_tool_subsystems[idx] == type)
		{
			return true;
		}
	}
	return false;
}

global_f b32
SubsystemCollectionInit(engine_shared_data_t *shared_data, b32 b_tool, config_t *config)
{
	b32 b_ok = true;
	shared_data->subsystems = {};
	shared_data->subsystems.subsystems[Subsystem_Config] = config;
	for(u32 idx = 0;
		idx < ArrayCount(k_subsystems);
		++idx)
	{
		subsystem_desc_t *desc = (subsystem_desc_t*)&k_subsystems[idx]; // k_ tables are the only const
		if((b_tool && !SubsystemIsForTools(desc->type)) || !desc->init)
		{
			continue;
		}
		arena_t *memory = EngineRequestMemory(desc->sandbox);
		if(!memory || (memory->used + desc->size > memory->size))
		{
			LOG(LogMemory, Error, "The %s does not fit in its sandbox (%u bytes)", desc->name, desc->size);
			b_ok = false;
			continue;
		}
		void *subsystem = push_size_zeroed(memory, desc->size);
		if(!desc->init(subsystem, memory, shared_data))
		{
			LOG(LogEngine, Error, "The %s could not start", desc->name);
			b_ok = false;
			continue;
		}
		shared_data->subsystems.subsystems[desc->type] = subsystem;
	}
	return b_ok;
}
