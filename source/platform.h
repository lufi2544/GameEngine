/* date = January 22nd 2026 7:52 pm */

//////// Platform related functions. This will get expaned in the platform.cpp


#ifdef _WINDOWS
#include "Windows.h"
#endif // WINDOWS


/** Called once at startup, before any other Platform* function. */
global_f void
PlatformInit();

global_f void
PlatformUpdate();


/** High resolution time in milliseconds since an arbitrary point. Only differences are meaningful. */
global_f f64
PlatformNow();


/** Sleeps the thread for roughly that time. Can overshoot ~1ms, use PlatformWaitUntil for precise waits. */
global_f void
PlatformSleep(f64 sleep_for_ms);

/** Precise wait until PlatformNow() >= target_ms: sleeps most of the time and spins the last bit. */
global_f void
PlatformWaitUntil(f64 target_ms);

///////
/// Files. Paths are relative to the working directory (bin/ when launched with run_editor.bat / run_game.bat).

#define PLATFORM_MAX_PATH 1024 // chars, with the 0

/** Creates or overwrites the file with exactly these bytes. Returns false if anything failed.
 * All or nothing: the bytes go to "<path>.tmp" first, which then replaces the file in one step. If anything fails (or
 * the process dies half way) the old file is still there, whole: a crash while saving never leaves half a scene. */
global_f b32
PlatformWriteFile(char *path, void *data, u64 size);

/** Reads the whole file into the arena. A 0 is added after the last byte (handy for text); out->size does not count it.
 * Returns false, and pushes nothing, if the file does not exist, cannot be read or does not fit in the arena. */
global_f b32
PlatformReadFile(arena_t *arena, char *path, buffer_t *out);

global_f b32
PlatformFileExists(const char *path);

/** Creates one directory (not the whole chain). Returns true if it exists afterwards. */
global_f b32
PlatformCreateDirectory(const char *path);

///////
/// Platform Event signal

struct platform_event_t;

global_f platform_event_t*
PlatformEventCreate(arena_t *arena);

global_f void 
PlatformEventWait(platform_event_t *event);


global_f void
PlatformEventSignal(platform_event_t *event);


global_f void
PlatformMemoryBarrier();

///////
/// Atomics. All of them are full memory barriers: writes done before them are visible to the
/// other thread before the atomic value itself.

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
