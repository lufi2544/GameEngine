/* date = December 21st 2026 */
#pragma once

/* What the engine and the game both say about assets (assets.h has the engine's side). Only types: game.dll includes it, and its
 * reflection.
 *
 * A soft asset is a reference to an asset that loads nothing: only its path. It does not say what class of asset it is: the asset's
 * own file does (its first line, "asset Widget", which the registry reads when it scans). Whoever loads one says what it expects,
 * in its code: WidgetManagerSpawn a widget, AssetManagerGet the class it is given; AssetRegistryIsOfType checks the file is that.
 * In the files, a plain string, like a name_t.
 *
 * The game's classes of asset (a dialog...) are types it declares in GameModuleData (game_type_desc_t, kind GameTypeKind_DataAsset), with
 * fixed numbers from GAME_TYPE_FIRST (engine_limits.h), like its components. The numbers only live in memory and in code, never in a
 * file. */

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	name_t path; // "../data/widgets/dialog_widget.asset"; NAME_NONE = none
};

#define SOFT_ASSET_NONE (soft_asset_t{ NAME_NONE })
static_assert(sizeof(soft_asset_t) == sizeof(name_t), "a soft asset is its path: written and copied as a name");
