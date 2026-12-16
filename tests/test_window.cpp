/* window.h: client size packed in one atomic. */

TEST_SUITE_BEGIN("window");

TEST_CASE("client size round trip")
{
	window_t window = {};
	u32 w = 0, h = 0;
	
	WindowSetClientSize(&window, 1904, 1041);
	WindowGetClientSize(&window, &w, &h);
	CHECK_EQ(w, 1904);
	CHECK_EQ(h, 1041);
	
	WindowSetClientSize(&window, 0, 0);
	WindowGetClientSize(&window, &w, &h);
	CHECK_EQ(w, 0);
	CHECK_EQ(h, 0);
	
	// Biggest size that fits in 16 bits per side (packed value is negative as s32).
	WindowSetClientSize(&window, 65535, 65535);
	WindowGetClientSize(&window, &w, &h);
	CHECK_EQ(w, 65535);
	CHECK_EQ(h, 65535);
	
	WindowSetClientSize(&window, 65535, 1);
	WindowGetClientSize(&window, &w, &h);
	CHECK_EQ(w, 65535);
	CHECK_EQ(h, 1);
}

TEST_SUITE_END();
