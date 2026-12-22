/* date = December 21st 2026 */

/* The game's own classes of asset: files the engine reads with the game's reflection (asset_file.h, like its own Texture), made with the
 * game asset tool (Tools > Dialog) and asked for with ASSET_GET. The engine knows them by what GameModuleData says (game.cpp), never
 * by their structs. Their numbers: game_module_data.h. */

/* Each class's struct by its name, for ASSET_GET. */
struct dialog_asset_t;
typedef dialog_asset_t asset_Dialog_t;

/** The asset soft names, of that class of the game, with its type (asset_Dialog_t*...); 0 if it is not one (logged). Read the first time
 * and kept by the engine while the game runs (AssetManagerGet); its lists may change between frames (it is read again when its file
 * changes). */
#define ASSET_GET(shared_data, soft, name) \
	((asset_##name##_t*)AssetManagerGet(SUBSYSTEM((shared_data), AssetManager), (soft), GameType_##name))
