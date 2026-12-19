/* date = December 19th 2026 */

/* Recording telemetry (trace.h): F9, or --trace <path> for the whole run. Engine thread only. */
struct engine_trace_t
{
	char path[TRACE_PATH_MAX];       // where this recording goes, "" = the next free name in TRACE_FOLDER
	char saved_path[TRACE_PATH_MAX]; // where the last one went
	u32 started_count;               // whoever tells the user sees these change
	u32 saved_count;
	u32 failed_count;                // could not be saved, or not even started
	b32 b_was_full;                  // the last one stopped by itself: no more room
};

struct engine_t;

/** Engine thread: starts recording telemetry, to path (0 = the next free name in TRACE_FOLDER). */
global_f b32
EngineStartTrace(engine_t *engine, char *path);

/** Engine thread: stops recording and saves it: engine->trace.saved_path. False if nobody was recording, or it could
 * not be saved. */
global_f b32
EngineStopTrace(engine_t *engine);

/** Engine thread, at the end of a frame while recording: the counters of this frame (the renderer adds what it draws). */
global_f void
EngineTraceCounters(engine_t *engine);
