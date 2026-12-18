/* date = December 18th 2026 */

/* The telemetry tool: shows the .trace files that trace.h records. It is editor.exe in another process (--tool telemetry),
 * with its own window: no level, no game, only this UI. The editor opens it (Tools > Telemetry).
 *
 *   - top: the file (the newest at the start), and what it is;
 *   - a bar per frame: grey what the frame lasted, in colour what the busiest thread worked. A click picks a frame, also
 *     the left and right arrows;
 *   - the timeline of that frame: a block per thread, and in it what each function calls goes under it. Wheel: zoom,
 *     drag: move, F: the whole frame again, click: that function marked everywhere;
 *   - the functions of that frame added up.
 *
 * A frame is the engine thread's and the render thread's of the same number. The render thread draws it while the
 * engine is already in the next one: that is why they are not one over the other. */

#if WITH_EDITOR

#define TELEMETRY_MAX_FILES    256
#define TELEMETRY_FILE_NAME_MAX 64
#define TELEMETRY_MAX_FRAMES   16384 // more than two minutes at 120 FPS; of a longer one, the first ones
#define TELEMETRY_MAX_STATS    256   // different functions in a frame
#define TELEMETRY_MAX_ROWS     24    // levels of calls shown for a thread
#define TELEMETRY_MAX_BARS     2500  // of the timeline, in a UI frame
#define TELEMETRY_MAX_LETTERS  1500  // in those bars

struct telemetry_file_t
{
	char name[TELEMETRY_FILE_NAME_MAX];
	u64 write_time;
};

/* What one thread did in a frame. */
struct telemetry_frame_thread_t
{
	u32 first_event;         // its events: from this one
	u32 end_event;           // to before this one (which is the Frame itself). 0 = this thread has no such frame
	u64 begin;
	u64 end;
	u64 wait;                // of it, waiting
};

struct telemetry_frame_t
{
	u32 number;
	telemetry_frame_thread_t threads[TRACE_MAX_THREADS];
};

/* A function in the frame picked, all its calls in a thread added up. */
struct telemetry_stat_t
{
	u32 name;
	u32 thread;
	u32 kind;   // enum_trace_kind
	u32 calls;
	u64 total;  // with what it calls. A call inside another of the same function (recursion) is not added twice
	u64 own;    // without what it calls
	u64 max;    // the longest call
	u64 bytes;
};

enum enum_telemetry_sort
{
	TelemetrySort_Own,
	TelemetrySort_Total,
	TelemetrySort_Max,
	TelemetrySort_Calls,

	TelemetrySort_Num
};

struct telemetry_t
{
	arena_t *file_memory;  // the file shown, whole
	arena_t *scratch;

	telemetry_file_t files[TELEMETRY_MAX_FILES]; // of TRACE_FOLDER, the newest first
	u32 file_count;

	trace_file_t trace;
	b32 b_loaded;
	char name[TELEMETRY_FILE_NAME_MAX]; // of the file shown
	char error[128];                    // why the last one could not be

	telemetry_frame_t *frames;          // TELEMETRY_MAX_FRAMES
	u32 frame_count;
	b32 b_frames_cut;                   // it had more
	f64 work_average_ms;
	f64 work_worst_ms;
	u32 rows[TRACE_MAX_THREADS];        // levels of calls of each thread

	u32 frame;                          // the one picked (index)
	telemetry_stat_t stats[TELEMETRY_MAX_STATS];
	u32 stat_count;
	u32 sort;                           // enum_telemetry_sort
	u32 marked_name;                    // the function marked, 0 = none

	// What the timeline shows, in ticks from the start of the recording.
	f64 view_begin;
	f64 view_end;
	f64 drag_view_begin;

	// Of the UI frame being built.
	f32 mouse_x;
	f32 mouse_y;
	b32 b_mouse_in_timeline;
	font_t *font;
	trace_event_t *hover;               // the call under the mouse, 0 = none
	u32 hover_thread;
};

/** Takes the memory for the frames from `memory`. */
global_f void
TelemetryInit(telemetry_t *telemetry, arena_t *memory, arena_t *file_memory, arena_t *scratch_arena);

/** Finds the .trace files of a folder again, the newest first. */
global_f void
TelemetryFindFiles(telemetry_t *telemetry, char *folder);

/** Shows this file, its worst frame picked. False: nothing is shown and telemetry->error says why. */
global_f b32
TelemetryOpen(telemetry_t *telemetry, char *folder, char *name);

global_f void
TelemetryPickFrame(telemetry_t *telemetry, u32 frame);

global_f f64
TelemetryMs(telemetry_t *telemetry, u64 ticks);

/** The most any thread worked (without its waits) in a frame. */
global_f u64
TelemetryFrameWork(telemetry_frame_t *frame);

/** A frame of the tool: builds its whole UI and does what it asks. */
global_f void
TelemetryUpdate(telemetry_t *telemetry, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                font_t *mono_font);

// Its functions in k_editor_tools (editor_tool.h).
global_f void
TelemetryToolInit();

global_f void
TelemetryToolUpdate(editor_tool_frame_t *frame);

#endif // WITH_EDITOR
