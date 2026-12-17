// UI core (ui.h): keys, layout, cache between frames, signals with a simulated mouse, draw list.
// No GPU: the draw list is only read. The font is the built in fallback (8 pixels per character, 10 per line), so
// sizes are exact numbers.

static arena_t g_tests_ui_memory;
static u64 g_tests_ui_memory_size; // push_arena (UIInit) takes from the end and shrinks it: restored for every test
static ui_draw_list_t g_tests_ui_draw; // big: not on the stack

struct tests_ui_t
{
	ui_atlas_t atlas;
	font_t font;
	ui_state_t ui;
	ui_input_t input;

	tests_ui_t()
	{
		static bool b_memory = false;
		if(!b_memory)
		{
			g_tests_ui_memory = push_arena(&g_memory.permanent, Megabyte(8));
			g_tests_ui_memory_size = g_tests_ui_memory.size;
			b_memory = true;
		}
		g_tests_ui_memory.used = 0;
		g_tests_ui_memory.size = g_tests_ui_memory_size;
		REQUIRE(UIAtlasInit(&atlas, &g_tests_ui_memory));
		REQUIRE(FontLoadFallback(&font, &atlas, 1));
		REQUIRE(UIInit(&ui, &g_tests_ui_memory));
		input = {};
		input.window_width = 800.0f;
		input.window_height = 600.0f;
	}

	void Begin()
	{
		UIBeginFrame(&ui, &input, &g_tests_ui_draw);
		UIDrawClear(&g_tests_ui_draw);
		UIPushFont(&ui, &font);
		UIPushTextPadding(&ui, 4.0f);
	}

	void End()
	{
		UIEndFrame(&ui);
		// Mouse events last one frame, like InputBeginFrame does.
		input.b_left_pressed = false;
		input.b_left_released = false;
	}

	void MoveMouse(f32 x, f32 y)
	{
		input.mouse_x = x;
		input.mouse_y = y;
	}

	void Press()
	{
		input.b_left_down = true;
		input.b_left_pressed = true;
	}

	void Release()
	{
		input.b_left_down = false;
		input.b_left_released = true;
	}
};

/** A box of fixed size in pixels, with the given flags. */
static ui_box_t*
TestsUIFixedBox(ui_state_t *ui, u32 flags, char *string, f32 width, f32 height)
{
	ui_box_t *box = UIBuildBox(ui, flags, string);
	box->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(height, 1.0f);
	return box;
}

#define CHECK_UI_RECT(rect, ex0, ey0, ex1, ey1) \
	CHECK((rect).x0 == doctest::Approx(ex0));   \
	CHECK((rect).y0 == doctest::Approx(ey0));   \
	CHECK((rect).x1 == doctest::Approx(ex1));   \
	CHECK((rect).y1 == doctest::Approx(ey1))

TEST_SUITE("ui")
{
	TEST_CASE("keys: seed, ## and ###")
	{
		CHECK(UIKeyFromString(0, "") == 0);
		CHECK(UIKeyFromString(0, "Save") != 0);
		CHECK(UIKeyFromString(0, "Save") == UIKeyFromString(0, "Save"));
		CHECK(UIKeyFromString(1, "Save") != UIKeyFromString(2, "Save"));       // same text, different parents
		CHECK(UIKeyFromString(0, "Save##a") != UIKeyFromString(0, "Save##b"));  // same text shown, different boxes
		CHECK(UIKeyFromString(0, "x 1.5###px") == UIKeyFromString(0, "x 2###px")); // the text changes, same box
	}

	TEST_CASE("text: only the part before ## is shown")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *a = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "Save##toolbar");
		ui_box_t *b = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "x 1.5###position_x");
		ui_box_t *c = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "Play");
		t.End();
		CHECK(std::string(a->text, a->text_length) == "Save");
		CHECK(std::string(b->text, b->text_length) == "x 1.5");
		CHECK(std::string(c->text, c->text_length) == "Play");
	}

	TEST_CASE("layout: a row of pixels, text content and parent percent")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *row = TestsUIFixedBox(&t.ui, 0, "row", 300, 100);
		row->child_layout_axis = UIAxis_X;
		UIPushParent(&t.ui, row);
		ui_box_t *fixed = TestsUIFixedBox(&t.ui, 0, "fixed", 50, 20);
		ui_box_t *text = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "abc"); // 3 * 8 + 2 * 4 wide, 10 + 4 high
		ui_box_t *half = UIBuildBox(&t.ui, 0, "half");
		half->pref_size[UIAxis_X] = UIParentPct(0.5f, 1.0f);
		half->pref_size[UIAxis_Y] = UIParentPct(1.0f, 1.0f);
		UIPopParent(&t.ui);
		t.End();

		CHECK_UI_RECT(row->rect, 0, 0, 300, 100);
		CHECK_UI_RECT(fixed->rect, 0, 0, 50, 20);
		CHECK_UI_RECT(text->rect, 50, 0, 82, 14);
		CHECK_UI_RECT(half->rect, 82, 0, 232, 100);
	}

	TEST_CASE("layout: a column sized by its children")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *column = UIBuildBox(&t.ui, 0, "column");
		column->pref_size[UIAxis_X] = UIChildrenSum(1.0f);
		column->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
		column->child_layout_axis = UIAxis_Y;
		UIPushParent(&t.ui, column);
		ui_box_t *a = TestsUIFixedBox(&t.ui, 0, "a", 40, 20);
		ui_box_t *b = TestsUIFixedBox(&t.ui, 0, "b", 70, 30);
		UIPopParent(&t.ui);
		ui_box_t *after = TestsUIFixedBox(&t.ui, 0, "after", 10, 10); // root lays out along x by default
		t.End();

		CHECK_UI_RECT(column->rect, 0, 0, 70, 50);
		CHECK_UI_RECT(a->rect, 0, 0, 40, 20);
		CHECK_UI_RECT(b->rect, 0, 20, 70, 50);
		CHECK_UI_RECT(after->rect, 70, 0, 80, 10);
	}

	TEST_CASE("layout: children that do not fit shrink by their strictness")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *row = TestsUIFixedBox(&t.ui, 0, "row", 100, 20);
		UIPushParent(&t.ui, row);
		ui_box_t *soft = UIBuildBox(&t.ui, 0, "soft");
		soft->pref_size[UIAxis_X] = UIPixels(80, 0.0f);   // can shrink to nothing
		soft->pref_size[UIAxis_Y] = UIPixels(50, 0.5f);   // too tall: can lose half
		ui_box_t *hard = TestsUIFixedBox(&t.ui, 0, "hard", 80, 10); // never shrinks
		UIPopParent(&t.ui);
		t.End();

		// 160 in 100: 60 too many, all of it from soft.
		CHECK(soft->size[UIAxis_X] == doctest::Approx(20));
		CHECK(hard->size[UIAxis_X] == doctest::Approx(80));
		CHECK_UI_RECT(hard->rect, 20, 0, 100, 10);
		// Across: 50 in 20, it may only lose 25.
		CHECK(soft->size[UIAxis_Y] == doctest::Approx(25));
	}

	TEST_CASE("layout: floating boxes go where they are told and take no room")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *panel = TestsUIFixedBox(&t.ui, 0, "panel", 200, 200);
		panel->flags |= UIBoxFlag_FloatingX | UIBoxFlag_FloatingY;
		panel->fixed_position[UIAxis_X] = 500;
		panel->fixed_position[UIAxis_Y] = 30;
		UIPushParent(&t.ui, panel);
		ui_box_t *inside = TestsUIFixedBox(&t.ui, 0, "inside", 10, 10);
		UIPopParent(&t.ui);
		ui_box_t *next = TestsUIFixedBox(&t.ui, 0, "next", 10, 10);
		t.End();

		CHECK_UI_RECT(panel->rect, 500, 30, 700, 230);
		CHECK_UI_RECT(inside->rect, 500, 30, 510, 40);
		CHECK_UI_RECT(next->rect, 0, 0, 10, 10); // the floating panel did not push it
	}

	TEST_CASE("clip: children are cut to a Clip box, also in the draw list")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *clip = TestsUIFixedBox(&t.ui, UIBoxFlag_Clip, "clip", 50, 50);
		UIPushParent(&t.ui, clip);
		ui_box_t *big = TestsUIFixedBox(&t.ui, UIBoxFlag_DrawBackground, "big", 80, 30);
		UIPopParent(&t.ui);
		t.End();

		CHECK_UI_RECT(big->rect, 0, 0, 80, 30);
		CHECK_UI_RECT(big->visible_rect, 0, 0, 50, 30);

		// One batch with the clip, holding the background quad.
		bool b_found = false;
		for(u32 idx = 0;
			idx < g_tests_ui_draw.batch_count;
			++idx)
		{
			ui_draw_batch_t *batch = &g_tests_ui_draw.batches[idx];
			if((batch->vertex_count == 6) && (batch->clip.x1 == 50.0f) && (batch->clip.y1 == 50.0f))
			{
				b_found = true;
			}
		}
		CHECK(b_found);
	}

	TEST_CASE("cache: a keyed box is the same box every frame and keeps its last rect")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *first = TestsUIFixedBox(&t.ui, 0, "box", 30, 20);
		t.End();

		t.Begin();
		ui_box_t *second = UIBuildBox(&t.ui, 0, "box");
		// Built but not laid out yet this frame: the rect is the last one (signals use it).
		CHECK(second == first);
		CHECK_UI_RECT(second->rect, 0, 0, 30, 20);
		second->pref_size[UIAxis_X] = UIPixels(30, 1.0f);
		second->pref_size[UIAxis_Y] = UIPixels(20, 1.0f);
		t.End();
	}

	TEST_CASE("cache: a box not declared for a frame is recycled")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *box = TestsUIFixedBox(&t.ui, 0, "gone", 30, 20);
		u64 key = box->key;
		t.End();

		t.Begin(); // not declared
		t.End();
		t.Begin(); // freed here
		CHECK(UIFindBox(&t.ui, key) == nullptr);
		CHECK_FALSE(box->b_in_use);
		t.End();
	}

	TEST_CASE("cache: the same key twice in a frame gives the second box no key")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *a = UIBuildBox(&t.ui, UIBoxFlag_Clickable, "twin");
		ui_box_t *b = UIBuildBox(&t.ui, UIBoxFlag_Clickable, "twin");
		t.End();
		CHECK(a != b);
		CHECK(a->key != 0);
		CHECK(b->key == 0);
	}

	TEST_CASE("cache: out of boxes gives a throwaway box, never a crash")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *last = 0;
		for(u32 idx = 0;
			idx < UI_MAX_BOXES + 10;
			++idx)
		{
			last = UIBuildBox(&t.ui, 0, ""); // keyless
		}
		REQUIRE(last != nullptr);
		CHECK(t.ui.b_out_of_boxes);
		last->flags = UIBoxFlag_DrawBackground; // writable
		t.End();

		t.Begin(); // the keyless boxes came back
		ui_box_t *box = UIBuildBox(&t.ui, 0, "fine");
		CHECK(box->b_in_use);
		CHECK_FALSE(t.ui.b_out_of_boxes);
		t.End();
	}

	TEST_CASE("signals: hover, press, click")
	{
		tests_ui_t t;
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30);
		t.End();

		t.MoveMouse(50, 15);
		t.Begin();
		ui_signal_t s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30));
		CHECK(s.b_hovering);
		CHECK_FALSE(s.b_pressed);
		CHECK(UIWantsMouse(&t.ui));
		t.End();

		t.Press();
		t.Begin();
		s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30));
		CHECK(s.b_pressed);
		CHECK(s.b_dragging);
		CHECK_FALSE(s.b_clicked);
		t.End();

		t.Release();
		t.Begin();
		s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30));
		CHECK(s.b_released);
		CHECK(s.b_clicked);
		CHECK_FALSE(s.b_dragging);
		t.End();
		CHECK(t.ui.active_key == 0);
	}

	TEST_CASE("signals: a click the same frame the mouse arrives (hot from the mouse of this frame)")
	{
		tests_ui_t t;
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30);
		t.End();

		// The mouse was elsewhere; it jumps onto the button and presses in the same frame.
		t.MoveMouse(10, 10);
		t.Press();
		t.Begin();
		ui_signal_t s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "button", 100, 30));
		CHECK(s.b_pressed);
		t.End();
	}

	TEST_CASE("signals: drag with delta, released outside is not a click")
	{
		tests_ui_t t;
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "handle", 20, 20);
		t.End();

		t.MoveMouse(10, 10);
		t.Press();
		t.Begin();
		UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "handle", 20, 20));
		t.End();

		t.MoveMouse(300, 45); // far outside: still dragging, and the UI keeps the mouse
		t.Begin();
		ui_signal_t s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "handle", 20, 20));
		CHECK(s.b_dragging);
		CHECK_FALSE(s.b_hovering);
		CHECK(s.drag_delta_x == doctest::Approx(290));
		CHECK(s.drag_delta_y == doctest::Approx(35));
		CHECK(UIWantsMouse(&t.ui));
		t.End();

		t.Release();
		t.Begin();
		s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "handle", 20, 20));
		CHECK(s.b_released);
		CHECK_FALSE(s.b_clicked);
		t.End();
		CHECK_FALSE(UIWantsMouse(&t.ui));
	}

	TEST_CASE("signals: only the active box gets the mouse while dragging")
	{
		tests_ui_t t;
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "a", 50, 50);
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "b", 50, 50);
		t.End();

		t.MoveMouse(25, 25);
		t.Press();
		t.Begin();
		UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "a", 50, 50));
		UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "b", 50, 50));
		t.End();

		t.MoveMouse(75, 25); // over b, a still held
		t.Begin();
		ui_signal_t a = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "a", 50, 50));
		ui_signal_t b = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "b", 50, 50));
		CHECK(a.b_dragging);
		CHECK_FALSE(b.b_hovering);
		t.End();
	}

	TEST_CASE("signals: what is drawn on top takes the mouse, backgrounds block it")
	{
		tests_ui_t t;
		auto build = [&t](ui_signal_t *out)
		{
			t.Begin();
			*out = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "under", 100, 100));
			ui_box_t *cover = TestsUIFixedBox(&t.ui, UIBoxFlag_DrawBackground, "cover", 60, 60);
			cover->flags |= UIBoxFlag_FloatingX | UIBoxFlag_FloatingY; // on top of the button
			t.End();
		};
		ui_signal_t s = {};
		build(&s);

		t.MoveMouse(30, 30); // under the cover
		build(&s);
		CHECK_FALSE(s.b_hovering);
		CHECK(UIWantsMouse(&t.ui)); // the panel takes it: the world below must not

		t.MoveMouse(80, 80); // on the visible part of the button
		build(&s);
		CHECK(s.b_hovering);

		t.MoveMouse(500, 500); // nothing of the UI
		build(&s);
		CHECK_FALSE(s.b_hovering);
		CHECK_FALSE(UIWantsMouse(&t.ui));
	}

	TEST_CASE("signals: a clipped away part of a box cannot be clicked")
	{
		tests_ui_t t;
		auto build = [&t](ui_signal_t *out)
		{
			t.Begin();
			ui_box_t *clip = TestsUIFixedBox(&t.ui, UIBoxFlag_Clip, "clip", 50, 50);
			UIPushParent(&t.ui, clip);
			*out = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "wide", 200, 20));
			UIPopParent(&t.ui);
			t.End();
		};
		ui_signal_t s = {};
		build(&s);
		t.MoveMouse(120, 10); // on the button, but outside the clip
		build(&s);
		CHECK_FALSE(s.b_hovering);
		t.MoveMouse(20, 10);
		build(&s);
		CHECK(s.b_hovering);
	}

	TEST_CASE("draw: background, border, text and the hot colour")
	{
		tests_ui_t t;
		ui_color_t background = UI_COLOR(40, 40, 40, 255);
		auto build = [&]()
		{
			t.Begin();
			UIPushBackgroundColor(&t.ui, background);
			ui_box_t *box = TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder |
			                                UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects, "Ok y", 100, 30);
			UISignalFromBox(&t.ui, box);
			UIPopBackgroundColor(&t.ui);
			t.End();
		};
		build();

		// Background (6) + border (4 x 6) + 3 visible characters (the space draws nothing).
		CHECK(g_tests_ui_draw.vertex_count == 6 + 24 + 18);
		CHECK(g_tests_ui_draw.vertices[0].color == background);
		CHECK_FALSE(g_tests_ui_draw.b_full);

		t.MoveMouse(50, 15);
		build();
		CHECK(g_tests_ui_draw.vertices[0].color == UI_COLOR(58, 58, 58, 255)); // + UI_HOT_BRIGHTEN
	}

	TEST_CASE("stacks: unbalanced pops are ignored, the defaults stay")
	{
		tests_ui_t t;
		t.Begin();
		UIPopBackgroundColor(&t.ui);
		UIPopBackgroundColor(&t.ui); // more pops than pushes
		ui_box_t *box = UIBuildBox(&t.ui, 0, "box");
		CHECK(box->background_color == UI_DEFAULT_BACKGROUND_COLOR);
		UIPopParent(&t.ui); // never below the root
		CHECK(UIBuildBox(&t.ui, 0, "child")->parent == t.ui.root);
		t.End();
	}

	TEST_CASE("font: the fallback measures 8 pixels per character, unknown characters too")
	{
		tests_ui_t t;
		CHECK(FontTextWidth(&t.font, "abc", 3) == doctest::Approx(24));
		CHECK(FontTextWidth(&t.font, "\x01\xe9", 2) == doctest::Approx(16));
		CHECK(FontLineHeight(&t.font) == doctest::Approx(10));
		CHECK(t.font.b_fallback);
	}

	TEST_CASE("font: Inter and JetBrains Mono load (the editor's fonts)")
	{
		tests_ui_t t;
		font_t inter = {};
		font_t mono = {};
		REQUIRE(FontLoad(&inter, &t.atlas, &g_tests_ui_memory, "../data/editor/fonts/Inter-Regular.ttf", "Inter", 15));
		REQUIRE(FontLoad(&mono, &t.atlas, &g_tests_ui_memory, "../data/editor/fonts/JetBrainsMono-Regular.ttf", "JetBrains Mono", 14));
		CHECK_FALSE(inter.b_fallback);
		CHECK_FALSE(mono.b_fallback);
		// Proportional vs monospaced.
		CHECK(FontTextWidth(&inter, "i", 1) < FontTextWidth(&inter, "W", 1));
		CHECK(FontTextWidth(&mono, "i", 1) == FontTextWidth(&mono, "W", 1));
		CHECK(FontLineHeight(&inter) > 15.0f);
	}

	TEST_CASE("font: a missing file or a wrong family falls back to the built in font")
	{
		tests_ui_t t;
		font_t missing = {};
		font_t wrong = {};
		CHECK(FontLoad(&missing, &t.atlas, &g_tests_ui_memory, "../data/editor/fonts/nope.ttf", "Inter", 16));
		CHECK(missing.b_fallback);
		CHECK(FontTextWidth(&missing, "a", 1) == doctest::Approx(16)); // 16 px -> 2x
		CHECK(FontLoad(&wrong, &t.atlas, &g_tests_ui_memory, "../data/editor/fonts/Inter-Regular.ttf", "Not Inter", 15));
		CHECK(wrong.b_fallback);
	}

	TEST_CASE("atlas: full or frozen atlases refuse more, without overflowing")
	{
		tests_ui_t t;
		u32 x = 0;
		u32 y = 0;
		CHECK(UIAtlasAllocate(&t.atlas, 100, 100, &x, &y));
		CHECK_FALSE(UIAtlasAllocate(&t.atlas, UI_ATLAS_WIDTH + 1, 10, &x, &y));
		CHECK_FALSE(UIAtlasAllocate(&t.atlas, 10, UI_ATLAS_HEIGHT, &x, &y));
		t.atlas.b_uploaded = true; // what UIAtlasUpload does (without the renderer)
		CHECK_FALSE(UIAtlasAllocate(&t.atlas, 1, 1, &x, &y));
	}
}
