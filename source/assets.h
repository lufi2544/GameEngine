/* date = December 18th 2026 */
#pragma once

/* The project's assets: every file under the data folder whose extension is a known asset type, found by scanning
 * the folders (assets.cpp). A list only, nothing is loaded: the editor shows it (Assets panel) and assigns its paths
 * to component properties. Lives in the engine: the game will need to know its assets too.
 *
 * An asset's path is a string of the string table, written like the components write theirs ("../data/crate.png"):
 * the string table gives one pointer per text, so "which asset does this sprite use" is comparing two pointers, and
 * assigning an asset is copying one. */

enum enum_asset_type
{
	AssetType_None,
	AssetType_Mesh,
	AssetType_Texture, // every .png: textures of meshes and of sprites alike (sprite sheets will have data of their own)
	AssetType_Level,

	AssetType_Num
};

struct asset_type_desc_t
{
	u32 type;        // enum_asset_type
	char *name;      // the category, as people read it ("Meshes")
	char *extension; // with the dot, compared without case; 0 = none
};

#define ASSETS_MAX  512
#define ASSETS_ROOT "../data" // relative to bin/, like every asset path in the levels

struct asset_t
{
	u32 type;       // enum_asset_type
	string_t *path; // "../data/crate.png", interned
	char *name;     // just the file name: points inside path's text
};

struct asset_registry_t
{
	asset_t assets[ASSETS_MAX]; // sorted by type, then by path
	u32 count;
	u32 capacity;               // ASSETS_MAX (AssetRegistryInit); tests make it smaller
	b32 b_full;                 // the last scan found more assets than fit: the rest were left out (logged)
};

global_f void
AssetRegistryInit(asset_registry_t *registry);

/** Finds the assets under root again (root's folders too, but not the ones in k_assets_skipped_folders). Paths are
 * "<root>/<folders>/<name>". scratch_arena: only during the call. False if root cannot be read or the registry
 * filled up (what fit is kept). */
global_f b32
AssetRegistryScan(asset_registry_t *registry, char *root, string_table_t *strings, arena_t *scratch_arena);

/** The asset with this path (an interned string), or 0. */
global_f asset_t*
AssetRegistryFind(asset_registry_t *registry, string_t *path);

global_f asset_type_desc_t*
AssetTypeDesc(u32 type);
