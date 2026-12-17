/* Picking answers (renderer): how the render thread publishes "entity under the pixel" to the engine. The GPU side
 * (the ID buffer itself) is checked by the ID view golden image. */

TEST_SUITE_BEGIN("picking");

// Every test starts with no answer published, and leaves it that way for the game code.
struct tests_picking_fixture_t
{
	tests_picking_fixture_t()
	{
		g_renderer.pick_result = 0;
		g_renderer.pick_last_frame = 0;
	}

	~tests_picking_fixture_t()
	{
		g_renderer.pick_result = 0;
		g_renderer.pick_last_frame = 0;
	}
};

TEST_CASE("64 bit atomics keep both halves together")
{
	volatile s64 value = 0;
	s64 packed = (s64)(((u64)0xFFFFFFF0 << 32) | 0x12345678);
	CHECK_EQ(PlatformAtomicExchange64(&value, packed), 0);
	CHECK_EQ(PlatformAtomicLoad64(&value), packed);
}

TEST_CASE_FIXTURE(tests_picking_fixture_t, "no answer before the first one")
{
	u32 id = 99;
	u32 frame = 99;
	CHECK_FALSE(RendererGetPickResult(&id, &frame));
	CHECK_EQ(id, 99);
	CHECK_EQ(frame, 99);
}

TEST_CASE_FIXTURE(tests_picking_fixture_t, "an answer carries its entity and the frame it was asked in")
{
	RendererPublishPick(&g_renderer, 5, 12);

	u32 id = 0;
	u32 frame = 0;
	REQUIRE(RendererGetPickResult(&id, &frame));
	CHECK_EQ(id, 12);
	CHECK_EQ(frame, 5);

	// "Nothing under the mouse" is an answer too.
	RendererPublishPick(&g_renderer, 6, ENTITY_ID_NONE);
	REQUIRE(RendererGetPickResult(&id, &frame));
	CHECK_EQ(id, (u32)ENTITY_ID_NONE);
	CHECK_EQ(frame, 6);
}

TEST_CASE_FIXTURE(tests_picking_fixture_t, "answers never go back in time")
{
	// An outside-the-window request answered at once (frame 9) and a GPU one finishing later (frame 7): the older
	// one is dropped, the engine never sees the mouse going back to where it was.
	RendererPublishPick(&g_renderer, 9, 3);
	RendererPublishPick(&g_renderer, 7, 4);

	u32 id = 0;
	u32 frame = 0;
	REQUIRE(RendererGetPickResult(&id, &frame));
	CHECK_EQ(id, 3);
	CHECK_EQ(frame, 9);
}

TEST_CASE("gizmo-sized ids survive the round trip")
{
	tests_picking_fixture_t fixture;
	RendererPublishPick(&g_renderer, 1, 0xFFFFFF01);

	u32 id = 0;
	u32 frame = 0;
	REQUIRE(RendererGetPickResult(&id, &frame));
	CHECK_EQ(id, 0xFFFFFF01u);
	CHECK_EQ(frame, 1);
}

TEST_SUITE_END();
