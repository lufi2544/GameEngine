/* date = December 25th 2026 */

/* Renaming and duplicating the assets' files, for the editor's browser.
 *
 * An asset is used by its path, between quotes, in the text of others (asset_references.h): renaming it changes those texts too, and nothing
 * else of them. No code per class. The configuration's files (the .config of data/) name assets as well. A level is also said by its name
 * ("the_drain"), but any text can be a name: only the ones that something called level says are changed.
 *
 * All or nothing: every new text is written aside before the first file changes, and if one fails the ones that changed go back.
 *
 * What the code names (the game's HUD, its cards) is not in any file, so nothing here can change it. */

#if WITH_EDITOR

#define ASSET_FILES_REASON_MAX 256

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

/** How many files name this asset: assets, and the configuration's of root (AssetsDir()). Itself does not count. */
global_f u32
AssetFilesCountUsers(asset_registry_t *asset_registry, string_table_t *string_table, char *root, name_t path);

/** The asset with another name (without folder nor extension) in its folder, and every file that names it changed. False, with the reason,
 * and then no file is different. The registry is as it was: whoever calls scans it. */
global_f b32
AssetFilesRename(arena_t *arena, engine_shared_data_t *shared_data, char *root, name_t path, char *new_name, asset_files_renamed_t *renamed);

/** A copy beside it, with the next free name ("crate_2"). One made from a text (a dialog) is made by hand from now on. None, with the
 * reason, if it cannot be. */
global_f name_t
AssetFilesDuplicate(engine_shared_data_t *shared_data, name_t path, char **reason);

#endif // WITH_EDITOR
