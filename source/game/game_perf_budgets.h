/* date = December 20th 2026 */

/* How long each part of a frame is expected to take and may take at most, in ms (perf_budget_types.h): what the performance tests
 * measure against (context/perf_budgets.md). A frame at 120 FPS is 8.33 ms; the engine thread, the render thread and the GPU work at
 * the same time, so each of them has the whole frame, and the parts of the engine thread share its budget.
 *
 * First values: to be set with the first measures (release, the scenarios of tests/test_perf.cpp). */

static const perf_budget_desc_t k_game_perf_budgets[] =
{
	//  section                 expected  most
	{ PerfSection_Frame,       4.0f,     6.0f },
	{ PerfSection_Game,        1.0f,     2.0f },
	{ PerfSection_Animation,   0.5f,     1.0f },
	{ PerfSection_UI,          0.5f,     1.0f },
	{ PerfSection_RenderCPU,   2.0f,     4.0f },
	{ PerfSection_GPU,         4.0f,     7.0f },
};
static_assert((ArrayCount(k_game_perf_budgets)) == PerfSection_Num, "A budget per perf section, in enum order");
