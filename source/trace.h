/* date = December 18th 2026 */

/* Telemetry: how long each function takes, in every frame and thread.
 *
 *     global_f void RenderMeshes(...)
 *     {
 *         TRACE(RenderMeshes);          // from here to the end of the scope, shown with this name
 *         ...
 *
 *     TRACE_FUNCTION();                 // named like the function
 *     TRACE_BANDWIDTH(LoadMesh, bytes); // and how many bytes it works on: the tool shows GB/s
 *     TRACE_WAIT(WaitForRender);        // the thread waits here, it does not work
 *     TRACE_FRAME(frame_number);        // a whole frame of this thread
 *     TRACE_COUNTER(Actors, count);     // not a time: how many there are in this frame
 *
 * F9 (or --trace <path>) records: StartTrace ... StopTrace, then TraceFileWrite (trace_file.h). The tool that shows the
 * file is telemetry.h. While nobody records, a TRACE is one `if`.
 *
 * From the profiler of ComputerEnhance: the block that measures its scope, its parent, __COUNTER__ to give every
 * TRACE its number when compiling. That one added up the time of each function; this one keeps every call, because a total does not
 * say in which frame it was. The adding up is done later, by the tool.
 *
 * Threads: each one writes only in its own buffer, without locks. An event is never touched once event_count says it
 * is there, so it can be saved while the other threads go on. A new recording does not empty the buffers of the others
 * either: each thread sees that `recording` changed and empties its own. */

#include "trace_scope.h"

#define TRACE_MAX_THREADS     4
#define TRACE_THREAD_NAME_MAX 32
#define TRACE_THREAD_ENGINE   "Engine" // the thread whose frames are the frames of the tool
#define TRACE_THREAD_RENDER   "Render"
#define TRACE_THREAD_GPU      "GPU"        // not a thread: the render thread writes here what the GPU says it took
#define TRACE_THREAD_GPU_ID   0xFFFFFFFF   // trace_thread_t::id, no thread of the OS has it

/* One call. Written as it is in the .trace file: fixed sizes, no pointers. */
struct trace_event_t
{
	u64 begin; // PlatformCPUTimer
	u64 end;
	u32 value; // bytes it worked on (0 = not said); of a Frame, its number; of a Counter, what it counts
	u16 name;  // index in the names
	u8 depth;  // how many TRACEs it is inside of, in its thread (255 = that or more)
	u8 kind;   // enum_trace_kind
};
static_assert(sizeof(trace_event_t) == 24, "trace_event_t goes to the file as it is");

/* 15 MB for each thread: ~90 seconds with 60 TRACEs per frame at 120 FPS. With the 4 threads full the file still fits in
 * the sandbox it came from, which is where the tool reads it. */
#define TRACE_EVENTS_PER_THREAD ((u32)(Megabyte(15) / sizeof(trace_event_t)))

struct trace_thread_t
{
	volatile u32 id;          // PlatformThreadId, 0 = free. Written last: the rest is ready
	char name[TRACE_THREAD_NAME_MAX];
	trace_event_t *events;    // in the order they ENDED: what a function calls goes before it
	volatile u32 event_count; // written by its thread, after the event
	volatile u32 session;     // the recording the events are from
	u32 depth;
};

struct trace_t
{
	volatile u32 recording;   // the number of the recording under way, 0 = none. All a TRACE reads while nobody records
	u32 last_session;
	volatile b32 b_full;      // a thread ran out of room: somebody has to stop it (the engine does, every frame)
	b32 b_ready;              // TraceInit

	trace_thread_t threads[TRACE_MAX_THREADS];
	volatile s32 thread_count;
	u32 events_per_thread;

	char *names[TRACE_MAX_NAMES]; // 0 = not called yet
	char game_names[TRACE_MAX_NAMES - TRACE_GAME_FIRST_NAME][TRACE_NAME_MAX]; // copies: the DLL's go away with it

	// Both clocks at the start and at the end of the last recording: how fast the CPU's goes comes out of them.
	u64 begin_cpu;
	u64 begin_os;
	u64 end_cpu;
	u64 cpu_frequency; // ticks per second
};

global trace_t g_trace;

/** Takes the threads' buffers from the arena, as big as they fit up to TRACE_EVENTS_PER_THREAD. */
global_f void
TraceInit(arena_t *arena);

/** The name of the calling thread. Without it, "Thread <n>" from its first TRACE on. */
global_f void
TraceNameThread(char *name);

/** Starts recording, from nothing. False if it already was, or there is no memory (TraceInit). */
global_f b32
StartTrace();

/** Stops. What was recorded stays until the next StartTrace. False if nobody was recording. */
global_f b32
StopTrace();

/** The events of a thread that are of the last recording: how many, and where. They can be read while it goes on. */
global_f u32
TraceThreadEvents(trace_thread_t *thread, trace_event_t **out_events);

/** The names of the game's TRACEs are forgotten: new code (a reload) has other ones in the same numbers. Not while
 * recording. */
global_f void
TraceForgetGameNames();

/** How fast the CPU's clock goes (ticks per second), measured from the start of the recording to now. StopTrace leaves the
 * exact one in g_trace.cpu_frequency. */
global_f f64
TraceCPUFrequencySoFar();

/** A call that was not measured by a TRACE of this thread: what the GPU did. `thread` is TRACE_THREAD_GPU_ID, and only one
 * thread may write to it. In the order they ended. Nothing happens if `session` is not being recorded any more. */
global_f void
TraceAddEvent(u32 thread_id, char *thread_name, u32 session, u32 name, char *text, trace_event_t event);

/** What TRACE_COUNTER does, for a name that is in a table: TRACE_NAME(text) gives its two first parameters. */
global_f void
TraceCounter(u32 name, char *text, u64 value);

/** What the macros do, through trace_scope_t. */
MY_GAME_API()
global_f void
TraceBegin(trace_scope_data_t *scope, u32 name, char *text, u64 value, u32 kind);

MY_GAME_API()
global_f void
TraceEnd(trace_scope_data_t *scope);

struct trace_scope_t
{
	trace_scope_data_t data;

	trace_scope_t(u32 name, char *text, u64 value, u32 kind)
	{
		data.thread = 0;
		if(g_trace.recording)
		{
			TraceBegin(&data, name, text, value, kind);
		}
	}

	~trace_scope_t()
	{
		if(data.thread)
		{
			TraceEnd(&data);
		}
	}
};

// + 1: the name 0 is nobody's.
#define TRACE_SCOPE(text, value, kind) \
	trace_scope_t TRACE_JOIN(trace_scope_, __LINE__)(__COUNTER__ + 1, (char*)(text), (value), (kind))

#define TRACE(Name)                  TRACE_SCOPE(#Name, 0, TraceKind_Work)
#define TRACE_FUNCTION()             TRACE_SCOPE(__FUNCTION__, 0, TraceKind_Work)
#define TRACE_BANDWIDTH(Name, Bytes) TRACE_SCOPE(#Name, (Bytes), TraceKind_Work)
#define TRACE_WAIT(Name)             TRACE_SCOPE(#Name, 0, TraceKind_Wait)
#define TRACE_FRAME(Number)          TRACE_SCOPE("Frame", (Number), TraceKind_Frame)

// A number and its text, for a function that takes both.
#define TRACE_NAME(text)             (__COUNTER__ + 1), (char*)(text)
#define TRACE_COUNTER(Name, Value)   TraceCounter(TRACE_NAME(#Name), (Value))

// After the last TRACE of the engine (cpp_includes.h).
#define TRACE_CHECK_NAMES() static_assert(__COUNTER__ < TRACE_GAME_FIRST_NAME, "More TRACEs than names: raise TRACE_MAX_NAMES")
