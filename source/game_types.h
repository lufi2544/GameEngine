/* date = December 20th 2026 */

/* The game's own types: what game.dll declares in GameTypes (game_api.h), its components and their reflection, copied into the
 * engine's memory when the DLL is loaded. Nothing points into the DLL afterwards: it can be unloaded or reloaded.
 *
 * Its classes of asset (asset_types.h) keep their own numbers (GAME_ASSET_TYPE_FIRST + n): the registry and AssetTypeDesc see them
 * after the engine's, and their structs are read with its reflection (game_asset_file.h).
 *
 * Its reflected types take the engine's numbers after the engine's own (MetaType_num + n); the ones the engine has too (the
 * primitives, name_t, vec3_t...) are the engine's, found by name, and must have the same size. Its components take their numbers
 * from GAME_COMPONENT_TYPE_FIRST (component_types.h) and behave like the engine's to the level files, the serializer and the
 * editor: ComponentFindType, ComponentFindTypeByName and SerializerFindType look here after the engine's tables. They are only
 * data: a new one gets its default values, and nothing runs when it is attached, changed or destroyed.
 *
 * A global, written only when a DLL is loaded (engine thread): it is an extension of the engine's reflection table, which is
 * global data too, and who looks a type up (the serializer, ComponentFindType) has no subsystem at hand.
 *
 * Two copies: a reload reads the new DLL's types aside (pending). If they are the same (its fingerprint), they are used at once;
 * if not, whoever runs the game uses them (GameTypesApplyPending) once the level has been written with the old ones, and read
 * again with the new ones (level_file.h): the components in memory are bytes laid out as the old structs said. */

#define GAME_TYPES_REFLECTION_MAX 256        // the game's reflected types, with the ones it shares with the engine
#define GAME_TYPES_TEXT_SIZE      Kilobyte(96) // names and member lists of one copy

/** Its memory (the sandbox game_types), for good: two copies of the tables. */
global_f b32
GameTypesInit(arena_t *memory);

/** What a DLL declared, checked and copied aside (pending). False (logged, `path` says which DLL) if it is not valid: a component
 * out of its numbers, too big, with a name that is taken, a type the engine has with another size... */
global_f b32
GameTypesRead(game_types_t *theirs, char *path);

/** There are types read and not in use yet. */
global_f b32
GameTypesHasPending();

/** The pending types are the same as the ones in use (their fingerprint): nothing to convert. */
global_f b32
GameTypesPendingIsSame();

/** The pending types are the ones in use from now on. */
global_f void
GameTypesApplyPending();

/** No game types (the engine without a DLL, the tests). */
global_f void
GameTypesClear();

/** A list of a class of asset of the game (asset_types.h), as the engine keeps it. */
struct game_asset_list_t
{
	char *member;          // its buffer_t member
	char *element_name;    // the word of each element in the file ("line")
	u32 offset;            // of its buffer_t in the asset's struct (from the reflection)
	u32 element_meta_type; // the engine's number
	u32 element_size;
};

/** A class of asset of the game, as the engine keeps it. */
struct game_asset_type_t
{
	asset_type_desc_t desc; // what AssetTypeDesc gives for its number: its name, its file word, its struct (the engine's number)
	char *folder;           // under the data folder, where new ones are made
	game_asset_list_t lists[GAME_ASSET_TYPE_LISTS_MAX];
	u32 list_count;
};

/** A class of asset of the game in use, by its number (GAME_ASSET_TYPE_FIRST + n). 0 if there is none. */
global_f game_asset_type_t*
GameTypesFindAssetType(u32 type);

/** The game's classes of asset in use, in number order: idx < GameTypesAssetTypeCount(). */
global_f u32
GameTypesAssetTypeCount();

global_f game_asset_type_t*
GameTypesAssetTypeAt(u32 idx);

/** A reflected type of the game, by its engine number (>= MetaType_num). 0 if there is none. */
global_f type_definition*
GameTypesFindType(u32 meta_type);

/** The engine's number of one of the game's own types in use, by its name; MetaType_none if it has none. */
global_f u32
GameTypesFindTypeByName(char *name);

/** A component of the game, by its number. 0 if there is none. */
global_f component_type_desc_t*
GameTypesFindComponent(u32 type);

/** By level file name ("Health"). 0 if there is none. */
global_f component_type_desc_t*
GameTypesFindComponentByName(char *name, u32 length);

/** The game's components in use, in number order: idx < GameTypesComponentCount(). */
global_f u32
GameTypesComponentCount();

global_f component_type_desc_t*
GameTypesComponentAt(u32 idx);

/** The game's modes (game_mode_types.h), by number: its name, 0 if the game has no such mode. */
global_f char*
GameTypesGameModeName(u32 type);

/** By the name a level says ("Battle"): its number, 0 if the game has none. */
global_f u32
GameTypesFindGameModeByName(char *name, u32 length);

/** The one a level that says nothing gets, 0 if the game has none. */
global_f u32
GameTypesGameModeDefault();

/** The game's modes in their order: idx < GameTypesGameModeCount(), each one's number. For lists (the editor). */
global_f u32
GameTypesGameModeCount();

global_f u32
GameTypesGameModeAt(u32 idx);

/** What the types in use are: two DLLs with the same types have the same one. Its game modes do not count: nothing in memory is laid
 * out as they say. */
global_f u64
GameTypesFingerprint();
