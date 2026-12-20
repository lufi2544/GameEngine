/* perf_overlay.h: the samples, their averages and what the panel puts in the drawing list. Without threads nor GPU: the
 * samples are written by hand. */

TEST_SUITE_BEGIN("perf");

/** Every line at these values. */
static void
TestsPerfPush(perf_overlay_t *overlay, f32 frame, f32 cpu, f32 render, f32 gpu)
{
	f32 values[PerfLine_Num] = { frame, cpu, render, gpu };
	PerfOverlayPush(overlay, values);
}

TEST_CASE("perf: the samples go round, the newest first, and the averages skip what was not measured")
{
	static perf_overlay_t overlay; // ~4 KB of samples: not on the stack
	overlay = {};
	CHECK_EQ(PerfOverlaySample(&overlay, 0), nullptr);
	CHECK_LT(PerfOverlayAverage(&overlay, PerfLine_Frame, 10), 0.0f); // nothing yet

	TestsPerfPush(&overlay, 8.0f, 1.0f, 2.0f, -1.0f);
	TestsPerfPush(&overlay, 10.0f, 3.0f, 4.0f, 5.0f);
	REQUIRE_NE(PerfOverlaySample(&overlay, 0), nullptr);
	CHECK_EQ(PerfOverlaySample(&overlay, 0)[PerfLine_Frame], 10.0f);
	CHECK_EQ(PerfOverlaySample(&overlay, 1)[PerfLine_Frame], 8.0f);
	CHECK_EQ(PerfOverlaySample(&overlay, 2), nullptr);
	CHECK_EQ(PerfOverlayAverage(&overlay, PerfLine_Frame, 10), 9.0f);
	CHECK_EQ(PerfOverlayAverage(&overlay, PerfLine_GPU, 10), 5.0f); // the frame without GPU does not count
	CHECK_EQ(PerfOverlayAverage(&overlay, PerfLine_Frame, 1), 10.0f);

	for(u32 idx = 0;
		idx < PERF_OVERLAY_SAMPLES;
		++idx)
	{
		TestsPerfPush(&overlay, (f32)idx, 0.0f, 0.0f, 0.0f);
	}
	CHECK_EQ(overlay.count, (u32)PERF_OVERLAY_SAMPLES);
	CHECK_EQ(PerfOverlaySample(&overlay, 0)[PerfLine_Frame], (f32)(PERF_OVERLAY_SAMPLES - 1));
	CHECK_EQ(PerfOverlaySample(&overlay, PERF_OVERLAY_SAMPLES - 1)[PerfLine_Frame], 0.0f); // the two first ones went
	CHECK_EQ(PerfOverlaySample(&overlay, PERF_OVERLAY_SAMPLES), nullptr);
}

TEST_CASE("perf: a frame's sample: begin to begin, the work until its end, the render thread's last one, the GPU only while open")
{
	static perf_overlay_t overlay;
	overlay = {};
	PerfOverlayFrameEnd(&overlay, 100.0, 1.0f); // no frame began (a tool): nothing
	CHECK_EQ(overlay.count, 0u);

	PerfOverlayFrameBegin(&overlay, 1000.0);
	PerfOverlayRenderWork(&overlay, 2.5f);
	PerfOverlayFrameEnd(&overlay, 1003.0, 4.0f);
	REQUIRE_EQ(overlay.count, 1u);
	f32 *sample = PerfOverlaySample(&overlay, 0);
	CHECK_EQ(sample[PerfLine_Frame], 0.0f); // the first one has no frame before it
	CHECK_EQ(sample[PerfLine_CPU], 3.0f);
	CHECK(sample[PerfLine_Render] == doctest::Approx(2.5f));
	CHECK_LT(sample[PerfLine_GPU], 0.0f); // closed: the GPU is not measured

	overlay.b_open = true;
	PerfOverlayFrameBegin(&overlay, 1008.0);
	PerfOverlayFrameEnd(&overlay, 1009.0, 4.0f);
	sample = PerfOverlaySample(&overlay, 0);
	CHECK_EQ(sample[PerfLine_Frame], 8.0f);
	CHECK_EQ(sample[PerfLine_CPU], 1.0f);
	CHECK_EQ(sample[PerfLine_GPU], 4.0f);
}

TEST_CASE("perf: the scale is twice the budget, more for a slower frame, but never more than the most")
{
	static perf_overlay_t overlay;
	overlay = {};
	CHECK_EQ(PerfOverlayScaleMs(&overlay), 2.0f * PERF_OVERLAY_DEFAULT_BUDGET_MS); // no budget set yet
	overlay.budget_ms = 1000.0f / 120.0f; // the target fps of the configuration
	CHECK(PerfOverlayScaleMs(&overlay) == doctest::Approx(2000.0f / 120.0f));
	overlay.budget_ms = 1000.0f / 60.0f;
	TestsPerfPush(&overlay, 8.0f, 1.0f, 1.0f, 1.0f);
	CHECK(PerfOverlayScaleMs(&overlay) == doctest::Approx(2000.0f / 60.0f));
	TestsPerfPush(&overlay, 40.0f, 1.0f, 1.0f, 1.0f);
	CHECK(PerfOverlayScaleMs(&overlay) == doctest::Approx(44.0f));
	TestsPerfPush(&overlay, 700.0f, 1.0f, 1.0f, 1.0f); // loading a level
	CHECK_EQ(PerfOverlayScaleMs(&overlay), PERF_OVERLAY_MAX_SCALE_MS);
}

TEST_CASE("perf: the panel goes at the top in the middle, every segment of its lines inside its graph, no GPU no orange")
{
	TestsInitEngineMemory();
	static ui_draw_list_t list; // big: not on the stack
	static ui_atlas_t atlas;
	static font_t font;
	static perf_overlay_t overlay;
	SCRATCH_ARENA(&g_memory.transient);
	REQUIRE(UIAtlasInit(&atlas, temp_arena));
	REQUIRE(FontLoadFallback(&font, &atlas, 1));
	overlay = {};
	for(u32 idx = 0;
		idx < 20;
		++idx)
	{
		TestsPerfPush(&overlay, 8.0f + (f32)(idx % 3), 1.0f, 2.0f, -1.0f); // no GPU
	}
	UIDrawClear(&list);
	PerfOverlayDraw(&overlay, &list, &font, 1280, 720);
	REQUIRE_GT(list.vertex_count, 0u);

	f32 x0 = (1280.0f - PERF_OVERLAY_WIDTH) * 0.5f;
	u32 orange = 0;
	for(u32 idx = 0;
		idx < list.vertex_count;
		++idx)
	{
		ui_vertex_t *vertex = &list.vertices[idx];
		CHECK_GE(vertex->x, x0);
		CHECK_LE(vertex->x, x0 + PERF_OVERLAY_WIDTH);
		CHECK_GE(vertex->y, PERF_OVERLAY_MARGIN);
		CHECK_LE(vertex->y, PERF_OVERLAY_MARGIN + PERF_OVERLAY_HEIGHT);
		orange += (vertex->color == UI_COLOR(255, 170, 60, 255)) ? 1 : 0;
	}
	// The GPU's name and its two "--" are orange text: no segment of a line.
	u32 text_quads = (3 + 2 + 2) * 6; // "GPU", "--", "--"
	CHECK_EQ(orange, text_quads);
}

TEST_CASE("perf: F3 opens and closes it, like --perf on")
{
	TestsInitEngineMemory();
	static engine_t engine; // big: not on the stack
	engine = {};
	InputReleaseAll();
	InputBeginFrame();
	SetKeyState(InputKey_F3, true);
	EngineHotkeys(&engine);
	CHECK(engine.perf.b_open);
	InputBeginFrame();
	SetKeyState(InputKey_F3, false);
	EngineHotkeys(&engine);
	CHECK(engine.perf.b_open); // held, or let go: no change
	InputBeginFrame();
	SetKeyState(InputKey_F3, true);
	EngineHotkeys(&engine);
	CHECK_FALSE(engine.perf.b_open);
	InputReleaseAll();
	InputBeginFrame();
}

TEST_SUITE_END();
