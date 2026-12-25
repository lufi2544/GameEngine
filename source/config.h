/* date = December 20th 2026 */

/* The configuration (config_types.h): files of settings the engine reads when it starts, Engine (engine_config.h,
 * data/engine.config) and Game (the game's struct, data/game.config). What is fixed in the code and can change without building
 * again: frame rate, window, render quality, camera, limits and memory, editor...
 *
 *     version 1
 *     config Engine
 *     {
 *         frame { target_fps 60 b_vsync true }
 *         ...
 *     }
 *
 * - A field that is missing keeps its default; one the struct does not have is a warning; one out of its range is set to it, with
 *   a warning (each category's table of fields: path, range, Live or Restart).
 * - Precedence: defaults, then the file, then the command line (--width, --level, --game win). --config none: no file
 *   (the tests: what somebody has in theirs does not change them).
 * - Two copies of each: the one in use and the one of the file. A Restart field changed in the file waits for the next start; a
 *   Live one is used at once.
 * - The subsystem Config. It is read before anything (ConfigBoot, in EngineMain: it says how big the others' memory is), so it has
 *   its own memory and its own string table for its texts, from the permanent memory and not from a sandbox. The engine gives it
 *   to the subsystems before the rest start (they may read it in their init).
 * - Engine thread only: the render thread gets what it needs in its init (Restart) or in frame_data_t (Live). */

#define CONFIG_FILE_VERSION  1
#define CONFIG_MEMORY        Megabyte(1)
#define CONFIG_FILE_MAX_SIZE Kilobyte(64)
#define CONFIG_ENGINE_FILE   "engine.config" // in AssetsDir()
#define CONFIG_GAME_FILE     "game.config"   // next to the engine's (data/)
#define CONFIG_GAME_MAX_SIZE Kilobyte(4)     // of the game's struct
#define CONFIG_PATH_MAX      64              // of a field's path the game gives (copied: its DLL may go)
#define CONFIG_WATCH_SECONDS 0.5f            // how often the engine looks at the files' dates (ConfigUpdate)

/* A field found in the reflection: where it is in the category's struct and its type. */
struct config_field_t
{
	config_field_desc_t *desc;
	u32 offset;
	u32 meta_type; // MetaType_u32, MetaType_f32, MetaType_bool or MetaType_name_t
};

#define CONFIG_FIELDS_MAX 64 // of a category

struct config_category_t
{
	char *name;                   // what its file says: config Engine
	u32 meta_type;                // its reflected struct
	u32 size;
	void *running;                // in use; 0 = the category has none (the game declares none)
	void *file;                   // what the file says, without the command line: what is edited in Settings and saved
	void *start;                  // what the file said when it started: a Restart field that is another now waits (ConfigFieldPending)
	void *defaults;
	config_field_t fields[CONFIG_FIELDS_MAX]; // its table, found in the reflection (ConfigFindFields)
	u32 field_count;
	char path[PLATFORM_MAX_PATH]; // its file, "" = none
	u64 write_time;               // of its file when it was last read or saved (ConfigUpdate reads it again when it changes)
};

struct config_t
{
	arena_t memory;              // its own (it says how big the others are)
	string_table_t string_table; // its texts
	config_category_t categories[ConfigCategory_Num];
	engine_config_t engine;      // Engine in use
	engine_config_t engine_file; // ... and in its file
	engine_config_t engine_start; // ... and what it said when it started
	engine_config_t engine_defaults;
	u8 game[CONFIG_GAME_MAX_SIZE];          // Game: the game's struct in use, in its file, its defaults
	u8 game_file[CONFIG_GAME_MAX_SIZE];
	u8 game_defaults[CONFIG_GAME_MAX_SIZE];
	config_field_desc_t game_fields[CONFIG_FIELDS_MAX];     // the game's table, copied
	char game_paths[CONFIG_FIELDS_MAX][CONFIG_PATH_MAX];
	b32 b_files;                 // its categories have files (not --config none)
	f32 watch_seconds;           // since the files' dates were last looked at
};

/** Before anything else, once the command line is read: its memory (from `permanent`), the Engine category with its defaults, its file
 * (path: --config's, default data/engine.config; "none" or 0 = no file) and the command line on top. Never fails: what is wrong is
 * logged and the defaults stay. */
global_f config_t*
ConfigBoot(arena_t *permanent, char *path);

/** The game's configuration (what its GameConfig said), copied, and read from data/game.config (defaults first; all its fields in use:
 * the game is starting). False (logged) if its struct is not one of the game's types in use, its size is not the one it says, or a field
 * is not in it: then there is no Game configuration. desc 0: the game declares none. */
global_f b32
ConfigDeclareGame(config_t *config, game_config_desc_t *desc, arena_t *scratch_arena);

/** The values in use of a category, 0 if it has none. */
MY_GAME_API()
global_f void*
ConfigGet(config_t *config, u32 category);

/** The Engine defaults (strings in the config's table). */
global_f void
ConfigEngineDefaults(config_t *config, engine_config_t *out);

/** A category's text read on top of data (warnings: fields it does not have). False (error says why) if it is not a config of that
 * category; data is then half read: read into a copy. */
global_f b32
ConfigReadText(config_t *config, u32 category, buffer_t text, void *data, char *error, u32 *out_warnings);

/** The category's struct as the text of its file. */
global_f b32
ConfigWriteText(config_t *config, u32 category, void *data, serializer_writer_t *writer);

/** What the file of a category says now: read into its file copy (defaults first) and checked; the Live fields go to the copy in use.
 * False (logged) if there is no file or it is wrong: nothing changes. */
global_f b32
ConfigLoad(config_t *config, u32 category, arena_t *scratch_arena);

/** The Live fields of a category's file copy go to the copy in use (the Restart ones wait for the next start). */
global_f void
ConfigApplyLive(config_t *config, u32 category);

/** Engine thread, every frame: every CONFIG_WATCH_SECONDS, a file whose date changed is read again (ConfigLoad: its Live fields are
 * used at once). True if one was. */
global_f b32
ConfigUpdate(config_t *config, f32 dt, arena_t *scratch_arena);

/** The file copy of a category to its file. False (logged) if it could not be written. */
global_f b32
ConfigSave(config_t *config, u32 category, arena_t *scratch_arena);

/** A category's table of fields found in its reflected struct: where each one is and its type. False (logged) if a path is not in
 * the struct, or is not a number, a bool or a string. */
global_f b32
ConfigFindFields(config_category_t *category, config_field_desc_t *table, u32 count);

/** Every field of data within its range (logged when one is not). */
global_f void
ConfigClamp(config_t *config, u32 category, void *data);

/** The fields of the command line that were given, on top of data (Engine). */
global_f void
ConfigApplyCommandLine(config_t *config, engine_config_t *data);

/** A category's field by its path ("memory.renderer"), 0 if it has none. */
global_f config_field_t*
ConfigFindField(config_t *config, u32 category, char *path);

/** A u32 field of the values in use by its path; fallback (logged) if there is none. */
global_f u32
ConfigU32(config_t *config, u32 category, char *path, u32 fallback);

/** The engine's sandbox table (memory_manager.h) with the sizes of the Engine config: k_memory_sandboxes, each memory.* field on its
 * sandbox (k_config_sandboxes), and the ones its limits need at least (raised, logged). out: enum_memory_sandbox_num rows. */
global_f void
ConfigSandboxes(config_t *config, memory_sandbox_desc_t *out);

/** The path of the first level the configuration says (game.start_level). False (logged) if it does not fit. */
global_f b32
ConfigStartLevelPath(config_t *config, char *out, u32 capacity);

/** A field whose value in the file is not the one in use: it waits for the next start (Restart). */
global_f b32
ConfigFieldPending(config_t *config, u32 category, u32 field);
