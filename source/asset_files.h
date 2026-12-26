/* date = December 25th 2026 */

/* Renaming, duplicating and deleting the assets' files, for the editor's browser.
 *
 * An asset is used by its path, between quotes, in the text of others (asset_references.h): renaming it changes those texts too, and nothing
 * else of them. No code per class. The configuration's files (the .config of data/) name assets as well. A level is also said by its name
 * ("the_drain"), but any text can be a name: only the ones that something called level says are changed.
 *
 * All or nothing: every new text is written aside before the first file changes, and if one fails the ones that changed go back.
 *
 * One that some file names is not deleted. Deleted, it goes to a folder of root that nobody reads (".trash"), with its folders in its name
 * ("textures~crate.asset"): it can go back.
 *
 * What the code names (the game's HUD, its cards) is not in any file, so nothing here can know it. */

#if WITH_EDITOR

#define ASSET_FILES_REASON_MAX 256
#define ASSET_FILES_TRASH      ".trash" // skipped by the scan (assets.cpp)
#define ASSET_FILES_TRASH_SAME 999      // how many with the same name it holds

struct asset_files_renamed_t
{
	name_t path;     // the new one
	name_t *changed; // the files that named it, in the arena
	u32 changed_count;
	char reason[ASSET_FILES_REASON_MAX]; // why not, if it was not
};

/** Where the extension of a file name starts (its '.'); its end, if it has none. */
global_f u32
AssetFilesExtensionAt(char *name);

/** The files that name this asset: assets, and the configuration's of root (AssetsDir()). Itself does not count. In arena, 0 if there is
 * none. False if some file could not be looked at (logged): it may be one more. */
global_f b32
AssetFilesUsers(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, name_t path, name_t **users, u32 *out_count);

/** The asset with another name (without folder nor extension) in its folder, and every file that names it changed. False, with the reason,
 * and then no file is different. The registry is as it was: whoever calls scans it. */
global_f b32
AssetFilesRename(arena_t *arena, engine_shared_data_t *shared_data, char *root, name_t path, char *new_name, asset_files_renamed_t *renamed);

/** The files that say this gameplay tag (gameplay_tags.h) or one under it: the members and the parameters called "tag" or "tags". As
 * AssetFilesUsers. */
global_f b32
AssetFilesTagUsers(arena_t *arena, asset_registry_t *asset_registry, string_table_t *string_table, char *root, name_t tag, name_t **users, u32 *out_count);

/** The gameplay tags one file says, each one once. In arena. */
global_f name_t*
AssetFilesTagsOf(arena_t *arena, string_table_t *string_table, buffer_t text, u32 *out_count);

/** This tag, and the ones under it, with another name: in the list, in its file, and in every file that says them. False, with the reason,
 * and then nothing is different. renamed->path: the new name. */
global_f b32
AssetFilesRenameTag(arena_t *arena, engine_shared_data_t *shared_data, char *root, gameplay_tags_t *gameplay_tags, name_t tag, char *new_text,
                    asset_files_renamed_t *renamed);

/** A copy beside it, with the next free name ("crate_2"). One made from a text (a dialog) is made by hand from now on. None, with the
 * reason, if it cannot be. */
global_f name_t
AssetFilesDuplicate(engine_shared_data_t *shared_data, name_t path, char **reason);

/** What the asset was made from (its .png, its .obj, the text of a dialog) if it is still there: importing would make it again. None = nothing. */
global_f name_t
AssetFilesMadeFrom(engine_shared_data_t *shared_data, name_t path);

/** The asset to the trash. Where it is there; none, with the reason, if it cannot be, or somebody names it. The registry is as it was. */
global_f name_t
AssetFilesDelete(engine_shared_data_t *shared_data, char *root, name_t path, char *reason);

/** Back from the trash to where it was. False, with the reason, if there is another one there now, or it is not in the trash. */
global_f b32
AssetFilesPutBack(name_t trash, name_t path, char *reason);

#endif // WITH_EDITOR
