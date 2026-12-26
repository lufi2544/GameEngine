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
	u8 text[64]; // what input.text points to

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
		// Mouse events, text and key presses last one frame, like InputBeginFrame does.
		input.b_left_pressed = false;
		input.b_left_released = false;
		input.b_right_pressed = false;
		input.text = 0;
		input.text_count = 0;
		input.b_enter_pressed = false;
		input.b_escape_pressed = false;
		input.wheel = 0.0f;
	}

	// Text typed this frame; '\b' is a backspace.
	void Type(char *typed)
	{
		u32 count = 0;
		for(char *at = typed;
			*at && (count < sizeof(text));
			++at)
		{
			text[count++] = (*at == '\b') ? (u8)UI_TEXT_BACKSPACE : (u8)*at;
		}
		input.text = text;
		input.text_count = count;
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

	TEST_CASE("draw list: an image goes in a batch with its texture, and what follows is of the atlas again")
	{
		ui_draw_list_t *list = &g_tests_ui_draw;
		ui_rect_t rect = { 0.0f, 0.0f, 10.0f, 10.0f };
		ui_rect_t uv = { 0.25f, 0.0f, 0.5f, 1.0f };
		UIDrawClear(list);
		UIDrawImage(list, rect, uv, UI_COLOR(255, 255, 255, 255), 5);
		CHECK_EQ(list->batch_count, 1u); // nothing before it: the same batch
		CHECK_EQ(list->batches[0].texture, 5u);
		CHECK_EQ(list->vertices[0].u, 0.25f);
		UIDrawImage(list, rect, uv, UI_COLOR(255, 255, 255, 255), 5);
		CHECK_EQ(list->batch_count, 1u);
		UIDrawRect(list, rect, UI_COLOR(1, 2, 3, 255));
		REQUIRE_EQ(list->batch_count, 2u);
		CHECK_EQ(list->batches[1].texture, 0u);
		CHECK_EQ(list->batches[1].first_vertex, 12u);
		UIDrawSetClip(list, ui_rect_t{ 0.0f, 0.0f, 5.0f, 5.0f });
		UIDrawImage(list, ui_rect_t{ 6.0f, 6.0f, 9.0f, 9.0f }, uv, UI_COLOR(255, 255, 255, 255), 7); // cut away: no batch
		UIDrawRect(list, rect, UI_COLOR(1, 2, 3, 255));
		CHECK_EQ(list->batch_count, 3u);
		CHECK_EQ(list->batches[2].texture, 0u);
	}

	TEST_CASE("draw list: a line in any direction, as wide as asked with soft edges, and nothing of it out of the clip")
	{
		ui_draw_list_t *list = &g_tests_ui_draw;
		ui_color_t color = UI_COLOR(10, 20, 30, 255);
		UIDrawClear(list);
		ui_point_t across[] = { { 0.0f, 10.0f }, { 50.0f, 10.0f } };
		UIDrawLine(list, across, ArrayCount(across), 3.0f, color);
		REQUIRE_EQ(list->vertex_count, 18u); // an edge, the middle and the other edge
		CHECK_EQ(list->batch_count, 1u);
		CHECK_EQ(list->vertices[0].y, 8.0f);
		CHECK_EQ(list->vertices[0].color, (color & 0x00FFFFFF));
		CHECK_EQ(list->vertices[2].y, 9.0f);
		CHECK_EQ(list->vertices[2].color, color);
		CHECK_EQ(list->vertices[17].y, 12.0f);

		// So thin that it is only its edges.
		UIDrawClear(list);
		UIDrawLine(list, across, ArrayCount(across), 1.0f, color);
		CHECK_EQ(list->vertex_count, 12u);

		// Slanted, and a corner: both stretches end in the same place.
		UIDrawClear(list);
		ui_point_t corner[] = { { 0.0f, 0.0f }, { 30.0f, 40.0f }, { 60.0f, 0.0f } };
		UIDrawLine(list, corner, ArrayCount(corner), 3.0f, color);
		REQUIRE_EQ(list->vertex_count, 36u);
		CHECK_EQ(list->vertices[0].x, doctest::Approx(1.6f));
		CHECK_EQ(list->vertices[0].y, doctest::Approx(-1.2f));
		CHECK_EQ(list->vertices[1].x, list->vertices[18].x);
		CHECK_EQ(list->vertices[1].y, list->vertices[18].y);

		// Out of the clip: only the stretch that is in it.
		UIDrawClear(list);
		UIDrawSetClip(list, ui_rect_t{ 40.0f, 0.0f, 100.0f, 100.0f });
		UIDrawLine(list, corner, ArrayCount(corner), 3.0f, color);
		CHECK_EQ(list->vertex_count, 18u);
	}

	TEST_CASE("anchors: stretched, a point with a size, a corner; whole pixels; the offsets times the scale")
	{
		ui_rect_t parent = { 0.0f, 0.0f, 800.0f, 600.0f };
		ui_rect_t stretched = UIRectFromAnchors(parent, ui_anchors_t{ 0.0f, 0.0f, 1.0f, 1.0f }, ui_rect_t{ 10.0f, 20.0f, -10.0f, -20.0f }, 1.0f);
		CHECK_UI_RECT(stretched, 10.0f, 20.0f, 790.0f, 580.0f);
		ui_rect_t centred = UIRectFromAnchors(parent, ui_anchors_t{ 0.5f, 0.5f, 0.5f, 0.5f }, ui_rect_t{ -50.0f, -25.0f, 50.0f, 25.0f }, 2.0f);
		CHECK_UI_RECT(centred, 300.0f, 250.0f, 500.0f, 350.0f);
		ui_rect_t corner = UIRectFromAnchors(parent, ui_anchors_t{ 1.0f, 1.0f, 1.0f, 1.0f }, ui_rect_t{ -100.0f, -40.0f, -10.0f, -10.0f }, 1.0f);
		CHECK_UI_RECT(corner, 700.0f, 560.0f, 790.0f, 590.0f);
		ui_rect_t inside = UIRectFromAnchors(ui_rect_t{ 100.0f, 50.0f, 301.0f, 151.0f }, ui_anchors_t{ 0.5f, 0.0f, 0.5f, 0.0f },
		                                     ui_rect_t{ -10.0f, 0.0f, 10.0f, 5.0f }, 1.0f);
		CHECK_UI_RECT(inside, 191.0f, 50.0f, 211.0f, 55.0f); // 200.5 rounds up: whole pixels

		CHECK_EQ(UIScaleForWindow(1920.0f, 1080.0f, 640.0f, 360.0f), 3u);
		CHECK_EQ(UIScaleForWindow(1280.0f, 719.0f, 640.0f, 360.0f), 1u); // never 1.99: whole steps
		CHECK_EQ(UIScaleForWindow(700.0f, 1080.0f, 640.0f, 360.0f), 1u); // a narrow one: both sides fit
		CHECK_EQ(UIScaleForWindow(100.0f, 100.0f, 640.0f, 360.0f), 1u);  // at least 1
		CHECK_EQ(UIScaleForWindow(1920.0f, 1080.0f, 640.0f, 0.0f), 1u);
	}

	TEST_CASE_FIXTURE(tests_ui_t, "text scale: the letters, and the size they take, a whole number of times bigger")
	{
		Begin();
		UIPushTextScale(&ui, 2.0f);
		ui_box_t *label = UIBuildBox(&ui, UIBoxFlag_DrawText, "abc");
		UIPopTextScale(&ui);
		ui_box_t *normal = UIBuildBox(&ui, UIBoxFlag_DrawText, "abc");
		End();
		CHECK_EQ(label->size[UIAxis_X], 3.0f * 8.0f * 2.0f + 2.0f * 4.0f); // the padding is not scaled
		CHECK_EQ(label->size[UIAxis_Y], 10.0f * 2.0f + 4.0f);
		CHECK_EQ(normal->size[UIAxis_X], 3.0f * 8.0f + 2.0f * 4.0f);
		// The first letter's quad is twice as big as the same letter unscaled.
		ui_vertex_t *first = &g_tests_ui_draw.vertices[0];
		u32 per_letter = 6;
		ui_vertex_t *unscaled = &g_tests_ui_draw.vertices[3 * per_letter];
		f32 scaled_width = first[1].x - first[0].x;
		f32 unscaled_width = unscaled[1].x - unscaled[0].x;
		CHECK(scaled_width != 0.0f);
		CHECK_EQ(scaled_width, 2.0f * unscaled_width);
	}

	TEST_CASE_FIXTURE(tests_ui_t, "a box at a rect: where it says in its parent, of that size, taking no room in its layout")
	{
		Begin();
		ui_box_t *parent = TestsUIFixedBox(&ui, 0, "parent", 300.0f, 200.0f);
		parent->fixed_position[UIAxis_X] = 50.0f;
		parent->fixed_position[UIAxis_Y] = 40.0f;
		parent->flags |= UIBoxFlag_FloatingX | UIBoxFlag_FloatingY;
		UIPushParent(&ui, parent);
		ui_box_t *placed = UIBuildBoxAt(&ui, 0, "placed", ui_rect_t{ 10.0f, 20.0f, 60.0f, 50.0f });
		ui_box_t *after = TestsUIFixedBox(&ui, 0, "after", 30.0f, 30.0f);
		UIPopParent(&ui);
		End();
		CHECK_UI_RECT(placed->rect, 60.0f, 60.0f, 110.0f, 90.0f);
		CHECK_UI_RECT(after->rect, 50.0f, 40.0f, 80.0f, 70.0f); // the first in the layout: the placed one took no room
	}

	TEST_CASE_FIXTURE(tests_ui_t, "an image: its texture and its rect of it, tinted; it takes no mouse")
	{
		MoveMouse(20.0f, 20.0f);
		for(u32 frame = 0;
			frame < 2;
			++frame)
		{
			Begin();
			UIImage(&ui, "###portrait", 9, ui_rect_t{ 0.5f, 0.0f, 1.0f, 0.5f }, UI_COLOR(255, 0, 0, 255), 64.0f, 32.0f);
			End();
		}
		REQUIRE(g_tests_ui_draw.batch_count >= 1);
		b32 b_found = false;
		for(u32 idx = 0;
			idx < g_tests_ui_draw.batch_count;
			++idx)
		{
			ui_draw_batch_t *batch = &g_tests_ui_draw.batches[idx];
			if((batch->texture == 9) && (batch->vertex_count == 6))
			{
				ui_vertex_t *vertex = &g_tests_ui_draw.vertices[batch->first_vertex];
				CHECK_EQ(vertex[0].u, 0.5f);
				CHECK_EQ(vertex[0].color, UI_COLOR(255, 0, 0, 255));
				b_found = true;
			}
		}
		CHECK(b_found);
		Begin();
		CHECK_FALSE(UIWantsMouse(&ui));
		End();
	}

	TEST_CASE_FIXTURE(tests_ui_t, "an image button: a veil over it when hot, clicked when pressed and released on it; disabled, never clicked")
	{
		u32 vertices_alone = 0;
		Begin();
		UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, false);
		End();
		vertices_alone = g_tests_ui_draw.vertex_count;

		MoveMouse(40.0f, 60.0f);
		Begin();
		ui_signal_t hot = UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, false);
		End();
		CHECK(hot.b_hovering);
		CHECK_EQ(g_tests_ui_draw.vertex_count, vertices_alone + 6); // the veil

		Press();
		Begin();
		UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, false);
		End();
		Release();
		Begin();
		ui_signal_t clicked = UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, false);
		End();
		CHECK(clicked.b_clicked);

		Press();
		Begin();
		UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, true);
		End();
		Release();
		Begin();
		CHECK(UIWantsMouse(&ui)); // disabled, it still takes the mouse: nothing behind gets the click
		ui_signal_t disabled = UIImageButton(&ui, "###card", 3, ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f }, 80.0f, 120.0f, true);
		End();
		CHECK_FALSE(disabled.b_clicked);
		CHECK_EQ(disabled.box->image_color, UI_IMAGE_DISABLED_COLOR);
	}

	TEST_CASE_FIXTURE(tests_ui_t, "a progress bar: filled from the left in whole pixels, kept inside 0..1, and it takes no mouse")
	{
		MoveMouse(10.0f, 5.0f);
		ui_box_t *bar = 0;
		ui_box_t *full = 0;
		for(u32 frame = 0;
			frame < 2;
			++frame)
		{
			Begin();
			UIColumnBegin(&ui, "");
			bar = UIProgressBar(&ui, "###health", 0.333f, 90.0f, 8.0f, UI_COLOR(0, 255, 0, 255), UI_COLOR(40, 0, 0, 255));
			full = UIProgressBar(&ui, "###over", 7.0f, 90.0f, 8.0f, UI_COLOR(0, 255, 0, 255), UI_COLOR(40, 0, 0, 255));
			UIColumnEnd(&ui);
			End();
		}
		CHECK_EQ(bar->size[UIAxis_X], 90.0f);
		REQUIRE(bar->first != nullptr);
		CHECK_EQ(bar->first->size[UIAxis_X], 30.0f); // 29.97, whole
		CHECK_EQ(bar->first->size[UIAxis_Y], 8.0f);
		CHECK_EQ(full->first->size[UIAxis_X], 90.0f);
		Begin();
		CHECK_FALSE(UIWantsMouse(&ui));
		End();
	}

	TEST_CASE("text: only the part before ## is shown")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *a = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "Save##toolbar");
		ui_box_t *b = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "x 1.5###position_x");
		ui_box_t *c = UIBuildBox(&t.ui, UIBoxFlag_DrawText, "Play");
		t.End();
		CHECK(TestsText(a->text, a->text_length) == "Save");
		CHECK(TestsText(b->text, b->text_length) == "x 1.5");
		CHECK(TestsText(c->text, c->text_length) == "Play");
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

	TEST_CASE("signals: a drag starts only after UI_DRAG_THRESHOLD pixels, and stays started until the release")
	{
		tests_ui_t t;
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "field", 100, 30);
		t.End();

		auto signal = [&]()
		{
			t.Begin();
			ui_signal_t s = UISignalFromBox(&t.ui, TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "field", 100, 30));
			t.End();
			return s;
		};

		t.MoveMouse(50, 15);
		t.Press();
		CHECK_FALSE(signal().b_drag_started);
		t.MoveMouse(52, 16); // a wobble
		ui_signal_t s = signal();
		CHECK(s.b_dragging);
		CHECK_FALSE(s.b_drag_started);
		t.MoveMouse(54, 15); // 4 pixels
		CHECK(signal().b_drag_started);
		t.MoveMouse(50, 15); // back where it was pressed: still a drag
		CHECK(signal().b_drag_started);
		t.Release();
		CHECK(signal().b_drag_started); // the release frame says it was a drag

		t.Press(); // a new press starts over
		CHECK_FALSE(signal().b_drag_started);
	}

	TEST_CASE("focus: the keyboard is the UI's while a box has the focus; it goes with the box")
	{
		tests_ui_t t;
		t.Begin();
		ui_box_t *field = TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "field", 100, 30);
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		UISetFocus(&t.ui, field, (char*)"1.5", 3);
		CHECK(UIWantsKeyboard(&t.ui));
		CHECK_EQ(t.ui.edit_length, 3u);
		CHECK(t.ui.b_edit_select_all);
		t.End();

		// Declared again: it keeps the focus.
		t.Begin();
		TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, "field", 100, 30);
		CHECK(UIWantsKeyboard(&t.ui));
		t.End();

		// A frame without it: the focus goes with it.
		t.Begin();
		t.End();
		t.Begin();
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		t.End();

		// A keyless box cannot have the focus.
		t.Begin();
		UISetFocus(&t.ui, TestsUIFixedBox(&t.ui, 0, "", 10, 10), (char*)"a", 1);
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		t.End();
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
		char inter_path[PLATFORM_MAX_PATH];
		char mono_path[PLATFORM_MAX_PATH];
		PathsJoin(inter_path, sizeof(inter_path), EditorContentDir(), (char*)"fonts/Inter-Regular.ttf");
		PathsJoin(mono_path, sizeof(mono_path), EngineContentDir(), (char*)"fonts/JetBrainsMono-Regular.ttf");
		REQUIRE(FontLoad(&inter, &t.atlas, &g_tests_ui_memory, inter_path, "Inter", 15));
		REQUIRE(FontLoad(&mono, &t.atlas, &g_tests_ui_memory, mono_path, "JetBrains Mono", 14));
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
		char missing_path[PLATFORM_MAX_PATH];
		char inter_path[PLATFORM_MAX_PATH];
		PathsJoin(missing_path, sizeof(missing_path), EditorContentDir(), (char*)"fonts/nope.ttf");
		PathsJoin(inter_path, sizeof(inter_path), EditorContentDir(), (char*)"fonts/Inter-Regular.ttf");
		CHECK(FontLoad(&missing, &t.atlas, &g_tests_ui_memory, missing_path, "Inter", 16));
		CHECK(missing.b_fallback);
		CHECK(FontTextWidth(&missing, "a", 1) == doctest::Approx(16)); // 16 px -> 2x
		CHECK(FontLoad(&wrong, &t.atlas, &g_tests_ui_memory, inter_path, "Not Inter", 15));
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

// Widgets (ui_widgets.h).
TEST_SUITE("ui")
{
	static string_t
	TestsUIFormat(f32 value, u32 decimals)
	{
		char text[64];
		u32 length = UIFormatF32(text, sizeof(text), value, decimals);
		return TestsText(text, length);
	}

	TEST_CASE("widgets: numbers are shown with few decimals")
	{
		CHECK(TestsUIFormat(1.5f, 3) == "1.5");
		CHECK(TestsUIFormat(-0.25f, 3) == "-0.25");
		CHECK(TestsUIFormat(3.0f, 3) == "3");
		CHECK(TestsUIFormat(0.05f, 3) == "0.05");
		CHECK(TestsUIFormat(3.1660814f, 3) == "3.166");
		CHECK(TestsUIFormat(2.9996f, 3) == "3");
		CHECK(TestsUIFormat(-0.0001f, 3) == "0");      // rounds to zero: no "-0"
		CHECK(TestsUIFormat(0.0f, 3) == "0");
		CHECK(TestsUIFormat(12.5f, 0) == "13");
		CHECK(TestsUIFormat(10000000.0f, 3) == "10000000"); // huge: TextWriteF32
		char tiny[2];
		CHECK(UIFormatF32(tiny, sizeof(tiny), 1.25f, 3) == 0); // does not fit: nothing
	}

	TEST_CASE("widgets: a button is clicked by press and release on it")
	{
		tests_ui_t t;
		bool b_clicked = false;
		auto build = [&]()
		{
			t.Begin();
			b_clicked = UIButton(&t.ui, "Save").b_clicked;
			t.End();
		};
		build();
		t.MoveMouse(5, 5);
		t.Press();
		build();
		CHECK_FALSE(b_clicked);
		t.Release();
		build();
		CHECK(b_clicked);
	}

	TEST_CASE("widgets: a checkbox toggles, also clicking its square")
	{
		tests_ui_t t;
		b32 value = false;
		auto build = [&]()
		{
			t.Begin();
			UICheckbox(&t.ui, "Grid", &value);
			t.End();
		};
		build();

		// The square is at the left (a piece of the checkbox, it must not block it).
		t.MoveMouse(5, 5);
		t.Press();
		build();
		t.Release();
		build();
		CHECK(value);

		// Now on the text.
		t.MoveMouse(30, 5);
		t.Press();
		build();
		t.Release();
		build();
		CHECK_FALSE(value);
	}

	TEST_CASE("widgets: dragging a number changes it, Ctrl snaps")
	{
		tests_ui_t t;
		f32 value = 1.0f;
		ui_signal_t signal = {};
		auto build = [&]()
		{
			t.Begin();
			signal = UIDragNumber(&t.ui, "x###position_x", &value, 0.1f, 0.5f);
			t.End();
		};
		build();
		ui_rect_t field = signal.box->rect;
		CHECK(field.x0 == doctest::Approx(16 + t.ui.theme.row_gap)); // after the label "x" (8 + 2 * 4) and the gap
		CHECK(field.x1 - field.x0 == doctest::Approx(UI_DRAG_NUMBER_WIDTH));

		t.MoveMouse(field.x0 + 10, field.y0 + 5);
		t.Press();
		build();
		CHECK(signal.b_pressed);

		t.MoveMouse(field.x0 + 23, field.y0 + 5); // 13 pixels: +1.3
		build();
		CHECK(signal.b_dragging);
		CHECK(value == doctest::Approx(2.3f));
		CHECK(TestsText(signal.box->text, signal.box->text_length) == "2.3"); // shown the same frame

		t.input.b_ctrl = true;
		build();
		CHECK(value == doctest::Approx(2.5f));

		t.input.b_ctrl = false;
		t.MoveMouse(field.x0 + 400, field.y0 + 5); // far outside the field: still dragging
		build();
		CHECK(value == doctest::Approx(1.0f + 39.0f));

		t.Release();
		build();
		CHECK(signal.b_released);
		CHECK(value == doctest::Approx(40.0f));

		// After the drag, moving the mouse changes nothing.
		t.MoveMouse(field.x0, field.y0);
		build();
		CHECK(value == doctest::Approx(40.0f));
	}

	TEST_CASE("widgets: a click on a number types into it; Enter accepts, Esc cancels, a click elsewhere accepts")
	{
		tests_ui_t t;
		f32 value = 1.0f;
		ui_signal_t signal = {};
		auto build = [&]()
		{
			t.Begin();
			signal = UIDragNumber(&t.ui, "x###position_x", &value, 0.1f, 0.5f);
			t.End();
		};
		auto shown = [&]()
		{
			return TestsText(signal.box->text, signal.box->text_length);
		};
		build();
		ui_rect_t field = signal.box->rect;
		f32 x = field.x0 + 10;
		f32 y = field.y0 + 5;

		// A click that wobbles 2 pixels: not a drag, the value does not move; it types.
		t.MoveMouse(x, y);
		t.Press();
		build();
		t.MoveMouse(x + 2, y);
		build();
		t.Release();
		build();
		CHECK(value == 1.0f);
		CHECK(UIWantsKeyboard(&t.ui));
		CHECK(t.ui.b_edit_select_all);
		CHECK(shown() == "1|");

		// The first key replaces the selected value; letters are not part of a number; backspace deletes.
		t.Type((char*)"25a\b.75");
		build();
		CHECK(shown() == "2.75|");
		CHECK(value == 1.0f); // nothing until accepted
		t.input.b_enter_pressed = true;
		build();
		CHECK(signal.b_committed);
		CHECK(value == doctest::Approx(2.75f));
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		CHECK(shown() == "2.75");

		// Typing and Enter in the same frame keeps what was typed.
		t.MoveMouse(x, y);
		t.Press();
		build();
		t.Release();
		build();
		t.Type((char*)"-3");
		t.input.b_enter_pressed = true;
		build();
		CHECK(value == doctest::Approx(-3.0f));

		// Esc: as it was.
		t.Press();
		build();
		t.Release();
		build();
		t.Type((char*)"9");
		build();
		t.input.b_escape_pressed = true;
		build();
		CHECK_FALSE(signal.b_committed);
		CHECK(value == doctest::Approx(-3.0f));
		CHECK_FALSE(UIWantsKeyboard(&t.ui));

		// Not a number: the value stays.
		t.Press();
		build();
		t.Release();
		build();
		t.Type((char*)"1-");
		t.input.b_enter_pressed = true;
		build();
		CHECK_FALSE(signal.b_committed);
		CHECK(value == doctest::Approx(-3.0f));

		// A press somewhere else accepts it.
		t.Press();
		build();
		t.Release();
		build();
		t.Type((char*)"4");
		build();
		t.MoveMouse(700, 500);
		t.Press();
		build();
		CHECK(signal.b_committed);
		CHECK(value == doctest::Approx(4.0f));
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		t.Release();
		build();
	}

	TEST_CASE("widgets: a text field types on a click and gives the text when accepted")
	{
		tests_ui_t t;
		string_t stored = TestsText("../data/a.png");
		ui_signal_t signal = {};
		auto build = [&]()
		{
			t.Begin();
			signal = UITextField(&t.ui, "texture###texture", stored.to_cstr(), stored.size);
			if(signal.b_committed)
			{
				u32 length = 0;
				char *text = UIEditText(&t.ui, &length);
				stored = TestsText(text, length);
			}
			t.End();
		};
		build();
		CHECK(TestsText(signal.box->text, signal.box->text_length) == "../data/a.png");
		ui_rect_t field = signal.box->rect;
		CHECK(field.x1 - field.x0 == doctest::Approx(UI_TEXT_FIELD_WIDTH));

		t.MoveMouse(field.x0 + 10, field.y0 + 5);
		t.Press();
		build();
		t.Release();
		build();
		CHECK(UIWantsKeyboard(&t.ui));

		t.Type((char*)"../data/b.pnx\bg");
		build();
		CHECK(TestsText(signal.box->text, signal.box->text_length) == "../data/b.png|");
		CHECK(stored == "../data/a.png");
		t.input.b_enter_pressed = true;
		build();
		CHECK(signal.b_committed);
		CHECK(stored == "../data/b.png");
		CHECK(TestsText(signal.box->text, signal.box->text_length) == "../data/b.png");

		// Esc keeps the old text.
		t.Press();
		build();
		t.Release();
		build();
		t.Type((char*)"zzz");
		build();
		t.input.b_escape_pressed = true;
		build();
		CHECK(stored == "../data/b.png");
	}

	TEST_CASE("widgets: a text area has the lines its text needs, and a click puts the caret where it is")
	{
		tests_ui_t t;
		string_t stored = TestsText("one two three four");
		ui_signal_t signal = {};
		auto build = [&]()
		{
			t.Begin();
			UIPanelBegin(&t.ui, "p###p", { 0.0f, 0.0f, 500.0f, 500.0f });
			signal = UITextArea(&t.ui, "text###text", stored.to_cstr(), stored.size, 88.0f); // ten letters of 8 pixels, and the padding
			if(signal.b_committed)
			{
				u32 length = 0;
				char *text = UIEditText(&t.ui, &length);
				stored = TestsText(text, length);
			}
			UIPanelEnd(&t.ui);
			t.End();
		};
		auto line = [&](u32 idx) -> string_t
		{
			ui_box_t *box = signal.box->first;
			for(u32 at = 0;
				box && (at < idx);
				++at)
			{
				box = box->next;
			}
			return box ? TestsText(box->text, box->text_length) : TestsText("");
		};
		auto click = [&](f32 x, f32 y)
		{
			t.MoveMouse(signal.box->rect.x0 + x, signal.box->rect.y0 + y);
			t.Press();
			build();
			t.Release();
			build();
		};
		build();
		build();
		CHECK(line(0) == "one two ");
		CHECK(line(1) == "three four");
		CHECK(line(2) == "");
		f32 height = signal.box->rect.y1 - signal.box->rect.y0;
		f32 row = height * 0.5f;

		// In "three", after the t: nothing is selected, it is written in there.
		click(4.0f + 9.0f, row + 4.0f);
		CHECK_EQ(t.ui.edit_caret, 9u);
		t.Type((char*)"xy\b");
		build();
		CHECK(TestsText(t.ui.edit_text, t.ui.edit_length) == "one two txhree four");
		build();
		CHECK(signal.box->rect.y1 - signal.box->rect.y0 > height); // it grew: "four" went down

		// Another click moves it, before the caret and after it; past the end, the end.
		click(4.0f, 4.0f);
		CHECK(t.ui.focus_key != 0);
		CHECK_EQ(t.ui.edit_caret, 0u);
		t.Type((char*)"A");
		build();
		click(80.0f, row * 2.0f + 4.0f);
		CHECK_EQ(t.ui.edit_caret, t.ui.edit_length);
		t.Type((char*)"!");
		build();
		t.input.b_enter_pressed = true;
		build();
		CHECK(stored == "Aone two txhree four!");

		// Empty, one line.
		stored = TestsText("");
		build();
		build();
		CHECK(signal.box->rect.y1 - signal.box->rect.y0 == doctest::Approx(row));
	}

	TEST_CASE("widgets: a dropdown opens a list over everything; an item picks and closes; outside, Esc or not declaring closes")
	{
		tests_ui_t t;
		string_t current = TestsText("a.png");
		string_t picked = TestsText("");
		bool b_open = false;
		bool b_declare = true;
		bool b_behind_clicked = false;
		f32 behind_top = 400.0f; // moved under the dropdown after the first frame: the list must cover it
		ui_box_t *field = 0;
		auto build = [&]()
		{
			t.Begin();
			picked = TestsText("");
			UIPanelBegin(&t.ui, "Panel", { 10.0f, 10.0f, 330.0f, 10.0f }); // clips its children
			if(b_declare)
			{
				b_open = UIDropdownBegin(&t.ui, "texture###tex", current.to_cstr(), current.size);
				field = UIFindBox(&t.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), "Panel"), "###ui_panel_contents"), "###tex"));
				if(b_open)
				{
					const char *items[3] = { "a.png", "b.png", "c.png" };
					for(int idx = 0; idx < 3; ++idx)
					{
						if(UIDropdownItem(&t.ui, (char*)items[idx], current == items[idx]))
						{
							picked = TestsText((char*)items[idx]);
						}
					}
					UIDropdownEnd(&t.ui);
				}
			}
			UIPanelEnd(&t.ui);
			// Declared after the dropdown's panel: without the popup layer it would be drawn over the list.
			UIPanelBegin(&t.ui, "Behind", { 10.0f, behind_top, 330.0f, behind_top + 200.0f });
			ui_box_t *behind = UIBuildBox(&t.ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground, "behind");
			behind->pref_size[UIAxis_X] = UIParentPct(1.0f, 1.0f);
			behind->pref_size[UIAxis_Y] = UIPixels(150.0f, 1.0f);
			b_behind_clicked = UISignalFromBox(&t.ui, behind).b_clicked;
			UIPanelEnd(&t.ui);
			t.End();
		};
		auto click = [&](f32 x, f32 y)
		{
			t.MoveMouse(x, y);
			t.Press();
			build();
			t.Release();
			build();
		};

		build();
		REQUIRE(field != nullptr);
		ui_rect_t field_rect = field->rect;
		CHECK(TestsText(field->text, field->text_length) == "a.png");
		behind_top = field_rect.y1 + 2.0f;
		build();
		CHECK_FALSE(b_open);

		// Open: the list is under the field, as wide, over the panel behind.
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		REQUIRE(b_open);
		CHECK(UIWantsKeyboard(&t.ui)); // Esc is the list's
		build();
		ui_box_t *b_item = UIFindBox(&t.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box"), "b.png"));
		REQUIRE(b_item != nullptr);
		CHECK(b_item->rect.y0 >= field_rect.y1 - 0.5f);
		CHECK(b_item->rect.x0 == doctest::Approx(field_rect.x0));
		CHECK(b_item->rect.x1 == doctest::Approx(field_rect.x1));
		CHECK(b_item->rect.y0 > behind_top); // really over the panel behind

		// An item: picked, closed, the panel behind got nothing.
		click(b_item->rect.x0 + 5, b_item->rect.y0 + 3);
		CHECK(picked == "b.png");
		CHECK_FALSE(b_behind_clicked);
		current = picked;
		build();
		CHECK_FALSE(b_open);

		// A press outside (on the panel behind): closes, eaten, the panel behind is not clicked.
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		REQUIRE(b_open);
		build();
		t.MoveMouse(field_rect.x0 + 200, behind_top + 180.0f);
		t.Press();
		build();
		CHECK(UIWantsMouse(&t.ui));
		CHECK_FALSE(b_open);
		t.Release();
		build();
		CHECK_FALSE(b_behind_clicked);
		CHECK(picked.is_empty());

		// Clicking the field again while open closes it (the press outside the list), it does not reopen.
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		REQUIRE(b_open);
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		CHECK_FALSE(b_open);

		// Esc closes.
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		REQUIRE(b_open);
		t.input.b_escape_pressed = true;
		build();
		CHECK_FALSE(b_open);
		CHECK_FALSE(UIWantsKeyboard(&t.ui));

		// Not declared for a frame: closed.
		click(field_rect.x0 + 10, field_rect.y0 + 5);
		REQUIRE(b_open);
		b_declare = false;
		build();
		b_declare = true;
		build();
		CHECK_FALSE(b_open);
		CHECK(current == "b.png");
	}

	TEST_CASE("widgets: a panel floats at its rect, as tall as its contents, and takes the mouse")
	{
		tests_ui_t t;
		ui_box_t *contents = 0;
		ui_box_t *button = 0;
		auto build = [&]()
		{
			t.Begin();
			contents = UIPanelBegin(&t.ui, "Inspector", ui_rect_t{ 100, 50, 300, 50 });
			button = UIButton(&t.ui, "Ok").box;
			UIPanelEnd(&t.ui);
			t.End();
		};
		build();

		ui_box_t *panel = contents->parent;
		ui_box_t *bar = panel->first;
		CHECK(TestsText(bar->text, bar->text_length) == "Inspector");
		CHECK_UI_RECT(bar->rect, 100, 50, 300, 64);                   // title: whole width, one text line
		f32 contents_height = UI_PANEL_MARGIN + 14 + UI_PANEL_MARGIN; // margin, button, margin
		CHECK_UI_RECT(panel->rect, 100, 50, 300, 64 + contents_height);
		f32 left = 100 + t.ui.theme.panel_padding;
		CHECK_UI_RECT(button->rect, left, 64 + UI_PANEL_MARGIN, left + 2 * 8 + 8, 64 + UI_PANEL_MARGIN + 14);

		t.MoveMouse(250, 60); // the title bar, not a button
		build();
		CHECK(UIWantsMouse(&t.ui));
		t.MoveMouse(350, 60);
		build();
		CHECK_FALSE(UIWantsMouse(&t.ui));
	}

	TEST_CASE("widgets: rows, columns, spacers and separators")
	{
		tests_ui_t t;
		t.Begin();
		UIColumnBegin(&t.ui, "column");
			ui_box_t *row = UIRowBegin(&t.ui, "row");
				ui_box_t *a = UILabel(&t.ui, "ab").box;  // 2 * 8 + 8 = 24 wide
				UISpacer(&t.ui, 10);
				ui_box_t *b = UILabel(&t.ui, "c").box;   // 16 wide
			UIRowEnd(&t.ui);
			UISeparator(&t.ui);
			ui_box_t *c = UILabel(&t.ui, "d").box;
		UIColumnEnd(&t.ui);
		t.End();

		CHECK_UI_RECT(a->rect, 0, 0, 24, 14);
		CHECK_UI_RECT(b->rect, 34, 0, 50, 14);
		CHECK_UI_RECT(row->rect, 0, 0, 50, 14);
		CHECK_UI_RECT(c->rect, 0, 21, 16, 35);              // below the 7 pixels of the separator
		ui_box_t *separator = row->next;
		CHECK_UI_RECT(separator->first->rect, 0, 17, 50, 18); // the line: as wide as the column, in the middle
	}
	TEST_CASE("room between things: a gap between two, none next to a spacer or a floating one; what is a share of a panel leaves its padding")
	{
		tests_ui_t t;
		t.Begin();
		UIRowBegin(&t.ui, "row")->child_gap = 5.0f;
			ui_box_t *a = TestsUIFixedBox(&t.ui, 0, "a", 10, 10);
			ui_box_t *b = TestsUIFixedBox(&t.ui, 0, "b", 10, 10);
			TestsUIFixedBox(&t.ui, UIBoxFlag_FloatingX, "over", 10, 10);
			ui_box_t *c = TestsUIFixedBox(&t.ui, 0, "c", 10, 10);
			UISpacer(&t.ui, 20);
			ui_box_t *d = TestsUIFixedBox(&t.ui, 0, "d", 10, 10);
		UIRowEnd(&t.ui);
		ui_box_t *contents = UIPanelBegin(&t.ui, "Panel", ui_rect_t{ 100, 50, 300, 50 });
			ui_box_t *whole = UIBuildBox(&t.ui, 0, "whole");
			whole->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
		UIPanelEnd(&t.ui);
		t.End();
		CHECK_EQ(a->rect.x0, 0.0f);
		CHECK_EQ(b->rect.x0, 15.0f);
		CHECK_EQ(c->rect.x0, 30.0f);
		CHECK_EQ(d->rect.x0, 60.0f);
		CHECK_EQ(d->parent->rect.x1, 70.0f); // as wide as all that
		CHECK_EQ(whole->rect.x0, 100.0f + contents->side_padding);
		CHECK_EQ(whole->rect.x1, 300.0f - contents->side_padding);
	}
	TEST_CASE("fields in a column: all begin in the same place, a checkbox too; a longer name takes what it needs")
	{
		tests_ui_t t;
		f32 number = 1.0f;
		b32 b_on = false;
		t.Begin();
		UIPushLabelWidth(&t.ui, 60.0f);
		ui_box_t *one = UIDragNumber(&t.ui, "x###one", &number, 1.0f, 0.0f).box;
		ui_box_t *two = UITextField(&t.ui, "name###two", (char*)"", 0).box;
		ui_box_t *check = UICheckbox(&t.ui, "on###check", &b_on).box;
		ui_box_t *wide = UIDragNumber(&t.ui, "a longer name###wide", &number, 1.0f, 0.0f).box;
		UIPopLabelWidth(&t.ui);
		t.End();
		CHECK_EQ(one->rect.x0 - one->parent->rect.x0, 60.0f + t.ui.theme.row_gap);
		CHECK_EQ(two->rect.x0 - two->parent->rect.x0, 60.0f + t.ui.theme.row_gap);
		CHECK_EQ(check->last->rect.x0 - check->rect.x0, 60.0f + t.ui.theme.row_gap); // its square
		CHECK(wide->rect.x0 - wide->parent->rect.x0 > 60.0f + t.ui.theme.row_gap);
	}
	TEST_CASE("scroll: a panel with a maximum height stops there and the wheel scrolls its contents, kept in range")
	{
		tests_ui_t t;
		ui_box_t *contents = 0;
		ui_box_t *rows[30] = {};
		auto build = [&]()
		{
			t.Begin();
			contents = UIPanelBegin(&t.ui, "List", ui_rect_t{ 10, 10, 210, 210 });
			for(int idx = 0; idx < 30; ++idx)
			{
				string_t key = TestsFormat("row%u", idx);
				rows[idx] = TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, (char*)key.to_cstr(), 100, 20);
			}
			UIPanelEnd(&t.ui);
			t.End();
		};
		build();
		ui_box_t *panel = contents->parent;
		CHECK(panel->rect.y1 - panel->rect.y0 == doctest::Approx(200.0f)); // not 600 and more: the maximum
		CHECK(contents->content_height == doctest::Approx(2 * UI_PANEL_MARGIN + 600.0f + 29.0f * t.ui.theme.line_gap));
		CHECK_EQ(contents->scroll_y, 0.0f);
		f32 first_top = rows[0]->rect.y0;
		CHECK(first_top == doctest::Approx(contents->rect.y0 + UI_PANEL_MARGIN));

		// A row below the panel's bottom cannot be hot: it is cut away.
		t.MoveMouse(50, rows[20]->rect.y0 + 5);
		build();
		CHECK(t.ui.hot_key != rows[20]->key);

		// One notch towards the user, over the panel: everything goes up UI_SCROLL_PIXELS_PER_NOTCH.
		t.MoveMouse(50, 100);
		t.input.wheel = -1.0f;
		build();
		CHECK_EQ(contents->scroll_y, UI_SCROLL_PIXELS_PER_NOTCH);
		CHECK(rows[0]->rect.y0 == doctest::Approx(first_top - UI_SCROLL_PIXELS_PER_NOTCH));

		// Far down: stops at the end of the contents. Far up: at the top.
		t.input.wheel = -100.0f;
		build();
		f32 most = contents->content_height - contents->size[UIAxis_Y];
		CHECK(contents->scroll_y == doctest::Approx(most));
		CHECK(rows[29]->rect.y1 + UI_PANEL_MARGIN == doctest::Approx(contents->rect.y1));
		t.input.wheel = 100.0f;
		build();
		CHECK_EQ(contents->scroll_y, 0.0f);

		// The wheel somewhere else does not scroll it.
		t.MoveMouse(500, 100);
		t.input.wheel = -1.0f;
		build();
		CHECK_EQ(contents->scroll_y, 0.0f);
	}

	TEST_CASE("scroll: a panel that fits, or one without a maximum, does not scroll")
	{
		tests_ui_t t;
		ui_box_t *contents = 0;
		auto build = [&](ui_rect_t rect)
		{
			t.Begin();
			contents = UIPanelBegin(&t.ui, "Small", rect);
			TestsUIFixedBox(&t.ui, 0, "", 100, 20);
			UIPanelEnd(&t.ui);
			t.End();
		};
		build(ui_rect_t{ 10, 10, 210, 300 });
		ui_box_t *panel = contents->parent;
		CHECK(panel->rect.y1 < 300.0f); // as tall as its contents, below the maximum
		t.MoveMouse(50, 30);
		t.input.wheel = -3.0f;
		build(ui_rect_t{ 10, 10, 210, 300 });
		CHECK_EQ(contents->scroll_y, 0.0f);
		t.input.wheel = -3.0f;
		build(ui_rect_t{ 10, 10, 210, 10 });
		CHECK_EQ(contents->scroll_y, 0.0f);
	}

	TEST_CASE("scroll: a long popup list stops at UI_POPUP_MAX_HEIGHT and scrolls")
	{
		tests_ui_t t;
		u64 key = UIKeyFromString(0, "opener");
		ui_box_t *popup = 0;
		auto build = [&]()
		{
			t.Begin();
			if(!UIPopupIsOpen(&t.ui, key))
			{
				UIPopupOpen(&t.ui, key);
			}
			if(UIPopupBegin(&t.ui, key, ui_rect_t{ 20, 20, 220, 40 }))
			{
				popup = t.ui.popup_box;
				for(int idx = 0; idx < 50; ++idx)
				{
					string_t item = TestsFormat("item%u", idx);
					TestsUIFixedBox(&t.ui, UIBoxFlag_Clickable, (char*)item.to_cstr(), 100, 20);
				}
				UIPopupEnd(&t.ui);
			}
			t.End();
		};
		build();
		REQUIRE(popup != nullptr);
		CHECK(popup->rect.y1 - popup->rect.y0 == doctest::Approx(UI_POPUP_MAX_HEIGHT));
		t.MoveMouse(100, 100);
		t.input.wheel = -2.0f;
		build();
		CHECK_EQ(popup->scroll_y, 2.0f * UI_SCROLL_PIXELS_PER_NOTCH);
	}

	TEST_CASE("colours: hue, saturation and value are the same colour as r, g, b")
	{
		f32 red[3] = { 1.0f, 0.0f, 0.0f };
		f32 dark_cyan[3] = { 0.0f, 0.5f, 0.5f };
		f32 grey[3] = { 0.25f, 0.25f, 0.25f };
		f32 hsv[3];
		UIColorToHSV(red, hsv);
		CHECK_VEC3((vec3_t{ hsv[0], hsv[1], hsv[2] }), 0.0f, 1.0f, 1.0f);
		UIColorToHSV(dark_cyan, hsv);
		CHECK_VEC3((vec3_t{ hsv[0], hsv[1], hsv[2] }), 0.5f, 1.0f, 0.5f);
		UIColorToHSV(grey, hsv);
		CHECK_VEC3((vec3_t{ hsv[0], hsv[1], hsv[2] }), 0.0f, 0.0f, 0.25f);

		// Every colour goes and comes back.
		for(u32 idx = 0;
			idx < 6 * 6 * 6;
			++idx)
		{
			f32 rgb[3] = { (f32)(idx % 6) / 5.0f, (f32)(idx / 6 % 6) / 5.0f, (f32)(idx / 36) / 5.0f };
			f32 back[3];
			UIColorToHSV(rgb, hsv);
			UIColorFromHSV(hsv, back);
			CHECK_VEC3((vec3_t{ back[0], back[1], back[2] }), rgb[0], rgb[1], rgb[2]);
		}
	}

	TEST_CASE("colour button: a click opens the picker, the square and the bar change the colour, a click outside closes it")
	{
		tests_ui_t t;
		f32 rgb[3] = { 1.0f, 0.0f, 0.0f };
		b32 b_changed = false;
		auto build = [&]()
		{
			t.Begin();
			UIPanelBegin(&t.ui, "Panel", { 10.0f, 10.0f, 330.0f, 10.0f });
			b_changed = UIColorButton(&t.ui, "###color", rgb);
			UIPanelEnd(&t.ui);
			t.End();
		};
		auto press = [&](f32 x, f32 y)
		{
			t.MoveMouse(x, y);
			t.Press();
			build();
		};
		auto release = [&]()
		{
			t.Release();
			build();
		};
		u64 panel = UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), "Panel"), "###ui_panel_contents");
		u64 picker = UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box"), "###picker");

		build();
		ui_box_t *button = UIFindBox(&t.ui, UIKeyFromString(panel, "###color"));
		REQUIRE(button != nullptr);
		CHECK(UIFindBox(&t.ui, UIKeyFromString(picker, "###square")) == nullptr);
		press(button->rect.x0 + 5.0f, button->rect.y0 + 5.0f);
		release();
		build();
		ui_box_t *square = UIFindBox(&t.ui, UIKeyFromString(picker, "###square"));
		ui_box_t *hues = UIFindBox(&t.ui, UIKeyFromString(picker, "###hues"));
		REQUIRE(square != nullptr);
		REQUIRE(hues != nullptr);
		CHECK(rgb[0] == 1.0f); // looking at it changes nothing
		CHECK_FALSE(b_changed);
		CHECK_FALSE(t.ui.draw->b_full);
		ui_rect_t s = square->rect;
		ui_rect_t h = hues->rect;
		CHECK(s.x1 < h.x0);
		CHECK(square->visible_rect.y1 == s.y1); // all of it in its popup
		CHECK(hues->visible_rect.x1 == h.x1);

		// In the middle of the bar: cyan, at the press.
		press(h.x0 + 4.0f, h.y0 + UI_COLOR_SQUARE_HEIGHT * 0.5f);
		CHECK(b_changed);
		CHECK_VEC3((vec3_t{ rgb[0], rgb[1], rgb[2] }), 0.0f, 1.0f, 1.0f);
		release();

		// Dragged out of the square, down: black, and it stays at its edge.
		press(s.x0 + UI_COLOR_SQUARE_WIDTH * 0.5f, s.y0);
		CHECK_VEC3((vec3_t{ rgb[0], rgb[1], rgb[2] }), 0.5f, 1.0f, 1.0f);
		t.MoveMouse(s.x0 + UI_COLOR_SQUARE_WIDTH * 0.5f, s.y1 + 100.0f);
		build();
		CHECK_VEC3((vec3_t{ rgb[0], rgb[1], rgb[2] }), 0.0f, 0.0f, 0.0f);
		release();

		// Black has no hue: the picker still knows it was cyan.
		press(s.x1 - 0.01f, s.y0 + UI_COLOR_SQUARE_HEIGHT * 0.5f);
		CHECK(rgb[0] < 0.001f);
		CHECK(rgb[1] == doctest::Approx(0.5f));
		CHECK(rgb[2] == doctest::Approx(0.5f));
		release();

		// Somebody else changes it (undo): the picker follows.
		rgb[0] = 0.0f;
		rgb[1] = 1.0f;
		rgb[2] = 0.0f;
		build();
		CHECK(t.ui.color_hsv[0] == doctest::Approx(1.0f / 3.0f));
		CHECK(rgb[1] == 1.0f);

		press(900.0f, 600.0f);
		release();
		build();
		CHECK(UIFindBox(&t.ui, UIKeyFromString(picker, "###square")) == nullptr);
		CHECK(rgb[1] == 1.0f);
	}

	TEST_CASE("double click: two clicks soon on the same box; not slow ones, not on two boxes, and a third is not another")
	{
		tests_ui_t t;
		f32 height = 0.0f;
		auto click = [&](f32 y, f64 time) -> u32 // 1 = the first button double clicked, 2 = the second
		{
			u32 result = 0;
			for(u32 step = 0;
				step < 3;
				++step)
			{
				t.input.time = time;
				t.MoveMouse(4.0f, y);
				if(step == 1)
				{
					t.Press();
				}
				if(step == 2)
				{
					t.Release();
				}
				t.Begin();
				UIColumnBegin(&t.ui, "");
				ui_signal_t one = UIButton(&t.ui, "one");
				ui_signal_t two = UIButton(&t.ui, "two");
				UIColumnEnd(&t.ui);
				t.End();
				height = one.box->rect.y1;
				result = one.b_double_clicked ? 1 : (two.b_double_clicked ? 2 : result);
			}
			return result;
		};
		CHECK_EQ(click(2.0f, 1.0), 0u);
		CHECK_EQ(click(2.0f, 1.2), 1u);
		CHECK_EQ(click(2.0f, 1.3), 0u); // the third
		CHECK_EQ(click(2.0f, 3.0), 0u);
		CHECK_EQ(click(2.0f, 3.5), 0u); // too late
		CHECK_EQ(click(height + 2.0f, 3.6), 0u); // another box
		CHECK_EQ(click(height + 2.0f, 3.7), 2u);
	}

	TEST_CASE("right click: opens a menu at the mouse, kept inside the window; a press elsewhere closes it")
	{
		tests_ui_t t;
		b32 b_open = false;
		ui_rect_t menu = {};
		auto build = [&]()
		{
			t.Begin();
			ui_box_t *box = UIBuildBox(&t.ui, UIBoxFlag_Clickable, "thing");
			box->pref_size[UIAxis_X] = UIPixels(800.0f, 1.0f);
			box->pref_size[UIAxis_Y] = UIPixels(600.0f, 1.0f);
			if(UISignalFromBox(&t.ui, box).b_right_clicked)
			{
				UIPopupOpen(&t.ui, box->key);
			}
			b_open = UIPopupBeginAtMouse(&t.ui, box->key, 100.0f);
			if(b_open)
			{
				UIDropdownItem(&t.ui, "Open", false);
				UIDropdownEnd(&t.ui);
			}
			t.End();
			menu = t.ui.popup_rect;
		};
		build();
		t.MoveMouse(200.0f, 100.0f);
		t.input.b_right_pressed = true;
		build();
		CHECK(b_open);
		CHECK(menu.x0 == 200.0f);
		CHECK(menu.y0 == 100.0f);

		// The mouse goes and it stays; the right button in the corner opens it there, whole.
		t.MoveMouse(790.0f, 595.0f);
		build();
		CHECK(menu.x0 == 200.0f);
		t.input.b_right_pressed = true;
		build();
		CHECK(b_open);
		CHECK(menu.x1 == 800.0f);
		CHECK(menu.y1 <= 600.0f);

		t.MoveMouse(10.0f, 10.0f);
		t.Press();
		build();
		CHECK_FALSE(b_open);
	}

	TEST_CASE("search field: the text changes while it is typed; Enter leaves it, Esc empties it")
	{
		tests_ui_t t;
		char text[8] = "";
		b32 b_changed = false;
		auto build = [&]()
		{
			t.Begin();
			b_changed = UISearchField(&t.ui, "Search###search", text, sizeof(text), 100.0f);
			t.End();
		};
		build();
		t.MoveMouse(4.0f, 4.0f);
		t.Press();
		build();
		t.Release();
		build();
		CHECK(UIWantsKeyboard(&t.ui));
		CHECK_FALSE(b_changed);
		t.Type((char*)"ca");
		build();
		CHECK(b_changed);
		CHECK(cstr_compare(text, (char*)"ca"));
		t.Type((char*)"rdsandmore"); // cut: it does not write past its end
		build();
		CHECK(cstr_compare(text, (char*)"cardsan"));
		t.input.b_enter_pressed = true;
		build();
		CHECK_FALSE(UIWantsKeyboard(&t.ui));
		CHECK(cstr_compare(text, (char*)"cardsan"));

		t.Press();
		build();
		t.Release();
		build();
		t.input.b_escape_pressed = true;
		build();
		CHECK(b_changed);
		CHECK_EQ(text[0], 0);
	}
}
