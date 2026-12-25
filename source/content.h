/* date = December 23rd 2026 */

/* The content: every file under data/ the engine reads (assets, levels, their images, shaders, fonts, configuration) is asked for here,
 * by its path as always ("../data/textures/crate.asset"). Where it comes from:
 *   - its folder, on disk: the editor, and the game while it is made;
 *   - game.pack, once one is open (ContentOpenPack): the cooked game (cook.h). Then only what is in it exists.
 * What is not content (logs, screenshots, what the editor writes) goes straight to platform.h.
 *
 * game.pack: the files one after another, then a row per file (pack_file_t), then their paths, then the footer (pack_footer_t). Its rows
 * are at the end so it is written in one go; a pack cut short has no footer, and does not open. */

#define PACK_MAGIC   0x4B434150 // "PACK"
#define PACK_VERSION 1

#define COOKED_GAME_LIBRARY "game" // the game's code, next to the cooked game: always called this

struct pack_file_t
{
	u64 offset;      // of its bytes, from the start of the pack
	u64 size;
	u32 path_offset; // in the paths, 0 terminated
	u32 path_hash;   // ContentPathHash
};

struct pack_footer_t
{
	u64 files_offset; // the rows
	u64 paths_offset;
	u64 pack_size;    // the whole file, this footer too
	u32 file_count;
	u32 paths_size;
	u32 version;
	u32 magic;
};

/** From here on everything is read from this pack. False (logged) if it is not there, it is cut or it is of another version. At start,
 * before anything is read. */
global_f b32
ContentOpenPack(char *path);

/** Whether this is the cooked game: a pack is open. Known from the start of main, before the log, the configuration and the memory. False in
 * the editor, also in its Play cooked (that is a filter over the folders). Any thread. */
global_f b32
ContentIsCooked();

/** Back to the folders. */
global_f void
ContentClosePack();

/** The same for every way to write a path: without capitals, and '\' as '/'. */
global_f u32
ContentPathHash(char *path);

/** The whole file into the arena, as PlatformReadFile (a 0 after it). */
global_f b32
ContentRead(arena_t *arena, char *path, buffer_t *out);

global_f b32
ContentExists(char *path);

/** What a folder of the content holds, as PlatformListDirectory (from a pack: in the order they were packed). */
global_f b32
ContentListDirectory(arena_t *arena, char *path, platform_directory_list_t *out);

/** Whether this file is there, for ContentSetFilter. */
typedef b32 content_filter_t(void *user, char *path);

/** Files the filter says no to do not exist, until it is taken away (0): the editor's Play cooked. Engine thread, with no level loading. */
global_f void
ContentSetFilter(content_filter_t *filter, void *user);
