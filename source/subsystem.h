/* date = December 19th 2026 */

/* Subsystems: the engine's modules with state (string table, actors, assets...). Each one lives in its own sandbox
 * (memory_manager.h): its struct at the start, the rest for it. Their collection is in engine_shared_data_t, and they are
 * reached through it:
 *
 *     asset_manager_t *manager = SUBSYSTEM(shared_data, AssetManager);
 *
 * No function looks for one in a global: it gets the subsystem it uses as a parameter, or shared_data if it uses several (the
 * components' callbacks). The game gets shared_data too. Asking for one with the wrong type does not compile (each one has
 * its typedef).
 *
 * A new subsystem = its enum + its typedef here + its row in k_subsystems (subsystem.cpp) + its sandbox + its init.
 * Only types here: game.dll may include it one day (it would not get the table, which points to engine code).
 *
 * Not subsystems: the renderer (the render thread's, it asks for its sandbox), the mesh importer's geometry, the UI and the
 * trace (they use their sandbox), the editor (g_editor: it does not exist in engine.exe) and g_log / g_trace (they work
 * from the first line of main, before there is any memory). */

struct engine_shared_data_t;
struct string_table_t;
struct actor_manager_t;
struct asset_registry_t;
struct asset_manager_t;
struct addon_shapes_t;
struct animations_manager_t;
struct game_module_t;
struct level_t;
struct event_manager_t;
struct input_manager_t;
struct action_manager_t;
struct player_controller_t;
struct game_mode_manager_t;
struct widget_manager_t;
struct game_asset_manager_t;
struct config_t;

/* In the order they start: one may use those above it in its init. */
enum enum_subsystem
{
	Subsystem_StringTable,
	Subsystem_ActorManager,
	Subsystem_AssetRegistry,
	Subsystem_AssetManager,
	Subsystem_AddonShapes,
	Subsystem_AnimationsManager,
	Subsystem_GameModule,
	Subsystem_Level,
	// The game's input (input.md). At the end: the numbers of those above are the ones game.dll reads.
	Subsystem_EventManager,
	Subsystem_InputManager,
	Subsystem_ActionManager,
	Subsystem_PlayerController,
	Subsystem_GameModeManager, // game_mode.h
	Subsystem_WidgetManager,   // widget_manager.h
	Subsystem_GameAssetManager, // game_asset_manager.h
	Subsystem_Config,          // config.h: read before the rest, the engine gives it

	Subsystem_Num
};

typedef string_table_t       subsystem_StringTable_t;
typedef actor_manager_t      subsystem_ActorManager_t;
typedef asset_registry_t     subsystem_AssetRegistry_t;
typedef asset_manager_t      subsystem_AssetManager_t;
typedef addon_shapes_t       subsystem_AddonShapes_t;
typedef animations_manager_t subsystem_AnimationsManager_t;
typedef game_module_t        subsystem_GameModule_t;
typedef level_t              subsystem_Level_t;
typedef event_manager_t      subsystem_EventManager_t;
typedef input_manager_t      subsystem_InputManager_t;
typedef action_manager_t     subsystem_ActionManager_t;
typedef player_controller_t  subsystem_PlayerController_t;
typedef game_mode_manager_t  subsystem_GameModeManager_t;
typedef widget_manager_t     subsystem_WidgetManager_t;
typedef game_asset_manager_t subsystem_GameAssetManager_t;
typedef config_t             subsystem_Config_t;

/** Each subsystem's struct, indexed by enum_subsystem; 0 = not started (a tool starts only some of them). */
struct subsystem_collection_t
{
	void *subsystems[Subsystem_Num];
};

/** Every subsystem's init has this shape, with its own type first: XInit(x_t *x, arena_t *memory, engine_shared_data_t
 * *shared_data). Its struct (zero, at the start of its sandbox), the rest of its sandbox, and shared_data, to ask for the
 * subsystems it uses (SUBSYSTEM). False (logged): it cannot work. The table calls them through this type (the cast is in
 * k_subsystems). */
typedef b32 subsystem_init_t(void *subsystem, arena_t *memory, engine_shared_data_t *shared_data);

/** The subsystem with its type; 0 if shared_data is 0 or it was not started. SubsystemGet: engine_shared_data.h. */
#define SUBSYSTEM(shared_data, name) ((subsystem_##name##_t*)SubsystemGet((shared_data), Subsystem_##name))

/** Starts the subsystems in table order (a tool, only those it uses), each struct at the start of its sandbox. config: the one
 * read first (ConfigBoot), given before the rest start (they may read it). False (logged) if one does not fit or its init fails:
 * it stays 0 and the others go on. */
global_f b32
SubsystemCollectionInit(engine_shared_data_t *shared_data, b32 b_tool, config_t *config);
