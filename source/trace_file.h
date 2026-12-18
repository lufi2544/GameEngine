/* date = December 18th 2026 */

/* A recording (trace.h) in a .trace file, and back. Binary, with a version:
 *
 *     trace_file_header_t
 *     trace_file_name_t   x name_count       only the names that were called
 *     trace_file_thread_t x thread_count
 *     trace_event_t       x the event_count of each thread, one thread after the other
 *
 * Fixed sizes, no pointers, little endian (every CPU the game runs on) and with the speed of the clock it was measured
 * with: one recorded on a Mac opens on Windows, and the other way round. Change any of it = TRACE_FILE_VERSION + 1. */

#define TRACE_FILE_VERSION    2 // 2: counters and what the GPU did. The rest is the same, so a 1 is read too
#define TRACE_FILE_OLDEST     1
#define TRACE_FILE_MAGIC      0x45434152545F594Dull // "MY_TRACE"
#define TRACE_FILE_EXTENSION  ".trace"
#define TRACE_FOLDER          "../traces" // relative to bin/
#define TRACE_PATH_MAX        260

struct trace_file_header_t
{
	u64 magic;
	u32 version;
	u32 platform;      // enum_platform it was recorded on
	u64 cpu_frequency; // ticks per second of trace_event_t::begin and end
	u64 begin;         // of the recording, in those ticks
	u64 end;
	u32 b_release;     // the build: times of a debug one say little
	u32 name_count;
	u32 thread_count;
	u32 event_size;    // sizeof(trace_event_t)
};

struct trace_file_name_t
{
	u32 index; // trace_event_t::name
	u32 unused;
	char text[TRACE_NAME_MAX];
};

struct trace_file_thread_t
{
	char name[TRACE_THREAD_NAME_MAX];
	u32 event_count;
	u32 unused;
};

/* A file read: everything points into the memory it was read to. */
struct trace_file_t
{
	trace_file_header_t *header;
	char *names[TRACE_MAX_NAMES]; // by trace_event_t::name, 0 = not in the file
	trace_file_thread_t *threads;
	trace_event_t *events[TRACE_MAX_THREADS]; // of each thread, in the order they ended
};

/** The last recording (after StopTrace) to path, whole or not at all. False (logged) if it could not be written. */
global_f b32
TraceFileWrite(char *path);

/** Reads and checks all of it: whoever uses it can trust every index and every time. False: *reason says why, and nothing
 * stays in the arena. */
global_f b32
TraceFileRead(arena_t *arena, char *path, trace_file_t *out, char **reason);
