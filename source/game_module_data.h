/* date = December 20th 2026 */

/* What game.dll declares (GameModuleData, game_api.h): its types (class_desc_t: components and data assets), their reflection and its
 * game modes and its blueprint functions. The GameModule (game_module.h), the only one that talks to the DLL, asks for it, checks it and keeps a copy in its own
 * memory (the one the engine gives it): nothing points into the DLL afterwards, it can be unloaded or reloaded. Then it adds it to the
 * engine's table of each thing (GameModuleAddGameData): its reflected types to the reflection (reflection_table.h), its components to the
 * component types (component.h), its data assets to the classes of asset (assets.h), its game modes to the GameModeManager, its
 * functions to the blueprints' (blueprint.h). From there
 * the engine uses them as its own, without knowing whose they are.
 *
 * Its reflected types take the engine's numbers after the engine's own (MetaType_num + n); the ones the engine has too (the primitives,
 * name_t, vec3_t...) are the engine's, found by name, and must have the same size. Its types take their numbers from GAME_TYPE_FIRST
 * (engine_limits.h): the game's code uses them when it is built. They are only data: no default values (a new one is all zero), and
 * nothing of the game runs when one is attached, changed or destroyed.
 *
 * Two copies: a reload reads the new DLL's declarations aside (pending). If they are the same (its fingerprint), they are used at once;
 * if not, whoever runs the game uses them (GameModuleDataApplyPending) once the level has been written with the old ones, and read
 * again with the new ones (level_file.h): the components in memory are bytes laid out as the old structs said. */

#define GAME_MODULE_DATA_REFLECTION_MAX 256        // the game's reflected types, with the ones it shares with the engine
#define GAME_MODULE_DATA_TEXT_SIZE      Kilobyte(96) // names and member lists of one copy

struct game_module_data_table_t;
struct game_module_data_t; // game_api.h: what the DLL gives

/** The two copies of what the DLL declared: the GameModule's (game_module_t::module_data), or a test's. */
struct game_module_data_registry_t
{
	game_module_data_table_t *tables[2];
	u32 current;   // the one in use; the other one is read into
	b32 b_pending; // the other one has types that are not in use yet
};

/** What the two copies take of memory (GameModuleDataInit). */
global_f u64
GameModuleDataMemoryFor();

/** Its two copies from memory, for good. False (logged) without room: no game can be loaded then. */
global_f b32
GameModuleDataInit(game_module_data_registry_t *module_data, arena_t *memory);

/** What a DLL declared, checked and copied aside (pending). False (logged, `path` says which DLL) if it is not valid: a type out of its
 * numbers, too big for a component, with a name that is taken, a type the engine has with another size... */
global_f b32
GameModuleDataRead(game_module_data_registry_t *module_data, game_module_data_t *theirs, char *path);

/** There are declarations read and not in use yet. */
global_f b32
GameModuleDataHasPending(game_module_data_registry_t *module_data);

/** The pending ones are the same as the ones in use (their fingerprint): nothing to convert. */
global_f b32
GameModuleDataPendingIsSame(game_module_data_registry_t *module_data);

/** The copy in use, to the engine's table of each thing (reflection, component types, classes of asset, game modes), in place of what was
 * added before. */
global_f void
GameModuleAddGameData(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data);

/** The pending ones are the ones in use from now on: added to the engine's tables (GameModuleAddGameData). */
global_f void
GameModuleDataApplyPending(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data);

/** No game data: both copies empty, and nothing of them in the engine's tables (the engine without a DLL, the tests). */
global_f void
GameModuleDataClear(game_module_data_registry_t *module_data, engine_shared_data_t *shared_data);

/** What the declarations in use are: two DLLs with the same ones have the same one. Its game modes do not count: nothing in memory is laid
 * out as they say. */
global_f u64
GameModuleDataFingerprint(game_module_data_registry_t *module_data);
