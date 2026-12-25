/* date = December 18th 2026 */
#pragma once

/* The project's assets: every .asset file under the data folder (asset_file.h: its type is inside it) and every
 * level, found by scanning the folders (assets.cpp). What they come from (.png, .obj) is not loaded here: the registry
 * knows where it is (AssetSource). The components name their assets; the editor shows them (its browser, editor_browser.h) and
 * assigns them.
 *
 * An asset's path is a string of the string table, written like the components write theirs
 * ("../data/textures/crate.asset"): the string table gives one pointer per text, so "which asset does this sprite use"
 * is comparing two pointers, and assigning an asset is copying one. */

enum enum_asset_type
{
	AssetType_None,
	AssetType_Actor,   // a kind of actor (its components and their values): placed in the level as a new actor
	AssetType_Mesh,
	AssetType_Texture, // textures of meshes and of sprites alike (sprite sheets will have data of their own)
	AssetType_AddonShape, // what was painted on an actor with the editor's brush (addon_shape.h)
	AssetType_Animation, // the states of a character and their drawings (animation.h)
	AssetType_Widget,    // a piece of the game's UI: a tree of elements (widget_asset.h)
	AssetType_Level,
	AssetType_Blueprint, // logic made of boxes (blueprint.h)
	AssetType_InputAction, // something the player does and what does it (input_asset.h)
	AssetType_ActionSet,   // the actions there are at a time (input_asset.h)
	AssetType_GameMode,    // what a level is played with (game_mode.h)

	AssetType_Num
};
// The game's own classes of asset take their numbers from GAME_TYPE_FIRST (engine_limits.h): the engine's stay below.
static_assert(AssetType_Num <= GAME_TYPE_FIRST, "The engine's asset types reach the game's numbers");

struct engine_shared_data_t;
typedef void asset_release_t(engine_shared_data_t *shared_data, u32 handle);
typedef u32 asset_unload_unused_t(engine_shared_data_t *shared_data);

/* A class of asset: the engine's (k_asset_types) or one the game declares (GameModuleData, game_api.h), which the engine makes into
 * one of these when it loads the DLL (game_module_data.h). */
struct asset_type_desc_t
{
	u32 asset_type;  // enum_asset_type, or one of the game's (GAME_TYPE_FIRST + n)
	u32 kind;        // enum_class_kind: ClassKind_Asset (code of its own) or ClassKind_DataAsset (AssetTypeIsDataAsset)
	char *name;      // the category, as people read it ("Meshes")
	char *extension; // the files that are this type by themselves (levels), with the dot, without case; 0 = none
	char *source_extension; // the files its assets are imported from (AssetRegistryImport), same format; 0 = none
	char *file_name; // in asset files ("asset Texture"); 0 = this type has no .asset
	u32 meta_type;   // the reflected struct of its .asset block (asset_file.h), MetaType_none if it is not one

	// What is loaded of this type: who holds it lets go of it (AssetManagerRelease), and when a level has been loaded what
	// nobody holds is unloaded (AssetManagerUnloadUnused). 0 = nothing of this type is loaded.
	asset_release_t *release;
	asset_unload_unused_t *unload_unused;

	// The texts it can be made from (class_desc_t, editor_text_import.h): their extension and their folder in data/; 0 = none.
	char *text_extension;
	char *text_folder;
};

#define ASSETS_MAX  512
// Where they are, and where new ones go: AssetsDir(), LevelsDir(), ActorsDir(), AddonsDir(), AnimationsDir() (paths.h).

struct asset_t
{
	u32 type;       // enum_asset_type, or one of the game's (GAME_TYPE_FIRST + n)
	name_t path; // "../data/textures/crate.asset", interned
	char *name;     // just the file name: points inside path's text
	asset_desc_t desc; // what its .asset says (of an actor, an addon shape or an animation, only the type: the rest is read
	                   // when it is needed); type AssetType_None if it is not an .asset
};

struct asset_registry_t
{
	asset_t assets[ASSETS_MAX]; // sorted by type, then by path
	u32 count;
	u32 capacity;               // ASSETS_MAX (AssetRegistryInit); tests make it smaller
	u32 broken_count;           // .asset files that could not be read in the last scan: left out (logged)
	b32 b_full;                 // the last scan found more assets than fit: the rest were left out (logged)
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h): empty, the list is in its struct (EngineScanAssets fills it). memory, shared_data: not used. */
global_f b32
AssetRegistryInit(asset_registry_t *asset_registry, arena_t *memory, engine_shared_data_t *shared_data);

/** Finds the assets under root again (root's folders too, but not the ones in k_assets_skipped_folders). Paths are
 * "<root>/<folders>/<name>". Its listings in the temporary memory, only during the call. False if root cannot be read or the registry
 * filled up (what fit is kept). */
global_f b32
AssetRegistryScan(asset_registry_t *asset_registry, char *root, engine_shared_data_t *shared_data);

/** Writes the .asset of every file under root that can be one (source_extension) and that no asset comes from yet, next
 * to it: "crate.png" -> "crate.asset", or "crate_Texture.asset" if another asset has that name (crate.obj's). Never
 * writes over a file. Scans before and after: the registry ends up with the new ones. Returns how many it wrote. */
global_f u32
AssetRegistryImport(asset_registry_t *asset_registry, char *root, engine_shared_data_t *shared_data);

/** The asset with this path (an interned string), or 0. */
global_f asset_t*
AssetRegistryFind(asset_registry_t *asset_registry, name_t path);

/** The asset of this class with this name: its file's, without folders nor extension ("city" for "../data/levels/city.level"). 0 if there is
 * none. With two of the same name in different folders, the first one by path (logged). */
global_f asset_t*
AssetRegistryFindByName(asset_registry_t *asset_registry, u32 type, char *name);

/** The soft asset (asset_types.h) is an asset of the project of this class (enum_asset_type, or one of the game's): what whoever loads
 * one checks, with the class it expects. False, logged, if it is not in the registry or it is of another class; false too, silent,
 * if it names nothing. */
global_f b32
AssetRegistryIsOfType(asset_registry_t *asset_registry, soft_asset_t soft, u32 type);

/** The paths of every asset of this class (enum_asset_type, or one of the game's), in the order of the registry: name_t[*out_count], in arena.
 * 0 and none if there is none, or no room (logged). */
MY_GAME_API()
global_f name_t*
AssetRegistryAssetsOfType(arena_t *arena, asset_registry_t *asset_registry, u32 asset_type, u32 *out_count);

/** A class of asset by its number, the engine's or one of the game's in use; 0 if there is none. */
global_f asset_type_desc_t*
AssetTypeDesc(u32 type);

/** A class of Data Assets (ClassKind_DataAsset): a reflected struct in its own file, only data, edited with the Data Asset Inspector.
 * False if there is no such class. */
global_f b32
AssetTypeIsDataAsset(u32 type);

/** Every class of asset, the engine's and then the added ones: idx < AssetTypeCount() (AssetType_None is not one). */
global_f u32
AssetTypeCount();

global_f asset_type_desc_t*
AssetTypeAt(u32 idx);

/** These classes are the added ones from now on (a module's: numbers from GAME_TYPE_FIRST, in number order). Not copied: whoever adds them
 * keeps them while they are added, and has checked them (numbers out of the added ones assert). */
global_f void
AssetTypesAdd(asset_type_desc_t *rows, u32 count);

/** No added classes: only the engine's. */
global_f void
AssetTypesRemoveAdded();

/** The file an asset comes from (the .png of a texture, the .obj of a mesh), which is what the renderer and the mesh
 * importer load. NAME_NONE, with a log, if path is not an asset of this type, or there is no registry yet. Engine thread. */
global_f name_t
AssetRegistrySource(asset_registry_t *asset_registry, name_t path, u32 type);

