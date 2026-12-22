/* date = December 18th 2026 */
#pragma once

/* Asset files (.asset): the project's own format for everything the game uses, as text (serializer.h):
 *
 *     version 1
 *     asset Texture
 *     {
 *         source "../data/textures/crate.png"
 *     }
 *
 * Actor assets (kinds of actor) come from no other file: their block is an actor's, as in a level (LevelActorRead).
 * Addon shapes (what is painted with the brush) neither: their block is their strokes (AddonShapeRead).
 * Nor animations: their states (AnimationRead).
 *
 * The word after "asset" says what it is (k_asset_types), not the extension: two assets that come from the same kind
 * of file (a mesh's texture and a sprite sheet, both .png) can be different types. The block is the reflected struct
 * of that type. Pictures, meshes... stay in their own file, and source points to it.
 *
 * AssetFileLoad is the only way in: whoever uses an asset gets an asset_desc_t and does not know how the file is
 * written, so the format can become binary without touching them. */

struct string_table_t;
struct level_actor_desc_t;
struct addon_shape_t;
struct animation_t;

#define ASSET_FILE_EXTENSION ".asset"
#define ASSET_FILE_VERSION   1 // of the format: a file with another version is an error

MY_STRUCT()
struct texture_asset_t
{
	MY_PROPERTY()
	name_t source; // the .png
};

MY_STRUCT()
struct mesh_asset_t
{
	MY_PROPERTY()
	name_t source; // the .obj
};

/** What an asset file says. */
struct asset_desc_t
{
	u32 type;          // enum_asset_type: which member of the union
	u32 warning_count; // unknown keys skipped while reading: writing this over the file would lose them
	union
	{
		texture_asset_t texture;
		mesh_asset_t mesh;
	};
};

/** The file the asset comes from, NAME_NONE if it does not say (or its type has none). */
global_f name_t
AssetFileSource(asset_desc_t *asset);

global_f void
AssetFileSetSource(asset_desc_t *asset, name_t source);

/** Text -> asset. Unknown keys are skipped with a warning; any error stops it (reader->error says where). */
global_f b32
AssetFileRead(serializer_reader_t *reader, asset_desc_t *asset);

/** Asset -> text, in the same format AssetFileRead reads. A type that has no asset file is a writer error. */
global_f void
AssetFileWrite(serializer_writer_t *writer, asset_desc_t *asset);

/** Reads and parses the file. On failure error (SERIALIZER_ERROR_MAX chars) says why. */
global_f b32
AssetFileLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, asset_desc_t *asset, char *error);

/** Writes the asset as text to the file, all or nothing. */
global_f b32
AssetFileSave(arena_t *scratch_arena, char *path, asset_desc_t *asset);

/** Actor assets: the file -> the actor it describes, ready to be created. False, with error, if it is not one. */
global_f b32
ActorAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, level_actor_desc_t *actor, char *error);

/** An actor -> its asset file. What belongs to the one actor and not to its kind is left out: name, type, and where it
 * is on the floor (x, z). Its height (y), rotation and scale are the kind's. */
global_f b32
ActorAssetSave(arena_t *scratch_arena, char *path, level_actor_desc_t *actor);

/** Addon shapes: the file -> its strokes. False, with error, if it is not one (shape is then half written). */
global_f b32
AddonShapeAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, addon_shape_t *shape, char *error);

/** shape 0: a file without strokes. */
global_f b32
AddonShapeAssetSave(arena_t *scratch_arena, char *path, addon_shape_t *shape);

/** Animations: the file -> its states. False, with error, if it is not one. Its sheets are not looked at
 * (AnimationFindSheets). warning_count (optional): unknown keys, that saving it would lose. */
global_f b32
AnimationAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, animation_t *animation, char *error,
                   u32 *warning_count = 0);

global_f b32
AnimationAssetSave(arena_t *scratch_arena, char *path, animation_t *animation);

/** Widgets (widget_asset.h): the file -> its elements, checked. False, with error, if it is not one. warning_count (optional): unknown
 * keys, that saving it would lose. */
global_f b32
WidgetAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, widget_asset_t *widget, char *error,
                u32 *warning_count = 0);

global_f b32
WidgetAssetSave(arena_t *scratch_arena, char *path, widget_asset_t *widget);

/** An asset of a reflected class (the game's: a dialog; asset_type_desc_t::meta_type): the file -> data, its struct (zeroed first), and
 * its lists' elements in arena. False, with error, if it is not an asset of that class, or it does not fit (the arena as it was).
 * warning_count (optional): unknown keys, that saving it would lose. */
global_f b32
AssetFileLoadReflected(arena_t *scratch_arena, char *path, string_table_t *string_table, u32 asset_type, void *data, arena_t *arena,
                       char *error, u32 *warning_count = 0);

/** Its struct, its lists as blocks of elements (serializer.h). */
global_f b32
AssetFileSaveReflected(arena_t *scratch_arena, char *path, u32 asset_type, void *data);

/** The path (PLATFORM_MAX_PATH chars) of a new asset of this folder (made if it is not there): "crate.asset", or
 * "crate_2.asset"... if it is taken. Characters a file name cannot have are written as '_'. False, with reason. */
global_f b32
AssetFileNewPath(char *path, char *folder, char *name, char **reason);

/** ActorAssetSave to a new file of this folder (made if it is not there), named after the actor: "crate.asset", or
 * "crate_2.asset", "crate_3.asset"... if it is taken: never over another file. Characters a file name cannot have are
 * written as '_'. Returns its path, NAME_NONE (logged) if the actor has no name or it could not be written: then reason
 * (optional) says why, to show it. */
global_f name_t
ActorAssetSaveNew(arena_t *scratch_arena, char *folder, string_table_t *string_table, level_actor_desc_t *actor,
                  char **reason = 0);
