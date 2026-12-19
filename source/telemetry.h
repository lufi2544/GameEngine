/* date = December 18th 2026 */

/* The telemetry tool: shows the .trace files that trace.h records. It is editor.exe in another process (--tool telemetry),
 * with its own window: no level, no game, only this UI. The editor opens it (Tools > Telemetry).
 *
 *   - top: the file (the newest at the start), and what it is;
 *   - a bar per frame: grey what the frame lasted, in colour what the busiest thread worked, and a green mark at what the
 *     GPU took. A click picks a frame, also the left and right arrows. With a function or a counter marked, the bars are
 *     how much of it there was in each frame;
 *   - the timeline of that frame: a block per thread, and in it what each function calls goes under it. Wheel: zoom,
 *     drag: move, Shift + drag: measure, F: the whole frame again, click: that function marked everywhere;
 *   - the functions of that frame added up, and its counters.
 *
 * A frame is the engine thread's and the render thread's of the same number. The render thread draws it while the
 * engine is already in the next one: that is why they are not one over the other. */

#if WITH_EDITOR

#define TELEMETRY_MAX_FILES    256
#define TELEMETRY_FILE_NAME_MAX 64
#define TELEMETRY_MAX_FRAMES   16384 // more than two minutes at 120 FPS; of a longer one, the first ones
#define TELEMETRY_MAX_STATS    256   // different functions in a frame
#define TELEMETRY_MAX_COUNTERS 64    // different counters in a frame
#define TELEMETRY_FIND_MAX     48
#define TELEMETRY_NO_FRAME     0xFFFFFFFF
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
	u64 whole; // what it lasted: the longest of the CPU's threads
	u64 work;  // the most any thread of the CPU worked (without its waits)
	u64 gpu;   // 0 = not measured
	u64 load;  // the most of the two: the CPU and the GPU work at the same time, so the slowest one sets the pace
};

struct telemetry_counter_t
{
	u32 name;
	u32 value;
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
	u32 main_thread;                    // the one whose frames they are
	u32 gpu_thread;                     // TRACE_MAX_THREADS = the trace has no GPU
	u64 *series;                        // of what is marked, in each frame (TELEMETRY_MAX_FRAMES)
	u64 series_worst;
	f64 series_average;

	// Of the whole recording. An average hides the stutters, the others do not.
	f64 fps;
	f64 work_average_ms;
	f64 work_worst_ms;
	f64 gpu_average_ms;                 // of the frames that have it
	f64 load_median_ms;
	f64 load_worst_share_ms;            // average of the worst 1% of the frames
	u32 worst_frame;                    // the one with the most load
	u32 late_count;                     // frames over TELEMETRY_BUDGET_MS
	u64 spike_load;                     // a frame with more than this is a spike
	u32 spike_count;
	u32 rows[TRACE_MAX_THREADS];        // levels of calls of each thread

	u32 frame;                          // the one picked (index)
	telemetry_stat_t stats[TELEMETRY_MAX_STATS];
	u32 stat_count;
	telemetry_counter_t counters[TELEMETRY_MAX_COUNTERS];
	u32 counter_count;
	u32 sort;                           // enum_telemetry_sort
	char find[TELEMETRY_FIND_MAX];      // the table only shows the functions with this in their name, "" = all
	u32 marked_name;                    // the function or counter marked, 0 = none
	b32 b_marked_counter;

	// What the timeline shows, in ticks from the start of the recording.
	f64 view_begin;
	f64 view_end;
	f64 drag_view_begin;
	b32 b_measured;                     // there is a piece of it measured (Shift + drag), and from where to where
	b32 b_measuring;                    // the button is still down
	f64 measure_begin;
	f64 measure_end;

	// Of the UI frame being built.
	f32 mouse_x;
	f32 mouse_y;
	b32 b_mouse_in_timeline;
	font_t *font;
	trace_event_t *hover;               // the call under the mouse, 0 = none
	u32 hover_thread;
	u32 hover_frame;                    // the frame under the mouse in the graph, or TELEMETRY_NO_FRAME
};

// What TelemetryInit takes from its `memory`.
#define TELEMETRY_MEMORY_SIZE ((u32)((sizeof(telemetry_frame_t) + sizeof(u64)) * TELEMETRY_MAX_FRAMES))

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

/** Marks a function or a counter (0 = nothing): the graph shows how much of it there was in each frame. */
global_f void
TelemetryMark(telemetry_t *telemetry, u32 name, b32 b_counter);

/** The nearest spike before (direction -1) or after (1) the frame picked, TELEMETRY_NO_FRAME if there is none. */
global_f u32
TelemetryFindSpike(telemetry_t *telemetry, s32 direction);

/** A frame of the tool: builds its whole UI and does what it asks. */
global_f void
TelemetryUpdate(telemetry_t *telemetry, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font,
                font_t *mono_font);

// As a tool: its row in k_editor_tools (editor_tool.h), what it takes of the editor sandbox and its functions.
enum enum_telemetry_sandbox
{
	TelemetrySandbox_Frames, // TelemetryInit's memory
	TelemetrySandbox_File,   // the .trace it shows, whole

	TelemetrySandbox_Num
};

static const memory_sandbox_desc_t k_telemetry_sandboxes[] =
{
	{ TelemetrySandbox_Frames, TELEMETRY_MEMORY_SIZE + Kilobyte(1) },
	{ TelemetrySandbox_File,   Megabyte(64)                        },
};
static_assert((ArrayCount(k_telemetry_sandboxes)) == TelemetrySandbox_Num, "One row per telemetry sandbox, in enum order");

global_f void
TelemetryToolInit(engine_t *engine, memory_manager_t *memory);

global_f void
TelemetryToolUpdate(editor_tool_frame_t *frame);

#endif // WITH_EDITOR
