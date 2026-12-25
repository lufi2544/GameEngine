/* date = December 25th 2026 */

/* A project: a game with its own folder in projects/, that the engine opens by the folder's name (--project projectphoenix).
 *
 *     projects/projectphoenix/
 *         projectphoenix.project   what it is called and its code (project_file_t)
 *         data/             its assets, levels and configuration ("../data/..." in every path saved)
 *         saved/            what running it leaves: logs, screenshots, traces. The working folder (paths.h). Not in git
 *
 * No path that is saved says the project's folder, so renaming one breaks nothing. Without a project the editor shows the list of them
 * (project_selector.h). The cooked game has none: its pack is the project.
 *
 * Its texts are of the string table given: read before the configuration, which is inside the project. */

#define PROJECT_FILE_EXTENSION ".project"
#define PROJECT_FILE_VERSION   1
#define PROJECT_FOLDER_MAX     48 // a folder's name, with its 0
#define PROJECT_STRINGS_MEMORY Megabyte(1) // EngineMain: the string table of the projects' files

#define PROJECT_NAME_MAX       64 // what is typed for a new one, with its 0
#define PROJECTS_MAX           64 // in the list
#define PROJECT_OPEN_FILE      "open.lock" // in saved/: kept open while the project is

MY_STRUCT()
struct project_file_t
{
	MY_PROPERTY()
	name_t name; // the game's: the window's, and the cooked game's

	MY_PROPERTY()
	name_t library; // its code: a library of bin/, without its extension (each platform adds its own)
};

struct project_t
{
	char folder[PROJECT_FOLDER_MAX];  // in projects/
	char path[PLATFORM_MAX_PATH];     // its .project
	project_file_t file;
	char error[SERIALIZER_ERROR_MAX]; // why it cannot be opened; "" = it can
};

/** Whether a folder in projects/ can be called this: letters, numbers, '_' and '-', and it fits. */
global_f b32
ProjectFolderIsValid(char *folder);

/** The .project (the first one) of a folder of projects/. False, with why in out->error, if there is none or it does not read. */
global_f b32
ProjectRead(project_t *out, string_table_t *string_table, char *folder);

/** Writes project->file in project->path. False (logged) if it cannot. */
global_f b32
ProjectSave(project_t *project);

/** From here on this is the project in use: its folder is where the relative paths start (PathsSetProject). */
global_f b32
ProjectUse(project_t *project);

/** Every folder of projects/ with a .project, by folder: also the ones that do not read, with why. From the arena; 0 (logged) without room. */
global_f project_t*
ProjectsFind(arena_t *arena, string_table_t *string_table, u32 *out_count);

/** The project is in use from now until this process ends, however it does: nobody renames it meanwhile. Best effort: a second one that has it
 * open too does not count. */
global_f void
ProjectKeepOpen(project_t *project);

/** Whether an engine or an editor has it open. */
global_f b32
ProjectIsOpen(char *folder);

/** The folder a project with this name goes in: its letters in lower case and its numbers, '_' for the rest ("My game!", my_game). False if
 * nothing is left or it does not fit. out: PROJECT_FOLDER_MAX. */
global_f b32
ProjectFolderFromName(char *name, char *out);

#if WITH_EDITOR

// Where the template says this, in its code and in the names of its files, goes the project's folder.
#define PROJECT_TEMPLATE_WORD          "new_project"
#define PROJECT_TEMPLATE_WORD_CAPITALS "NEW_PROJECT"

/** A new project with this name, from the one that comes with the editor (data/editor/new_project/): its level, its configuration and its code,
 * with its name where that one says new_project (my_game.cpp, MY_GAME_API). Its folder starts with a letter: the code is called like it.
 * All of it or nothing, and never over a folder that is there. False: why, in out->error. */
global_f b32
ProjectCreate(project_t *out, string_table_t *string_table, char *name);

/** Another name for a project, and the folder that goes with it. All or nothing, and not while it is open. False: why, in error
 * (SERIALIZER_ERROR_MAX), and it stays as it was. Its library is still the one it had: it is what is built. */
global_f b32
ProjectRename(project_t *project, string_table_t *string_table, char *name, char *error);

#endif // WITH_EDITOR

/** The library with the game's code: the one of --game, or the project's (0 = the cooked game's, next to it). out, or 0 (logged) if it does
 * not fit. */
global_f char*
ProjectLibraryPath(project_t *project, char *out, u32 capacity);
