/* date = December 20th 2026 */

/* How long each part of a frame is expected to take and may take at most, in ms (perf_budget_types.h): what the performance tests
 * measure against (context/perf_budgets.md). The game aims at 60 FPS (frame.target_fps of the configuration): a frame is 16.6 ms. The
 * engine thread, the render thread and the GPU work at the same time, so each of them has the whole frame (with room below 16.6), and
 * the parts of the engine thread share its budget. */

static const perf_budget_desc_t k_game_perf_budgets[] =
{
	//  section                 expected  most
	{ PerfSection_Frame,       8.0f,     14.0f },
	{ PerfSection_Game,        2.0f,     4.0f  },
	{ PerfSection_Animation,   1.0f,     2.0f  },
	{ PerfSection_UI,          1.0f,     2.0f  },
	{ PerfSection_RenderCPU,   6.0f,     12.0f },
	{ PerfSection_GPU,         10.0f,    15.0f },
};
static_assert((ArrayCount(k_game_perf_budgets)) == PerfSection_Num, "A budget per perf section, in enum order");
