/* date = December 23rd 2026 */

/* The cook: what is marked (cook_settings.h) written into one file, game.pack (content.h), for the game that is given to people.
 *
 *   editor --cook <game.pack>   this, without a window (cook.sh / cook.bat call it, and build and pack the rest)
 *
 * Next to the pack it leaves who the program is (Settings > Cook, The program), for the script that makes it: its name (COOK_NAME_FILE) and
 * its icon (COOK_ICON_FILE), an .ico with every size made from the texture.
 *
 * Each class of asset knows how it is cooked: a function in k_asset_cooks (cook.cpp). Today they check that the asset reads and copy its
 * files as they are; to cook textures into what the GPU takes, only the function of the textures changes, and the one that reads them.
 * A class without a row is copied; the Data Assets, the game's too, all have the same one. */

#if WITH_EDITOR

#define COOK_FILES_MAX 4096
#define COOK_NAME_FILE "game.name" // one line, without its end
#define COOK_ICON_FILE "game.ico"

/* A pack being written. */
struct cook_t
{
	engine_shared_data_t *shared_data;
	cook_settings_t *settings;
	platform_append_file_t file;
	u64 written;
	pack_file_t *files; // COOK_FILES_MAX
	u32 file_count;
	char *paths;
	u32 paths_size;
	u32 paths_capacity;
};

/** Everything marked, and what always goes (the shaders, the engine's fonts, the configuration), to the pack at path. All or nothing:
 * if an asset is broken or something cannot be written it says which (log), returns false and there is no pack. */
global_f b32
CookRun(engine_shared_data_t *shared_data, cook_settings_t *settings, char *path);

/** The name and the icon of the program, in the folder of the pack. project_name: what it is called if the settings do not say it. False (logged) if
 * the name cannot be a file's or the icon is not a texture that reads. */
global_f b32
CookWriteExecutable(engine_shared_data_t *shared_data, cook_settings_t *settings, char *project_name, char *pack_path);

/** The assets that something marked names and are not marked, or do not exist: said one by one in the log. How many. What only the
 * game's code names is not seen here: Play cooked is for that. */
global_f u32
CookWarnMissing(engine_shared_data_t *shared_data, cook_settings_t *settings);

/** --cook: starts what the cook needs (no window, no GPU) and does it. Returns the exit code. */
global_f int
CookMain(engine_t *engine, char *path);

#endif // WITH_EDITOR
