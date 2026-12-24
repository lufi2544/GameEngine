/* date = December 19th 2026 */

/* subsystem.h. */

struct subsystem_desc_t
{
	u32 type;               // enum_subsystem
	char *name;             // for the log
	u32 size;               // of its struct
	u32 sandbox;            // enum_memory_sandbox: its own
	subsystem_init_t *init; // 0: not started here, the engine gives it (SubsystemCollectionInit)
	b32 b_tools;            // a tool (editor_tool.h) starts it too
};

// The inits have their own type first: the cast to subsystem_init_t is here, once.
static const subsystem_desc_t k_subsystems[] =
{
	{ Subsystem_StringTable,       "string table",       sizeof(subsystem_StringTable_t),       enum_memory_sandbox_string_table,
	  (subsystem_init_t*)StringTableInit,       true  },
	{ Subsystem_ActorManager,      "actor manager",      sizeof(subsystem_ActorManager_t),      enum_memory_sandbox_actor_manager,
	  (subsystem_init_t*)ActorManagerInit,      false },
	{ Subsystem_AssetRegistry,     "asset registry",     sizeof(subsystem_AssetRegistry_t),     enum_memory_sandbox_asset_registry,
	  (subsystem_init_t*)AssetRegistryInit,     true  },
	{ Subsystem_AssetManager,      "asset manager",      sizeof(subsystem_AssetManager_t),      enum_memory_sandbox_asset_manager,
	  (subsystem_init_t*)AssetManagerInit,      true  },
	{ Subsystem_AddonShapes,       "addon shapes",       sizeof(subsystem_AddonShapes_t),       enum_memory_sandbox_addon_shapes,
	  (subsystem_init_t*)AddonShapesInit,       false },
	{ Subsystem_AnimationsManager, "animations manager", sizeof(subsystem_AnimationsManager_t), enum_memory_sandbox_animations_manager,
	  (subsystem_init_t*)AnimationsManagerInit, false },
	{ Subsystem_GameModule,        "game module",        sizeof(subsystem_GameModule_t),        enum_memory_sandbox_game_module,
	  (subsystem_init_t*)GameModuleInit,        true  }, // a tool reads what the game declares too (GameModuleReadTypes)
	// A tool draws an empty world too: its frame takes the light from here.
	{ Subsystem_Level,             "level",              sizeof(subsystem_Level_t),             enum_memory_sandbox_level,
	  (subsystem_init_t*)LevelInit,             true  },
	{ Subsystem_EventManager,      "event manager",      sizeof(subsystem_EventManager_t),      enum_memory_sandbox_event_manager,
	  (subsystem_init_t*)EventManagerInit,      false },
	{ Subsystem_InputManager,      "input manager",      sizeof(subsystem_InputManager_t),      enum_memory_sandbox_input_manager,
	  (subsystem_init_t*)InputManagerInit,      false },
	{ Subsystem_ActionManager,     "action manager",     sizeof(subsystem_ActionManager_t),     enum_memory_sandbox_action_manager,
	  (subsystem_init_t*)ActionManagerInit,     false },
	{ Subsystem_PlayerController,  "player controller",  sizeof(subsystem_PlayerController_t),  enum_memory_sandbox_player_controller,
	  (subsystem_init_t*)PlayerControllerInit,  false },
	{ Subsystem_GameModeManager,   "game mode manager",  sizeof(subsystem_GameModeManager_t),   enum_memory_sandbox_game_mode_manager,
	  (subsystem_init_t*)GameModeManagerInit,   false },
	{ Subsystem_WidgetManager,     "widget manager",     sizeof(subsystem_WidgetManager_t),     enum_memory_sandbox_widget_manager,
	  (subsystem_init_t*)WidgetManagerInit,     false },
	// Read before the memory of the others (it says how big it is), with memory of its own: ConfigBoot.
	{ Subsystem_Config,            "config",             sizeof(subsystem_Config_t),            enum_memory_sandbox_num,
	  0,                                        true  },
	{ Subsystem_BlueprintManager,  "blueprint manager",  sizeof(subsystem_BlueprintManager_t),  enum_memory_sandbox_blueprint_manager,
	  (subsystem_init_t*)BlueprintManagerInit,  false },
};
static_assert((ArrayCount(k_subsystems)) == Subsystem_Num, "Every subsystem needs its row in k_subsystems, in enum order");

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
		if((b_tool && !desc->b_tools) || !desc->init)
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
