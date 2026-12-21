/* date = December 21st 2026 */

/* The assets of the game's classes (asset_types.h) the game has asked for, read and kept: GameAssetGet. A slot per asset, each with
 * memory of its own (GAME_ASSET_SIZE_MAX: its struct, then its lists), found by path. Engine thread.
 *
 * The struct GameAssetGet gives is good while the game runs: the slot is not given to another asset until the game stops
 * (GameAssetManagerClear). If its file changes it is read again in place (looked at every GAME_ASSET_RELOAD_SECONDS): the struct stays
 * where it was, its lists may be others, so the game does not keep pointers to their elements between frames. If the new file is wrong,
 * the struct is left empty (zeroed: no lists), logged. */

#define GAME_ASSETS_MAX           64
#define GAME_ASSET_SIZE_MAX       Kilobyte(64) // one asset's struct and lists
#define GAME_ASSET_RELOAD_SECONDS 0.5f

struct game_asset_slot_t
{
	name_t path;    // NAME_NONE = free
	u32 type;       // its class (GAME_ASSET_TYPE_FIRST + n)
	u64 write_time; // of the file when it was read
	arena_t memory; // GAME_ASSET_SIZE_MAX of its own
	void *data;     // its struct, at the start of memory
};

struct game_asset_manager_t
{
	engine_shared_data_t *shared_data;
	game_asset_slot_t slots[GAME_ASSETS_MAX];
	f32 reload_seconds;
};

/** A subsystem (subsystem.h): its slots' memory from memory (GAME_ASSETS_MAX * GAME_ASSET_SIZE_MAX). False (logged) without room. */
global_f b32
GameAssetManagerInit(game_asset_manager_t *game_asset_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** The asset soft names, of the game's class type, read (the first time) and kept: its struct, the game's type of that class. 0
 * (logged) if soft names nothing, is not an asset of that class (AssetRegistryIsOfType), cannot be read or there is no free slot. */
global_f void*
GameAssetGet(game_asset_manager_t *game_asset_manager, soft_asset_t soft, u32 type);

/** Every frame: the files of the assets read are looked at every GAME_ASSET_RELOAD_SECONDS; one that changed is read again. */
global_f void
GameAssetManagerUpdate(game_asset_manager_t *game_asset_manager, f32 dt);

/** Every slot free: the game stopped (its classes may be others next time). */
global_f void
GameAssetManagerClear(game_asset_manager_t *game_asset_manager);
