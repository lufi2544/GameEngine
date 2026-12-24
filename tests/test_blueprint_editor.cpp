/* blueprint_editor.h: the boxes of a blueprint made, moved, wired, changed, undone and saved, with a simulated mouse and with its functions.
 * Only functions of the engine. No GPU. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("blueprint_editor");

#define TESTS_BLUEPRINT_EDITOR_FILE "engine_tests_blueprint_editor.tmp"

struct tests_blueprint_editor_t
{
	tests_assets_scope_t assets;
	blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t blueprint_scope;
	tests_ui_t window;
	blueprint_editor_t *blueprint_editor;

	tests_blueprint_editor_t() :
		blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager)
	{
		BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
		static blueprint_editor_t static_editor;
		static u8 *memory_data = (u8*)push_size(&g_memory.permanent, BLUEPRINT_EDITOR_MEMORY + 64);
		arena_t memory = {};
		memory.data = memory_data;
		memory.size = BLUEPRINT_EDITOR_MEMORY + 64;
		blueprint_editor = &static_editor;
		BlueprintEditorInit(blueprint_editor, &memory, TestsSharedData());
		window.input.window_width = 1600.0f;
		window.input.window_height = 900.0f;
		InputReleaseAll();
		InputBeginFrame();
	}

	~tests_blueprint_editor_t()
	{
		InputReleaseAll();
		InputBeginFrame();
		PlatformDeleteFile((char*)TESTS_BLUEPRINT_EDITOR_FILE);
	}

	// An event, a question with its yes wired, and an action.
	void Open(const char *nodes = "{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } }"
	                              "{ id 2 function \"SpriteIsMirrored\" x 300 y 0 next { 3 } }"
	                              "{ id 3 function \"WaitSeconds\" x 600 y 0 values { { name \"seconds\" text \"1.5\" } } }")
	{
		TestsWriteTextFile((char*)TESTS_BLUEPRINT_EDITOR_FILE, TestsFormat("version 1\nasset Blueprint { nodes { %s } }", nodes).to_cstr());
		REQUIRE(BlueprintEditorOpen(blueprint_editor, NameFromText(TestsLevelStrings(), (char*)TESTS_BLUEPRINT_EDITOR_FILE)));
		Frame();
		Frame();
	}

	void Frame()
	{
		UIDrawClear(&g_tests_ui_draw);
		BlueprintEditorUpdate(blueprint_editor, &window.ui, &window.input, &g_tests_ui_draw, &window.font, &window.font, 0.0f);
		CHECK_FALSE(g_tests_ui_draw.b_full);
		window.input.b_left_pressed = false;
		window.input.b_left_released = false;
		window.input.b_right_pressed = false;
		window.input.text = 0;
		window.input.text_count = 0;
		window.input.b_enter_pressed = false;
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
		Click(box->visible_rect.x0 + 3.0f, box->visible_rect.y0 + 3.0f);
	}

	void RightClick(f32 x, f32 y)
	{
		window.MoveMouse(x, y);
		Frame();
		window.input.b_right_pressed = true;
		Frame();
		Frame();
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

	blueprint_node_t *Node(u32 id)
	{
		blueprint_node_t *node = BlueprintFindNode(blueprint_editor->working, id);
		REQUIRE(node);
		return node;
	}

	b32 Has(u32 id)
	{
		return BlueprintFindNode(blueprint_editor->working, id) != 0;
	}

	// The title of a box: where it is picked and dragged.
	void ClickNode(u32 id)
	{
		ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(id));
		Click(rect.x0 + 20.0f, rect.y0 + 8.0f);
	}

	// From the square of a way out to a point of the window.
	void PullWire(u32 id, u32 output, f32 to_x, f32 to_y)
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		BlueprintEditorOutputPoint(blueprint_editor, Node(id), output, &x, &y);
		Drag(x - 8.0f, y, to_x, to_y);
	}

	string_t Value(u32 id, const char *name)
	{
		name_t value = BlueprintNodeValue(Node(id), (char*)name);
		return TestsText(NameIsNone(value) ? (char*)"" : NameText(value));
	}
};

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "without anything open it draws, and nothing it has does anything")
{
	Frame();
	RightClick(300.0f, 400.0f);
	Key(InputKey_D, true);
	Key(InputKey_Backspace);
	Key(InputKey_S, true);
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	CHECK_EQ(blueprint_editor->working->nodes[0].id, 0u);
	CHECK_FALSE(BlueprintEditorOpen(blueprint_editor, NameFromText(TestsLevelStrings(), (char*)"engine_tests_not_there.tmp")));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a box is picked and moved; the whole drag is one undo")
{
	Open();
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	CHECK_EQ(blueprint_editor->problem[0], 0);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	Drag(rect.x0 + 20.0f, rect.y0 + 8.0f, rect.x0 + 60.0f, rect.y0 + 108.0f);
	CHECK_EQ(blueprint_editor->selected, 3u);
	CHECK_EQ(Node(3)->x, 640.0f);
	CHECK_EQ(Node(3)->y, 100.0f);
	CHECK(BlueprintEditorIsDirty(blueprint_editor));
	Key(InputKey_Z, true);
	CHECK_EQ(Node(3)->x, 600.0f);
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	Key(InputKey_Y, true);
	CHECK_EQ(Node(3)->x, 640.0f);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "wires: pulled from each way out to another box, cut on nothing, and never to itself or to an event")
{
	Open();
	ui_rect_t event = BlueprintEditorNodeRect(blueprint_editor, Node(1));
	ui_rect_t question = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	ui_rect_t wait = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	PullWire(2, 1, wait.x0 + 30.0f, wait.y0 + 10.0f);
	CHECK_EQ(Node(2)->next[0], 3u);
	CHECK_EQ(Node(2)->next[1], 3u);
	PullWire(2, 0, question.x0 + 30.0f, wait.y1 + 200.0f); // nothing there
	CHECK_EQ(Node(2)->next[0], 0u);
	CHECK_EQ(Node(2)->next[1], 3u);
	PullWire(3, 0, wait.x0 + 30.0f, wait.y0 + 10.0f); // itself
	CHECK_EQ(Node(3)->next[0], 0u);
	PullWire(3, 0, event.x0 + 30.0f, event.y0 + 10.0f); // an event
	CHECK_EQ(Node(3)->next[0], 0u);
	PullWire(3, 0, question.x0 + 30.0f, question.y0 + 10.0f); // back: a loop
	CHECK_EQ(Node(3)->next[0], 2u);
	CHECK_FALSE(BlueprintEditorConnect(blueprint_editor, 3, 1, 2)); // only a question has two
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the right button on nothing: every function, searched while it is typed, and the one picked is a box there")
{
	Open();
	RightClick(400.0f, 600.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  OnBegin", true));
	window.Type((char*)"mirrored set");
	Frame();
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  OnBegin", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  SpriteIsMirrored", true));
	ClickText("  SpriteSetMirrored");
	blueprint_node_t *made = Node(4);
	CHECK(TestsText(NameText(made->function)) == "SpriteSetMirrored");
	CHECK_EQ(blueprint_editor->selected, 4u);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, made);
	CHECK_EQ(rect.x0, 400.0f);
	CHECK_EQ(rect.y0, 600.0f);
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 4: Nobody comes to it"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the menu of a box: another one like it, its wires cut, and gone with the ones that came to it")
{
	Open();
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	RightClick(rect.x0 + 20.0f, rect.y0 + 8.0f);
	ClickText("Duplicate (Ctrl+D)");
	CHECK_EQ(blueprint_editor->selected, 4u);
	CHECK(Value(4, "seconds") == "1.5");

	rect = BlueprintEditorNodeRect(blueprint_editor, Node(1));
	RightClick(rect.x0 + 20.0f, rect.y0 + 8.0f);
	ClickText("Cut its wires");
	CHECK_EQ(Node(1)->next[0], 0u);

	rect = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	RightClick(rect.x0 + 6.0f, rect.y0 + 4.0f);
	ClickText("Delete (Backspace)");
	CHECK_FALSE(Has(3));
	CHECK_EQ(Node(2)->next[0], 0u);
	CHECK_EQ(blueprint_editor->working->nodes[2].id, 4u); // one after the other
	Frame(); // the mouse goes by what was on screen the frame before
	ClickNode(4);
	Key(InputKey_Backspace);
	CHECK_FALSE(Has(4));
	Key(InputKey_Z, true);
	CHECK(Has(4));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what it is given is edited on the right: a number typed, a box ticked, and whom it is about")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 next { 3 } } { id 3 function \"SpriteSetMirrored\" x 600 }");
	ClickNode(2);
	ui_box_t *field = UIFindBoxByKey(&window.ui, (char*)"seconds");
	REQUIRE(field);
	Click(field->visible_rect.x0 + 3.0f, field->visible_rect.y0 + 3.0f);
	window.Type((char*)"2.5");
	window.input.b_enter_pressed = true;
	Frame();
	CHECK(Value(2, "seconds") == "2.5");

	ClickNode(3);
	ClickText("b_mirrored");
	CHECK(Value(3, "b_mirrored") == "true");
	ClickText("b_mirrored");
	CHECK(Value(3, "b_mirrored") == ""); // what is zero is not written

	field = UIFindBoxByKey(&window.ui, (char*)"Actor###target");
	REQUIRE(field);
	Click(field->visible_rect.x0 + 3.0f, field->visible_rect.y0 + 3.0f);
	window.Type((char*)"Jax");
	window.input.b_enter_pressed = true;
	Frame();
	REQUIRE_FALSE(NameIsNone(Node(3)->target));
	CHECK(TestsText(NameText(Node(3)->target)) == "Jax");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"of Jax", false));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what is saved is read back the same; a file with unknown keys is not saved over")
{
	Open();
	BlueprintEditorConnect(blueprint_editor, 2, 1, 1); // refused: an event
	BlueprintEditorConnect(blueprint_editor, 3, 0, 2);
	Key(InputKey_S, true);
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	static blueprint_asset_t saved;
	saved = *blueprint_editor->working;
	REQUIRE(BlueprintEditorOpen(blueprint_editor, blueprint_editor->file));
	CHECK(bytes_compare(&saved, blueprint_editor->working, sizeof(saved)));

	// Half done: it is saved, and says what is missing.
	BlueprintEditorAddNode(blueprint_editor, (char*)"WaitSeconds", 0.0f, 300.0f);
	CHECK(BlueprintEditorSave(blueprint_editor));
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"something wrong"));

	Open("{ id 1 function \"OnBegin\" nonsense 3 }");
	BlueprintEditorAddNode(blueprint_editor, (char*)"WaitSeconds", 0.0f, 0.0f);
	CHECK_FALSE(BlueprintEditorSave(blueprint_editor));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what is wrong is said with its box: a function that is not there, a value that cannot be read, a wire to nowhere")
{
	Open("{ id 5 function \"NotAFunction\" x 0 }");
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 5: There is no function NotAFunction"));
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 values { { name \"seconds\" text \"soon\" } } }");
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 2: seconds cannot be \"soon\""));
	Open("{ id 1 function \"OnBegin\" next { 9 } }");
	CHECK(TestsContains(blueprint_editor->problem, (char*)"a box that is not there"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "in Play: the box somebody waits in is lit, the ones done go out, and so does the way they took")
{
	Open();
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 1, 0), 0.0f);
	blueprint_manager.seconds = 10.0f;
	blueprint_manager.visits[0] = { blueprint_editor->file, 2, 1, 10.0f - BLUEPRINT_EDITOR_LIGHT_SECONDS * 0.5f }; // "No", a moment ago
	blueprint_manager.visits[1] = { blueprint_editor->file, 1, 0, 5.0f };                                         // long ago
	blueprint_manager.visit_count = 2;
	blueprint_manager.runs[0].blueprint = blueprint_editor->file;
	blueprint_manager.runs[0].node = 3;
	blueprint_manager.run_count = 1;
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 3, 0), 1.0f);
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 2, 0), doctest::Approx(0.5f));
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 2, 1), 0.0f); // not the yes
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 2, 2), doctest::Approx(0.5f));
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 1, 0), 0.0f);
	Frame();

	blueprint_manager.runs[0].blueprint = NameFromText(TestsLevelStrings(), (char*)"another.asset");
	CHECK_EQ(BlueprintEditorNodeLight(blueprint_editor, 3, 0), 0.0f);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "as many boxes as fit, one next to the other, and one more is refused")
{
	Open("{ id 1 function \"OnBegin\" }");
	for(u32 idx = 1;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		REQUIRE(BlueprintEditorAddNode(blueprint_editor, (char*)"SpriteIsMirrored", (f32)(idx % 5) * 230.0f, (f32)(idx / 5) * 80.0f));
	}
	Frame();
	Frame();
	CHECK_FALSE(window.ui.b_out_of_boxes);
	CHECK(BlueprintEditorAddNode(blueprint_editor, (char*)"WaitSeconds", 0.0f, 0.0f) == nullptr);
	CHECK_EQ(Node(BLUEPRINT_NODES_MAX)->id, (u32)BLUEPRINT_NODES_MAX);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
