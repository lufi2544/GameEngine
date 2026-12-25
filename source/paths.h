/* date = December 19th 2026 */

/* Where things are, like Unreal's FPaths: a function per folder (AssetsDir(), LogsDir()...) instead of paths written by hand.
 * Each one gives its path relative to bin/, ending in '/'. They hold because PathsInit puts the working folder in the
 * executable's at start, wherever the engine was opened from (Finder, another terminal, a debugger). The same on every
 * platform: from the OS only PlatformExecutablePath, PlatformSetWorkingDirectory and PLATFORM_SHADERS_FOLDER (platform.h).
 * No memory: literals and the caller's buffers. Works from the first line of main, before there is any. Plan:
 * ../plans/paths.md. */

/** First in main: the working folder is the executable's (bin/). False (logged) if it could not be: relative paths then start
 * where the process was opened. */
global_f b32
PathsInit();

global_f char* EngineDir();        // engine/: the build scripts
global_f char* BinDir();           // the executables: the working folder
global_f char* AssetsDir();        // data/: the content (with the project pipeline, the project's)
global_f char* LevelsDir();        // where new levels go
global_f char* ActorsDir();        // where new actor types go
global_f char* AddonsDir();        // where what is painted goes
global_f char* AnimationsDir();    // where new animations go
global_f char* WidgetsDir();       // where new widgets go (the widget tool)
global_f char* BlueprintsDir();    // where the ones made for an actor go
global_f char* ShadersDir();       // this renderer's shaders
global_f char* EngineContentDir(); // the engine's own files (its fonts, its icon)
global_f char* EditorContentDir(); // the editor's own files (its fonts)
global_f char* LogsDir();
global_f char* ScreenshotsDir();
global_f char* TracesDir();
global_f char* LoadedDir();        // the copies of the game's library that are loaded (hot reload)

/* The game's folders: the configuration says where (game.dir in engine.config), so they hold from ConfigBoot on; asked before, it is a
 * mistake of the programmer (assert). Relative to bin/, ending in '/'. */
global_f char* GameDir();          // the game's folder
global_f char* GameAssetDir();     // where its assets are, and new ones go (a dialog made in the Data Asset Inspector): in GameDir()

/** What the executable is called, without its extension ("engine"; the cooked game's, its title: "Block 24"). "" before PathsInit. */
global_f char* PathsExecutableName();

/** The logs, screenshots and traces go to this folder from now on (made if it is not there), instead of next to the program: the cooked
 * game, whose own folder is not written. False (logged): they stay where they were. */
global_f b32
PathsSetUserDir(char *dir);

/** What GameDir() is (ConfigBoot calls it): copied, with a '/' at the end if it has none. Too long or empty: logged, and AssetsDir(). */
global_f void
PathsSetGameDir(char *dir);

/** dir + relative into out ("../data/" + "textures/crate.png"), with a '/' between them if dir does not end with one ("" stays
 * ""): out, or 0 (logged) if it does not fit. */
global_f char*
PathsJoin(char *out, u32 capacity, char *dir, char *relative);

/** The first file of folder that is not there yet of "<prefix>000<extension>", "<prefix>001<extension>"... ("shot_", ".png"): out, or 0
 * (logged) if the 1000 are taken or it does not fit. The folder is made if it is not there. */
global_f char*
PathsNextFreeName(char *out, u32 capacity, char *folder, char *prefix, char *extension);

/** The whole path of a relative one (from bin/), with its "." and ".." resolved: to start a process or to show it. An absolute
 * one stays as it is. out, or 0 (logged) if it does not fit or the executable's folder is not known. */
global_f char*
PathsAbsolute(char *out, u32 capacity, char *path);
