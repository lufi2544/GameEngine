/* date = December 21st 2026 */

/* The game's own classes of asset: files the engine reads with the game's reflection (asset_file.h, like its own Texture), made with the
 * Data Asset Inspector (Tools > Dialog) and asked for with ASSET_GET. Each struct says it is one (MY_STRUCT(DataAsset=Dialog)): its
 * number (GameType_Dialog), its asset_Dialog_t and its row in k_game_types are generated (game/generated/game_types_generated.h). The
 * engine knows them by what GameModuleData says, never by their structs. */

/** The asset soft names, of that class of the game, with its type (asset_Dialog_t*...); 0 if it is not one (logged). Read the first time
 * and kept by the engine while the game runs (AssetManagerGet); its lists may change between frames (it is read again when its file
 * changes). */
#define ASSET_GET(shared_data, soft, name) \
	((asset_##name##_t*)AssetManagerGet(SUBSYSTEM((shared_data), AssetManager), (soft), GameType_##name))

/** As OBJECT_CREATE (asset_types.h), of a class of the game: a copy of the asset, to be changed and given to whoever asks for one. */
#define GAME_OBJECT_CREATE(shared_data, soft, name) \
	((asset_##name##_t*)ObjectManagerCreate(SUBSYSTEM((shared_data), ObjectManager), (soft), GameType_##name))
