/* date = December 20th 2026 */
#pragma once

/* What the engine and game.dll agree on about performance budgets (perf_budget.h): only types, game.dll includes it too.
 *
 * Each part of a frame has a budget: what it is expected to take and the most it may take, in ms. The game declares them
 * (GamePerfBudgets, game_api.h; its table: game/game_perf_budgets.h), the performance tests measure each part against them. */

enum enum_perf_section
{
	PerfSection_Frame,     // what the engine thread works in a frame (its waits do not count)
	PerfSection_Game,      // the game's code and its mode
	PerfSection_Animation,
	PerfSection_UI,        // the game's UI and its widgets
	PerfSection_RenderCPU, // what the render thread works in a frame
	PerfSection_GPU,       // the whole frame on the GPU

	PerfSection_Num
};

struct perf_budget_desc_t
{
	u32 section;     // enum_perf_section
	f32 expected_ms; // the aim: going over it is a warning
	f32 max_ms;      // the red line: more than 1 % of the frames over it is a failure
};

/* What GamePerfBudgets gives: its table (the DLL's memory: the engine copies it). */
struct perf_budgets_t
{
	perf_budget_desc_t *budgets;
	u32 count;
};
