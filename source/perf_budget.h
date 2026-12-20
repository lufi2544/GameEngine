/* date = December 20th 2026 */

/* Performance budgets (perf_budget_types.h): what the game declares, checked and copied (a perf_budget_table_t, in the loaded code:
 * game_module.h), what each section measures (k_perf_sections: the TRACE zones it adds up, telemetry.md), and a recording (.trace)
 * measured against them: per section, one sample per frame of its thread, and their average, p99 and worst. The performance tests
 * (context/perf_budgets.md) use it; the telemetry tool may too. */

#define PERF_SECTION_SCOPES_MAX 4

enum enum_perf_source
{
	PerfSource_Scopes,       // the time of some TRACE zones of the engine thread
	PerfSource_EngineFrame,  // the engine thread's frame, without its waits (TRACE_WAIT)
	PerfSource_RenderFrame,  // the render thread's frame, without its waits
	PerfSource_GPUFrame,     // the frame of the GPU row
};

struct perf_section_desc_t
{
	u32 section;  // enum_perf_section
	char *name;
	u32 source;   // enum_perf_source
	char *scopes[PERF_SECTION_SCOPES_MAX]; // PerfSource_Scopes: the TRACE names it adds up (0 = no more)
};

/* The budgets of a game, by section. */
struct perf_budget_table_t
{
	b32 b_declared;                              // the game gave a valid table
	perf_budget_desc_t budgets[PerfSection_Num]; // by section
};

/** What each section is and measures; 0 for a number out of the table. */
global_f perf_section_desc_t*
PerfSectionDesc(u32 section);

/** What a game gave (theirs: 0 = it exports none), checked and copied into table. False (logged, `path` says which DLL) if it is not
 * valid (a section twice or missing, 0 or less, expected over the most): then table has none. No table is not an error. */
global_f b32
PerfBudgetTableRead(perf_budget_table_t *table, perf_budgets_t *theirs, char *path);

enum enum_perf_verdict
{
	PerfVerdict_NotChecked,   // no budgets
	PerfVerdict_Ok,
	PerfVerdict_OverExpected, // its average: a warning
	PerfVerdict_OverMax,      // a frame (or more) over its most: a failure, each one listed
	PerfVerdict_NotMeasured,  // no sample: its zone was not recorded (renamed?), or no GPU times. A failure

	PerfVerdict_Num
};

/* A section measured in a recording. */
struct perf_section_result_t
{
	u32 frame_count;  // samples: its thread's frames after the warm-up
	f32 average_ms;
	f32 p99_ms;       // 99 % of the frames took this or less
	f32 worst_ms;
	u32 worst_frame;  // its frame number
	f32 expected_ms;  // its budget
	f32 max_ms;
	u32 over_count;   // frames over max_ms
	u32 verdict;      // enum_perf_verdict
};

/* A frame that took more than the most of a section. */
struct perf_over_t
{
	u32 section;  // enum_perf_section
	u32 frame;    // its number
	f32 seconds;  // when, from the start of the recording
	f32 ms;
};

struct perf_report_t
{
	b32 b_release;        // the build that was recorded: times of a debug one say little
	b32 b_budgets;        // there were budgets to check against
	b32 b_passed;         // no section over its most nor without samples
	f32 seconds;          // measured (after the warm-up)
	u32 frame_count;      // of the engine thread, measured
	perf_section_result_t sections[PerfSection_Num];
	perf_over_t *overs;   // every frame over a most, by section and then in order (in the arena given)
	u32 over_count;
};

/** Every section of a recording, after its first warmup_seconds (the level loading), against the budgets (table; without them nothing
 * is checked and it does not pass): one sample per frame of its thread, their average, p99 and worst, and each frame over a most. The
 * frames over go in arena (exactly them); the samples in the scratch arena, given back. False if it has no frames of the engine thread
 * after the warm-up, or no room (logged). */
global_f b32
PerfBudgetMeasure(arena_t *arena, arena_t *scratch_arena, trace_file_t *trace, perf_budget_table_t *table, f32 warmup_seconds,
                  perf_report_t *out_report);

/** The report as text: a line per section (average, p99, worst, expected, most, frames over, verdict), and at the end each frame over a
 * most (written until capacity: then how many more). */
global_f void
PerfBudgetWriteReport(perf_report_t *report, char *out, u32 capacity);
