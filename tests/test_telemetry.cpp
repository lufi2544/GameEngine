/* telemetry.h: a trace cut in frames and added up, and its window with a simulated mouse. The trace is made by hand: a
 * tick of its clock is a microsecond, so every number is known. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("telemetry");

#define TESTS_TELEMETRY_FOLDER "engine_tests_telemetry.tmp"

enum
{
	TestsName_Frame = 1,
	TestsName_Update,
	TestsName_Move,
	TestsName_Wait,
	TestsName_Recurse,
	TestsName_Draw,
	TestsName_Loading,
};

static void
TestsTelemetryEvent(u32 thread, u32 name, u32 kind, u32 depth, u64 begin, u64 end, u32 value = 0)
{
	trace_thread_t *place = &g_trace.threads[thread];
	trace_event_t *event = &place->events[place->event_count];
	event->begin = 1000 + begin;
	event->end = 1000 + end;
	event->value = value;
	event->name = (u16)name;
	event->depth = (u8)depth;
	event->kind = (u8)kind;
	++place->event_count;
}

struct tests_telemetry_t
{
	tests_trace_scope_t trace; // its own g_trace
	arena_t file_memory;
	arena_t scratch;

	tests_telemetry_t()
	{
		static arena_t memory;
		static arena_t file_arena;
		static arena_t scratch_arena;
		static telemetry_t static_tool;
		if(!memory.data)
		{
			memory = push_arena(&g_memory.permanent, (u32)(sizeof(telemetry_frame_t) * TELEMETRY_MAX_FRAMES) + Kilobyte(1));
			file_arena = push_arena(&g_memory.permanent, Megabyte(1));
			scratch_arena = push_arena(&g_memory.permanent, Megabyte(1));
		}
		reset_arena(&memory);
		file_memory = file_arena;
		scratch = scratch_arena;
		tool = &static_tool;
		TelemetryInit(tool, &memory, &file_memory, &scratch);
		PlatformCreateDirectory(TESTS_TELEMETRY_FOLDER);

		char *names[] = { 0, (char*)"Frame", (char*)"Update", (char*)"Move", (char*)"Wait", (char*)"Recurse", (char*)"Draw", (char*)"Loading" };
		for(u32 idx = 1; idx < (ArrayCount(names)); ++idx)
		{
			g_trace.names[idx] = names[idx];
		}
		g_trace.last_session = 1;
		g_trace.begin_cpu = 1000;
		g_trace.end_cpu = 41000;
		g_trace.cpu_frequency = 1000000;
		text_format(g_trace.threads[1].name, TRACE_THREAD_NAME_MAX, "%s", TRACE_THREAD_RENDER);
		g_trace.threads[0].session = 1;
		g_trace.threads[1].session = 1;

		// Engine: 1 works 6 of its 10 ms; 2 works 20.
		TestsTelemetryEvent(0, TestsName_Loading, TraceKind_Work, 0, 0, 500); // before any frame
		TestsTelemetryEvent(0, TestsName_Move, TraceKind_Work, 2, 2000, 3000, 1000000);
		TestsTelemetryEvent(0, TestsName_Move, TraceKind_Work, 2, 3000, 3500);
		TestsTelemetryEvent(0, TestsName_Update, TraceKind_Work, 1, 1500, 5500);
		TestsTelemetryEvent(0, TestsName_Wait, TraceKind_Wait, 2, 6000, 7000); // inside the next one: counted once
		TestsTelemetryEvent(0, TestsName_Wait, TraceKind_Wait, 1, 5500, 9500);
		TestsTelemetryEvent(0, TestsName_Frame, TraceKind_Frame, 0, 500, 10500, 1);
		TestsTelemetryEvent(0, TestsName_Recurse, TraceKind_Work, 2, 12000, 15000);
		TestsTelemetryEvent(0, TestsName_Recurse, TraceKind_Work, 1, 11000, 21000);
		TestsTelemetryEvent(0, TestsName_Frame, TraceKind_Frame, 0, 10500, 30500, 2);
		// Render: 1 is drawn while the engine is in 2. Its frame 9 is of no engine frame.
		TestsTelemetryEvent(1, TestsName_Draw, TraceKind_Work, 1, 10600, 12600);
		TestsTelemetryEvent(1, TestsName_Frame, TraceKind_Frame, 0, 10550, 12650, 1);
		TestsTelemetryEvent(1, TestsName_Frame, TraceKind_Frame, 0, 31000, 32000, 9);
	}

	~tests_telemetry_t()
	{
		DeleteFileA(TESTS_TELEMETRY_FOLDER "/a.trace");
		DeleteFileA(TESTS_TELEMETRY_FOLDER "/b.trace");
		DeleteFileA(TESTS_TELEMETRY_FOLDER "/c.txt");
		RemoveDirectoryA(TESTS_TELEMETRY_FOLDER);
	}

	telemetry_t *tool;

	void Open()
	{
		REQUIRE(TraceFileWrite((char*)TESTS_TELEMETRY_FOLDER "/a.trace"));
		REQUIRE_MESSAGE(TelemetryOpen(tool, (char*)TESTS_TELEMETRY_FOLDER, (char*)"a.trace"), tool->error);
	}

	telemetry_stat_t *Stat(u32 name)
	{
		for(u32 idx = 0; idx < tool->stat_count; ++idx)
		{
			if(tool->stats[idx].name == name)
			{
				return &tool->stats[idx];
			}
		}
		return 0;
	}
};

TEST_CASE("a trace is cut in frames: the engine's, with the render thread's of the same number")
{
	tests_telemetry_t t;
	t.Open();
	REQUIRE_EQ(t.tool->frame_count, 2u);
	CHECK_EQ(t.tool->frames[0].number, 1u);
	CHECK_EQ(t.tool->frames[1].number, 2u);
	CHECK_EQ(TelemetryFrameWork(&t.tool->frames[0]), 6000u);
	CHECK_EQ(TelemetryFrameWork(&t.tool->frames[1]), 20000u);
	CHECK_EQ(t.tool->frames[0].threads[0].wait, 4000u);
	CHECK_EQ(t.tool->frames[0].threads[0].first_event, 1u); // what was loaded before is not of the frame
	CHECK_EQ(t.tool->frames[0].threads[1].begin, 11550u);
	CHECK_EQ(t.tool->frames[1].threads[1].end_event, 0u); // not drawn yet when it stopped
	CHECK_EQ(t.tool->frame, 1u);                          // the worst one, picked
	CHECK(F32Abs((f32)t.tool->work_worst_ms - 20.0f) < 0.001f);
	CHECK(F32Abs((f32)t.tool->work_average_ms - 13.0f) < 0.001f);
}

TEST_CASE("the functions of a frame: calls, total, own, the longest, and recursion counted once")
{
	tests_telemetry_t t;
	t.Open();
	TelemetryPickFrame(t.tool, 0);
	telemetry_stat_t *update = t.Stat(TestsName_Update);
	telemetry_stat_t *move = t.Stat(TestsName_Move);
	telemetry_stat_t *frame = t.Stat(TestsName_Frame);
	REQUIRE(update);
	REQUIRE(move);
	REQUIRE(frame);
	CHECK_EQ(update->total, 4000u);
	CHECK_EQ(update->own, 2500u);
	CHECK_EQ(move->calls, 2u);
	CHECK_EQ(move->total, 1500u);
	CHECK_EQ(move->own, 1500u);
	CHECK_EQ(move->max, 1000u);
	CHECK_EQ(move->bytes, 1000000u);
	CHECK_EQ(t.Stat(TestsName_Loading), nullptr);
	CHECK_EQ(t.Stat(TestsName_Draw)->thread, 1u);
	CHECK_EQ(t.tool->stats[0].name, (u32)TestsName_Update);                      // the most time of its own
	CHECK_EQ(t.tool->stats[t.tool->stat_count - 1].name, (u32)TestsName_Wait);   // the waits, last

	TelemetryPickFrame(t.tool, 1);
	telemetry_stat_t *recurse = t.Stat(TestsName_Recurse);
	REQUIRE(recurse);
	CHECK_EQ(recurse->calls, 2u);
	CHECK_EQ(recurse->total, 10000u);
	CHECK_EQ(recurse->own, 10000u);
}

TEST_CASE("the files of a folder, the newest first; a broken one says why and shows nothing")
{
	tests_telemetry_t t;
	REQUIRE(TraceFileWrite((char*)TESTS_TELEMETRY_FOLDER "/a.trace"));
	thread_sleep(30); // another write time
	REQUIRE(PlatformWriteFile((char*)TESTS_TELEMETRY_FOLDER "/b.trace", (void*)"broken", 6));
	REQUIRE(PlatformWriteFile((char*)TESTS_TELEMETRY_FOLDER "/c.txt", (void*)"no", 2));
	TelemetryFindFiles(t.tool, (char*)TESTS_TELEMETRY_FOLDER);
	REQUIRE_EQ(t.tool->file_count, 2u);
	CHECK(TestsText(t.tool->files[0].name) == "b.trace");
	CHECK(TestsText(t.tool->files[1].name) == "a.trace");

	t.Open();
	CHECK_FALSE(TelemetryOpen(t.tool, (char*)TESTS_TELEMETRY_FOLDER, (char*)"b.trace"));
	CHECK_FALSE(t.tool->b_loaded);
	CHECK_EQ(t.tool->frame_count, 0u);
	CHECK(TestsText(t.tool->error) == "b.trace: it is not a trace");
	TelemetryFindFiles(t.tool, (char*)"engine_tests_no_such_folder");
	CHECK_EQ(t.tool->file_count, 0u);
}

struct tests_telemetry_window_t
{
	tests_ui_t resources;

	void Frame(telemetry_t *tool)
	{
		UIDrawClear(&g_tests_ui_draw);
		TelemetryUpdate(tool, &resources.ui, &resources.input, &g_tests_ui_draw, &resources.font, &resources.font);
		CHECK_FALSE(g_tests_ui_draw.b_full);
		resources.input.b_left_pressed = false;
		resources.input.b_left_released = false;
		resources.input.wheel = 0.0f;
	}

	void Press(telemetry_t *tool, f32 x, f32 y)
	{
		resources.input.mouse_x = x;
		resources.input.mouse_y = y;
		resources.input.b_left_pressed = true;
		resources.input.b_left_down = true;
		Frame(tool);
	}

	void Release(telemetry_t *tool)
	{
		resources.input.b_left_released = true;
		resources.input.b_left_down = false;
		Frame(tool);
	}
};

TEST_CASE("the window: a click picks a frame, the arrows too; zoom around the mouse, drag, and a function marked")
{
	tests_telemetry_t t;
	tests_telemetry_window_t window;
	telemetry_t *tool = t.tool;
	InputReleaseAll();
	InputBeginFrame();
	window.Frame(tool); // without any file
	window.Frame(tool);
	t.Open();
	window.Frame(tool);
	window.Frame(tool);

	// Two bars of 16 pixels.
	window.Press(tool, TELEMETRY_MARGIN + 4.0f, TELEMETRY_TOP + 40.0f);
	CHECK_EQ(tool->frame, 0u);
	window.Release(tool);
	window.Press(tool, TELEMETRY_MARGIN + 300.0f, TELEMETRY_TOP + 40.0f); // past the last one
	window.Release(tool);
	CHECK_EQ(tool->frame, 0u);
	SetKeyState(InputKey_Right, true);
	window.Frame(tool);
	CHECK_EQ(tool->frame, 1u);
	InputBeginFrame();
	SetKeyState(InputKey_Right, false);
	SetKeyState(InputKey_Left, true);
	window.Frame(tool);
	CHECK_EQ(tool->frame, 0u);
	InputBeginFrame();
	SetKeyState(InputKey_Left, false);

	// Frame 1: from 0.5 ms (engine) to 12.65 (render).
	CHECK(F32Abs((f32)tool->view_begin - 500.0f) < 1.0f);
	CHECK(F32Abs((f32)tool->view_end - 12650.0f) < 1.0f);

	f32 bars = TELEMETRY_MARGIN + TELEMETRY_LABEL_WIDTH;
	f32 width = window.resources.input.window_width - TELEMETRY_MARGIN - bars;
	f32 row = TELEMETRY_TOP + TELEMETRY_GRAPH_HEIGHT + TELEMETRY_MARGIN + TELEMETRY_RULER_HEIGHT;
	f32 x = bars + width * (3000.0f - 500.0f) / 12150.0f;
	window.resources.input.mouse_x = x;
	window.resources.input.mouse_y = row + TELEMETRY_ROW_HEIGHT * 1.5f;
	window.Frame(tool);
	window.Frame(tool);
	REQUIRE(tool->hover);
	CHECK_EQ((u32)tool->hover->name, (u32)TestsName_Update);

	window.Press(tool, x, row + TELEMETRY_ROW_HEIGHT * 1.5f);
	window.Release(tool);
	CHECK_EQ(tool->marked_name, (u32)TestsName_Update);

	window.resources.input.wheel = 2.0f;
	window.Frame(tool);
	f64 length = tool->view_end - tool->view_begin;
	CHECK(length < 8000.0);
	f64 under = tool->view_begin + length * (f64)((x - bars) / width);
	CHECK(F32Abs((f32)under - 3000.0f) < 5.0f);

	f64 before = tool->view_begin;
	window.Press(tool, x, row + 5.0f);
	window.resources.input.mouse_x = x - 50.0f;
	window.Frame(tool);
	CHECK(tool->view_begin > before);
	CHECK(F32Abs((f32)((tool->view_end - tool->view_begin) - length)) < 1.0f);
	window.Release(tool);
	CHECK_EQ(tool->marked_name, (u32)TestsName_Update); // a drag is not a click

	for(u32 idx = 0; idx < 60; ++idx) // out: never more than there is
	{
		window.resources.input.wheel = -3.0f;
		window.Frame(tool);
	}
	CHECK_EQ(tool->view_begin, 0.0);
	CHECK(F32Abs((f32)tool->view_end - 40000.0f) < 1.0f);
	for(u32 idx = 0; idx < 60; ++idx) // in
	{
		window.resources.input.wheel = 3.0f;
		window.Frame(tool);
	}
	CHECK(tool->view_end > tool->view_begin);

	SetKeyState(InputKey_F, true);
	window.Frame(tool);
	CHECK(F32Abs((f32)tool->view_begin - 500.0f) < 1.0f);
	InputReleaseAll();
	InputBeginFrame();

	window.resources.input.window_width = 0.0f; // minimized
	window.Frame(tool);
	window.resources.input.window_width = 120.0f; // tiny
	window.resources.input.window_height = 90.0f;
	window.Frame(tool);
	window.Frame(tool);
}

TEST_CASE("a full trace still fits in what the window can draw")
{
	tests_telemetry_t t;
	tests_telemetry_window_t window;
	window.resources.input.window_width = 1904.0f;
	window.resources.input.window_height = 1041.0f;
	g_trace.threads[0].event_count = 0;
	g_trace.threads[1].event_count = 0;
	g_trace.names[TestsName_Update] = (char*)"AFunctionWithAQuiteLongNameToFillTheScreen";
	u64 at = 0;
	for(u32 frame = 1; frame <= 40; ++frame)
	{
		u64 begin = at;
		for(u32 idx = 0; idx < 99; ++idx)
		{
			TestsTelemetryEvent(0, TestsName_Update, TraceKind_Work, 1, at, at + 8 + (idx % 7));
			at += 10 + (idx % 11);
		}
		TestsTelemetryEvent(0, TestsName_Frame, TraceKind_Frame, 0, begin, at, frame);
	}
	g_trace.end_cpu = 1000 + at;
	t.Open();
	CHECK_EQ(t.tool->frame_count, 40u);
	window.Frame(t.tool);
	t.tool->view_begin = 0.0;
	t.tool->view_end = (f64)at;
	window.Frame(t.tool);
	TelemetryPickFrame(t.tool, 20);
	window.Frame(t.tool);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
