/* perf_budget.h: the performance budgets the game declares (GamePerfBudgets), checked and copied when its library is loaded, and what
 * each section measures. The real game's table (bin/game, build_tests builds it) and tables written here. */

TEST_SUITE_BEGIN("perf_budget");

TEST_CASE("every section says what it measures, with a name; a TRACE section names its zones")
{
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		perf_section_desc_t *desc = PerfSectionDesc(section);
		REQUIRE(desc != nullptr);
		CHECK_EQ(desc->section, section);
		CHECK(desc->name != nullptr);
		if(desc->source == PerfSource_Scopes)
		{
			CHECK(desc->scopes[0] != nullptr);
		}
	}
	CHECK(PerfSectionDesc(PerfSection_Num) == nullptr);
}

static perf_budgets_t
TestsPerfBudgets(perf_budget_desc_t *budgets, u32 count)
{
	perf_budgets_t result = {};
	result.budgets = budgets;
	result.count = count;
	return result;
}

TEST_CASE("a table: copied by section; none is not an error; a section twice, missing, 0 or expected over the most is not taken")
{
	perf_budget_desc_t good[] =
	{
		{ PerfSection_GPU,       4.0f, 7.0f }, // out of order: copied by section
		{ PerfSection_Frame,     4.0f, 6.0f },
		{ PerfSection_Game,      1.0f, 2.0f },
		{ PerfSection_Animation, 0.5f, 1.0f },
		{ PerfSection_UI,        0.5f, 0.5f }, // expected = most: fine
		{ PerfSection_RenderCPU, 2.0f, 4.0f },
	};
	perf_budget_table_t table;
	perf_budgets_t theirs = TestsPerfBudgets(good, ArrayCount(good));
	REQUIRE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));
	CHECK(table.b_declared);
	CHECK_EQ(table.budgets[PerfSection_GPU].max_ms, 7.0f);
	CHECK_EQ(table.budgets[PerfSection_Frame].expected_ms, 4.0f);

	CHECK(PerfBudgetTableRead(&table, 0, (char*)"test")); // it exports none
	CHECK_FALSE(table.b_declared);

	perf_budget_desc_t bad[ArrayCount(good)];
	bytes_copy(bad, good, sizeof(good));
	bad[1].section = PerfSection_GPU; // twice (and Frame missing)
	theirs = TestsPerfBudgets(bad, ArrayCount(bad));
	CHECK_FALSE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));
	CHECK_FALSE(table.b_declared);

	theirs = TestsPerfBudgets(good, ArrayCount(good) - 1); // RenderCPU missing
	CHECK_FALSE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));

	bytes_copy(bad, good, sizeof(good));
	bad[2].expected_ms = 3.0f; // over its most
	theirs = TestsPerfBudgets(bad, ArrayCount(bad));
	CHECK_FALSE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));

	bytes_copy(bad, good, sizeof(good));
	bad[3].expected_ms = 0.0f;
	theirs = TestsPerfBudgets(bad, ArrayCount(bad));
	CHECK_FALSE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));

	bytes_copy(bad, good, sizeof(good));
	bad[0].section = PerfSection_Num;
	theirs = TestsPerfBudgets(bad, ArrayCount(bad));
	CHECK_FALSE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "the real game declares a budget for every section; a game without them loads and has none")
{
	Build(TESTS_LIBRARY("game"));
	REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	perf_budget_table_t *table = GameModulePerfBudgets(&game_module);
	REQUIRE(table->b_declared);
	for(u32 section = 0;
		section < PerfSection_Num;
		++section)
	{
		CAPTURE(PerfSectionDesc(section)->name);
		CHECK(table->budgets[section].expected_ms > 0.0f);
		CHECK(table->budgets[section].max_ms >= table->budgets[section].expected_ms);
	}
	GameModuleUnload(&game_module);
	CHECK_FALSE(GameModulePerfBudgets(&game_module)->b_declared); // the stubs: none

	LoadA();
	CHECK(GameModuleIsLoaded(&game_module));
	CHECK_FALSE(GameModulePerfBudgets(&game_module)->b_declared);
}

/* A recording written here: the engine thread, the render thread and the GPU, a frame every 10 ms, a clock of 1 MHz (1 tick = 1 µs).
 * Each frame of a thread is its zones (ending in order, the inner ones first) and then the frame. */
#define TESTS_PERF_FRAME_US 10000
#define TESTS_PERF_EVENTS   4096

enum enum_tests_perf_thread
{
	TestsPerfThread_Engine,
	TestsPerfThread_Render,
	TestsPerfThread_GPU,

	TestsPerfThread_Num
};

/* The names of the zones, by their index in the file. */
enum enum_tests_perf_name
{
	TestsPerfName_None,
	TestsPerfName_Frame,
	TestsPerfName_Wait,
	TestsPerfName_Game,
	TestsPerfName_Animation,
	TestsPerfName_UI,

	TestsPerfName_Num
};

struct tests_perf_trace_t
{
	trace_file_header_t header;
	trace_file_thread_t threads[TestsPerfThread_Num];
	trace_event_t events[TestsPerfThread_Num][TESTS_PERF_EVENTS];
	trace_file_t file;

	void Init(u32 thread_count)
	{
		*this = {};
		header.cpu_frequency = 1000000;
		header.b_release = 1;
		header.thread_count = thread_count;
		char *names[TestsPerfThread_Num] = { (char*)TRACE_THREAD_ENGINE, (char*)TRACE_THREAD_RENDER, (char*)TRACE_THREAD_GPU };
		for(u32 idx = 0;
			idx < TestsPerfThread_Num;
			++idx)
		{
			text_format(threads[idx].name, sizeof(threads[idx].name), (char*)"%s", names[idx]);
			file.events[idx] = events[idx];
		}
		file.header = &header;
		file.threads = threads;
		file.names[TestsPerfName_Frame] = (char*)"Frame";
		file.names[TestsPerfName_Wait] = (char*)"WaitForRender";
		file.names[TestsPerfName_Game] = (char*)"EngineGameUpdate";
		file.names[TestsPerfName_Animation] = (char*)"AnimationsManagerUpdate";
		file.names[TestsPerfName_UI] = (char*)"EngineProcessGameUI";
	}

	void Event(u32 thread, u32 name, u32 kind, u64 begin, u64 us, u32 value = 0, u8 depth = 1)
	{
		REQUIRE(threads[thread].event_count < TESTS_PERF_EVENTS);
		trace_event_t *event = &events[thread][threads[thread].event_count++];
		event->begin = begin;
		event->end = begin + us;
		event->name = (u16)name;
		event->kind = (u8)kind;
		event->value = value;
		event->depth = depth;
	}

	/* A frame of the engine thread: its zones one after the other from its start (0 µs = not called), the wait at the end. */
	void EngineFrame(u32 number, u64 whole, u64 wait, u64 game, u64 animation, u64 ui, u64 ui_inner = 0)
	{
		u64 begin = (u64)number * TESTS_PERF_FRAME_US;
		u64 at = begin;
		if(game)
		{
			Event(TestsPerfThread_Engine, TestsPerfName_Game, TraceKind_Work, at, game);
			at += game;
		}
		if(animation)
		{
			Event(TestsPerfThread_Engine, TestsPerfName_Animation, TraceKind_Work, at, animation);
			at += animation;
		}
		if(ui)
		{
			if(ui_inner)
			{
				Event(TestsPerfThread_Engine, TestsPerfName_UI, TraceKind_Work, at + 1, ui_inner, 0, 2); // inside the outer one: not again
			}
			Event(TestsPerfThread_Engine, TestsPerfName_UI, TraceKind_Work, at, ui);
		}
		Event(TestsPerfThread_Engine, TestsPerfName_Wait, TraceKind_Wait, begin + whole - wait, wait);
		Event(TestsPerfThread_Engine, TestsPerfName_Frame, TraceKind_Frame, begin, whole, number, 0);
	}

	void OtherFrame(u32 thread, u32 number, u64 whole, u64 wait)
	{
		u64 begin = (u64)number * TESTS_PERF_FRAME_US + 100;
		if(wait)
		{
			Event(thread, TestsPerfName_Wait, TraceKind_Wait, begin, wait);
		}
		Event(thread, TestsPerfName_Frame, TraceKind_Frame, begin, whole, number, 0);
	}
};

static perf_budget_table_t
TestsPerfBudgetTable()
{
	perf_budget_desc_t budgets[] =
	{
		{ PerfSection_Frame,     4.0f, 6.0f },
		{ PerfSection_Game,      1.5f, 2.0f },
		{ PerfSection_Animation, 0.5f, 1.0f },
		{ PerfSection_UI,        0.5f, 1.0f },
		{ PerfSection_RenderCPU, 2.0f, 4.0f },
		{ PerfSection_GPU,       4.0f, 7.0f },
	};
	perf_budget_table_t table;
	perf_budgets_t theirs = TestsPerfBudgets(budgets, ArrayCount(budgets));
	REQUIRE(PerfBudgetTableRead(&table, &theirs, (char*)"test"));
	return table;
}

static tests_perf_trace_t*
TestsPerfTrace()
{
	static tests_perf_trace_t trace; // big: not on the stack
	return &trace;
}

/* 150 frames: the first 50 (half a second) are the warm-up, with a Game of 50 ms that does not count. Then: work 3 ms of 5 (2 ms
 * waiting), Game 1 ms (frame 120: 3 ms, over its most), Animation 0.7 ms (over expected, under its most), UI 0.4 ms with another one
 * inside (not counted twice); the render thread 2 ms of work, the GPU 4 ms. */
static void
TestsPerfWriteStandardTrace(tests_perf_trace_t *trace, b32 b_gpu)
{
	trace->Init(b_gpu ? 3 : 2);
	for(u32 number = 1;
		number <= 150;
		++number)
	{
		b32 b_warmup = (number < 51);
		u64 game = b_warmup ? 50000 : ((number == 120) ? 3000 : 1000);
		trace->EngineFrame(number, b_warmup ? 60000 : 5000, 2000, game, 700, 400, 200);
		trace->OtherFrame(TestsPerfThread_Render, number, 3000, 1000);
		if(b_gpu)
		{
			trace->OtherFrame(TestsPerfThread_GPU, number, 4000, 0);
		}
	}
}

TEST_CASE("a recording measured: after the warm-up, per frame of its thread, waits out, a zone inside itself once; every frame over a most listed")
{
	tests_perf_trace_t *trace = TestsPerfTrace();
	TestsPerfWriteStandardTrace(trace, true);
	perf_budget_table_t table = TestsPerfBudgetTable();
	perf_report_t report;
	SCRATCH_ARENA(&g_memory.transient);
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 0.5f, &report));
	CHECK(report.b_release);
	CHECK(report.b_budgets);
	CHECK_EQ(report.frame_count, 100u); // 51 .. 150
	CHECK(report.seconds == doctest::Approx(0.99f));

	perf_section_result_t *frame = &report.sections[PerfSection_Frame];
	CHECK(frame->average_ms == doctest::Approx(3.0f)); // 5 ms, 2 of them waiting
	CHECK_EQ(frame->verdict, (u32)PerfVerdict_Ok);

	perf_section_result_t *game = &report.sections[PerfSection_Game];
	CHECK_EQ(game->frame_count, 100u);
	CHECK(game->average_ms == doctest::Approx(1.02f));
	CHECK(game->worst_ms == doctest::Approx(3.0f)); // the warm-up's 50 ms do not count
	CHECK_EQ(game->worst_frame, 120u);
	CHECK(game->p99_ms == doctest::Approx(1.0f));
	CHECK_EQ(game->over_count, 1u);
	CHECK_EQ(game->verdict, (u32)PerfVerdict_OverMax);

	CHECK(report.sections[PerfSection_Animation].average_ms == doctest::Approx(0.7f));
	CHECK_EQ(report.sections[PerfSection_Animation].verdict, (u32)PerfVerdict_OverExpected); // a warning
	CHECK(report.sections[PerfSection_UI].average_ms == doctest::Approx(0.4f));             // not 0.6: the inner one is in it
	CHECK_EQ(report.sections[PerfSection_UI].verdict, (u32)PerfVerdict_Ok);
	CHECK(report.sections[PerfSection_RenderCPU].average_ms == doctest::Approx(2.0f));
	CHECK_EQ(report.sections[PerfSection_RenderCPU].frame_count, 100u);
	CHECK(report.sections[PerfSection_GPU].average_ms == doctest::Approx(4.0f));

	CHECK_FALSE(report.b_passed); // Game went over its most once
	REQUIRE_EQ(report.over_count, 1u);
	CHECK_EQ(report.overs[0].section, (u32)PerfSection_Game);
	CHECK_EQ(report.overs[0].frame, 120u);
	CHECK(report.overs[0].seconds == doctest::Approx(1.2f));
	CHECK(report.overs[0].ms == doctest::Approx(3.0f));

	char text[2048];
	PerfBudgetWriteReport(&report, text, sizeof(text));
	CHECK(TestsContains(text, "release"));
	CHECK(TestsContains(text, "OVER MAX"));
	CHECK(TestsContains(text, "over expected"));
	CHECK(TestsContains(text, "Frames over budget (1)"));
	CHECK(TestsContains(text, "frame    120"));
}

TEST_CASE("every frame under its most passes; no GPU times, a zone not recorded or no budgets do not")
{
	tests_perf_trace_t *trace = TestsPerfTrace();
	perf_budget_table_t table = TestsPerfBudgetTable();
	table.budgets[PerfSection_Game].max_ms = 3.5f;
	perf_report_t report;
	SCRATCH_ARENA(&g_memory.transient);

	TestsPerfWriteStandardTrace(trace, true);
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 0.5f, &report));
	CHECK(report.b_passed); // Animation over expected is only a warning
	CHECK_EQ(report.over_count, 0u);
	CHECK(report.overs == nullptr);

	TestsPerfWriteStandardTrace(trace, false); // no GPU row
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 0.5f, &report));
	CHECK_EQ(report.sections[PerfSection_GPU].verdict, (u32)PerfVerdict_NotMeasured);
	CHECK_FALSE(report.b_passed);

	TestsPerfWriteStandardTrace(trace, true);
	trace->file.names[TestsPerfName_Animation] = (char*)"AnimationsUpdate"; // a renamed zone
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 0.5f, &report));
	CHECK_EQ(report.sections[PerfSection_Animation].verdict, (u32)PerfVerdict_NotMeasured);
	CHECK_FALSE(report.b_passed);

	TestsPerfWriteStandardTrace(trace, true);
	perf_budget_table_t none = {};
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &none, 0.5f, &report));
	CHECK_FALSE(report.b_budgets);
	CHECK_FALSE(report.b_passed);
	CHECK_EQ(report.sections[PerfSection_Game].verdict, (u32)PerfVerdict_NotChecked);
	CHECK(report.sections[PerfSection_Game].average_ms > 0.0f); // measured all the same

	CHECK_FALSE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 10.0f, &report)); // nothing after the warm-up
}

TEST_CASE("many frames over: all in the report while they fit, then how many more")
{
	tests_perf_trace_t *trace = TestsPerfTrace();
	trace->Init(2);
	for(u32 number = 1;
		number <= 100;
		++number)
	{
		trace->EngineFrame(number, 5000, 1000, 2500, 100, 100); // every Game over its most
		trace->OtherFrame(TestsPerfThread_Render, number, 3000, 1000);
	}
	perf_budget_table_t table = TestsPerfBudgetTable();
	perf_report_t report;
	SCRATCH_ARENA(&g_memory.transient);
	REQUIRE(PerfBudgetMeasure(temp_arena, &g_memory.permanent, &trace->file, &table, 0.0f, &report));
	CHECK_EQ(report.sections[PerfSection_Game].over_count, 100u);
	REQUIRE_EQ(report.over_count, 100u);
	CHECK_EQ(report.overs[99].frame, 100u);
	char text[1024];
	PerfBudgetWriteReport(&report, text, sizeof(text));
	CHECK(TestsContains(text, "Frames over budget (100)"));
	CHECK(TestsContains(text, "more"));
	CHECK(cstr_size(text) < sizeof(text));
}

TEST_SUITE_END();
