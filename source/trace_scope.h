/* date = December 18th 2026 */

/* What a TRACE leaves on the stack, and the limits both sides share. Alone, without the rest of trace.h (the buffers):
 * game.dll needs it too (engine_api.h, GAME_TRACE) and records through the engine. trace.h explains how it is used. */

#define TRACE_MAX_NAMES       4096 // different TRACEs. 0 = none, then the engine's, and from TRACE_GAME_FIRST_NAME the game's
#define TRACE_GAME_FIRST_NAME 2048 // each side counts its own with __COUNTER__, which starts again in the DLL
#define TRACE_NAME_MAX        48   // chars of a name in a file, with the 0

enum enum_trace_kind
{
	TraceKind_Work,
	TraceKind_Wait,  // the thread does nothing (the other thread, the screen, the 120 FPS): not counted as work
	TraceKind_Frame, // a whole frame of this thread; trace_event_t::value is its number
	TraceKind_Counter, // not a time: trace_event_t::value is how many of something there are in this frame

	TraceKind_Num
};

struct trace_thread_t;

struct trace_scope_data_t
{
	trace_thread_t *thread; // 0: nobody was recording when it began, there is nothing to end
	u64 begin;              // PlatformCPUTimer
	u32 session;            // the recording it began in
	u32 value;              // trace_event_t::value
	u16 name;
	u8 kind;                // enum_trace_kind
	u8 depth;
};

// A variable name of its own for each line.
#define TRACE_JOIN_(a, b) a##b
#define TRACE_JOIN(a, b)  TRACE_JOIN_(a, b)
