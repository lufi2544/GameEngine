/* date = December 19th 2026 */

/* What the tests need from the operating system that the engine does not (platform.h has the rest). The same rule as the
 * engine: the tests never call Windows or macOS directly, only these, and each platform has its file
 * (tests_platform_windows.cpp, tests_platform_macos.mm). Test code only: the engine knows nothing about it. */

// TESTS_PROGRAM(name), in each platform's file: an executable of bin/ to launch (PlatformProcessStart). "engine.exe" on
// Windows, "./engine" on macOS (a name without a folder would be looked for in the PATH there, not here).
// TESTS_LIBRARY(name): a library of bin/ ("test_game_a.dll", "test_game_a.dylib"), from the project's saved/ (the working folder).
#define TESTS_PROJECT "projectphoenix" // the one whose content the tests read (project.h)
#define TESTS_LIBRARY(name) "../../../bin/" name PLATFORM_LIBRARY_EXTENSION

/** Inside a loop that waits for another thread: tells the CPU (it saves power and lets the other core of the pair run). */
static void
TestsSpinPause();

/** Removes an empty folder. False if it is not there, or not empty. */
static b32
TestsRemoveDirectory(char *path);

/* Somebody has the file and does not let it be replaced, deleted or copied (an editor, an antivirus...). */
struct tests_file_block_t;

static b32
TestsBlockFile(char *path, tests_file_block_t *out);

static void
TestsUnblockFile(tests_file_block_t *block);

/** The whole file, read as a text editor does while another program still writes it (the log). Returns its size, or
 * capacity + 1 if it did not fit; 0 if it could not be opened. */
static u32
TestsReadFileBeingWritten(char *path, char *dest, u32 capacity);

/** Asks a process to close, as the X of its window does. False while it has no window yet (try again). */
static b32
TestsAskToClose(platform_process_t *process);
