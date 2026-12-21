/* date = December 21st 2026 */
#pragma once

/* What the engine and the game both say about assets (assets.h has the engine's side). Only types: game.dll includes it, and its
 * reflection.
 *
 * A soft asset is a reference to an asset that loads nothing: only its path. It does not say what class of asset it is: the asset's
 * own file does (its first line, "asset Widget", which the registry reads when it scans). Whoever loads one says what it expects,
 * in its code: WidgetManagerSpawn a widget, GameAssetGet the game class it is given; AssetRegistryIsOfType checks the file is that.
 * In the files, a plain string, like a name_t.
 *
 * The game's classes of asset (a dialog...) are declared in GameTypes (game_asset_type_desc_t) with fixed numbers of their own, from
 * GAME_ASSET_TYPE_FIRST (after the engine's enum_asset_type), like its components. The numbers only live in memory and in code,
 * never in a file. */

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	name_t path; // "../data/widgets/dialog_widget.asset"; NAME_NONE = none
};

#define SOFT_ASSET_NONE (soft_asset_t{ NAME_NONE })
static_assert(sizeof(soft_asset_t) == sizeof(name_t), "a soft asset is its path: written and copied as a name");

#define GAME_ASSET_TYPE_FIRST     32 // the game's classes of asset: from here (the engine's are below: assets.h checks it)
#define GAME_ASSET_TYPES_MAX      32
#define GAME_ASSET_TYPE_LISTS_MAX 8  // buffer_t lists of one class

/** A list of an asset of the game: a buffer_t member of its struct, its elements one after another. What the reflection does not know
 * about it: the word of each element in the file, and what an element is. */
struct game_asset_list_desc_t
{
	char *member;          // the buffer_t member of the asset's struct ("lines")
	char *element_name;    // the word of each element in the file ("line": line { speaker "Kira" text "..." })
	u32 element_meta_type; // the reflected struct of an element, by the game's number (its reflection)
};

/** A class of asset of the game: GameTypes declares them (game_api.h). */
struct game_asset_type_desc_t
{
	u32 type;      // GAME_ASSET_TYPE_FIRST + n: fixed, the game's own enum
	char *name;    // the word of its files ("asset Dialog")
	char *folder;  // under the data folder, where new ones are made ("dialogs")
	u32 meta_type; // its reflected struct, by the game's number
	game_asset_list_desc_t *lists;
	u32 list_count;
};
