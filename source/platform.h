/* date = January 22nd 2026 7:52 pm */

//////// Platform related functions. This will get expaned in the platform.cpp


#ifdef _WINDOWS
#include "Windows.h"
#endif // WINDOWS

/* What changes with the platform in names and commands: the common code never writes ".exe", ".dll", "\r\n" or "cmd"
 * itself (always.md). Each platform defines all of them.
 *   PLATFORM_EXE(name)          an executable of bin/ by its name: PLATFORM_EXE("engine")
 *   PLATFORM_LIBRARY_EXTENSION  of a library loaded while running (the game)
 *   PLATFORM_LINE_END           how the lines of a text file the user reads end (the log)
 *   PLATFORM_RENDER_DEVICES     what --device accepts
 *   PLATFORM_BUILD_GAME_COMMAND the command that builds only a project's library, from engine/, in this mode: a format with %s, the project's folder
 *   PLATFORM_COOK_COMMAND       the one that cooks a project with the editor there is (it may be running): the same %s
 *   PLATFORM_COOKED_GAME        what the cook leaves, from engine/: a format with %s, the program's name
 *   PLATFORM_PACK_FILE          the cooked game's content (content.h), from the executable's folder
 *   PLATFORM_SHADERS_FOLDER     where this renderer's shaders are, under data/ (paths.h, ShadersDir) */
#ifdef _WINDOWS
#define PLATFORM_EXE(name)          name ".exe"
#define PLATFORM_LIBRARY_EXTENSION  ".dll"
#define PLATFORM_LINE_END           "\r\n"
#define PLATFORM_RENDER_DEVICES     "hardware|warp" // --device: the GPU, or WARP (D3D11 in software)
// The variable emptied: if whoever started the engine has it set, cmd does not run what is in the current folder.
#define PLATFORM_BUILD_GAME_COMMAND(mode) "cmd /c \"set NoDefaultCurrentDirectoryInExePath=&& .\\scripts\\build.bat dll " mode " %s\""
#define PLATFORM_COOK_COMMAND       "cmd /c \"set NoDefaultCurrentDirectoryInExePath=&& .\\scripts\\cook.bat %s --no-editor-build\""
#define PLATFORM_COOKED_GAME        "cooked/windows/%s"
#define PLATFORM_PACK_FILE          "game.pack"     // next to the .exe
#define PLATFORM_SHADERS_FOLDER     ""              // the .hlsl, in data/ itself
#endif // _WINDOWS

#ifdef _APPLE
#define PLATFORM_EXE(name)          name
#define PLATFORM_LIBRARY_EXTENSION  ".dylib"
#define PLATFORM_LINE_END           "\n"
#define PLATFORM_RENDER_DEVICES     "hardware"      // --device: only the GPU, macOS has no software renderer
#define PLATFORM_BUILD_GAME_COMMAND(mode) "./scripts/build.sh dll " mode " %s"
#define PLATFORM_COOK_COMMAND       "./scripts/cook.sh %s --no-editor-build"
#define PLATFORM_COOKED_GAME        "cooked/macos/%s.app"
#define PLATFORM_PACK_FILE          "../Resources/game.pack" // in the .app
#define PLATFORM_SHADERS_FOLDER     "metal/"        // the .metal, in data/metal/
#endif // _APPLE


/** Called once at startup, before any other Platform* function. */
global_f void
PlatformInit();

global_f void
PlatformUpdate();


/** High resolution time in milliseconds since an arbitrary point. Only differences are meaningful. */
global_f f64
PlatformNow();


///////
/// The clocks of the telemetry (trace.h). Two: the CPU's is cheap to read and fine, but nobody says how fast it goes;
/// the OS's has a known speed. Read both twice and the first one's speed comes out.

/** The CPU's own counter: always the same speed (not the one the CPU runs at), the same in every thread. */
global_f u64
PlatformCPUTimer();

global_f u64
PlatformOSTimer();

/** Ticks per second of PlatformOSTimer. */
global_f u64
PlatformOSTimerFrequency();

/** The calling thread's number, never 0, unique among the ones running. Cheap: the telemetry asks in every call. */
global_f u32
PlatformThreadId();

/** Where this build runs. Written in files that travel from one to another (.trace): do not change the numbers. */
enum enum_platform
{
	Platform_Unknown = 0,
	Platform_Windows = 1,
	Platform_MacOS = 2,
	Platform_Linux = 3,
};

global_f u32
PlatformCurrent();

/** Sleeps the thread for roughly that time. Can overshoot ~1ms, use PlatformWaitUntil for precise waits. */
global_f void
PlatformSleep(f64 sleep_for_ms);

/** Precise wait until PlatformNow() >= target_ms: sleeps most of the time and spins the last bit. */
global_f void
PlatformWaitUntil(f64 target_ms);

///////
/// Files. Paths are relative to the working directory: bin/, wherever the program was opened from (PathsInit, paths.h).

#define PLATFORM_MAX_PATH 1024 // chars, with the 0

/** Creates or overwrites the file with exactly these bytes. Returns false if anything failed.
 * All or nothing: the bytes go to "<path>.tmp" first, which then replaces the file in one step. If anything fails (or
 * the process dies half way) the old file is still there, whole: a crash while saving never leaves half a level. */
global_f b32
PlatformWriteFile(char *path, void *data, u64 size);

/** Reads the whole file into the arena. A 0 is added after the last byte (handy for text); out->size does not count it.
 * Returns false, and pushes nothing, if the file does not exist, cannot be read or does not fit in the arena. */
global_f b32
PlatformReadFile(arena_t *arena, char *path, buffer_t *out);

/** The whole file in memory, only to read: the OS brings each part when it is looked at. Until PlatformUnmapFile. False if it does not
 * exist, is empty or cannot be. */
global_f b32
PlatformMapFile(char *path, buffer_t *out);

global_f void
PlatformUnmapFile(buffer_t *file);

global_f b32
PlatformFileExists(const char *path);

/** from becomes to, in place of the file that had that name. False if from does not exist or somebody is using either. */
global_f b32
PlatformRenameFile(char *from, char *to);

/** A copy of from at to, over the file that had that name. False if from does not exist or to is in use. */
global_f b32
PlatformCopyFile(char *from, char *to);

/** False if it does not exist or somebody is using it (a library that is loaded). */
global_f b32
PlatformDeleteFile(char *path);

/** The OS's code for why the last call of this thread failed, for the log. Right after the failure. */
global_f u32
PlatformLastError();

/** When the file was last written, in the OS's units: only for comparing two of them (has it changed?). False if the
 * file does not exist. */
global_f b32
PlatformFileWriteTime(char *path, u64 *out_time);

/** How many bytes it has. False if it does not exist. */
global_f b32
PlatformFileSize(char *path, u64 *out_size);

/* A file that is written a piece at a time, always at its end (the log). Each append is one call to the OS: whole even
 * with several threads, and safe there if the program crashes right after. Others can read it meanwhile, not write it. */
struct platform_append_file_t
{
	void *handle; // 0 = not open
};

/** A new empty file, over the one there was; with previous, that one is kept there first. False (without a log: this is what the log uses) if it
 * cannot: another one running has it open, and then nothing is touched. */
global_f b32
PlatformAppendFileOpen(char *path, platform_append_file_t *out, char *previous = 0);

/** False if not all of it was written (disk full), or it is not open. */
global_f b32
PlatformAppendFileWrite(platform_append_file_t *file, void *data, u32 size);

global_f void
PlatformAppendFileClose(platform_append_file_t *file);

/** The time of the user's clock. */
struct platform_clock_t
{
	u32 hour;
	u32 minute;
	u32 second;
	u32 millisecond;
};

global_f platform_clock_t
PlatformClock();

/** The text to the clipboard, in place of what it had: Ctrl+V pastes it in any program. */
global_f b32
PlatformSetClipboardText(char *text, u32 length);

/** Opens the system's file browser (Explorer, Finder) with this file or folder selected. */
global_f b32
PlatformShowInFolder(char *path);

/** Opens this file with the program the system has for its kind (a .txt: Notepad, TextEdit). False if it does not exist. */
global_f b32
PlatformOpenFile(char *path);

/** Creates one directory (not the whole chain). Returns true if it exists afterwards. */
global_f b32
PlatformCreateDirectory(const char *path);

struct platform_directory_entry_t
{
	char *name;       // just the name ("crate.png"), 0 terminated, in the arena
	b32 b_directory;
};

struct platform_directory_list_t
{
	platform_directory_entry_t *entries; // in the arena, by name without caring for capitals (NTFS's order: macOS sorts them the same)
	u32 count;
};

/** What a directory holds (files and directories, without "." and ".."), not what is inside its directories: the
 * caller goes down if it wants to. Returns false, and pushes nothing, if the directory does not exist or does not
 * fit in the arena. */
global_f b32
PlatformListDirectory(arena_t *arena, char *path, platform_directory_list_t *out);

///////
/// Libraries (a DLL on Windows): code loaded while the program runs. The game is one (game_module.h).

struct platform_library_t; // what the OS gives, never looked into

/** 0 if it does not exist or is not a library this program can load. */
global_f platform_library_t*
PlatformLibraryLoad(char *path);

/** A function the library exports by that name (extern "C", __declspec(dllexport)), 0 if it has none. */
global_f void*
PlatformLibraryFunction(platform_library_t *library, char *name);

/** Its code is gone after this: nothing may point into it (functions, constant data). */
global_f void
PlatformLibraryUnload(platform_library_t *library);

/** The program that is running, whole (to run it again: a tool in its own window; where it is: paths.h). False if it does not
 * fit. */
global_f b32
PlatformExecutablePath(char *out_path, u32 capacity);

/** The folder where the user's programs keep what they write, without a '/' at its end: %LOCALAPPDATA% on Windows, ~/Library/Application
 * Support on macOS. False if it is not known or does not fit. */
global_f b32
PlatformUserDir(char *out_path, u32 capacity);

/** A message of the system with an OK, and waits for it: for when there is no window to say it in (the game cannot start). */
global_f void
PlatformShowMessage(char *title, char *text);

/** The process' working folder from now on (relative paths start there). False (logged) if it is not a folder. paths.h puts it
 * in the executable's folder at start. */
global_f b32
PlatformSetWorkingDirectory(char *path);

/** This process' number, unique among the ones running: for files that two instances must not share. */
global_f u32
PlatformProcessId();

///////
/// Processes: run another program without waiting for it (the editor builds game.dll with build.bat).

struct platform_process_t; // what the OS gives, never looked into

/** Runs command_line (program and arguments, as typed in a console) in working_dir, without a window. What it
 * writes (output and errors) goes to output_path, overwritten. 0 if it could not start; the reason is in the log. */
global_f platform_process_t*
PlatformProcessStart(char *command_line, char *working_dir, char *output_path);

/** Never waits. True once it has finished, with its exit code. */
global_f b32
PlatformProcessPoll(platform_process_t *process, u32 *out_exit_code);

/** Ends it now, without asking (a test that does not quit in time). It still has to be polled or closed. */
global_f void
PlatformProcessKill(platform_process_t *process);

/** Forgets it (it keeps running if it has not finished). */
global_f void
PlatformProcessClose(platform_process_t *process);

///////
/// Fonts: the operating system turns the letters of a font file (TTF/OTF) into small grey images. Only that: where
/// they go and how text is drawn is common code (font.h). Windows: GDI. macOS (later): CoreText.

/** One letter as the OS drew it. Pixels, y grows down. */
struct platform_glyph_t
{
	s32 offset_x;  // from the pen position to the left edge of the image
	s32 offset_y;  // from the baseline to the top edge of the image (negative: above the baseline)
	u32 width;     // 0 for letters with nothing to draw (space)
	u32 height;
	f32 advance;   // how far the pen moves after this letter
	u8 *coverage;  // width * height, rows top to bottom: how much of each pixel the letter covers, 0..255
};

struct platform_font_t
{
	f32 ascent;       // from the top of a line to the baseline
	f32 line_height;  // from one line to the next
	platform_glyph_t *glyphs; // char_count, glyphs[idx] is the character first_char + idx
	u32 glyph_count;
};

/** Draws the characters first_char .. first_char + char_count - 1 of a font file, whole in memory (path: only for the
 * log), its em at pixel_size pixels, antialiased. family_name: the name inside the file ("Inter"); Windows needs it to pick the font. Everything
 * goes in the arena. False (with a log) if the file does not load or is not that family: the caller falls back. */
global_f b32
PlatformRasterizeFont(arena_t *arena, buffer_t file, char *path, char *family_name, u32 pixel_size, u32 first_char, u32 char_count,
                      platform_font_t *out);

///////
/// Platform Event signal

struct platform_event_t;

global_f platform_event_t*
PlatformEventCreate(arena_t *arena);

global_f void 
PlatformEventWait(platform_event_t *event);


global_f void
PlatformEventSignal(platform_event_t *event);


///////
/// Atomics. All of them are full memory barriers: writes done before them are visible to the
/// other thread before the atomic value itself.

/** One thread writes, others read, and nobody needs to know who was first: much cheaper than the ones below. What was
 * written before the store is seen by whoever loads the new value. */
global_f void
PlatformStoreRelease(volatile u32 *target, u32 value);

global_f u32
PlatformLoadAcquire(volatile u32 *value);

/** Returns the new value. */
global_f s32
PlatformAtomicIncrement(volatile s32 *value);

/** Returns the new value. */
global_f s32
PlatformAtomicDecrement(volatile s32 *value);

/** Writes new_value and returns the previous one. */
global_f s32
PlatformAtomicExchange(volatile s32 *target, s32 new_value);

/** Writes new_value only if *target == expected. Returns the previous value (== expected on success). */
global_f s32
PlatformAtomicCompareExchange(volatile s32 *target, s32 new_value, s32 expected);

global_f s32
PlatformAtomicLoad(volatile s32 *value);

/** 64 bit versions: two 32 bit values that must always be read together (an id and the frame it belongs to)
 * travel packed in one. Writes new_value and returns the previous one. */
global_f s64
PlatformAtomicExchange64(volatile s64 *target, s64 new_value);

global_f s64
PlatformAtomicLoad64(volatile s64 *value);
