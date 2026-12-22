/* date = December 20th 2026 */

/* The game's own types: what game.dll declares in GameModuleData (game_api.h), its components and their reflection, copied into the
 * engine's memory when the DLL is loaded. Nothing points into the DLL afterwards: it can be unloaded or reloaded.
 *
 * What it declares are types (game_type_desc_t, game_api.h), each one put in the table of its kind: a component type, or a class of
 * asset, a row of asset_type_desc_t like the engine's (the registry, the reader and AssetTypeDesc see it after the engine's).
 *
 * Its reflected types take the engine's numbers after the engine's own (MetaType_num + n); the ones the engine has too (the
 * primitives, name_t, vec3_t...) are the engine's, found by name, and must have the same size. Its types take their numbers
 * from GAME_TYPE_FIRST (engine_limits.h) and behave like the engine's to the level files, the serializer and the
 * editor: ComponentFindType, ComponentFindTypeByName and SerializerFindType look here after the engine's tables. They are only
 * data: a new one gets its default values, and nothing runs when it is attached, changed or destroyed.
 *
 * A global, written only when a DLL is loaded (engine thread): it is an extension of the engine's reflection table, which is
 * global data too, and who looks a type up (the serializer, ComponentFindType) has no subsystem at hand.
 *
 * Two copies: a reload reads the new DLL's types aside (pending). If they are the same (its fingerprint), they are used at once;
 * if not, whoever runs the game uses them (GameModuleDataApplyPending) once the level has been written with the old ones, and read
 * again with the new ones (level_file.h): the components in memory are bytes laid out as the old structs said. */

#define GAME_MODULE_DATA_REFLECTION_MAX 256        // the game's reflected types, with the ones it shares with the engine
#define GAME_MODULE_DATA_TEXT_SIZE      Kilobyte(96) // names and member lists of one copy

/** Its memory (the sandbox game_module_data), for good: two copies of the tables. */
global_f b32
GameModuleDataInit(arena_t *memory);

/** What a DLL declared, checked and copied aside (pending). False (logged, `path` says which DLL) if it is not valid: a component
 * out of its numbers, too big, with a name that is taken, a type the engine has with another size... */
global_f b32
GameModuleDataRead(game_module_data_t *theirs, char *path);

/** There are types read and not in use yet. */
global_f b32
GameModuleDataHasPending();

/** The pending types are the same as the ones in use (their fingerprint): nothing to convert. */
global_f b32
GameModuleDataPendingIsSame();

/** The pending types are the ones in use from now on. */
global_f void
GameModuleDataApplyPending();

/** No game types (the engine without a DLL, the tests). */
global_f void
GameModuleDataClear();

/** A class of asset of the game in use, by its number (GAME_TYPE_FIRST + n): a row like the engine's (AssetTypeDesc gives it). 0 if there
 * is none. */
global_f asset_type_desc_t*
GameModuleDataFindAssetType(u32 type);

/** The game's classes of asset in use, in number order: idx < GameModuleDataAssetTypeCount(). */
global_f u32
GameModuleDataAssetTypeCount();

global_f asset_type_desc_t*
GameModuleDataAssetTypeAt(u32 idx);

/** A reflected type of the game, by its engine number (>= MetaType_num). 0 if there is none. */
global_f type_definition*
GameModuleDataFindType(u32 meta_type);

/** The engine's number of one of the game's own types in use, by its name; MetaType_none if it has none. */
global_f u32
GameModuleDataFindTypeByName(char *name);

/** A component of the game, by its number. 0 if there is none. */
global_f component_type_desc_t*
GameModuleDataFindComponent(u32 type);

/** By level file name ("Health"). 0 if there is none. */
global_f component_type_desc_t*
GameModuleDataFindComponentByName(char *name, u32 length);

/** The game's components in use, in number order: idx < GameModuleDataComponentCount(). */
global_f u32
GameModuleDataComponentCount();

global_f component_type_desc_t*
GameModuleDataComponentAt(u32 idx);

/** The game's modes (game_mode_types.h), by number: its name, 0 if the game has no such mode. */
global_f char*
GameModuleDataGameModeName(u32 type);

/** By the name a level says ("Battle"): its number, 0 if the game has none. */
global_f u32
GameModuleDataFindGameModeByName(char *name, u32 length);

/** The one a level that says nothing gets, 0 if the game has none. */
global_f u32
GameModuleDataGameModeDefault();

/** The game's modes in their order: idx < GameModuleDataGameModeCount(), each one's number. For lists (the editor). */
global_f u32
GameModuleDataGameModeCount();

global_f u32
GameModuleDataGameModeAt(u32 idx);

/** What the types in use are: two DLLs with the same types have the same one. Its game modes do not count: nothing in memory is laid
 * out as they say. */
global_f u64
GameModuleDataFingerprint();
