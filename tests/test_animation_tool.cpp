/* animation_tool.h: states made, changed, undone and saved, also with a simulated mouse. No GPU: the sheet counts as loaded.
 * The animation is the one of test_animation.cpp: idle (1) and shoot (3), which goes back to idle, in 12 cells of 16 x 16. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("animation_tool");

struct tests_animation_tool_t : tests_animation_fixture_t
{
	tests_ui_t window;
	animation_tool_t *tool;

	tests_animation_tool_t()
	{
		static animation_tool_t static_tool;
		static u8 history[ANIMATION_TOOL_MEMORY + 64];
		arena_t memory = {};
		memory.data = history;
		memory.size = sizeof(history);
		tool = &static_tool;
		assets.AddLoadedTexture("../data/textures/golden_kira.png");
		AnimationToolInit(tool, &memory, TestsSharedData());
		window.input.window_width = 1600.0f;
		window.input.window_height = 900.0f;
		InputReleaseAll();
		InputBeginFrame();
	}

	~tests_animation_tool_t()
	{
		InputReleaseAll();
		InputBeginFrame();
	}

	void Open()
	{
		REQUIRE(AnimationToolOpen(tool, Write("initial 1 " TESTS_ANIMATION_IDLE
			" state { id 3 name \"shoot\" texture \"tests_kira.asset\" cell_width 16 cell_height 16 first_cell 4 frame_count 2"
			" fps 10 b_loop false next 1 node { x 300 y 0 } }")));
		Frame();
		Frame();
	}

	void Frame(f32 dt = 0.0f)
	{
		UIDrawClear(&g_tests_ui_draw);
		AnimationToolUpdate(tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, dt);
		CHECK_FALSE(g_tests_ui_draw.b_full);
		window.input.b_left_pressed = false;
		window.input.b_left_released = false;
		window.input.text = 0;
		window.input.text_count = 0;
		window.input.b_enter_pressed = false;
		window.input.wheel = 0.0f;
		InputBeginFrame();
	}

	void Drag(f32 x0, f32 y0, f32 x1, f32 y1)
	{
		window.MoveMouse(x0, y0);
		window.Press();
		Frame();
		window.MoveMouse((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
		Frame();
		window.MoveMouse(x1, y1);
		Frame();
		window.Release();
		Frame();
	}

	void Click(f32 x, f32 y)
	{
		window.MoveMouse(x, y);
		window.Press();
		Frame();
		window.Release();
		Frame();
	}

	void ClickText(const char *text)
	{
		Frame();
		ui_box_t *box = TestsEditorFindUIBox(&window.ui, (char*)text, true);
		REQUIRE_MESSAGE(box, text);
		REQUIRE(box->visible_rect.x1 > box->visible_rect.x0);
		Click(box->visible_rect.x0 + 3.0f, box->visible_rect.y0 + 3.0f);
	}

	void Key(u8 key, b32 b_ctrl = false)
	{
		SetKeyState(InputKey_Ctrl, b_ctrl);
		SetKeyState(key, true);
		Frame();
		SetKeyState(key, false);
		SetKeyState(InputKey_Ctrl, false);
		Frame();
	}

	// The box built with this string ("Columns###columns"), wherever it hangs: its key is the string's, seeded with the key of
	// the nearest ancestor that has one (as UIBuildBox makes it).
	ui_box_t *FindBox(const char *string)
	{
		for(u32 idx = 0;
			idx < UI_MAX_BOXES;
			++idx)
		{
			ui_box_t *box = &window.ui.boxes[idx];
			if(!box->b_in_use || !box->key)
			{
				continue;
			}
			u64 seed = 0;
			for(ui_box_t *ancestor = box->parent;
				ancestor;
				ancestor = ancestor->parent)
			{
				if(ancestor->key)
				{
					seed = ancestor->key;
					break;
				}
			}
			if(UIKeyFromString(seed, (char*)string) == box->key)
			{
				return box;
			}
		}
		return 0;
	}

	// The value of a number ("Columns###columns"): clicked, typed, Enter.
	void TypeNumber(const char *string, const char *typed)
	{
		Frame();
		ui_box_t *field = FindBox(string);
		REQUIRE_MESSAGE(field, string);
		Click(field->visible_rect.x0 + 3.0f, field->visible_rect.y0 + 3.0f);
		window.Type((char*)typed);
		window.input.b_enter_pressed = true;
		Frame();
	}

	animation_state_t *State(u32 id)
	{
		animation_state_t *state = AnimationFindState(&tool->animation, id);
		REQUIRE(state);
		return state;
	}

	// The middle of a cell of the sheet.
	void Cell(u32 cell, f32 *x, f32 *y)
	{
		ui_rect_t rect = AnimationToolCellRect(tool, State(tool->selected), 3, cell);
		*x = (rect.x0 + rect.x1) * 0.5f;
		*y = (rect.y0 + rect.y1) * 0.5f;
	}
};

TEST_CASE_FIXTURE(tests_animation_tool_t, "without anything open it draws, and nothing it has does anything")
{
	Frame();
	Frame();
	Key(InputKey_S, true);
	Key(InputKey_Z, true);
	Key(InputKey_Backspace);
	Key(InputKey_Space);
	ClickText("New state");
	CHECK_EQ(tool->animation.state_count, 0u);
	CHECK_FALSE(AnimationToolIsDirty(tool));
	CHECK(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool)));
	CHECK_FALSE(AnimationToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)"engine_tests_no_such.asset")));
	CHECK(NameIsNone(tool->file));
	CHECK_EQ(tool->notice.verbosity, (u32)LogVerbosity_Error);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "dragging over the sheet gives its drawings to the state, backwards too; it is a single undo")
{
	Open();
	CHECK_EQ(tool->selected, 1u);
	f32 x0, y0, x1, y1;
	Cell(7, &x0, &y0);
	Cell(2, &x1, &y1);
	Drag(x0, y0, x1, y1);
	CHECK_EQ(State(1)->first_cell, 2u);
	CHECK_EQ(State(1)->frame_count, 6u);
	CHECK(AnimationToolIsDirty(tool));

	Drag(x0, y0, x0 + 2000.0f, y0 + 2000.0f); // out of it: as far as the last one
	CHECK_EQ(State(1)->first_cell, 7u);
	CHECK_EQ(State(1)->frame_count, 5u);
	CHECK(tool->error[0] == 0);

	Key(InputKey_Z, true);
	CHECK_EQ(State(1)->first_cell, 2u);
	Key(InputKey_Z, true);
	CHECK_EQ(State(1)->first_cell, 0u);
	CHECK_EQ(State(1)->frame_count, 4u);
	CHECK_FALSE(AnimationToolIsDirty(tool)); // as it is in the file
	Key(InputKey_Y, true);
	CHECK_EQ(State(1)->first_cell, 2u);
	CHECK(AnimationToolIsDirty(tool));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the zoom leaves what is under the mouse where it was; F shows the whole sheet again")
{
	Open();
	f32 zoom = tool->sheet_zoom;
	CHECK(zoom >= 1.0f);
	CHECK_EQ(zoom, F32Floor(zoom));
	f32 x, y, after_x, after_y;
	Cell(4, &x, &y);
	window.MoveMouse(x, y);
	window.input.wheel = 1.0f;
	Frame();
	CHECK(tool->sheet_zoom > zoom);
	Cell(4, &after_x, &after_y);
	CHECK(F32Abs(after_x - x) <= 1.0f);
	CHECK(F32Abs(after_y - y) <= 1.0f);
	Key(InputKey_F);
	CHECK_EQ(tool->sheet_zoom, zoom);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "nodes: picked, moved, and their arrow pulled to another, to nothing and to itself")
{
	Open();
	f32 half = ANIMATION_TOOL_NODE_HEIGHT * 0.5f;
	f32 handle = ANIMATION_TOOL_HANDLE * 0.5f;
	ui_rect_t shoot = AnimationToolNodeRect(tool, State(3));
	Drag(shoot.x0 + 20.0f, shoot.y0 + 40.0f, shoot.x0 + 60.0f, shoot.y0 + 70.0f);
	CHECK_EQ(tool->selected, 3u);
	CHECK_EQ(State(3)->node.x, 340.0f);
	CHECK_EQ(State(3)->node.y, 30.0f);

	shoot = AnimationToolNodeRect(tool, State(3));
	ui_rect_t idle = AnimationToolNodeRect(tool, State(1));
	Drag(shoot.x1 - handle, shoot.y0 + half, shoot.x1 + 200.0f, shoot.y0 + half);
	CHECK_EQ(State(3)->next, 0u);
	CHECK_FALSE(State(3)->b_loop);
	Drag(shoot.x1 - handle, shoot.y0 + half, idle.x0 + 30.0f, idle.y0 + 30.0f);
	CHECK_EQ(State(3)->next, 1u);
	Drag(shoot.x1 - handle, shoot.y0 + half, shoot.x0 + 10.0f, shoot.y0 + 50.0f);
	CHECK_EQ(State(3)->next, 1u); // itself: nothing changes
	CHECK_EQ(tool->arrow_from, 0u);

	// One that repeats stops doing it.
	Drag(idle.x1 - handle, idle.y0 + half, shoot.x0 + 30.0f, shoot.y0 + 30.0f);
	CHECK_EQ(State(1)->next, 3u);
	CHECK_FALSE(State(1)->b_loop);
	CHECK(tool->error[0] == 0);

	f32 graph_x = tool->graph_x;
	Drag(tool->graph_rect.x0 + 700.0f, tool->graph_rect.y0 + 200.0f, tool->graph_rect.x0 + 750.0f, tool->graph_rect.y0 + 200.0f);
	CHECK_EQ(tool->graph_x, graph_x + 50.0f);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "states: new ones, another id, where it starts, and deleting one takes its arrows")
{
	Open();
	ClickText("New state");
	REQUIRE_EQ(tool->animation.state_count, 3u);
	CHECK_EQ(tool->selected, 2u); // the first id that is free
	CHECK(NameEquals(State(2)->texture, State(1)->texture));
	CHECK_EQ(State(2)->cell_width, 16u);
	ui_rect_t added = AnimationToolNodeRect(tool, State(2));
	ui_rect_t idle = AnimationToolNodeRect(tool, State(1));
	CHECK((added.x0 >= idle.x1 || added.y0 >= idle.y1)); // not over another

	CHECK_FALSE(AnimationToolSetId(tool, 1, 3));
	CHECK_FALSE(AnimationToolSetId(tool, 1, 0));
	CHECK(AnimationToolSetId(tool, 1, 7));
	CHECK_EQ(State(3)->next, 7u);
	CHECK_EQ(tool->animation.initial, 7u);

	ClickText("Start here");
	CHECK_EQ(tool->animation.initial, 2u);
	tool->selected = 7;
	Key(InputKey_Backspace);
	CHECK(AnimationFindState(&tool->animation, 7) == nullptr);
	CHECK_EQ(State(3)->next, 0u);
	CHECK_EQ(tool->selected, 0u);
	AnimationToolDeleteState(tool, 2);
	CHECK_EQ(tool->animation.initial, 3u);
	AnimationToolDeleteState(tool, 3);
	CHECK_EQ(tool->animation.initial, 0u);
	Frame();

	while(tool->animation.state_count < ANIMATION_MAX_STATES)
	{
		REQUIRE(AnimationToolAddState(tool));
	}
	Frame();
	CHECK(AnimationToolAddState(tool) == nullptr);
	CHECK_EQ(tool->notice.verbosity, (u32)LogVerbosity_Warning);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the values: a name typed, the id typed, and what happens at the end, from its list")
{
	Open();
	ClickText("idle");
	window.Type((char*)"rest");
	window.input.b_enter_pressed = true;
	Frame();
	CHECK(TestsText(NameText(State(1)->name)) == "rest");

	ClickText("1");
	window.Type((char*)"3");
	window.input.b_enter_pressed = true;
	Frame();
	CHECK(TestsContains(tool->notice.text, "3 is already the id of shoot"));
	ClickText("1");
	window.Type((char*)"5");
	window.input.b_enter_pressed = true;
	Frame();
	CHECK_EQ(State(5)->first_cell, 0u);
	CHECK_EQ(tool->selected, 5u);

	ClickText("repeats");
	ClickText("goes to shoot");
	CHECK_EQ(State(5)->next, 3u);
	CHECK_FALSE(State(5)->b_loop);
	ClickText("goes to shoot");
	ClickText("repeats");
	CHECK_EQ(State(5)->next, 0u);
	CHECK(State(5)->b_loop);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "what is saved is read back; what could not be played is not saved, and says why")
{
	Open();
	State(1)->frame_count = 3;
	Frame();
	Key(InputKey_S, true);
	CHECK_EQ(tool->notice.verbosity, (u32)LogVerbosity_Log);
	CHECK_FALSE(AnimationToolIsDirty(tool));
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(AnimationAssetLoad(TestsSharedData(), (char*)TESTS_ANIMATION_FILE, &animation, error));
	CHECK(AnimationEqual(&animation, &tool->animation));

	State(3)->frame_count = 100;
	Frame();
	CHECK(TestsContains(tool->error, "do not fit"));
	CHECK(tool->bad_states[1]);
	CHECK_FALSE(tool->bad_states[0]);
	CHECK_FALSE(AnimationToolSave(tool));
	CHECK(TestsContains(tool->notice.text, "NOT saved"));
	REQUIRE(AnimationAssetLoad(TestsSharedData(), (char*)TESTS_ANIMATION_FILE, &animation, error));
	CHECK_EQ(animation.states[1].frame_count, 2u);

	// Cells bigger than the sheet: nothing to draw, nothing breaks.
	State(3)->cell_width = 5000;
	tool->selected = 3;
	Frame();
	Frame();
	CHECK_FALSE(AnimationToolSave(tool));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "a file with unknown keys opens, and is not saved over")
{
	REQUIRE(AnimationToolOpen(tool, Write("initial 1 color 3 " TESTS_ANIMATION_IDLE)));
	CHECK_EQ(tool->notice.verbosity, (u32)LogVerbosity_Warning);
	Frame();
	CHECK_FALSE(AnimationToolSave(tool));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "closing with something not saved asks for it twice, while the warning is there")
{
	Open();
	CHECK(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool)));
	State(1)->fps = 9.0f;
	CHECK_FALSE(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool)));
	CHECK(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool)));
	for(u32 idx = 0;
		idx < 60;
		++idx)
	{
		Frame(0.1f);
	}
	CHECK_FALSE(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool))); // the warning is gone: again
	REQUIRE(AnimationToolSave(tool));
	CHECK(EditorNoticeMayClose(&tool->notice, AnimationToolIsDirty(tool)));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "undo: what was undone goes with another change, and the oldest one when it is full")
{
	Open();
	CHECK(AnimationToolSave(tool));
	for(u32 idx = 0;
		idx < ANIMATION_TOOL_UNDO_MAX + 10;
		++idx)
	{
		State(1)->fps = 10.0f + (f32)idx;
		Frame();
	}
	CHECK_EQ(tool->history.count, (u32)ANIMATION_TOOL_UNDO_MAX);
	CHECK_EQ(tool->history.saved, -1);
	for(u32 idx = 0;
		idx < ANIMATION_TOOL_UNDO_MAX + 10;
		++idx)
	{
		AnimationToolUndo(tool);
	}
	CHECK_EQ(State(1)->fps, 20.0f);
	CHECK(AnimationToolIsDirty(tool)); // the saved one is no longer there
	State(1)->fps = 5.0f;
	AnimationToolRedo(tool);
	CHECK_EQ(State(1)->fps, 5.0f);
	CHECK_EQ(tool->history.count, 2u);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the preview goes at its speed, stops, and goes drawing by drawing")
{
	Open();
	Frame(0.3f); // idle: 4 at 4 per second
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 1u);
	Frame(0.75f);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 0u);
	Key(InputKey_Left);
	CHECK(tool->b_paused);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 3u);
	Frame(1.0f);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 3u);
	Key(InputKey_Right);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 0u);
	Key(InputKey_Space);
	CHECK_FALSE(tool->b_paused);
}

TEST_CASE("the preview's drawing: as big as it fits in whole times, or exactly the scale asked, standing in the middle")
{
	ui_rect_t panel = { 0.0f, 0.0f, 200.0f, 100.0f };
	ui_rect_t fit = AnimationToolDrawingRect(panel, 16, 16, 0.0f); // 12.5 across, 6.25 down: 6 times
	CHECK_EQ(fit.x1 - fit.x0, 96.0f);
	CHECK_EQ(fit.y1 - fit.y0, 96.0f);
	CHECK_EQ(fit.x0, 52.0f);
	CHECK_EQ(fit.y1, 100.0f); // on the bottom
	ui_rect_t twice = AnimationToolDrawingRect(panel, 16, 16, 2.0f);
	CHECK_EQ(twice.x1 - twice.x0, 32.0f);
	CHECK_EQ(twice.y1 - twice.y0, 32.0f);
	CHECK_EQ(twice.x0, 84.0f);
	ui_rect_t too_big = AnimationToolDrawingRect(panel, 16, 16, 8.0f); // 128 high: goes out of the panel, never smaller
	CHECK_EQ(too_big.y1 - too_big.y0, 128.0f);
	ui_rect_t small = AnimationToolDrawingRect(ui_rect_t{ 0.0f, 0.0f, 10.0f, 10.0f }, 16, 16, 0.0f); // smaller than 1: as it is
	CHECK_EQ(small.x1 - small.x0, doctest::Approx(10.0f));
}

TEST_CASE("the onion skin's drawing is the one before; the first one's is the last only if it repeats")
{
	animation_state_t state = AnimationStateDefault();
	state.frame_count = 4;
	state.b_loop = true;
	u32 before = 99;
	CHECK(AnimationToolOnionFrame(&state, 2, &before));
	CHECK_EQ(before, 1u);
	CHECK(AnimationToolOnionFrame(&state, 0, &before));
	CHECK_EQ(before, 3u);
	state.b_loop = false;
	CHECK_FALSE(AnimationToolOnionFrame(&state, 0, &before));
	CHECK(AnimationToolOnionFrame(&state, 3, &before));
	CHECK_EQ(before, 2u);
	state.frame_count = 1;
	CHECK_FALSE(AnimationToolOnionFrame(&state, 0, &before));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "how the preview is looked at: scale and what is behind from their lists, onion skin; none of it is a change")
{
	Open();
	CHECK_EQ(tool->preview_scale, (u32)AnimationToolPreviewScale_Fit);
	CHECK_EQ(tool->preview_background, (u32)AnimationToolPreviewBackground_Dark);
	CHECK_FALSE(tool->b_onion_skin);
	ClickText("Fit");
	ClickText("2x");
	CHECK_EQ(tool->preview_scale, (u32)AnimationToolPreviewScale_2);
	ClickText("Dark");
	ClickText("Squares");
	CHECK_EQ(tool->preview_background, (u32)AnimationToolPreviewBackground_Checker);

	ui_box_t *onion = TestsEditorFindUIBox(&window.ui, (char*)"Onion skin", false);
	REQUIRE(onion);
	Click(onion->visible_rect.x0 + 3.0f, onion->visible_rect.y0 + 3.0f);
	CHECK(tool->b_onion_skin);
	Frame(0.1f); // drawn with all of it on
	CHECK_FALSE(AnimationToolIsDirty(tool)); // it is not the animation's: nothing to save or undo
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the preview follows the arrows like the game: shoot, then idle twice, then shoot again")
{
	Open();
	tool->selected = 3; // shoot: 2 drawings at 10 per second, does not repeat, then idle (4 at 4 per second, repeats)
	Frame();
	CHECK_EQ(tool->preview_state, 3u);
	Frame(0.15f);
	CHECK_EQ(tool->preview_state, 3u);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(3)), 1u);
	Frame(0.1f); // past its end
	CHECK_EQ(tool->preview_state, 1u);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(1)), 0u);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"shoot -> idle  1 / 4", false) != nullptr);
	Frame(1.0f); // round once
	CHECK_EQ(tool->preview_state, 1u);
	Frame(1.0f); // twice: back to the one picked
	CHECK_EQ(tool->preview_state, 3u);
	CHECK(tool->preview_at == 0.0f);

	// The one picked that repeats goes round for ever.
	tool->selected = 1;
	Frame(10.0f);
	CHECK_EQ(tool->preview_state, 1u);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the white frame of the sheet follows the preview into the next state, if that one is on the same sheet")
{
	Open();
	tool->selected = 3; // shoot: cells 4-5, then idle: cells 0-3, same sheet and cells
	Frame();
	u32 cell = 99;
	REQUIRE(AnimationToolShownCell(tool, State(3), &cell));
	CHECK_EQ(cell, 4u);
	Frame(0.15f);
	REQUIRE(AnimationToolShownCell(tool, State(3), &cell));
	CHECK_EQ(cell, 5u);
	Frame(0.1f); // into idle
	CHECK_EQ(tool->preview_state, 1u);
	Frame(0.3f); // its second drawing
	REQUIRE(AnimationToolShownCell(tool, State(3), &cell));
	CHECK_EQ(cell, 1u);

	// Cut in other cells, its drawing is not on the sheet that is seen.
	State(1)->cell_width = 8;
	CHECK_FALSE(AnimationToolShownCell(tool, State(3), &cell));
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "without following the arrows, a state that does not repeat waits in its last drawing and starts again")
{
	Open();
	ui_box_t *follow = TestsEditorFindUIBox(&window.ui, (char*)"Follow arrows", false);
	REQUIRE(follow);
	Click(follow->visible_rect.x0 + 3.0f, follow->visible_rect.y0 + 3.0f);
	CHECK_FALSE(tool->b_follow_arrows);
	tool->selected = 3;
	Frame();
	Frame(0.25f); // 2.5 drawings: in its last one, waiting half a second (5 drawings)
	CHECK_EQ(tool->preview_state, 3u);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(3)), 1u);
	Frame(0.5f);
	CHECK_EQ(tool->preview_state, 3u);
	CHECK_EQ(AnimationToolPreviewFrame(tool, State(3)), 0u); // again from the start
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "following a circle of states that do not repeat goes round it, one state per frame at most")
{
	Open();
	State(1)->b_loop = false;
	State(1)->next = 3; // idle -> shoot -> idle -> ...
	tool->selected = 3;
	Frame();
	Frame(100.0f);
	CHECK_EQ(tool->preview_state, 1u);
	Frame(100.0f);
	CHECK_EQ(tool->preview_state, 3u);
	Frame(100.0f);
	CHECK_EQ(tool->preview_state, 1u);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "a click on another state's drawing picks that state and gives nothing; a drag from a free one goes over it")
{
	Open(); // idle (picked): cells 0-3; shoot: 4-5
	f32 x = 0.0f;
	f32 y = 0.0f;
	Cell(5, &x, &y);
	Click(x, y);
	CHECK_EQ(tool->selected, 3u);
	CHECK_EQ(State(1)->first_cell, 0u);
	CHECK_EQ(State(1)->frame_count, 4u);
	CHECK_EQ(State(3)->first_cell, 4u);
	CHECK_EQ(State(3)->frame_count, 2u);
	CHECK_FALSE(AnimationToolIsDirty(tool)); // picking is not a change

	// Its own drawing: a drag as always. From a free one, over idle's.
	f32 x1 = 0.0f;
	f32 y1 = 0.0f;
	Cell(8, &x, &y);
	Cell(1, &x1, &y1);
	Drag(x, y, x1, y1);
	CHECK_EQ(tool->selected, 3u);
	CHECK_EQ(State(3)->first_cell, 1u);
	CHECK_EQ(State(3)->frame_count, 8u);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "the cell under the mouse says its number and whose drawing it is")
{
	Open();
	f32 x = 0.0f;
	f32 y = 0.0f;
	Cell(2, &x, &y);
	window.MoveMouse(x, y);
	Frame();
	CHECK(TestsText(tool->sheet_hover) == "cell 2 - idle (3 of 4)");
	Cell(5, &x, &y);
	window.MoveMouse(x, y);
	Frame();
	CHECK(TestsText(tool->sheet_hover) == "cell 5 - shoot (2 of 2)");
	Cell(7, &x, &y);
	window.MoveMouse(x, y);
	Frame();
	CHECK(TestsText(tool->sheet_hover) == "cell 7 - free");
	window.MoveMouse(tool->graph_rect.x0 + 2.0f, tool->graph_rect.y1 - 2.0f); // not on the sheet
	Frame();
	CHECK(tool->sheet_hover[0] == 0);
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "columns and rows of the sheet give the cell's size, and say when it does not split evenly")
{
	Open(); // the sheet is 48 x 64: 3 columns and 4 rows of 16
	TypeNumber("Columns###columns", "6");
	CHECK_EQ(State(1)->cell_width, 8u);
	TypeNumber("Rows###rows", "2");
	CHECK_EQ(State(1)->cell_height, 32u);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Uneven: 0 x 0 px left over", false) == nullptr);
	TypeNumber("Columns###columns", "5"); // 9 wide: 3 pixels left over
	CHECK_EQ(State(1)->cell_width, 9u);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Uneven: 3 x 0 px left over", false) != nullptr);
	AnimationToolUndo(tool);
	CHECK_EQ(State(1)->cell_width, 8u); // each one its own change
}

TEST_CASE_FIXTURE(tests_animation_tool_t, "duplicating a state copies all of it with a new id and name, from its button or Ctrl+D; undo takes it away")
{
	Open();
	tool->selected = 3; // shoot
	ClickText("Duplicate (Ctrl+D)");
	REQUIRE_EQ(tool->animation.state_count, 3u);
	animation_state_t *copy = State(2); // the first free id
	CHECK_EQ(tool->selected, 2u);
	CHECK(TestsText(NameText(copy->name)) == "shoot_copy");
	CHECK(NameEquals(copy->texture, State(3)->texture));
	CHECK_EQ(copy->first_cell, 4u);
	CHECK_EQ(copy->frame_count, 2u);
	CHECK_EQ(copy->fps, 10.0f);
	CHECK_FALSE(copy->b_loop);
	CHECK_EQ(copy->next, 1u);
	b32 b_same_place = (copy->node.x == State(3)->node.x) && (copy->node.y == State(3)->node.y);
	CHECK_FALSE(b_same_place); // its node somewhere free

	Key(InputKey_D, true); // a copy of the copy
	CHECK_EQ(tool->animation.state_count, 4u);
	CHECK(TestsText(NameText(State(4)->name)) == "shoot_copy_copy");
	AnimationToolUndo(tool);
	CHECK_EQ(tool->animation.state_count, 3u);
	AnimationToolUndo(tool);
	CHECK_EQ(tool->animation.state_count, 2u);

	// No room: it says so.
	while(tool->animation.state_count < ANIMATION_MAX_STATES)
	{
		REQUIRE(AnimationToolDuplicateState(tool, 1));
	}
	CHECK(AnimationToolDuplicateState(tool, 1) == nullptr);
	CHECK_EQ(tool->notice.verbosity, (u32)LogVerbosity_Warning);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
