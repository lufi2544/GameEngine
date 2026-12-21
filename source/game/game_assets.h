/* date = December 21st 2026 */

/* The game's own classes of asset (asset_types.h): files the engine reads with the game's reflection, made with the game asset tool
 * (Tools > Dialog) and asked for with GAME_ASSET_GET. The engine knows them by what GameTypes says (game.cpp), never by their structs.
 *
 * A new one: its number here + its struct (MY_STRUCT, MY_PROPERTY on what is saved; a list is a buffer_t) + its lists and its row in
 * k_game_asset_types (game.cpp). Its number is fixed: only memory and code know it, never a file. */

enum enum_game_asset_type
{
	GameAssetType_Dialog = GAME_ASSET_TYPE_FIRST, // what characters say (dialog/dialog_types.h)

	GameAssetType_End
};
static_assert(GameAssetType_End - GAME_ASSET_TYPE_FIRST <= GAME_ASSET_TYPES_MAX, "Too many classes of asset of the game");

/* Each class's struct by its name, for GAME_ASSET_GET. */
struct dialog_asset_t;
typedef dialog_asset_t game_asset_Dialog_t;

/** The asset soft names, of that class of the game, with its type (game_asset_Dialog_t*...); 0 if it is not one (logged). Read the
 * first time and kept while the game runs; its lists may change between frames (it is read again when its file changes). */
#define GAME_ASSET_GET(shared_data, soft, name) \
	((game_asset_##name##_t*)GameAssetGet(SUBSYSTEM((shared_data), GameAssetManager), (soft), GameAssetType_##name))
