/* blueprint_editor.h: the boxes of a blueprint made, moved, wired, changed, undone and saved, with a simulated mouse and with its functions.
 * Only functions of the engine. No GPU. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("blueprint_editor");

#define TESTS_BLUEPRINT_EDITOR_FILE "engine_tests_blueprint_editor.tmp"

struct tests_blueprint_editor_t
{
	tests_assets_scope_t assets;
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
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
		BlueprintEditorUpdate(blueprint_editor, &window.ui, &window.input, &g_tests_ui_draw, &window.font, 0.0f);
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

	/** If some box says something with this in it: the ones that do not fit are cut. */
	b32 ShowsPart(const char *part)
	{
		for(ui_box_t *box = window.ui.root;
			box;
			box = UIBoxAfter(box, window.ui.root))
		{
			char text[256];
			text_format(text, sizeof(text), "%.*s", box->text ? (s32)box->text_length : 0, box->text ? box->text : (char*)"");
			if(TestsContains(text, (char*)part))
			{
				return true;
			}
		}
		return false;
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

	void RightClickOutput(u32 id, u32 output)
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		BlueprintEditorOutputPoint(blueprint_editor, Node(id), output, &x, &y);
		RightClick(x - 8.0f, y);
	}

	name_t Name(const char *text)
	{
		return text[0] ? NameFromText(TestsLevelStrings(), (char*)text) : NAME_NONE;
	}

	// From the square of what a box gives ("" = its result) to the one of a parameter of another; or, taking it off, from that one.
	void PullValue(u32 from, const char *output, u32 to, const char *parameter)
	{
		f32 x0 = 0.0f;
		f32 y0 = 0.0f;
		f32 x1 = 0.0f;
		f32 y1 = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, Node(from), Name(output), &x0, &y0, true);
		BlueprintEditorValuePoint(blueprint_editor, Node(to), Name(parameter), &x1, &y1);
		Drag(x0 - 8.0f, y0, x1 + 8.0f, y1);
	}

	u32 From(u32 id, const char *parameter)
	{
		blueprint_value_t *value = BlueprintFindValue(Node(id), (char*)parameter);
		return value ? value->from : 0;
	}

	u32 TestsCountItems(const char *text)
	{
		u32 count = 0;
		UIFindBoxByText(&window.ui, (char*)text, true, &count);
		return count;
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

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "wires: pulled from each way out to another box, cut with the right button on its square, and never to itself or to an event")
{
	Open();
	ui_rect_t event = BlueprintEditorNodeRect(blueprint_editor, Node(1));
	ui_rect_t question = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	ui_rect_t wait = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	PullWire(2, 1, wait.x0 + 30.0f, wait.y0 + 10.0f);
	CHECK_EQ(Node(2)->next[0], 3u);
	CHECK_EQ(Node(2)->next[1], 3u);
	Frame();
	RightClickOutput(2, 0); // cut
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
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true));
	window.Type((char*)"mirrored set");
	Frame();
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  If the sprite is mirrored", true));
	ClickText("  Mirror the sprite");
	blueprint_node_t *made = Node(4);
	CHECK(TestsText(NameText(made->function)) == "SpriteSetMirrored");
	CHECK_EQ(blueprint_editor->selected, 4u);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, made);
	CHECK_EQ(rect.x0, 400.0f);
	CHECK_EQ(rect.y0, 600.0f);
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 4: Nobody comes to it"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "opened from an actor: the functions of its components first, also of one added meanwhile, and the rest when asked for or searched")
{
	tests_actor_fixture_t actor_fixture;
	Open();
	blueprint_editor->actor = ActorManagerFindActor(&actor_fixture.actor_manager, actor_fixture.actor.handle);
	REQUIRE(blueprint_editor->actor);
	RightClick(400.0f, 600.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Mirror the sprite", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true)); // the events, always

	// The menu is open: it has a sprite from now on.
	sprite_component_t sprite = SpriteComponent();
	REQUIRE(RenderMailBoxAsignReserver(&actor_fixture.reserver));
	REQUIRE(ActorManagerActorAddComponent(&actor_fixture.actor_manager, actor_fixture.actor.handle, ComponentType_Sprite, &sprite));
	RenderMailBoxReturnReserver(&actor_fixture.reserver);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Mirror the sprite", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Play an animation", true));
	window.MoveMouse(420.0f, 700.0f);
	window.input.wheel = -50.0f; // it is at the end of the list
	Frame();
	window.input.wheel = 0.0f;
	ClickText("Other components, and widgets...");
	window.MoveMouse(420.0f, 700.0f);
	window.input.wheel = -50.0f;
	Frame();
	window.input.wheel = 0.0f;
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Play an animation", true));

	// Searched, it is there without asking.
	Click(1000.0f, 850.0f); // out of the menu: it closes
	RightClick(400.0f, 600.0f);
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Play an animation", true));
	window.Type((char*)"animation");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Play an animation", true));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what it needs is said, with the actors of the level that have it and lack something: a click asks for one")
{
	tests_actor_fixture_t actor_fixture;
	tests_subsystem_scope_t actor_scope(Subsystem_ActorManager, &actor_fixture.actor_manager);
	Open();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Needs: Sprite", false));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"1 of 1 actors has no Sprite:", false));

	actor_t *actor = ActorManagerFindActor(&actor_fixture.actor_manager, actor_fixture.actor.handle);
	actor->name = NameFromText(TestsLevelStrings(), (char*)"barrel_01");
	blueprint_component_t component = { blueprint_editor->file };
	REQUIRE(ActorManagerActorAddComponent(&actor_fixture.actor_manager, actor_fixture.actor.handle, ComponentType_Blueprint, &component));
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"1 of 1 actors has no Sprite:", false));
	ui_box_t *box = TestsEditorFindUIBox(&window.ui, (char*)"barrel_01", true);
	REQUIRE(box);
	window.MoveMouse(box->visible_rect.x0 + 3.0f, box->visible_rect.y0 + 3.0f);
	window.Press();
	Frame();
	CHECK(ActorHandleIsNone(blueprint_editor->ask_select));
	window.Release();
	Frame();
	CHECK(ActorHandleEqual(blueprint_editor->ask_select, actor_fixture.actor.handle));
	Frame();
	CHECK(ActorHandleIsNone(blueprint_editor->ask_select)); // once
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
	ClickText("mirrored");
	CHECK(Value(3, "b_mirrored") == "true");
	ClickText("mirrored");
	CHECK(Value(3, "b_mirrored") == ""); // what is zero is not written

	ClickText("(itself)");
	Frame();
	field = UIFindBoxByKey(&window.ui, (char*)"###target");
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

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the menu: Enter picks the first one of what was searched, and it says when there is nothing")
{
	Open();
	RightClick(400.0f, 600.0f);
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"Nothing found", false));
	window.Type((char*)"xyzzy");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Nothing found", false));
	window.input.b_enter_pressed = true;
	Frame();
	window.input.b_enter_pressed = false;
	Frame();
	CHECK_FALSE(Has(4));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Nothing found", false)); // still open

	// By a word of its help: the code calls it WaitSeconds.
	Click(1000.0f, 850.0f);
	RightClick(400.0f, 600.0f);
	window.Type((char*)"pause");
	Frame();
	window.input.b_enter_pressed = true;
	Frame();
	window.input.b_enter_pressed = false;
	Frame();
	REQUIRE(Has(4));
	CHECK(TestsText(NameText(Node(4)->function)) == "WaitSeconds");
	CHECK_FALSE(Has(5));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true)); // closed
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the menu, searched: first who is called so, by its title or by its name in C++; then who only says it in its help")
{
	const char *searches[][2] =
	{
		{ "for each", "ForEach" },
		{ "shake", "CameraShake" },
		{ "CameraEffectApply", "CameraEffectApply" },
		{ "waitseconds", "WaitSeconds" },
		{ "ActorDestroy", "ActorDestroy" },
		{ "OnBegin", "OnBegin" },
		{ "pause", "WaitSeconds" }, // only in its help
	};
	for(u32 idx = 0;
		idx < ArrayCount(searches);
		++idx)
	{
		Open();
		RightClick(400.0f, 600.0f);
		window.Type((char*)searches[idx][0]);
		Frame();
		CHECK(ShowsPart("In C++: ") == false); // nothing under the mouse
		window.input.b_enter_pressed = true;
		Frame();
		window.input.b_enter_pressed = false;
		Frame();
		REQUIRE(Has(4));
		CHECK_EQ(TestsText(NameText(Node(4)->function)), searches[idx][1]);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the menu by groups: a button for each, only its functions with it, the search inside it, and again all of them")
{
	Open();
	RightClick(400.0f, 600.0f);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Flow", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Add a comment", false));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Events", false));

	ClickText("Flow");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Repeat some times", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  a + b", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"Events", false));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"Add a comment", false));

	// What is typed goes to the search all the same.
	window.Type((char*)"pause");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Repeat some times", true));

	// Another one, and what it has not is not there.
	ClickText("Values");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Nothing found", false));
	ClickText("Values");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));

	// Opened again, all of them.
	ClickText("Flow");
	Click(1000.0f, 850.0f);
	RightClick(400.0f, 600.0f);
	Frame();
	CHECK(NameIsNone(blueprint_editor->menu_category));
}

TEST_CASE("the group of a function: the one it says, else its class, else \"General\"; none of the project's is \"General\"")
{
	engine_shared_data_t *shared_data = TestsSharedData();
	blueprint_function_desc_t function = {};
	CHECK(TestsText(BlueprintFunctionCategory(shared_data, &function)) == "General");
	function.component = ComponentType_Sprite;
	CHECK(TestsText(BlueprintFunctionCategory(shared_data, &function)) == "Sprite");
	function.category = (char*)"Player";
	CHECK(TestsText(BlueprintFunctionCategory(shared_data, &function)) == "Player");

	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *listed = BlueprintFunctionAt(idx);
		CAPTURE(listed->name);
		CHECK((BlueprintPropertyTypeOfFunction(listed) || !(TestsText(BlueprintFunctionCategory(shared_data, listed)) == "General")));
	}
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a wire goes round the boxes that are in its way, and straight if there are none")
{
	Open("{ id 1 function \"RandomRange\" x 0 y 0 } { id 2 function \"SpriteIsMirrored\" x 320 y 0 } { id 3 function \"IsGreater\" x 640 y 0 }"
	     "{ id 4 function \"IsLess\" x 320 y 300 }");
	editor_tool_point_t points[BLUEPRINT_EDITOR_ROUTE_MAX];
	u32 targets[] = { 3, 4, 1 };
	u32 expected[] = { BLUEPRINT_EDITOR_ROUTE_MAX, 4, BLUEPRINT_EDITOR_ROUTE_MAX }; // round the 2, straight, and back
	for(u32 idx = 0;
		idx < ArrayCount(targets);
		++idx)
	{
		CAPTURE(targets[idx]);
		blueprint_node_t *from = Node((targets[idx] == 1) ? 4 : 1);
		blueprint_node_t *to = Node(targets[idx]);
		SCRATCH_ARENA(&g_memory.transient);
		u32 rect_count = 0;
		ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &rect_count);
		blueprint_node_t *nodes = blueprint_editor->working->nodes;
		ui_rect_t from_rect = rects[from - nodes];
		ui_rect_t to_rect = rects[to - nodes];
		u32 count = BlueprintEditorRouteWire(rects, rect_count, (u32)(from - nodes), (u32)(to - nodes), from_rect.x1, from_rect.y0 + 11.0f, to_rect.x0, to_rect.y0 + 77.0f, 0.0f, points);
		CHECK_EQ(count, expected[idx]);

		// From one to the other, each stretch in line, and none over a box.
		CHECK_EQ(points[0].x, from_rect.x1);
		CHECK_EQ(points[count - 1].y, to_rect.y0 + 77.0f);
		for(u32 at = 0;
			at + 1 < count;
			++at)
		{
			CHECK(((points[at].x == points[at + 1].x) || (points[at].y == points[at + 1].y)));
			for(u32 id = 1;
				id <= 4;
				++id)
			{
				ui_rect_t rect = rects[Node(id) - nodes];
				f32 left = (points[at].x < points[at + 1].x) ? points[at].x : points[at + 1].x;
				f32 right = (points[at].x < points[at + 1].x) ? points[at + 1].x : points[at].x;
				f32 top = (points[at].y < points[at + 1].y) ? points[at].y : points[at + 1].y;
				f32 bottom = (points[at].y < points[at + 1].y) ? points[at + 1].y : points[at].y;
				CHECK_FALSE(((left < rect.x1) && (right > rect.x0) && (top < rect.y1) && (bottom > rect.y0)));
			}
		}
	}
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what does not fit in a box ends in three dots")
{
	Open("{ id 1 function \"LevelChange\" values { { name \"level\" text \"a_level_with_a_name_that_is_much_longer_than_any_box\" } } }");
	CHECK(ShowsPart("level: a_level_with"));
	CHECK_FALSE(ShowsPart("longer_than_any_box"));
	CHECK(ShowsPart("..."));
}

TEST_CASE("every function that a blueprint can use has a title for people, and no two the same")
{
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		if(BlueprintPropertyTypeOfFunction(function) || TestsContains(function->name, (char*)"Tests"))
		{
			continue; // the ones of a property say its name
		}
		CAPTURE(function->name);
		REQUIRE(function->title);
		for(u32 other = 0;
			other < idx;
			++other)
		{
			char *title = BlueprintFunctionAt(other)->title;
			CHECK_FALSE((title && cstr_compare(title, function->title)));
		}
	}
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "zoom: the wheel goes nearer and further round the mouse, boxes are moved by what the mouse moves, and F sees it all")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 } { id 3 function \"WaitSeconds\" x 3000 y 200 }");
	CHECK(ShowsPart("1 more >"));

	// Further, in bits: what is under the mouse stays.
	ui_rect_t before = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	window.MoveMouse(before.x0, before.y0);
	window.input.wheel = -0.5f;
	Frame();
	CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_100);
	Frame();
	window.input.wheel = 0.0f;
	CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_75);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	CHECK(F32Abs(rect.x0 - before.x0) <= 1.0f);
	CHECK(F32Abs(rect.y0 - before.y0) <= 1.0f);
	CHECK_EQ(rect.x1 - rect.x0, BLUEPRINT_EDITOR_NODE_WIDTH * 0.75f);

	// 75 pixels of the window are 100 of the graph.
	Drag(rect.x0 + 30.0f, rect.y0 + 5.0f, rect.x0 + 105.0f, rect.y0 + 5.0f);
	CHECK_EQ(Node(2)->x, 400.0f);
	CHECK_EQ(Node(2)->y, 0.0f);

	// A wire is pulled the same, and a new box goes where the menu was.
	PullWire(2, 0, rect.x0 + 400.0f, rect.y0 + 300.0f);
	Frame();
	window.Type((char*)"pause");
	Frame();
	Frame();
	ClickText("  Wait some seconds");
	CHECK_EQ(Node(2)->next[0], 4u);
	ui_rect_t made = BlueprintEditorNodeRect(blueprint_editor, Node(4));
	CHECK(F32Abs(made.x0 - (rect.x0 + 400.0f)) <= 1.0f);
	CHECK(F32Abs(made.y0 - (rect.y0 + 300.0f)) <= 1.0f);

	// It does not fit: from where it begins, and never so far that it has no words. The button goes that way, until the last one is seen.
	Key(InputKey_F);
	CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_50);
	CHECK(BlueprintEditorNodeRect(blueprint_editor, Node(1)).x0 >= blueprint_editor->graph_rect.x0);
	CHECK(ShowsPart("1 more >"));
	for(u32 click = 0;
		(click < 4) && ShowsPart("1 more >");
		++click)
	{
		ClickText("1 more >");
		Frame();
		CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_50);
	}
	CHECK_FALSE(ShowsPart("more >"));
	CHECK(BlueprintEditorNodeRect(blueprint_editor, Node(3)).x0 < blueprint_editor->graph_rect.x1);

	// It fits: all of it. The wheel never goes past the ends.
	Node(3)->x = 1200.0f;
	Key(InputKey_F);
	CHECK_FALSE(ShowsPart("more"));
	window.MoveMouse(600.0f, 500.0f);
	window.input.wheel = -5.0f;
	Frame();
	CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_25);
	window.input.wheel = 9.0f;
	Frame();
	CHECK_EQ(blueprint_editor->zoom, (u32)BlueprintEditorZoom_100);
	window.input.wheel = 0.0f;
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "to count without knowing of properties: the menu offers it until there is a number, and makes the property and its box")
{
	char *searches[] = { (char*)"third", (char*)"again", (char*)"how many times" };
	for(u32 idx = 0;
		idx < ArrayCount(searches);
		++idx)
	{
		INFO(searches[idx]);
		Open("{ id 1 function \"OnBegin\" }");
		PullWire(1, 0, 600.0f, 400.0f);
		Frame();
		window.Type(searches[idx]);
		Frame();
		Frame();
		CHECK_EQ(TestsCountItems("  Count how many times (a new property)"), 1u);
		Click(30.0f, 500.0f);
	}
	Open("{ id 1 function \"OnBegin\" }");

	PullWire(1, 0, 600.0f, 400.0f);
	Frame();
	ClickText("  Count how many times (a new property)");
	CHECK(TestsText(NameText(blueprint_editor->working->properties[0].name)) == "times");
	CHECK_EQ((u32)blueprint_editor->working->properties[0].type, (u32)BlueprintProperty_Number);
	blueprint_node_t *node = Node(2);
	REQUIRE(node);
	CHECK_EQ(Node(1)->next[0], 2u);
	CHECK(TestsText(NameText(node->function)) == "PropertyAddNumber");
	CHECK(TestsText(NameText(node->values[0].text)) == "times");
	CHECK(TestsText(NameText(node->values[1].text)) == "1");
	Frame();
	CHECK(TestsText(blueprint_editor->problem) == "");

	// With a number, its own lines are the ones found.
	PullWire(2, 0, 700.0f, 500.0f);
	Frame();
	window.Type((char*)"times");
	Frame();
	Frame();
	CHECK_EQ(TestsCountItems("  Count how many times (a new property)"), 0u);
	CHECK_EQ(TestsCountItems("  Set times"), 1u);
	Click(30.0f, 500.0f);

	// One undo takes both.
	BlueprintEditorUndo(blueprint_editor);
	CHECK(NameIsNone(blueprint_editor->working->properties[0].name));
	CHECK_FALSE(Has(2));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "whose it is: the one of a Data Asset says it at the top, an actor's does not")
{
	tests_asset_event_t asset_event;
	Open("{ id 1 function \"OnBegin\" }");
	CHECK_FALSE(ShowsPart("Blueprint of:"));
	Open("{ id 1 function \"TestsOnAsset\" }");
	CHECK(ShowsPart("Blueprint of: InputAction"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the one of a game mode: by its rules, or of any; its events are not in the menu of an actor's")
{
	Open("{ id 1 function \"OnModeBegin\" }");
	CHECK(ShowsPart("Blueprint of: GameMode"));

	// The game's modes, with its event of one of them.
	tests_asset_event_t of_mode;
	of_mode.row.asset_type = AssetType_GameMode;
	of_mode.row.game_mode = 1;
	static game_mode_type_desc_t k_modes[] = { { 1, (char*)"Fight" } };
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(TestsSharedData(), GameModeManager);
	game_mode_manager_t before = *game_mode_manager;
	GameModeManagerAddModes(game_mode_manager, k_modes, 1, 1);
	Open("{ id 1 function \"TestsOnAsset\" }");
	CHECK(ShowsPart("Blueprint of: Fight"));
	*game_mode_manager = before;
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "several boxes: picked with Shift or Ctrl, moved, duplicated and deleted together, each one a single undo")
{
	Open();
	ui_rect_t one = BlueprintEditorNodeRect(blueprint_editor, Node(1));
	ui_rect_t two = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	SetKeyState(InputKey_Shift, true);
	Drag(two.x1 - 5.0f, two.y1 + 60.0f, one.x0 + 5.0f, one.y0 - 10.0f); // from any corner
	SetKeyState(InputKey_Shift, false);
	CHECK_EQ(blueprint_editor->picked_count, 2u);
	CHECK(BlueprintEditorIsPicked(blueprint_editor, 1));
	CHECK(BlueprintEditorIsPicked(blueprint_editor, 2));
	CHECK_FALSE(BlueprintEditorIsPicked(blueprint_editor, 3));
	Frame();
	CHECK(ShowsPart("2 boxes picked"));

	Drag(two.x0 + 30.0f, two.y0 + 5.0f, two.x0 + 50.0f, two.y0 + 105.0f);
	CHECK_EQ(Node(1)->x, 20.0f);
	CHECK_EQ(Node(1)->y, 100.0f);
	CHECK_EQ(Node(2)->x, 320.0f);
	CHECK_EQ(Node(2)->y, 100.0f);
	CHECK_EQ(Node(3)->x, 600.0f);
	Key(InputKey_Z, true);
	CHECK_EQ(Node(1)->x, 0.0f);
	CHECK_EQ(Node(2)->x, 300.0f);
	CHECK_EQ(blueprint_editor->picked_count, 2u);

	// Duplicated: the wire between them too, the one that goes out of them not.
	Key(InputKey_D, true);
	CHECK_EQ(Node(4)->next[0], 5u);
	CHECK_EQ(Node(5)->next[0], 0u);
	CHECK_EQ(Node(5)->x, 324.0f);
	CHECK(BlueprintEditorIsPicked(blueprint_editor, 4));
	CHECK_FALSE(BlueprintEditorIsPicked(blueprint_editor, 1));
	Key(InputKey_Backspace);
	CHECK_FALSE(Has(4));
	CHECK_FALSE(Has(5));
	CHECK(Has(1));

	// Ctrl puts one more, or takes it off; a click leaves only one.
	ClickNode(1);
	window.input.b_ctrl = true;
	ClickNode(3);
	CHECK_EQ(blueprint_editor->picked_count, 2u);
	ClickNode(1);
	window.input.b_ctrl = false;
	CHECK_EQ(blueprint_editor->selected, 3u);
	CHECK_EQ(blueprint_editor->picked_count, 0u);
	Key(InputKey_A, true);
	CHECK_EQ(blueprint_editor->picked_count, 3u);
	ClickNode(2);
	CHECK_EQ(blueprint_editor->selected, 2u);
	CHECK_EQ(blueprint_editor->picked_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "copy and paste, in another blueprint: with their wires and the properties they use, and not at all if they do not fit")
{
	TestsWriteTextFile((char*)TESTS_BLUEPRINT_EDITOR_FILE, (char*)"version 1\nasset Blueprint { properties { { name \"times\" text \"4\" } { name \"other\" } } nodes {"
	                   "{ id 1 function \"OnBegin\" next { 2 } }"
	                   "{ id 2 function \"PropertyAddNumber\" x 300 next { 3 } values { { name \"property\" text \"times\" } { name \"amount\" text \"2\" from 7 } } }"
	                   "{ id 3 function \"WaitSeconds\" x 600 y 50 values { { name \"seconds\" text \"5\" from 8 } } }"
	                   "{ id 7 function \"Add\" x 300 y 300 } { id 8 function \"ToFloat\" x 600 y 300 } } }");
	REQUIRE(BlueprintEditorOpen(blueprint_editor, NameFromText(TestsLevelStrings(), (char*)TESTS_BLUEPRINT_EDITOR_FILE)));
	Frame();
	window.input.b_ctrl = true;
	ClickNode(2);
	ClickNode(3);
	ClickNode(7);
	window.input.b_ctrl = false;
	CHECK_EQ(blueprint_editor->picked_count, 3u);
	Key(InputKey_C, true);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"Copied: 3 boxes"));

	Open("{ id 5 function \"OnBegin\" }");
	window.MoveMouse(500.0f, 400.0f);
	Key(InputKey_V, true);
	CHECK_EQ(blueprint_editor->picked_count, 3u);
	CHECK_EQ(Node(6)->next[0], 7u);
	CHECK_EQ(From(6, "amount"), 8u);   // came with them
	CHECK_EQ(From(7, "seconds"), 0u);  // did not: its text counts again
	CHECK(Value(7, "seconds") == "5");
	CHECK_EQ(BlueprintEditorNodeRect(blueprint_editor, Node(6)).x0, 500.0f);
	CHECK_EQ(BlueprintEditorNodeRect(blueprint_editor, Node(6)).y0, 400.0f);
	CHECK_EQ(Node(7)->y - Node(6)->y, 50.0f);
	CHECK(TestsText(NameText(blueprint_editor->working->properties[0].name)) == "times");
	CHECK(TestsText(NameText(blueprint_editor->working->properties[0].text)) == "4");
	CHECK(NameIsNone(blueprint_editor->working->properties[1].name)); // nobody used it

	// Again, until they do not fit: nothing changes.
	for(u32 idx = 0;
		idx < BLUEPRINT_NODES_MAX / 3;
		++idx)
	{
		BlueprintEditorPaste(blueprint_editor, 0.0f, 0.0f);
	}
	CHECK_FALSE(BlueprintEditorPaste(blueprint_editor, 0.0f, 0.0f));
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"No room for 3 more boxes"));
	CHECK(blueprint_editor->working->nodes[BLUEPRINT_NODES_MAX - 1].id == 0);
	CHECK(NameIsNone(blueprint_editor->working->properties[1].name)); // the one there was is used
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "comments: round what is picked, written, moved with the boxes in it, made bigger, saved and deleted")
{
	Open();
	ClickNode(1);
	ui_rect_t one = BlueprintEditorNodeRect(blueprint_editor, Node(1));
	RightClick(one.x0 + 30.0f, one.y0 + 5.0f);
	ClickText("Put a comment round");
	blueprint_comment_t *comment = &blueprint_editor->working->comments[0];
	CHECK(comment->x < Node(1)->x);
	CHECK(comment->y < Node(1)->y);
	CHECK(comment->x + comment->width > Node(1)->x + BLUEPRINT_EDITOR_NODE_WIDTH);
	CHECK(comment->x + comment->width < Node(3)->x);
	CHECK_EQ(blueprint_editor->comment_selected, 1u);

	// Its text is asked for at once.
	Frame();
	window.Type((char*)"How it begins");
	Frame();
	window.input.b_enter_pressed = true;
	Frame();
	Frame();
	CHECK(TestsText(NameText(comment->text)) == "How it begins");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"How it begins", true));

	// By its title: the box in it goes too, the others do not.
	f32 x = comment->x;
	f32 y = comment->y;
	ui_rect_t graph = blueprint_editor->graph_rect;
	f32 window_x = graph.x0 + blueprint_editor->graph_x + x;
	f32 window_y = graph.y0 + blueprint_editor->graph_y + y;
	Drag(window_x + 20.0f, window_y + 8.0f, window_x + 60.0f, window_y + 208.0f);
	CHECK_EQ(comment->x, x + 40.0f);
	CHECK_EQ(comment->y, y + 200.0f);
	CHECK_EQ(Node(1)->x, 40.0f);
	CHECK_EQ(Node(1)->y, 200.0f);
	CHECK_EQ(Node(2)->y, 0.0f);

	// By its corner; never smaller than it can be read.
	f32 width = comment->width;
	f32 corner_x = window_x + 40.0f + width - 6.0f;
	f32 corner_y = window_y + 200.0f + comment->height - 6.0f;
	Drag(corner_x, corner_y, corner_x + 50.0f, corner_y + 30.0f);
	CHECK_EQ(comment->width, width + 50.0f);
	Drag(corner_x + 50.0f, corner_y + 30.0f, corner_x - 900.0f, corner_y);
	CHECK_EQ(comment->width, BLUEPRINT_EDITOR_COMMENT_MIN);
	Key(InputKey_Z, true);
	CHECK_EQ(comment->width, width + 50.0f);

	// Saved and opened again: the boxes are the same with it or without it.
	CHECK(BlueprintEditorSave(blueprint_editor));
	REQUIRE(BlueprintEditorOpen(blueprint_editor, blueprint_editor->file));
	CHECK(TestsText(NameText(comment->text)) == "How it begins");
	CHECK_EQ(comment->width, width + 50.0f);
	Frame();
	ClickText("How it begins");
	CHECK_EQ(blueprint_editor->comment_selected, 1u);
	Key(InputKey_Backspace);
	CHECK_EQ(comment->width, 0.0f);
	CHECK(Has(1));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "in Play: what is waiting, whose and in which box, and a click goes there")
{
	tests_actor_fixture_t actor_fixture;
	tests_subsystem_scope_t actor_scope(Subsystem_ActorManager, &actor_fixture.actor_manager);
	Open("{ id 1 function \"OnBegin\" } { id 2 function \"WaitSeconds\" x 4000 y 100 }");
	CHECK_FALSE(ShowsPart("No blueprint is waiting"));
	blueprint_editor->b_playing = true;
	Frame();
	Frame();
	CHECK(ShowsPart("No blueprint is waiting"));

	ActorManagerFindActor(&actor_fixture.actor_manager, actor_fixture.actor.handle)->name = Name("brick");
	for(u32 idx = 0;
		idx < 7;
		++idx)
	{
		blueprint_run_t *run = &blueprint_manager.runs[blueprint_manager.run_count++];
		*run = {};
		run->blueprint = blueprint_editor->file;
		run->actor = actor_fixture.actor.handle;
		run->node = 2;
		run->seconds = 1.25f + (f32)idx;
	}
	Frame();
	CHECK(ShowsPart("s  brick: Wait some seconds"));
	CHECK(ShowsPart("and 3 more"));
	ui_box_t *line = UIFindBoxByKey(&window.ui, (char*)"running_0");
	REQUIRE(line);
	Click(line->visible_rect.x0 + 3.0f, line->visible_rect.y0 + 3.0f);
	CHECK_EQ(blueprint_editor->selected, 2u);
	CHECK(BlueprintEditorNodeRect(blueprint_editor, Node(2)).x1 < blueprint_editor->graph_rect.x1);
	blueprint_manager.run_count = 0;
	blueprint_editor->b_playing = false;
}

TEST_CASE("the names of the code, as people read them")
{
	struct tests_shown_name_t
	{
		const char *name;
		const char *shown;
	};
	tests_shown_name_t names[] =
	{
		{ "SpriteSetMirrored", "Sprite Set Mirrored" },
		{ "OnHit",             "On Hit"              },
		{ "HUDShow",           "HUD Show"            },
		{ "b_mirrored",        "mirrored"            },
		{ "dialog_name",       "dialog name"         },
		{ "Add",               "Add"                 },
		{ "hit.b_critical",    "hit critical"        },
		{ "hit.damage",        "hit damage"          },
		{ "b",                 "b"                   },
		{ "b_",                "b "                  },
		{ "",                  ""                    },
	};
	char text[32];
	for(u32 idx = 0;
		idx < ArrayCount(names);
		++idx)
	{
		CHECK(TestsText(EditorToolShownName((char*)names[idx].name, text, sizeof(text))) == names[idx].shown);
	}
	char small[8];
	CHECK(cstr_size(EditorToolShownName((char*)"SpriteSetMirrored", small, sizeof(small))) < sizeof(small)); // cut, never past its end
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a wire let go of on nothing: the menu has only what it fits in, and the one picked is made there with the wire")
{
	Open();
	PullWire(3, 0, 700.0f, 500.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true)); // nothing goes on to an event
	window.Type((char*)"add");
	Frame();
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  a + b", true)); // ... nor to a value
	Click(1000.0f, 850.0f); // closed without picking: nothing has changed
	Frame();
	CHECK_EQ(blueprint_editor->wire_from, 0u);
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));

	// One that goes somewhere already keeps going there until another one is picked.
	PullWire(2, 0, 700.0f, 500.0f);
	CHECK_EQ(Node(2)->next[0], 3u);
	window.Type((char*)"set mirrored");
	Frame();
	Frame();
	ClickText("  Mirror the sprite");
	CHECK_EQ(Node(2)->next[0], 4u);
	CHECK(TestsText(NameText(Node(4)->function)) == "SpriteSetMirrored");
	CHECK_EQ(BlueprintEditorNodeRect(blueprint_editor, Node(4)).x0, 700.0f);
	CHECK_EQ(blueprint_editor->wire_from, 0u);
	Key(InputKey_Z, true); // the box and its wire are one change
	CHECK_FALSE(Has(4));
	CHECK_EQ(Node(2)->next[0], 3u);

	// The menu of the right button has everything again.
	RightClick(400.0f, 600.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a wire pulled from an empty parameter: into who gives it, or on nothing a menu with who could, already joined")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsGreater\" x 600 y 0 values { { name \"b\" text \"3\" } } }"
	     "{ id 3 function \"Add\" x 0 y 300 } { id 4 function \"ToFloat\" x 300 y 300 values { { name \"value\" text \"2\" } } }");
	auto pull = [&](u32 id, const char *parameter, f32 to_x, f32 to_y)
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, Node(id), Name(parameter), &x, &y);
		Drag(x + 8.0f, y, to_x, to_y);
	};

	// On the title of a box that gives a number: it does not have to be its square. One of another type, no.
	ui_rect_t gives = BlueprintEditorNodeRect(blueprint_editor, Node(3));
	ui_rect_t other = BlueprintEditorNodeRect(blueprint_editor, Node(4));
	pull(2, "a", other.x0 + 40.0f, other.y0 + 8.0f);
	CHECK_EQ(From(2, "a"), 0u);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"gives nothing that fits there"));
	pull(2, "a", gives.x0 + 40.0f, gives.y0 + 8.0f);
	CHECK_EQ(From(2, "a"), 3u);
	CHECK_EQ(blueprint_editor->wire_to, 0u);
	Key(InputKey_Z, true); // one change
	CHECK_EQ(From(2, "a"), 0u);

	// On nothing: only what gives a number. Closed, nothing changes.
	pull(2, "a", 500.0f, 700.0f);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  a + b", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  a + b, with decimals", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true));
	Click(1000.0f, 850.0f);
	Frame();
	CHECK_EQ(blueprint_editor->wire_to, 0u);
	CHECK_FALSE(Has(5));

	// The one picked is made at the left of the mouse, already joined: one change.
	pull(2, "b", 700.0f, 700.0f);
	Frame();
	ClickText("  a x b");
	REQUIRE(Has(5));
	CHECK_EQ(From(2, "b"), 5u);
	CHECK(Value(2, "b") == "3"); // for when it goes
	CHECK_EQ(BlueprintEditorNodeRect(blueprint_editor, Node(5)).x1, 700.0f);
	CHECK_EQ(blueprint_editor->wire_to, 0u);
	Key(InputKey_Z, true);
	CHECK_FALSE(Has(5));
	CHECK_EQ(From(2, "b"), 0u);

	// One that has a wire is still taken off by pulling it.
	pull(2, "a", gives.x0 + 40.0f, gives.y0 + 8.0f);
	pull(2, "a", 500.0f, 700.0f);
	CHECK_EQ(From(2, "a"), 0u);
	CHECK_EQ(blueprint_editor->wire_to, 0u);

	// The menu of the right button has everything again.
	RightClick(400.0f, 700.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When it begins", true));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what went wrong while it played: under its box, on the right with whose and how many times, and gone when it is saved")
{
	Open();
	BlueprintManagerReportAt(&blueprint_manager, blueprint_editor->file, 2, {}, LogVerbosity_Error, "it broke");
	BlueprintManagerReportAt(&blueprint_manager, blueprint_editor->file, 2, {}, LogVerbosity_Error, "it broke");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"it broke", false));
	CHECK(ShowsPart("Playing, box 2: it broke"));
	ui_box_t *button = UIFindBoxByKey(&window.ui, (char*)"file_error");
	REQUIRE(button);
	Click(button->visible_rect.x0 + 3.0f, button->visible_rect.y0 + 3.0f);
	CHECK_EQ(blueprint_editor->selected, 2u);
	Frame();
	CHECK(ShowsPart("Playing, 2 times: it broke"));
	CHECK(BlueprintEditorSave(blueprint_editor));
	Frame();
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"it broke", false));

	// Whoever opens it can ask for a box.
	blueprint_editor->ask_show = 3;
	Frame();
	CHECK_EQ(blueprint_editor->selected, 3u);
	CHECK_EQ(blueprint_editor->ask_show, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the two ways of Only once have names of their own; the ones of a question are Yes and No")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"OnlyOnce\" x 300 y 0 }");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"The first time", false));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"After that", false));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"Yes", false));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "what is wrong, clicked: its box is picked, in the middle")
{
	Open("{ id 1 function \"OnBegin\" } { id 5 function \"NotAFunction\" x 5000 y 3000 }");
	CHECK_EQ(blueprint_editor->problem_node, 5u);
	ClickText(blueprint_editor->problem);
	CHECK_EQ(blueprint_editor->selected, 5u);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(5));
	ui_rect_t graph = blueprint_editor->graph_rect;
	CHECK((rect.x0 + rect.x1) * 0.5f == doctest::Approx((graph.x0 + graph.x1) * 0.5f).epsilon(0.01));
	CHECK(rect.y0 > graph.y0);
	CHECK(rect.y1 < graph.y1);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "whom a box is about is picked from the named actors of the level that have its component")
{
	tests_actor_fixture_t actor_fixture;
	tests_subsystem_scope_t actor_scope(Subsystem_ActorManager, &actor_fixture.actor_manager);
	actor_t *actor = ActorManagerFindActor(&actor_fixture.actor_manager, actor_fixture.actor.handle);
	actor->name = Name("barrel_01");
	transform_t transform = TransformIdentity();
	ActorManagerFindActor(&actor_fixture.actor_manager, ActorManagerCreateActor(&actor_fixture.actor_manager, &transform))->name = Name("barrel_01");
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteIsMirrored\" x 300 next { 3 } } { id 3 function \"ActorDestroy\" x 600 }");
	ClickNode(3); // of nobody's component
	ClickText("(itself)");
	Frame();
	CHECK_EQ(TestsCountItems("barrel_01"), 1u); // two with that name: once
	ClickText("barrel_01");
	CHECK(NameEquals(Node(3)->target, Name("barrel_01")));

	ClickNode(2); // of Sprite, and it has none
	ClickText("(itself)");
	Frame();
	CHECK_EQ(TestsCountItems("barrel_01"), 0u);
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

#define TESTS_BLUEPRINT_VALUES \
	"{ id 1 function \"OnBegin\" next { 2 } }" \
	"{ id 2 function \"WaitSeconds\" x 300 values { { name \"seconds\" text \"1.5\" } } }" \
	"{ id 3 function \"ToFloat\" x 0 y 200 values { { name \"value\" text \"3\" } } }" \
	"{ id 4 function \"Add\" x 0 y 400 }" \
	"{ id 5 function \"Multiply\" x 300 y 400 }"

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "values: pulled from a result to a parameter of the same type, never round, and taken off its text is back")
{
	Open(TESTS_BLUEPRINT_VALUES);
	PullValue(3, "", 2, "seconds");
	CHECK_EQ(From(2, "seconds"), 3u);
	CHECK(Value(2, "seconds") == "1.5"); // for when it goes
	CHECK_EQ(Node(2)->next[0], 0u);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"seconds: To a decimal number", false));
	Key(InputKey_Z, true); // the whole pull is one change
	CHECK_EQ(From(2, "seconds"), 0u);
	Key(InputKey_Y, true);
	CHECK_EQ(From(2, "seconds"), 3u);

	PullValue(4, "", 2, "seconds"); // an s32
	CHECK_EQ(From(2, "seconds"), 3u);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"only the same type"));
	PullValue(4, "", 5, "a");
	PullValue(4, "", 5, "b");
	CHECK_EQ(From(5, "a"), 4u);
	CHECK_EQ(From(5, "b"), 4u);
	PullValue(5, "", 4, "a"); // round
	CHECK_EQ(From(4, "a"), 0u);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"round"));
	PullValue(4, "", 4, "b"); // itself
	CHECK_EQ(From(4, "b"), 0u);

	// Off: pulled from its parameter to another one, and to nothing.
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(5), Name("b"), &x, &y);
	f32 to_x = 0.0f;
	f32 to_y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("value"), &to_x, &to_y);
	Drag(x + 8.0f, y, to_x + 8.0f, to_y);
	CHECK_EQ(From(5, "b"), 0u);
	CHECK_EQ(From(3, "value"), 4u);
	BlueprintEditorValuePoint(blueprint_editor, Node(2), Name("seconds"), &x, &y);
	Drag(x + 8.0f, y, x + 400.0f, y + 250.0f);
	CHECK_EQ(From(2, "seconds"), 0u);
	CHECK(Value(2, "seconds") == "1.5");

	// The right button on its square: off too; on the one of the result, everybody's.
	PullValue(4, "", 5, "a");
	PullValue(4, "", 5, "b");
	BlueprintEditorValuePoint(blueprint_editor, Node(5), Name("b"), &x, &y);
	RightClick(x + 8.0f, y);
	CHECK_EQ(From(5, "b"), 0u);
	CHECK_EQ(From(5, "a"), 4u);
	BlueprintEditorValuePoint(blueprint_editor, Node(4), NAME_NONE, &x, &y);
	RightClick(x - 8.0f, y);
	CHECK_EQ(From(5, "a"), 0u);
	CHECK_EQ(From(3, "value"), 0u);

	// Let go of on nothing: only what has a parameter of its type, and it goes to the first one.
	BlueprintEditorValuePoint(blueprint_editor, Node(4), NAME_NONE, &x, &y);
	Drag(x - 8.0f, y, 900.0f, 700.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true)); // a number, not a whole one
	window.Type((char*)"subtract");
	Frame();
	Frame();
	ClickText("  a - b");
	CHECK_EQ(From(6, "a"), 4u);
	CHECK_EQ(From(6, "b"), 0u);

	// A turn does not go to a value.
	CHECK_FALSE(BlueprintEditorConnect(blueprint_editor, 2, 0, 4));
	CHECK_FALSE(BlueprintEditorConnect(blueprint_editor, 4, 0, 2));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "one that comes by a wire is not written on the right: a button takes it off, and then it is")
{
	Open(TESTS_BLUEPRINT_VALUES);
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 3, NAME_NONE, 2, Name("seconds")));
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 4, NAME_NONE, 5, Name("a")));
	ClickNode(2);
	CHECK_FALSE(UIFindBoxByKey(&window.ui, (char*)"seconds"));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"seconds: from 3 To a decimal number", false));
	ClickText("Take its wire off");
	CHECK_EQ(From(2, "seconds"), 0u);
	Frame();
	CHECK(UIFindBoxByKey(&window.ui, (char*)"seconds"));

	// Writing another one leaves the wire where it was.
	ClickNode(5);
	ui_box_t *field = UIFindBoxByKey(&window.ui, (char*)"b");
	REQUIRE(field);
	Click(field->visible_rect.x0 + 3.0f, field->visible_rect.y0 + 3.0f);
	window.Type((char*)"7");
	window.input.b_enter_pressed = true;
	Frame();
	CHECK(Value(5, "b") == "7");
	CHECK_EQ(From(5, "a"), 4u);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a box that goes, or whose wires are cut, takes the values it gave; one like it has the same ones")
{
	Open(TESTS_BLUEPRINT_VALUES);
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 4, NAME_NONE, 3, Name("value")));
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 4, NAME_NONE, 5, Name("a")));
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 3, NAME_NONE, 2, Name("seconds")));
	BlueprintEditorDuplicateNode(blueprint_editor, 5);
	CHECK_EQ(From(6, "a"), 4u);
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Nobody needs it"));

	BlueprintEditorCutWires(blueprint_editor, Node(3));
	CHECK_EQ(From(3, "value"), 0u);
	CHECK_EQ(From(2, "seconds"), 0u);
	CHECK(Value(3, "value") == "3");
	BlueprintEditorDeleteNode(blueprint_editor, 4);
	CHECK_EQ(From(5, "a"), 0u);
	CHECK_EQ(From(6, "a"), 0u);
	CHECK(BlueprintFindValue(Node(5), (char*)"a") == nullptr);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "in Play: a value that came by a wire is shown a moment, next to who gave it")
{
	Open(TESTS_BLUEPRINT_VALUES);
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 3, NAME_NONE, 2, Name("seconds")));
	blueprint_visit_t *visit = &blueprint_manager.visits[0];
	*visit = { blueprint_editor->file, 2, 0, 10.0f };
	visit->parameters_type = BlueprintFunctionFind((char*)"WaitSeconds")->parameters;
	((function_WaitSeconds_t*)visit->parameters)->seconds = 2.25f;
	blueprint_manager.visit_count = 1;
	blueprint_manager.seconds = 10.1f;
	Frame();
	CHECK(ShowsPart("seconds = 2.25 (To a"));
	blueprint_manager.seconds = 20.0f;
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"seconds: To a decimal number", false));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a struct is broken into its members: a line and a square each, wired one by one or whole")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Open("{ id 1 function \"TestsOnMoved\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 }"
	     "{ id 3 function \"TestsGiveVec3\" x 0 y 400 } { id 4 function \"AddFloat\" x 300 y 400 }");
	auto pull = [&](u32 from, const char *output, u32 to, const char *parameter)
	{
		f32 x0 = 0.0f;
		f32 y0 = 0.0f;
		f32 x1 = 0.0f;
		f32 y1 = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, Node(from), Name(output), &x0, &y0, true);
		BlueprintEditorValuePoint(blueprint_editor, Node(to), Name(parameter), &x1, &y1);
		Drag(x0 - 8.0f, y0, x1 + 8.0f, y1);
	};

	// A member of a result. The parameter of the same box with that name is another square.
	pull(3, "x", 4, "a");
	CHECK_EQ(From(4, "a"), 3u);
	CHECK(TestsText(NameText(BlueprintFindValue(Node(4), (char*)"a")->output)) == "x");
	f32 left = 0.0f;
	f32 right = 0.0f;
	f32 top = 0.0f;
	f32 bottom = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("x"), &left, &top);
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("x"), &right, &bottom, true);
	CHECK(left < right);
	CHECK(top < bottom);

	// A member of a parameter of an event.
	pull(1, "position.y", 2, "seconds");
	CHECK_EQ(From(2, "seconds"), 1u);
	CHECK(TestsText(NameText(BlueprintFindValue(Node(2), (char*)"seconds")->output)) == "position.y");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"seconds: position y", false));
	CHECK_FALSE(TestsContains(blueprint_editor->problem, (char*)"Box 2")); // only the last one, that nobody needs

	// The whole of it does not fit in a number, and says what it is.
	pull(3, "", 4, "b");
	CHECK_EQ(From(4, "b"), 0u);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"that is vec3"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a list has its line; its wire only goes into what takes one, and let go of on nothing the menu has only that")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"ListIsEmpty\" x 300 } { id 3 function \"TestsGiveLists\" x 0 y 200 } { id 4 function \"IsEqual\" x 300 y 200 }");
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"needs its list"));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"list: -", false)); // not an empty one: none
	auto pull = [&](const char *output, u32 to, const char *parameter)
	{
		f32 x0 = 0.0f;
		f32 y0 = 0.0f;
		f32 x1 = 0.0f;
		f32 y1 = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, Node(3), Name(output), &x0, &y0, true);
		BlueprintEditorValuePoint(blueprint_editor, Node(to), Name(parameter), &x1, &y1);
		Drag(x0 - 8.0f, y0, x1 + 8.0f, y1);
	};
	pull("values", 2, "list");
	CHECK_EQ(From(2, "list"), 3u);
	CHECK(TestsText(NameText(BlueprintFindValue(Node(2), (char*)"list")->output)) == "values");
	pull("values", 4, "a");
	CHECK_EQ(From(4, "a"), 0u);
	CHECK(TestsContains(blueprint_editor->notice.text, (char*)"that is a list"));
	pull("id", 2, "list"); // the one it had stays
	CHECK(TestsText(NameText(BlueprintFindValue(Node(2), (char*)"list")->output)) == "values");

	// Let go of on nothing.
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("next"), &x, &y, true);
	Drag(x - 8.0f, y, 700.0f, 650.0f);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  How many there are", false));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  a + b", true));
	ClickText("  How many there are");
	CHECK_EQ(From(5, "list"), 3u);
	CHECK_FALSE(window.ui.b_out_of_boxes);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a loop: with its list its element has a line, that goes to what takes one; what it goes through, picked from the components")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"ForEach\" x 300 } { id 3 function \"ActorsWith\" y 200 } { id 4 function \"ActorDestroy\" x 600 }");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Each one", false));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"When it is done", false));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"element", false));
	f32 x0 = 0.0f;
	f32 y0 = 0.0f;
	f32 x1 = 0.0f;
	f32 y1 = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("actors"), &x0, &y0, true);
	BlueprintEditorValuePoint(blueprint_editor, Node(2), Name("list"), &x1, &y1);
	Drag(x0 - 8.0f, y0, x1 + 8.0f, y1);
	Frame();
	CHECK_EQ(From(2, "list"), 3u);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"element", false));
	BlueprintEditorValuePoint(blueprint_editor, Node(2), Name("element"), &x0, &y0, true);
	BlueprintEditorValuePoint(blueprint_editor, Node(4), Name(BLUEPRINT_TARGET), &x1, &y1);
	Drag(x0 - 8.0f, y0, x1 + 8.0f, y1);
	CHECK_EQ(From(4, BLUEPRINT_TARGET), 2u);

	// It is not after "Each one" yet; and the component, from the list.
	blueprint_editor->selected = 4;
	Frame();
	char problem[SERIALIZER_ERROR_MAX] = {};
	CHECK(BlueprintNodeProblem(blueprint_editor->working, Node(4), TestsLevelStrings(), problem));
	CHECK(TestsContains(problem, (char*)"It uses what box 2 goes through"));
	BlueprintEditorOutputPoint(blueprint_editor, Node(2), 0, &x0, &y0);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(4));
	Drag(x0 - 8.0f, y0, rect.x0 + 60.0f, rect.y0 + 8.0f);
	CHECK_EQ(Node(2)->next[0], 4u);
	blueprint_editor->selected = 3;
	Frame();
	ClickText("(pick one)");
	ClickText("Light");
	blueprint_value_t *component = BlueprintFindValue(Node(3), (char*)BLUEPRINT_COMPONENT);
	REQUIRE(component);
	CHECK(TestsText(NameText(component->text)) == "Light");
	Frame();
	CHECK_FALSE(blueprint_editor->problem[0]);
	CHECK_FALSE(window.ui.b_out_of_boxes);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "the Stop of a loop: a wire let go of there stops it, in the rest of the box it goes on to it; its right click takes it off")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"Repeat\" x 300 next { 3 } values { { name \"times\" text \"3\" } } } { id 3 function \"IsEqual\" x 300 y 300 values { { name \"a\" text \"1\" } } }");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Stop", false));
	auto pull = [&](f32 to_x, f32 to_row)
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		BlueprintEditorOutputPoint(blueprint_editor, Node(3), 0, &x, &y);
		ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(2));
		Drag(x - 8.0f, y, rect.x0 + to_x, rect.y0 + (to_row + 0.5f) * BLUEPRINT_EDITOR_NODE_ROW);
	};
	pull(8.0f, 1.0f);
	CHECK_EQ(Node(3)->next[0], 2u);
	CHECK(Node(3)->b_next_stops[0]);
	Frame();
	CHECK_FALSE(blueprint_editor->problem[0]);

	// It ends in its square.
	blueprint_editor_wire_t wire;
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(3), BLUEPRINT_NODE_VALUES_MAX, &wire));
	editor_tool_point_t start;
	editor_tool_point_t end;
	BlueprintEditorWireEnds(blueprint_editor, &wire, &start, &end);
	CHECK_EQ(end.y, Node(2)->y + 1.5f * BLUEPRINT_EDITOR_NODE_ROW);

	// Into the title, only its next turn; and off, with the right click.
	pull(60.0f, 0.0f);
	CHECK_EQ(Node(3)->next[0], 2u);
	CHECK_FALSE(Node(3)->b_next_stops[0]);
	pull(8.0f, 1.0f);
	REQUIRE(Node(3)->b_next_stops[0]);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(2));
	RightClick(rect.x0 + 8.0f, rect.y0 + 1.5f * BLUEPRINT_EDITOR_NODE_ROW);
	Frame();
	CHECK_EQ(Node(3)->next[0], 0u);
	CHECK_FALSE(Node(3)->b_next_stops[0]);
	CHECK_FALSE(window.ui.b_out_of_boxes);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "an actor by a wire: into the line that says whom a box is about, off again, and the menu has what is about an actor")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteSetMirrored\" x 300 } { id 3 function \"Self\" x 0 y 300 }"
	     "{ id 4 function \"WaitSeconds\" x 300 y 300 }");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"of itself", false));
	PullValue(3, "", 2, BLUEPRINT_TARGET);
	CHECK_EQ(From(2, BLUEPRINT_TARGET), 3u);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"of This actor", false));
	PullValue(3, "", 4, "seconds"); // not a number
	CHECK_EQ(From(4, "seconds"), 0u);

	ClickNode(4);
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"(itself)", true)); // about nobody
	ClickNode(2);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Actor: from 3 This actor", false));
	ClickText("Take its wire off");
	CHECK_EQ(From(2, BLUEPRINT_TARGET), 0u);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"(itself)", true));

	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), NAME_NONE, &x, &y, true);
	Drag(x - 8.0f, y, 800.0f, 600.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true)); // about nobody
	window.Type((char*)"destroy");
	Frame();
	Frame();
	ClickText("  Make it disappear");
	CHECK_EQ(From(5, BLUEPRINT_TARGET), 3u);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a property: added, named, its boxes from the menu; another name goes into them, another type too, and deleted they say it")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 }");
	ClickText("+ Add property");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"a whole number", true)); // its type, as the list says it
	Frame();
	CHECK(NameEquals(blueprint_editor->working->properties[0].name, Name("value")));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"value = 0", true));
	ClickText("+ Add property");
	CHECK(NameEquals(blueprint_editor->working->properties[1].name, Name("value_2")));
	CHECK_FALSE(BlueprintEditorRenameProperty(blueprint_editor, 1, (char*)"value")); // taken
	CHECK_FALSE(BlueprintEditorRenameProperty(blueprint_editor, 1, (char*)""));
	BlueprintEditorDeleteProperty(blueprint_editor, 1);
	CHECK(NameIsNone(blueprint_editor->working->properties[1].name));

	// A wire let go of on nothing: from a turn, what is done with it; the box says which one.
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorOutputPoint(blueprint_editor, Node(2), 0, &x, &y);
	Drag(x - 8.0f, y, 800.0f, 500.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Get value", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Set value", true));
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Property Set Number", true)); // only by their property
	ClickText("  Add to value");
	CHECK_EQ(Node(2)->next[0], 3u);
	CHECK(Value(3, "property") == "value");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"3  Add to value", false));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"amount: 0", false));

	// Its getter, into the only line there is under the title.
	blueprint_node_t *get = BlueprintEditorAddNode(blueprint_editor, (char*)"PropertyGetNumber", 0.0f, 300.0f);
	get->values[0].name = Name("property");
	get->values[0].text = Name("value");
	Frame();
	PullValue(4, "", 3, "amount");
	CHECK_EQ(From(3, "amount"), 4u);
	CHECK_EQ(From(3, "property"), 0u);

	REQUIRE(BlueprintEditorRenameProperty(blueprint_editor, 0, (char*)"times"));
	CHECK(Value(3, "property") == "times");
	CHECK(Value(4, "property") == "times");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"amount: times", false));
	CHECK_EQ(blueprint_editor->problem[0], 0);

	// Another type: the getter is the one of that type; there is no "add to" of a yes or no.
	BlueprintEditorSetPropertyType(blueprint_editor, 0, BlueprintProperty_YesNo);
	CHECK(TestsText(NameText(Node(4)->function)) == "PropertyGetYesNo");
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 3"));
	Key(InputKey_Z, true);
	Frame();
	CHECK(TestsText(NameText(Node(4)->function)) == "PropertyGetNumber");
	CHECK_EQ(blueprint_editor->problem[0], 0);

	BlueprintEditorDeleteProperty(blueprint_editor, 0);
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"no property times"));
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a property that is a list: its boxes in the menu, its line, and another type takes them to theirs")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" x 300 }");
	ClickText("+ Add property");
	REQUIRE(BlueprintEditorRenameProperty(blueprint_editor, 0, (char*)"met"));
	Frame();
	ClickText("a whole number");
	ClickText("a list of actors");
	CHECK_EQ((u32)blueprint_editor->working->properties[0].type, (u32)BlueprintProperty_Actors);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"met = empty", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"It begins empty", false));

	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorOutputPoint(blueprint_editor, Node(2), 0, &x, &y);
	Drag(x - 8.0f, y, 800.0f, 500.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Set met", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Add to met", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Take from met", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Empty met", true));
	ClickText("  If it is in met");
	CHECK_EQ(Node(2)->next[0], 3u);
	CHECK(TestsText(NameText(Node(3)->function)) == "PropertyListHasActor");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"3  If it is in met", false));

	// What it gives is a list, for a loop.
	blueprint_node_t *get = BlueprintEditorAddNode(blueprint_editor, (char*)"PropertyGetActors", 0.0f, 300.0f);
	get->values[0].name = Name("property");
	get->values[0].text = Name("met");
	CHECK_EQ(BlueprintNodeOutputType(blueprint_editor->working, get, Name("actors")), (u32)MetaType_blueprint_list_t);

	BlueprintEditorSetPropertyType(blueprint_editor, 0, BlueprintProperty_Numbers);
	CHECK(TestsText(NameText(Node(3)->function)) == "PropertyListHasNumber");
	CHECK(TestsText(NameText(Node(4)->function)) == "PropertyGetNumbers");
	CHECK(Value(3, "property") == "met");
	CHECK_FALSE(window.ui.b_out_of_boxes);
}

TEST_CASE_FIXTURE(tests_blueprint_editor_t, "a property is picked in its panel, and a box of one can use another of its type; what was edited is saved and read")
{
	Open("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"PropertySetNumber\" x 300 values { { name \"property\" text \"value\" } } }");
	BlueprintEditorAddProperty(blueprint_editor, (char*)"value");
	BlueprintEditorAddProperty(blueprint_editor, (char*)"value");
	BlueprintEditorSetPropertyType(blueprint_editor, 1, BlueprintProperty_Decimal);
	BlueprintEditorAddProperty(blueprint_editor, (char*)"value");
	ClickNode(2);
	Frame();
	CHECK_EQ(blueprint_editor->property_selected, 0u);
	ui_box_t *picker = TestsEditorFindUIBox(&window.ui, (char*)"property", false);
	REQUIRE(picker);
	Click(picker->visible_rect.x1 + 20.0f, picker->visible_rect.y0 + 5.0f);
	Frame();
	CHECK_EQ(TestsCountItems("value_2"), 0u); // a decimal
	CHECK_EQ(TestsCountItems("value_3"), 1u);
	ClickText("value_3");
	CHECK(Value(2, "property") == "value_3");

	ClickText("value_2 = 0");
	Frame();
	CHECK_EQ(blueprint_editor->selected, 0u);
	CHECK_EQ(blueprint_editor->property_selected, 2u);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Property", false));

	static blueprint_asset_t saved;
	CHECK(BlueprintEditorSave(blueprint_editor));
	saved = *blueprint_editor->working;
	REQUIRE(BlueprintEditorOpen(blueprint_editor, blueprint_editor->file));
	CHECK(bytes_compare(&saved, blueprint_editor->working, sizeof(saved)));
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

/////////////////////
//// Bridges (blueprint_reroute_t)

/* Two events that go to the same places, and a value that one gives. All in lines that are known: titles 11 under the top of their box. */
#define TESTS_BLUEPRINT_REROUTES \
	"{ id 1 function \"OnBegin\" x 0 y 100 next { 2 } }" \
	"{ id 2 function \"WaitSeconds\" x 500 y 100 values { { name \"seconds\" from 3 } } }" \
	"{ id 3 function \"ToFloat\" x 0 y 300 }"

struct tests_blueprint_reroutes_t : tests_blueprint_editor_t
{
	blueprint_reroute_t *Reroute(u32 idx)
	{
		return &blueprint_editor->working->reroutes[idx];
	}

	u32 RerouteCount()
	{
		u32 count = 0;
		while((count < BLUEPRINT_REROUTES_MAX) && (Reroute(count)->id != 0))
		{
			++count;
		}
		return count;
	}

	// A place of the graph, in the window.
	editor_tool_point_t At(f32 x, f32 y)
	{
		f32 scale = 1.0f; // these tests see it from near
		return { blueprint_editor->graph_rect.x0 + blueprint_editor->graph_x + x * scale, blueprint_editor->graph_rect.y0 + blueprint_editor->graph_y + y * scale };
	}

	void DoubleClick(f32 x, f32 y)
	{
		editor_tool_point_t at = At(x, y);
		Click(at.x, at.y);
		Click(at.x, at.y);
	}

	// The corners of a wire, in the graph.
	u32 Points(u32 id, u32 slot, editor_tool_point_t *points)
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &count);
		blueprint_editor_wire_t wire;
		REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(id), slot, &wire));
		return BlueprintEditorWirePoints(blueprint_editor, rects, count, &wire, points);
	}
};

#define TESTS_BLUEPRINT_TURN BLUEPRINT_NODE_VALUES_MAX // the slot of the first way out

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "a double click on a wire makes a bridge in it; dragged, the wire goes through there; each is one undo")
{
	Open(TESTS_BLUEPRINT_REROUTES);
	DoubleClick(300.0f, 111.0f);
	REQUIRE_EQ(RerouteCount(), 1u);
	CHECK_EQ(Reroute(0)->x, 300.0f);
	CHECK_EQ(Reroute(0)->y, 111.0f);
	CHECK_EQ(blueprint_editor->reroute_selected, Reroute(0)->id);
	CHECK_EQ(Node(1)->next[0], 2u); // the wire is the same
	CHECK_EQ(Node(1)->next_through[0], Reroute(0)->id);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Bridge", false) != nullptr);

	editor_tool_point_t from = At(300.0f, 111.0f);
	Drag(from.x, from.y, from.x + 40.0f, from.y + 90.0f);
	CHECK_EQ(Reroute(0)->x, 340.0f);
	CHECK_EQ(Reroute(0)->y, 201.0f);
	editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
	u32 count = Points(1, TESTS_BLUEPRINT_TURN, points);
	REQUIRE_EQ(count, (u32)(BLUEPRINT_EDITOR_CURVE_POINTS * 2 + 1));
	CHECK_EQ(points[BLUEPRINT_EDITOR_CURVE_POINTS].x, 340.0f);
	CHECK_EQ(points[BLUEPRINT_EDITOR_CURVE_POINTS].y, 201.0f);
	for(u32 idx = 0;
		idx + 1 < count;
		++idx)
	{
		// Always on, and at the height of the bridge but next to the two boxes.
		CHECK(points[idx + 1].x >= points[idx].x);
		b32 b_level = (points[idx].x > points[0].x + BLUEPRINT_EDITOR_BEND) && (points[idx].x < points[count - 1].x - BLUEPRINT_EDITOR_BEND);
		CHECK((!b_level || (F32Abs(points[idx].y - 201.0f) < 0.01f)));
	}

	Key(InputKey_Z, true);
	CHECK_EQ(Reroute(0)->y, 111.0f);
	Key(InputKey_Z, true);
	CHECK_EQ(RerouteCount(), 0u);
	CHECK_EQ(blueprint_editor->reroute_selected, 0u);
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	Key(InputKey_Y, true);
	CHECK_EQ(RerouteCount(), 1u);

	// Where there is no wire, nothing.
	DoubleClick(300.0f, 500.0f);
	CHECK_EQ(RerouteCount(), 1u);
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "a wire is a curve from box to box, round what is in its way, and a double click on it makes its bridge there")
{
	Open("{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } } { id 2 function \"WaitSeconds\" x 500 y 300 next { 3 } } { id 3 function \"WaitSeconds\" x 0 y 300 }");
	editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
	u32 count = Points(1, TESTS_BLUEPRINT_TURN, points);
	REQUIRE_EQ(count, (u32)(BLUEPRINT_EDITOR_CURVE_POINTS + 1));
	CHECK_EQ(points[0].y, 11.0f);
	CHECK_EQ(points[count - 1].x, 492.0f); // the head goes after
	CHECK_EQ(points[count - 1].y, 311.0f);
	for(u32 idx = 0;
		idx + 1 < count;
		++idx)
	{
		CHECK(points[idx + 1].x > points[idx].x);
		CHECK(points[idx + 1].y >= points[idx].y);
	}

	// Where it is steep, not where the straight one went: there, there is none.
	editor_tool_point_t on = points[5];
	DoubleClick(on.x, on.y);
	REQUIRE_EQ(RerouteCount(), 1u);
	CHECK(F32Abs(Reroute(0)->x - on.x) <= 1.0f);
	CHECK(F32Abs(Reroute(0)->y - on.y) <= 1.0f);
	Key(InputKey_Z, true);
	DoubleClick(on.x, 311.0f);
	CHECK_EQ(RerouteCount(), 0u);

	// Back: round, and its corners too. No stretch goes over a box, but for the ends.
	count = Points(2, TESTS_BLUEPRINT_TURN, points);
	CHECK(count > BLUEPRINT_EDITOR_ROUTE_MAX);
	CHECK(count < BLUEPRINT_EDITOR_WIRE_POINTS_MAX);
	SCRATCH_ARENA(&g_memory.transient);
	u32 rect_count = 0;
	ui_rect_t *rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &rect_count);
	CHECK_EQ(BlueprintEditorCountCrossed(rects, rect_count, 1, 2, points, count), 0u);
	f32 longest = 0.0f;
	for(u32 idx = 0;
		idx + 1 < count;
		++idx)
	{
		b32 b_slanted = (points[idx].x != points[idx + 1].x) && (points[idx].y != points[idx + 1].y);
		f32 x = F32Abs(points[idx].x - points[idx + 1].x);
		longest = (b_slanted && (x > longest)) ? x : longest;
	}
	CHECK(longest > 0.0f); // its corners
	CHECK(longest < BLUEPRINT_EDITOR_ROUND);

	// With a box in the middle of the curve, round it.
	BlueprintEditorAddNode(blueprint_editor, (char*)"ToFloat", 290.0f, 130.0f);
	Frame();
	count = Points(1, TESTS_BLUEPRINT_TURN, points);
	rects = BlueprintEditorNodeRects(temp_arena, blueprint_editor, &rect_count);
	CHECK_EQ(BlueprintEditorCountCrossed(rects, rect_count, 0, 1, points, count), 0u);

	// A bridge behind its box: it turns round, and gets there.
	Open(TESTS_BLUEPRINT_REROUTES);
	DoubleClick(300.0f, 111.0f);
	Reroute(0)->x = -100.0f;
	Reroute(0)->y = 40.0f;
	count = Points(1, TESTS_BLUEPRINT_TURN, points);
	REQUIRE_EQ(count, (u32)(BLUEPRINT_EDITOR_CURVE_POINTS * 2 + 1));
	CHECK(points[4].x > points[0].x);
	CHECK_EQ(points[BLUEPRINT_EDITOR_CURVE_POINTS].x, -100.0f);
	CHECK_EQ(points[BLUEPRINT_EDITOR_CURVE_POINTS].y, 40.0f);
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "several in a wire, in the order it goes; one taken off joins what was before it with what came after")
{
	Open(TESTS_BLUEPRINT_REROUTES);
	DoubleClick(300.0f, 111.0f);
	DoubleClick(450.0f, 111.0f); // after it
	DoubleClick(280.0f, 111.0f); // and before both
	REQUIRE_EQ(RerouteCount(), 3u);
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	REQUIRE_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, Node(1)->next_through[0], reroutes), 3u);
	CHECK_EQ(reroutes[0]->x, 280.0f);
	CHECK_EQ(reroutes[1]->x, 300.0f);
	CHECK_EQ(reroutes[2]->x, 450.0f);

	// The one in the middle with the right button, the last one with the key.
	editor_tool_point_t middle = At(300.0f, 111.0f);
	RightClick(middle.x, middle.y);
	REQUIRE_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, Node(1)->next_through[0], reroutes), 2u);
	CHECK_EQ(reroutes[0]->x, 280.0f);
	CHECK_EQ(reroutes[1]->x, 450.0f);
	editor_tool_point_t last = At(450.0f, 111.0f);
	Click(last.x, last.y);
	Key(InputKey_Backspace);
	REQUIRE_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, Node(1)->next_through[0], reroutes), 1u);
	CHECK_EQ(reroutes[0]->x, 280.0f);
	CHECK_EQ(Node(1)->next[0], 2u);
	CHECK(Has(1));
	CHECK(Has(2));
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "of a value too; taken to another parameter it keeps them, and a wire that goes takes them")
{
	Open(TESTS_BLUEPRINT_REROUTES "{ id 4 function \"WaitSeconds\" x 500 y 400 }");
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), NAME_NONE, &x, &y, true);
	Click(x + 20.0f, y);
	Click(x + 20.0f, y);
	REQUIRE_EQ(RerouteCount(), 1u);
	CHECK_EQ(BlueprintFindValue(Node(2), (char*)"seconds")->through, Reroute(0)->id);
	CHECK_EQ(From(2, "seconds"), 3u);

	// To the one of another box.
	f32 x1 = 0.0f;
	f32 y1 = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(2), Name("seconds"), &x, &y);
	BlueprintEditorValuePoint(blueprint_editor, Node(4), Name("seconds"), &x1, &y1);
	Drag(x + 8.0f, y, x1 + 8.0f, y1);
	CHECK_EQ(From(2, "seconds"), 0u);
	REQUIRE_MESSAGE(From(4, "seconds") == 3u, blueprint_editor->notice.text << " " << blueprint_editor->wire_from << " " << y1);
	REQUIRE_EQ(RerouteCount(), 1u);
	CHECK_EQ(BlueprintFindValue(Node(4), (char*)"seconds")->through, Reroute(0)->id);

	// Its box goes: the wire, and its bridge with it, in one change.
	BlueprintEditorDeleteNode(blueprint_editor, 4);
	Frame();
	CHECK_EQ(RerouteCount(), 0u);
	Key(InputKey_Z, true);
	CHECK_EQ(RerouteCount(), 1u);
	CHECK(Has(4));

	// A turn that goes to another box: straight.
	DoubleClick(300.0f, 111.0f);
	CHECK_EQ(RerouteCount(), 2u);
	CHECK(BlueprintEditorConnect(blueprint_editor, 1, 0, 2)); // the same one: as it was
	CHECK_NE(Node(1)->next_through[0], 0u);
	CHECK(BlueprintEditorConnect(blueprint_editor, 1, 0, 4));
	Frame();
	CHECK_EQ(Node(1)->next_through[0], 0u);
	CHECK_EQ(RerouteCount(), 1u);
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "a file whose bridges make no sense: the wires are drawn straight, nothing is wrong, and it is not changed by itself")
{
	TestsWriteTextFile((char*)TESTS_BLUEPRINT_EDITOR_FILE, (char*)"version 1\nasset Blueprint { nodes {"
	                   "{ id 1 function \"OnBegin\" x 0 y 100 next { 2 } next_through { 7 } }"
	                   "{ id 2 function \"WaitSeconds\" x 500 y 100 values { { name \"seconds\" text \"1\" from 3 through 1 } } }"
	                   "{ id 3 function \"ToFloat\" x 0 y 300 } }"
	                   "reroutes { { id 1 x 10 y 10 through 2 } { id 2 x 20 y 20 through 1 } } }");
	REQUIRE(BlueprintEditorOpen(blueprint_editor, Name(TESTS_BLUEPRINT_EDITOR_FILE)));
	Frame();
	Frame();
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	CHECK_MESSAGE(blueprint_editor->problem[0] == 0, blueprint_editor->problem);
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	CHECK_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, 7, reroutes), 0u);
	CHECK_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, 1, reroutes), 0u);
	editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
	CHECK_EQ(Points(1, TESTS_BLUEPRINT_TURN, points), (u32)(BLUEPRINT_EDITOR_CURVE_POINTS + 1));

	// With the first change, they go.
	Node(1)->x = 5.0f;
	Frame();
	CHECK_EQ(RerouteCount(), 0u);
	CHECK_EQ(Node(1)->next_through[0], 0u);
	CHECK_EQ(BlueprintFindValue(Node(2), (char*)"seconds")->through, 0u);
	CHECK_EQ(From(2, "seconds"), 3u);
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "saved and read back they are the same; pasted boxes come with theirs")
{
	Open(TESTS_BLUEPRINT_REROUTES);
	DoubleClick(300.0f, 111.0f);
	DoubleClick(450.0f, 111.0f);
	REQUIRE(BlueprintEditorSave(blueprint_editor));
	static blueprint_asset_t saved;
	saved = *blueprint_editor->working;
	REQUIRE(BlueprintEditorOpen(blueprint_editor, blueprint_editor->file));
	CHECK(bytes_compare(&saved, blueprint_editor->working, sizeof(saved)));
	Frame();

	Key(InputKey_A, true);
	BlueprintEditorCopy(blueprint_editor);
	REQUIRE(BlueprintEditorPaste(blueprint_editor, 0.0f, 600.0f));
	Frame();
	CHECK_EQ(RerouteCount(), 4u);
	CHECK_EQ(Node(4)->next[0], 5u);
	CHECK_EQ(Node(4)->next_through[0], 4u);
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "with a box or a bridge picked, its wires keep their colour and the others lose it")
{
	Open(TESTS_BLUEPRINT_REROUTES "{ id 4 function \"OnBegin\" x 0 y 400 next { 5 } } { id 5 function \"WaitSeconds\" x 500 y 400 }");
	DoubleClick(300.0f, 411.0f);
	blueprint_editor_wire_t first;
	blueprint_editor_wire_t second;
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(1), TESTS_BLUEPRINT_TURN, &first));
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(4), TESTS_BLUEPRINT_TURN, &second));
	CHECK(BlueprintEditorWireIsPicked(blueprint_editor, &second)); // its bridge is
	CHECK_FALSE(BlueprintEditorWireIsPicked(blueprint_editor, &first));
	ClickNode(2);
	CHECK_EQ(blueprint_editor->reroute_selected, 0u);
	CHECK(BlueprintEditorWireIsPicked(blueprint_editor, &first)); // where it goes to
	CHECK_FALSE(BlueprintEditorWireIsPicked(blueprint_editor, &second));
	ui_color_t background = window.ui.theme.field_background;
	CHECK_NE(BlueprintEditorWireColor(blueprint_editor, &second, true, background), BlueprintEditorWireColor(blueprint_editor, &second, false, background));
	editor_tool_point_t nothing = At(300.0f, 550.0f);
	Click(nothing.x, nothing.y);
	CHECK_FALSE(BlueprintEditorHasPicked(blueprint_editor));
}

// A value to three boxes, by a trunk of two bridges, and a turn with one.
#define TESTS_BLUEPRINT_TRUNK \
	"{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } next_through { 3 } }" \
	"{ id 2 function \"WaitSeconds\" x 600 y 0 values { { name \"seconds\" from 5 through 2 } } }" \
	"{ id 3 function \"WaitSeconds\" x 600 y 200 values { { name \"seconds\" text \"4\" } } }" \
	"{ id 4 function \"WaitSeconds\" x 600 y 400 }" \
	"{ id 5 function \"ToFloat\" x 0 y 300 } } reroutes {" \
	"{ id 1 x 350 y 311 } { id 2 x 450 y 311 through 1 } { id 3 x 400 y 60 }"

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "a wire is pulled from the square by a bridge: it goes through the same ones up to there; one branch off, the others stay")
{
	Open(TESTS_BLUEPRINT_TRUNK);
	REQUIRE_EQ(RerouteCount(), 3u);

	// The square is not there until the mouse is on the bridge.
	CHECK(UIFindBoxByKey(&window.ui, (char*)"###reroute_pull_2") == nullptr);
	editor_tool_point_t bridge = At(450.0f, 311.0f);
	window.MoveMouse(bridge.x, bridge.y);
	Frame();
	Frame();
	Frame();
	CHECK(UIFindBoxByKey(&window.ui, (char*)"###reroute_pull_2") != nullptr);
	CHECK(UIFindBoxByKey(&window.ui, (char*)"###reroute_pull_1") == nullptr);

	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(3), Name("seconds"), &x, &y);
	Drag(bridge.x + BLUEPRINT_EDITOR_REROUTE, bridge.y, x + 20.0f, y);
	CHECK_EQ(From(3, "seconds"), 5u);
	CHECK_EQ(BlueprintFindValue(Node(3), (char*)"seconds")->through, 2u);
	CHECK_EQ(From(2, "seconds"), 5u);
	CHECK_EQ(Reroute(1)->x, 450.0f); // the bridge did not move
	CHECK_EQ(RerouteCount(), 3u);
	Key(InputKey_Z, true);
	CHECK_EQ(From(3, "seconds"), 0u);
	Key(InputKey_Y, true);
	CHECK_EQ(From(3, "seconds"), 5u);

	SUBCASE("from the first one, it does not go through the second; cut, the trunk is there for the others")
	{
		editor_tool_point_t first = At(350.0f, 311.0f);
		window.MoveMouse(first.x, first.y);
		Frame();
		Frame();
		Frame();
		BlueprintEditorValuePoint(blueprint_editor, Node(4), Name("seconds"), &x, &y);
		Drag(first.x + BLUEPRINT_EDITOR_REROUTE, first.y, x + 20.0f, y);
		CHECK_EQ(BlueprintFindValue(Node(4), (char*)"seconds")->through, 1u);
		CHECK(BlueprintEditorConnectValue(blueprint_editor, 0, NAME_NONE, 2, Name("seconds")));
		CHECK(BlueprintEditorConnectValue(blueprint_editor, 0, NAME_NONE, 3, Name("seconds")));
		Frame();
		CHECK_EQ(RerouteCount(), 2u); // only the second one had nobody
		CHECK_EQ(BlueprintFindValue(Node(4), (char*)"seconds")->through, 1u);
	}

	SUBCASE("let go of on nothing: the box made from the menu gets it by there")
	{
		window.MoveMouse(bridge.x, bridge.y);
		Frame();
		Frame();
		Frame();
		editor_tool_point_t nothing = At(300.0f, 560.0f);
		Drag(bridge.x + BLUEPRINT_EDITOR_REROUTE, bridge.y, nothing.x, nothing.y);
		CHECK(blueprint_editor->b_wire_menu);
		blueprint_node_t *made = BlueprintEditorAddFromMenu(blueprint_editor, BlueprintFunctionFind((char*)"WaitSeconds"));
		REQUIRE(made != nullptr);
		CHECK_EQ(From(made->id, "seconds"), 5u);
		CHECK_EQ(BlueprintFindValue(made, (char*)"seconds")->through, 2u);
	}

	SUBCASE("a turn has one place to go to: it changes, and keeps the bridge")
	{
		editor_tool_point_t turn = At(400.0f, 60.0f);
		window.MoveMouse(turn.x, turn.y);
		Frame();
		Frame();
		Frame();
		ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(4));
		Drag(turn.x + BLUEPRINT_EDITOR_REROUTE, turn.y, rect.x0 + 60.0f, rect.y0 + 8.0f);
		CHECK_EQ(Node(1)->next[0], 4u);
		CHECK_EQ(Node(1)->next_through[0], 3u);
		CHECK_EQ(RerouteCount(), 3u);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "bridges are picked with the boxes: moved, taken off, duplicated and copied to another blueprint, each one a single undo")
{
	Open(TESTS_BLUEPRINT_TRUNK);
	Key(InputKey_A, true);
	CHECK_EQ(blueprint_editor->picked_count, 8u);
	Frame();
	CHECK(ShowsPart("5 boxes and 3 bridges picked"));

	// A bridge moves them all, and so does a box.
	editor_tool_point_t bridge = At(450.0f, 311.0f);
	Drag(bridge.x, bridge.y, bridge.x + 10.0f, bridge.y + 20.0f);
	CHECK_EQ(Reroute(1)->x, 460.0f);
	CHECK_EQ(Reroute(0)->x, 360.0f);
	CHECK_EQ(Reroute(0)->y, 331.0f);
	CHECK_EQ(Node(5)->x, 10.0f);
	ui_rect_t rect = BlueprintEditorNodeRect(blueprint_editor, Node(5));
	Drag(rect.x0 + 60.0f, rect.y0 + 8.0f, rect.x0 + 50.0f, rect.y0 - 12.0f);
	CHECK_EQ(Reroute(1)->x, 450.0f);
	CHECK_EQ(Reroute(1)->y, 311.0f);
	Key(InputKey_Z, true);
	CHECK_EQ(Reroute(1)->x, 460.0f);
	Key(InputKey_Z, true);
	CHECK_EQ(Reroute(1)->x, 450.0f);
	CHECK_EQ(Node(5)->x, 0.0f);

	SUBCASE("Ctrl puts a bridge with the others, a box and a bridge with the same id are not the same, and a click leaves only one")
	{
		BlueprintEditorPickNothing(blueprint_editor);
		ClickNode(2);
		window.input.b_ctrl = true;
		Click(bridge.x, bridge.y); // the bridge 2
		window.input.b_ctrl = false;
		CHECK_EQ(blueprint_editor->picked_count, 2u);
		CHECK(BlueprintEditorIsPicked(blueprint_editor, 2));
		CHECK(BlueprintEditorIsPlacePicked(blueprint_editor, 2, true));
		CHECK_FALSE(BlueprintEditorIsPlacePicked(blueprint_editor, 1, true));
		Click(bridge.x, bridge.y);
		CHECK_EQ(blueprint_editor->picked_count, 0u);
		CHECK_EQ(blueprint_editor->reroute_selected, 2u);
		CHECK_EQ(blueprint_editor->selected, 0u);
	}

	SUBCASE("deleted: a bridge leaves its wire, a box takes its own")
	{
		BlueprintEditorPickNothing(blueprint_editor);
		ClickNode(1);
		window.input.b_ctrl = true;
		Click(bridge.x, bridge.y);
		window.input.b_ctrl = false;
		Key(InputKey_Backspace);
		CHECK_FALSE(Has(1));
		CHECK_EQ(RerouteCount(), 1u);
		CHECK_EQ(From(2, "seconds"), 5u);
		CHECK_EQ(BlueprintFindValue(Node(2), (char*)"seconds")->through, 1u);
		Key(InputKey_Z, true);
		CHECK_EQ(RerouteCount(), 3u);
		CHECK_EQ(BlueprintFindValue(Node(2), (char*)"seconds")->through, 2u);
	}

	SUBCASE("duplicated: the ones of the wires that come whole, with ids of their own and picked too")
	{
		BlueprintEditorPickNothing(blueprint_editor);
		ClickNode(2);
		window.input.b_ctrl = true;
		ClickNode(5);
		window.input.b_ctrl = false;
		Key(InputKey_D, true);
		REQUIRE_EQ(RerouteCount(), 5u); // not the one of the turn
		CHECK_EQ(Reroute(3)->id, 4u);
		CHECK_EQ(Reroute(3)->x, 374.0f);
		CHECK_EQ(Reroute(4)->through, 4u);
		CHECK_EQ(BlueprintFindValue(Node(6), (char*)"seconds")->through, 5u);
		CHECK_EQ(BlueprintFindValue(Node(2), (char*)"seconds")->through, 2u);
		CHECK_EQ(blueprint_editor->picked_count, 4u);
		CHECK(BlueprintEditorIsPlacePicked(blueprint_editor, 4, true));
		Key(InputKey_Z, true);
		CHECK_EQ(RerouteCount(), 3u);
	}

	SUBCASE("copied to another one; with no room for them, the wires go straight")
	{
		Key(InputKey_C, true);
		Open("{ id 9 function \"OnBegin\" }");
		window.MoveMouse(500.0f, 200.0f);
		Key(InputKey_V, true);
		REQUIRE_EQ(RerouteCount(), 3u);
		CHECK_EQ(Node(10)->next[0], 11u);
		CHECK_EQ(Reroute(0)->x - Node(10)->x, 400.0f); // the one of the turn: the first box has it
		CHECK_EQ(Reroute(0)->y - Node(10)->y, 60.0f);
		CHECK_NE(Node(10)->next_through[0], 0u);

		while(RerouteCount() < BLUEPRINT_REROUTES_MAX - 2)
		{
			u32 before = RerouteCount();
			*Reroute(before) = { before + 1, 0.0f, 0.0f, Node(10)->next_through[0] };
			Node(10)->next_through[0] = before + 1;
		}
		u32 count = RerouteCount();
		BlueprintEditorPaste(blueprint_editor, 0.0f, 900.0f);
		CHECK_EQ(RerouteCount(), count);
		CHECK(TestsContains(blueprint_editor->notice.text, (char*)"No room for 3 more bridges"));
		CHECK_EQ(Node(15)->next[0], 16u);
		CHECK_EQ(Node(15)->next_through[0], 0u);
	}

	SUBCASE("a comment put round them has them in it, and takes them with it")
	{
		blueprint_comment_t *comment = BlueprintEditorAddComment(blueprint_editor, 0.0f, 0.0f);
		REQUIRE(comment != nullptr);
		Frame();
		ui_rect_t bar = BlueprintEditorToWindow(blueprint_editor, comment->x, comment->y, 200.0f, 20.0f);
		Drag(bar.x0 + 100.0f, bar.y0 + 8.0f, bar.x0 + 130.0f, bar.y0 + 48.0f);
		CHECK_EQ(Node(5)->x, 30.0f);
		CHECK_EQ(Reroute(0)->x, 380.0f);
		CHECK_EQ(Reroute(0)->y, 351.0f);
		CHECK_EQ(Reroute(2)->y, 100.0f);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "what the mouse is on: its wire, or the ones of its square or bridge, are seen with their boxes, and the others less")
{
	// Two turns apart, and a value that goes to two boxes.
	Open("{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } } { id 2 function \"WaitSeconds\" x 500 y 0 values { { name \"seconds\" from 5 } } }"
	     "{ id 3 function \"OnBegin\" x 0 y 200 next { 4 } } { id 4 function \"WaitSeconds\" x 500 y 200 values { { name \"seconds\" from 5 } } }"
	     "{ id 5 function \"ToFloat\" x 0 y 400 }");
	blueprint_editor_wire_t first;
	blueprint_editor_wire_t second;
	blueprint_editor_wire_t value;
	blueprint_editor_wire_t other_value;
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(1), TESTS_BLUEPRINT_TURN, &first));
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(3), TESTS_BLUEPRINT_TURN, &second));
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(2), 0, &value));
	REQUIRE(BlueprintEditorFindWire(blueprint_editor->working, Node(4), 0, &other_value));
	blueprint_node_t *nodes = blueprint_editor->working->nodes;

	// On nothing, all the same.
	editor_tool_point_t at = At(380.0f, 600.0f);
	window.MoveMouse(at.x, at.y);
	Frame();
	Frame();
	CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_None);
	CHECK_FALSE(BlueprintEditorWireIsDim(blueprint_editor, &first));

	SUBCASE("a wire: only that one, wider, and its two boxes")
	{
		at = At(280.0f, 13.0f);
		window.MoveMouse(at.x, at.y);
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_Wire);
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &first));
		CHECK_FALSE(BlueprintEditorWireIsHovered(blueprint_editor, &second));
		CHECK_FALSE(BlueprintEditorWireIsDim(blueprint_editor, &first));
		CHECK(BlueprintEditorWireIsDim(blueprint_editor, &second));
		CHECK(BlueprintEditorWireIsDim(blueprint_editor, &value));
		CHECK(blueprint_editor->b_hover_nodes[Node(1) - nodes]);
		CHECK(blueprint_editor->b_hover_nodes[Node(2) - nodes]);
		CHECK_FALSE(blueprint_editor->b_hover_nodes[Node(3) - nodes]);
		CHECK(BlueprintEditorWireThickness(blueprint_editor, false, true) > BlueprintEditorWireThickness(blueprint_editor, false));

		// Nothing is picked by it, and nothing changes.
		CHECK_FALSE(BlueprintEditorHasPicked(blueprint_editor));
		CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
	}

	SUBCASE("a square: all of its wires; one without any changes nothing")
	{
		f32 x = 0.0f;
		f32 y = 0.0f;
		BlueprintEditorValuePoint(blueprint_editor, Node(5), NAME_NONE, &x, &y, true);
		window.MoveMouse(x - 8.0f, y);
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_Gives);
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &value));
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &other_value));
		CHECK(BlueprintEditorWireIsDim(blueprint_editor, &first));

		BlueprintEditorValuePoint(blueprint_editor, Node(4), Name("seconds"), &x, &y);
		window.MoveMouse(x + 8.0f, y);
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_Value);
		CHECK_FALSE(BlueprintEditorWireIsHovered(blueprint_editor, &value));
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &other_value));

		BlueprintEditorOutputPoint(blueprint_editor, Node(3), 0, &x, &y);
		window.MoveMouse(x - 8.0f, y);
		Frame();
		Frame();
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &second));
		CHECK_FALSE(BlueprintEditorWireIsHovered(blueprint_editor, &first));

		BlueprintEditorOutputPoint(blueprint_editor, Node(4), 0, &x, &y);
		window.MoveMouse(x - 8.0f, y);
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_None);
		CHECK_FALSE(BlueprintEditorWireIsDim(blueprint_editor, &first));
	}

	SUBCASE("a bridge: the wire that goes through it")
	{
		DoubleClick(300.0f, 11.0f);
		REQUIRE_EQ(RerouteCount(), 1u);
		at = At(380.0f, 600.0f);
		Click(at.x, at.y);
		at = At(300.0f, 11.0f);
		window.MoveMouse(at.x, at.y);
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_Reroute);
		CHECK(BlueprintEditorWireIsHovered(blueprint_editor, &first));
		CHECK_FALSE(BlueprintEditorWireIsHovered(blueprint_editor, &second));
	}

	SUBCASE("over a box, none; what is picked is still seen; and not while something is dragged")
	{
		at = At(100.0f, 211.0f);
		Click(at.x, at.y); // the 3
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_None);
		at = At(280.0f, 13.0f);
		window.MoveMouse(at.x, at.y);
		Frame();
		Frame();
		CHECK_FALSE(BlueprintEditorWireIsDim(blueprint_editor, &first));
		CHECK_FALSE(BlueprintEditorWireIsDim(blueprint_editor, &second));
		CHECK(BlueprintEditorWireIsDim(blueprint_editor, &value));
		window.Press();
		Frame();
		Frame();
		CHECK_EQ(blueprint_editor->hover.kind, (u32)BlueprintEditorHover_None);
		window.Release();
		Frame();
	}
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "a bridge of a list has its mark, the one of a value and the one of what comes after do not")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Open("{ id 1 function \"OnBegin\" next { 2 } next_through { 1 } } { id 2 function \"ListIsEmpty\" x 500 next { 4 } values { { name \"list\" from 3 through 2 output \"values\" } } }"
	     "{ id 3 function \"TestsGiveLists\" x 0 y 200 } { id 4 function \"IsEqual\" x 900 values { { name \"a\" from 5 through 3 } } } { id 5 function \"Add\" x 500 y 300 }"
	     "} reroutes { { id 1 x 400 y 20 } { id 2 x 400 y 300 } { id 3 x 820 y 200 }");
	Frame();
	b32 b_list[] = { false, true, false };
	for(u32 idx = 0;
		idx < ArrayCount(b_list);
		++idx)
	{
		CAPTURE(idx);
		blueprint_reroute_t *reroute = Reroute(idx);
		ui_rect_t at = BlueprintEditorToWindow(blueprint_editor, reroute->x, reroute->y, 0.0f, 0.0f);
		b32 b_square = false;
		b32 b_mark = false;
		for(ui_box_t *box = window.ui.root;
			box;
			box = UIBoxAfter(box, window.ui.root))
		{
			b32 b_there = ((box->rect.x1 - box->rect.x0) < 30.0f) && (at.x0 >= box->rect.x0) && (at.x0 <= box->rect.x1) && (at.y0 >= box->rect.y0) && (at.y0 <= box->rect.y1);
			b_square = b_square || b_there;
			b_mark = b_mark || (b_there && (box->custom_draw == BlueprintEditorDrawListSquare));
		}
		CHECK(b_square);
		CHECK_EQ(b_mark, b_list[idx]);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_reroutes_t, "as many bridges as there can be, all in one wire, and one more is refused")
{
	Open(TESTS_BLUEPRINT_REROUTES);
	for(u32 idx = 0;
		idx < BLUEPRINT_REROUTES_MAX;
		++idx)
	{
		editor_tool_point_t at = At(490.0f, 111.0f); // before its head: always the last stretch
		blueprint_reroute_t *reroute = BlueprintEditorAddReroute(blueprint_editor, at.x, at.y);
		REQUIRE(reroute);
		reroute->x = 270.0f + (f32)idx * 3.0f;
	}
	Frame();
	Frame();
	CHECK_FALSE(window.ui.b_out_of_boxes);
	blueprint_reroute_t *reroutes[BLUEPRINT_REROUTES_MAX];
	CHECK_EQ(BlueprintEditorWireReroutes(blueprint_editor->working, Node(1)->next_through[0], reroutes), (u32)BLUEPRINT_REROUTES_MAX);
	editor_tool_point_t points[BLUEPRINT_EDITOR_WIRE_POINTS_MAX];
	CHECK_EQ(Points(1, TESTS_BLUEPRINT_TURN, points), (u32)BLUEPRINT_EDITOR_WIRE_POINTS_MAX);

	editor_tool_point_t at = At(490.0f, 111.0f);
	CHECK(BlueprintEditorAddReroute(blueprint_editor, at.x, at.y) == nullptr);
	CHECK(blueprint_editor->notice.seconds_left > 0.0f);

	// The most there can be to draw: every box, each one wired to the next, too.
	for(u32 idx = 3;
		idx < BLUEPRINT_NODES_MAX;
		++idx)
	{
		blueprint_node_t *node = BlueprintEditorAddNode(blueprint_editor, (char*)"SpriteIsMirrored", (f32)(idx % 12) * 300.0f, 700.0f + (f32)(idx / 12) * 120.0f);
		REQUIRE(node);
		node->next[0] = (idx > 3) ? (node->id - 1) : 2;
		node->next[1] = 2;
	}
	Frame();
	TestsInitPlatform(); // the clock
	f64 best = 1000.0;
	f64 best_with = 1000.0;
	editor_tool_point_t on = At(490.0f, 111.0f);
	window.MoveMouse(on.x, on.y); // on a wire: the nearest one is looked for every frame
	for(u32 idx = 0;
		idx < 16;
		++idx)
	{
		// The last ones without the bridges: what they cost is the difference.
		if(idx == 8)
		{
			best_with = best;
			best = 1000.0;
			Node(1)->next_through[0] = 0;
			Frame();
			REQUIRE_EQ(RerouteCount(), 0u);
		}
		f64 start = PlatformNow();
		Frame();
		f64 took = PlatformNow() - start;
		best = (took < best) ? took : best;
	}
	// It all fits in what the UI can draw, from near and from far.
	for(u32 zoom = 0;
		zoom < BlueprintEditorZoom_Num;
		++zoom)
	{
		CAPTURE(zoom);
		blueprint_editor->zoom = zoom;
		Frame();
		Frame();
		CHECK_FALSE(g_tests_ui_draw.b_full);
	}
	MESSAGE("a frame with every box there can be: " << (u32)(best * 1000.0) << " us, and with every bridge " << (u32)(best_with * 1000.0) << " us");
}

/////////////////////
//// The Inputs of what a box makes

#define TESTS_EDITOR_EFFECT      "engine_tests_editor_effect.tmp"
#define TESTS_EDITOR_EFFECT_2    "engine_tests_editor_effect_2.tmp"
#define TESTS_EDITOR_EFFECT_BP   "engine_tests_editor_effect_bp.tmp"
#define TESTS_EDITOR_EFFECT_BP_2 "engine_tests_editor_effect_bp_2.tmp"

/* Two effects: one whose blueprint asks for `times` and `whom`, and another for `times` and `color`, that is a text there. */
struct tests_effect_editor_t : tests_blueprint_editor_t
{
	tests_effect_editor_t()
	{
		arena_t memory = TestsReflectedAssetMemory(); // a copy: AssetManagerInit cuts what it takes
		REQUIRE(AssetManagerInit(assets.asset_manager, &memory, &g_engine->shared_data));
		assets.Add(AssetType_CameraEffect, TESTS_EDITOR_EFFECT, "");
		assets.Add(AssetType_CameraEffect, TESTS_EDITOR_EFFECT_2, "");
		assets.Add(AssetType_Blueprint, TESTS_EDITOR_EFFECT_BP, "");
		assets.Add(AssetType_Blueprint, TESTS_EDITOR_EFFECT_BP_2, "");
		const char *event = "nodes { { id 1 function \"OnCameraEffect\" } }";
		TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT_BP, TestsFormat("version 1 asset Blueprint { properties { { name \"times\" type BlueprintProperty_Number text \"3\" b_input true }"
		                   "{ name \"whom\" type BlueprintProperty_Actor b_input true } } %s }", event).to_cstr());
		TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT_BP_2, TestsFormat("version 1 asset Blueprint { properties { { name \"times\" type BlueprintProperty_Number text \"4\" b_input true }"
		                   "{ name \"height\" type BlueprintProperty_Decimal text \"6\" b_input true } } %s }", event).to_cstr());
		TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT, "version 1 asset CameraEffect { blueprint \"" TESTS_EDITOR_EFFECT_BP "\" strength 2 seconds 0.5 }");
		TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT_2, "version 1 asset CameraEffect { blueprint \"" TESTS_EDITOR_EFFECT_BP_2 "\" strength 1 seconds 1 }");
		Open("{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } }"
		     "{ id 2 function \"CameraEffectApply\" x 300 y 0 values { { name \"effect\" text \"" TESTS_EDITOR_EFFECT "\" } { name \"effect.times\" text \"9\" } { name \"effect.whom\" from 3 } { name \"(wait)\" text \"true\" } } }"
		     "{ id 3 function \"Self\" x 0 y 300 }");
	}

	~tests_effect_editor_t()
	{
		PlatformDeleteFile((char*)TESTS_EDITOR_EFFECT);
		PlatformDeleteFile((char*)TESTS_EDITOR_EFFECT_2);
		PlatformDeleteFile((char*)TESTS_EDITOR_EFFECT_BP);
		PlatformDeleteFile((char*)TESTS_EDITOR_EFFECT_BP_2);
	}

	string_t Said(const char *name)
	{
		blueprint_value_t *value = BlueprintFindValue(Node(2), (char*)name);
		return TestsText(!value ? (char*)"<nothing>" : (value->from != 0) ? (char*)"<wire>" : NameText(value->text));
	}
};

TEST_CASE_FIXTURE(tests_effect_editor_t, "a box that makes an effect shows the Inputs of the one picked in it; another one, and they change: the same ones stay, in one undo")
{
	ClickNode(2);
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
	CHECK(ShowsPart("strength: 2"));
	CHECK(ShowsPart("times: 9"));
	CHECK(ShowsPart("whom: "));
	CHECK(ShowsPart("wait until it is over"));
	CHECK_FALSE(ShowsPart("height"));

	// Another asset, by its dropdown.
	ClickText(TESTS_EDITOR_EFFECT);
	ClickText(TESTS_EDITOR_EFFECT_2);
	Frame();
	CHECK_EQ(Said("effect"), TESTS_EDITOR_EFFECT_2);
	CHECK_EQ(Said("effect.times"), "9");
	CHECK_EQ(Said("effect.whom"), "<nothing>");
	CHECK_EQ(Said("(wait)"), "true");
	CHECK(ShowsPart("height: 6"));
	CHECK_FALSE(ShowsPart("whom"));
	CHECK(TestsContains(blueprint_editor->problem, (char*)"Box 3: Nobody needs it")); // who gave the one that is gone
	BlueprintEditorUndo(blueprint_editor);
	CHECK_EQ(Said("effect"), TESTS_EDITOR_EFFECT);
	CHECK_EQ(Said("effect.whom"), "<wire>");

	// As its asset says: it is not said any more.
	Frame();
	ClickText("As its asset says");
	CHECK_EQ(Said("effect.times"), "<nothing>");
	Frame();
	CHECK(ShowsPart("times: 3"));
}

TEST_CASE_FIXTURE(tests_effect_editor_t, "an Input with another name: who said it by the old one, box or asset, still says it; one that is not there, in red, is taken off")
{
	// Another blueprint has it by another name now, and remembers the old one.
	TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT_BP_2, "version 1 asset Blueprint { properties { { name \"again\" type BlueprintProperty_Number text \"4\" b_input true former { \"times\" } } }"
	                   " nodes { { id 1 function \"OnCameraEffect\" } } }");
	TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT_2, "version 1 asset CameraEffect { blueprint \"" TESTS_EDITOR_EFFECT_BP_2 "\" strength 1 seconds 1 inputs { { name \"times\" text \"5\" } } }");
	Open("{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } }"
	     "{ id 2 function \"CameraEffectApply\" x 300 y 0 values { { name \"effect\" text \"" TESTS_EDITOR_EFFECT_2 "\" } { name \"effect.times\" text \"9\" } } }");
	ClickNode(2);
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
	CHECK(ShowsPart("again: 9"));
	ClickText("As its asset says");
	Frame();
	CHECK_EQ(Said("effect.times"), "<nothing>");
	CHECK(ShowsPart("again: 5"));

	// Not there under any name.
	Open("{ id 1 function \"OnBegin\" x 0 y 0 next { 2 } }"
	     "{ id 2 function \"CameraEffectApply\" x 300 y 0 values { { name \"effect\" text \"" TESTS_EDITOR_EFFECT_2 "\" } { name \"effect.gone\" text \"9\" } } }");
	ClickNode(2);
	CHECK(TestsContains(blueprint_editor->problem, (char*)"effect.gone"));
	CHECK(ShowsPart("effect.gone = 9: there is no such Input"));
	ClickText("Take it off");
	Frame();
	CHECK_EQ(Said("effect.gone"), "<nothing>");
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
}

TEST_CASE("a property renamed: an Input remembers its last names, one that is not does not, and a name is only of one")
{
	static blueprint_asset_t blueprint;
	blueprint = {};
	string_table_t *string_table = TestsLevelStrings();
	blueprint_property_t *input = &blueprint.properties[0];
	blueprint_property_t *other = &blueprint.properties[1];
	input->b_input = true;
	const char *names[] = { "a", "b", "c", "d", "e", "f" };
	for(u32 idx = 0;
		idx < ArrayCount(names);
		++idx)
	{
		BlueprintPropertyRename(&blueprint, input, NameFromText(string_table, (char*)names[idx]));
	}
	CHECK(BlueprintPropertyIsCalled(input, (char*)"f"));
	CHECK(BlueprintPropertyIsCalled(input, (char*)"b"));
	CHECK_FALSE(BlueprintPropertyIsCalled(input, (char*)"a")); // the oldest: no room
	BlueprintPropertyRename(&blueprint, other, NameFromText(string_table, (char*)"x"));
	BlueprintPropertyRename(&blueprint, other, NameFromText(string_table, (char*)"d"));
	CHECK_FALSE(BlueprintPropertyIsCalled(other, (char*)"x"));
	CHECK_FALSE(BlueprintPropertyIsCalled(input, (char*)"d")); // of the other one now
	CHECK(BlueprintPropertyIsCalled(input, (char*)"c"));
}

TEST_CASE_FIXTURE(tests_effect_editor_t, "wires to the Inputs of a box: of their type, from its line or by the functions; and what is not there is not wired")
{
	name_t whom = NameFromText(TestsLevelStrings(), (char*)"effect.whom");
	name_t strength = NameFromText(TestsLevelStrings(), (char*)"effect.strength");
	REQUIRE(BlueprintEditorConnectValue(blueprint_editor, 0, NAME_NONE, 2, whom));
	CHECK_EQ(Said("effect.whom"), "<nothing>");
	CHECK_FALSE(BlueprintEditorConnectValue(blueprint_editor, 3, NAME_NONE, 2, strength)); // an actor is no number
	CHECK_FALSE(BlueprintEditorConnectValue(blueprint_editor, 3, NAME_NONE, 2, NameFromText(TestsLevelStrings(), (char*)"effect.height")));

	// With the mouse, from the square of who gives it to the line of the Input.
	f32 from_x = 0.0f;
	f32 from_y = 0.0f;
	f32 to_x = 0.0f;
	f32 to_y = 0.0f;
	Frame();
	BlueprintEditorValuePoint(blueprint_editor, Node(3), NAME_NONE, &from_x, &from_y, true);
	BlueprintEditorValuePoint(blueprint_editor, Node(2), whom, &to_x, &to_y, false);
	Drag(from_x - 6.0f, from_y, to_x + 20.0f, to_y);
	CHECK_EQ(Said("effect.whom"), "<wire>");
	Frame();
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
}

TEST_CASE_FIXTURE(tests_effect_editor_t, "the Input of a property: only in the blueprint of something that has them, and its event gives the object with its Inputs")
{
	REQUIRE(BlueprintEditorAddProperty(blueprint_editor, (char*)"extra"));
	Frame();
	Frame();
	CHECK_FALSE(ShowsPart("Input")); // of an actor

	Open("{ id 1 function \"OnCameraEffect\" x 0 y 0 }");
	CHECK(ShowsPart("strength"));
	CHECK(ShowsPart("seconds"));
	CHECK_FALSE(ShowsPart("blueprint:"));
	REQUIRE(BlueprintEditorAddProperty(blueprint_editor, (char*)"extra"));
	Frame();
	ClickText("Input");
	CHECK(blueprint_editor->working->properties[0].b_input);
	REQUIRE(BlueprintEditorSave(blueprint_editor));
	CHECK(TestsContains(TestsReadWholeFile(TESTS_BLUEPRINT_EDITOR_FILE).to_cstr(), (char*)"b_input true"));
}

TEST_CASE_FIXTURE(tests_effect_editor_t, "the asset says the Inputs of its blueprint as fields; one that is not there any more, in red, is taken off")
{
	static data_asset_inspector_t tool;
	static u8 *memory_data = (u8*)push_size(&g_memory.permanent, DATA_ASSET_INSPECTOR_MEMORY + 64);
	arena_t memory = {};
	memory.data = memory_data;
	memory.size = DATA_ASSET_INSPECTOR_MEMORY + 64;
	TestsWriteTextFile((char*)TESTS_EDITOR_EFFECT, "version 1 asset CameraEffect { blueprint \"" TESTS_EDITOR_EFFECT_BP "\" strength 2 inputs { { name \"gone\" text \"1\" } } }");
	DataAssetInspectorInit(&tool, &memory, TestsSharedData(), AssetTypeDesc(AssetType_CameraEffect));
	REQUIRE(DataAssetInspectorOpen(&tool, NameFromText(TestsLevelStrings(), (char*)TESTS_EDITOR_EFFECT)));
	CHECK_EQ(tool.list_count, 0u); // they are fields, not a list
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		UIDrawClear(&g_tests_ui_draw);
		DataAssetInspectorUpdate(&tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, 0.0f);
	}
	CHECK(ShowsPart("times"));
	CHECK_FALSE(ShowsPart("whom")); // an actor is not written
	CHECK(ShowsPart("gone = 1: its blueprint has no such Input"));
	ui_box_t *box = TestsEditorFindUIBox(&window.ui, (char*)"Take it off", true);
	REQUIRE(box);
	window.MoveMouse(box->visible_rect.x0 + 3.0f, box->visible_rect.y0 + 3.0f);
	window.Press();
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		UIDrawClear(&g_tests_ui_draw);
		DataAssetInspectorUpdate(&tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, 0.0f);
		window.input.b_left_pressed = false;
		window.Release();
	}
	window.input.b_left_released = false;
	CHECK(NameIsNone(((camera_effect_t*)tool.working)->inputs[0].name));
}

#define TESTS_EDITOR_WIDGET "engine_tests_blueprint_editor_widget.tmp"

/* A blueprint that two buttons and a label can be picked in: the ones of the widget that has it. */
struct tests_widget_editor_t : tests_blueprint_editor_t
{
	tests_widget_editor_t()
	{
		assets.Add(AssetType_Widget, TESTS_EDITOR_WIDGET, "");
		TestsWriteTextFile((char*)TESTS_EDITOR_WIDGET, "version 1 asset Widget { blueprint \"" TESTS_BLUEPRINT_EDITOR_FILE "\" element { name \"title\" type WidgetElement_Label } "
		                   "element { name \"accept\" type WidgetElement_Button } element { name \"cancel\" type WidgetElement_Button } }");
		Open("{ id 1 function \"OnWidgetButton\" x 0 y 0 next { 2 } values { { name \"button\" text \"cancel\" } } }"
		     "{ id 2 function \"WidgetElementShow\" x 400 y 0 values { { name \"element\" text \"title\" } } }");
	}

	~tests_widget_editor_t()
	{
		PlatformDeleteFile((char*)TESTS_EDITOR_WIDGET);
	}
};

TEST_CASE_FIXTURE(tests_widget_editor_t, "in the blueprint of a widget an element is picked from the ones it has, a button only from its buttons; one that is not there is wrong")
{
	CHECK_EQ(blueprint_editor->widget_count, 1u);
	CHECK_EQ(blueprint_editor->element_count, 3u);
	CHECK_EQ(TestsText(blueprint_editor->problem), "");

	// The buttons.
	ClickNode(1);
	ClickText("cancel");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"(any)", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"title", true) == nullptr);
	ClickText("accept");
	CHECK_EQ(TestsText(NameText(BlueprintNodeValue(Node(1), (char*)"button"))), "accept");
	ClickText("accept");
	ClickText("(any)");
	CHECK(NameIsNone(BlueprintNodeValue(Node(1), (char*)"button")));

	// The elements.
	ClickNode(2);
	ClickText("title");
	ClickText("cancel");
	CHECK_EQ(TestsText(NameText(BlueprintNodeValue(Node(2), (char*)"element"))), "cancel");

	// The widget is saved without it.
	TestsWriteTextFile((char*)TESTS_EDITOR_WIDGET, "version 1 asset Widget { blueprint \"" TESTS_BLUEPRINT_EDITOR_FILE "\" element { name \"title\" type WidgetElement_Label } }");
	blueprint_editor->widgets_seconds = 0.0f;
	blueprint_editor->widgets_seen = 0; // the file may have been written in the same instant
	Frame();
	CHECK_EQ(blueprint_editor->element_count, 1u);
	CHECK(TestsContains(blueprint_editor->problem, (char*)"the widget has no element \"cancel\""));
	Frame();
	CHECK(ShowsPart("cancel (not there)"));
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "the menu of a widget's blueprint has what is of the widget first; from an actor, only when it is asked for")
{
	RightClick(700.0f, 700.0f);
	ui_box_t *widget = TestsEditorFindUIBox(&window.ui, (char*)"  Play a widget animation", true);
	REQUIRE(widget);
	ui_box_t *wait = TestsEditorFindUIBox(&window.ui, (char*)"  Do nothing for some seconds", true);
	if(wait)
	{
		CHECK(widget->rect.y0 < wait->rect.y0);
	}
	Click(1000.0f, 850.0f);
	Open("{ id 1 function \"OnBegin\" x 0 y 0 }");
	actor_t actor = {};
	blueprint_editor->actor = &actor;
	RightClick(700.0f, 700.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Play a widget animation", true) == nullptr);
	window.Type((char*)"create a wid");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  Create a widget", true));
	blueprint_editor->actor = 0;
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "an animation in a widget's blueprint: on this one, and its element is picked from the ones it has")
{
	Open("{ id 1 function \"OnWidgetAppear\" x 0 y 0 next { 2 } }"
	     "{ id 2 function \"WidgetAnimationPlay\" x 400 y 0 next { 3 } values { { name \"animation\" text \"../data/widget_animations/slide_in.asset\" } } }"
	     "{ id 3 function \"WidgetElementFade\" x 800 y 0 next { 4 } }"
	     "{ id 4 function \"WidgetElementSetText\" x 0 y 400 values { { name \"element\" text \"title\" } } }");
	Frame();
	CHECK_FALSE(TestsContains(blueprint_editor->problem, (char*)"needs its"));
	ClickNode(2);
	CHECK(ShowsPart("widget: this one"));
	CHECK(ShowsPart("element: the whole widget"));
	ClickText("(as the animation says)");
	ClickText("cancel");
	CHECK_EQ(TestsText(NameText(BlueprintNodeValue(Node(2), (char*)"animation.element"))), "cancel");
	ClickNode(3);
	CHECK(ShowsPart("(the whole widget)"));

	// One that the widget has not.
	BlueprintNodeSayValue(Node(2), NameFromText(TestsLevelStrings(), (char*)"animation.element"), NameFromText(TestsLevelStrings(), (char*)"nobody"));
	Frame();
	CHECK(TestsContains(blueprint_editor->problem, (char*)"the widget has no element \"nobody\""));
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "a widget by a wire: from the box that makes it into the one that is about it, and its elements are written then")
{
	Open("{ id 1 function \"OnWidgetAppear\" x 0 y 0 next { 2 } }"
	     "{ id 2 function \"WidgetCreate\" x 400 y 0 next { 3 } values { { name \"asset\" text \"" TESTS_EDITOR_WIDGET "\" } } }"
	     "{ id 3 function \"WidgetElementShow\" x 800 y 0 values { { name \"element\" text \"title\" } } }");
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
	CHECK(ShowsPart("of this widget"));
	ClickNode(3);
	CHECK(ShowsPart("Widget: this one, or another by a wire"));

	// Joined: whose elements they are is not known here, so any name is good.
	PullValue(2, BLUEPRINT_RESULT, 3, BLUEPRINT_TARGET_WIDGET);
	CHECK_EQ(From(3, BLUEPRINT_TARGET_WIDGET), 2u);
	BlueprintNodeSayValue(Node(3), NameFromText(TestsLevelStrings(), (char*)"element"), NameFromText(TestsLevelStrings(), (char*)"of_the_other"));
	Frame();
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
	ClickNode(3);
	CHECK(ShowsPart("Widget: from 2 Create a widget"));

	// Off again: it is of this one, that has no such element.
	ClickText("Take its wire off");
	Frame();
	CHECK_EQ(From(3, BLUEPRINT_TARGET_WIDGET), 0u);
	CHECK(TestsContains(blueprint_editor->problem, (char*)"the widget has no element \"of_the_other\""));

	// On nothing: the menu has what is about a widget.
	f32 x = 0.0f;
	f32 y = 0.0f;
	BlueprintEditorValuePoint(blueprint_editor, Node(2), NameFromText(TestsLevelStrings(), (char*)BLUEPRINT_RESULT), &x, &y, true);
	Drag(x - 8.0f, y, 800.0f, 700.0f);
	Frame();
	CHECK_FALSE(TestsEditorFindUIBox(&window.ui, (char*)"  Wait some seconds", true));
	window.Type((char*)"destroy the");
	Frame();
	Frame();
	ClickText("  Destroy the widget");
	CHECK_EQ(From(4, BLUEPRINT_TARGET_WIDGET), 2u);
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "each button of the widget has an event of its own, called by its name; one that has it already goes to it")
{
	// Its name is in the title, and it is not a line under it.
	char name[BLUEPRINT_EDITOR_TEXT_MAX];
	CHECK_EQ(TestsText(BlueprintEditorNodeName(Node(1), name, sizeof(name))), "When cancel is pressed");
	CHECK_EQ(BlueprintEditorNodeRows(blueprint_editor, Node(1)), 0u);
	ClickNode(1);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"When cancel is pressed", false)); // on the right too

	// The other one, from the menu.
	RightClick(700.0f, 700.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When any button is pressed", true));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"  When title is pressed", true) == nullptr);
	ClickText("  When accept is pressed");
	REQUIRE(Node(3));
	CHECK_EQ(TestsText(NameText(BlueprintNodeButton(Node(3)))), "accept");
	CHECK_EQ(blueprint_editor->selected, 3u);
	RightClick(300.0f, 600.0f);
	ClickText("  When cancel is pressed (go to it)");
	CHECK_EQ(blueprint_editor->selected, 1u);
	CHECK(BlueprintFindNode(blueprint_editor->working, 4) == nullptr);

	// The way the widget tool asks for it.
	name_t cancel = NameFromText(blueprint_editor->string_table, (char*)"cancel");
	blueprint_editor->selected = 0;
	blueprint_editor->ask_button = cancel;
	Frame();
	CHECK_EQ(blueprint_editor->selected, 1u);
	BlueprintEditorDeleteNode(blueprint_editor, 1);
	blueprint_editor->ask_button = cancel;
	Frame();
	blueprint_node_t *made = BlueprintFindNode(blueprint_editor->working, blueprint_editor->selected);
	REQUIRE(made);
	CHECK(NameEquals(BlueprintNodeButton(made), cancel));
	CHECK(made->y > Node(2)->y); // under the rest
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "an element with another name: the blueprint's file says the new one, and the editor reads it again if there is nothing to save in it")
{
	string_table_t *string_table = blueprint_editor->string_table;
	static widget_asset_t widget;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(blueprint_editor->shared_data, (char*)TESTS_EDITOR_WIDGET, &widget, error));
	name_t cancel = NameFromText(string_table, (char*)"cancel");
	name_t back = NameFromText(string_table, (char*)"back");
	name_t leave = NameFromText(string_table, (char*)"leave");
	name_t title = NameFromText(string_table, (char*)"title");
	widget.elements[2].name = leave;
	editor_rename_t renames[] = { { cancel, back }, { back, leave }, { title, back } }; // the last one was undone: it is still called title
	name_t file = NameFromText(string_table, (char*)TESTS_EDITOR_WIDGET);
	asset_registry_t *asset_registry = blueprint_editor->asset_registry;
	CHECK_EQ(BlueprintEditorRenameElements(blueprint_editor->shared_data, asset_registry, file, &widget, renames, ArrayCount(renames)), 1u);
	CHECK_EQ(BlueprintEditorRenameElements(blueprint_editor->shared_data, asset_registry, file, &widget, renames, ArrayCount(renames)), 0u);

	// With something to save it stays as it is; without, it is read.
	f32 x = Node(1)->x;
	Node(1)->x = x + 10.0f;
	blueprint_editor->file_seconds = 0.0f;
	blueprint_editor->file_write_time = 0;
	Frame();
	CHECK(NameEquals(BlueprintNodeButton(Node(1)), cancel));
	BlueprintEditorUndo(blueprint_editor);
	blueprint_editor->file_seconds = 0.0f;
	Frame();
	CHECK(NameEquals(BlueprintNodeButton(Node(1)), leave));
	CHECK_EQ(TestsText(NameText(BlueprintNodeValue(Node(2), (char*)"element"))), "title");
	CHECK_FALSE(BlueprintEditorIsDirty(blueprint_editor));
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "a name that another widget with the same blueprint still has is not changed in it")
{
	#define TESTS_EDITOR_WIDGET_2 "engine_tests_blueprint_editor_widget_2.tmp"
	assets.Add(AssetType_Widget, TESTS_EDITOR_WIDGET_2, "");
	TestsWriteTextFile((char*)TESTS_EDITOR_WIDGET_2, "version 1 asset Widget { blueprint \"" TESTS_BLUEPRINT_EDITOR_FILE "\" element { name \"cancel\" type WidgetElement_Button } }");
	static widget_asset_t widget;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(blueprint_editor->shared_data, (char*)TESTS_EDITOR_WIDGET, &widget, error));
	editor_rename_t rename = { NameFromText(blueprint_editor->string_table, (char*)"cancel"), NameFromText(blueprint_editor->string_table, (char*)"leave") };
	widget.elements[2].name = rename.to;
	CHECK_EQ(BlueprintEditorRenameElements(blueprint_editor->shared_data, blueprint_editor->asset_registry, NameFromText(blueprint_editor->string_table, (char*)TESTS_EDITOR_WIDGET),
	                                       &widget, &rename, 1), 0u);
	PlatformDeleteFile((char*)TESTS_EDITOR_WIDGET_2);
}

TEST_CASE_FIXTURE(tests_widget_editor_t, "a timeline is picked from the ones of the widget, also if an element is called the same; another name goes to it")
{
	TestsWriteTextFile((char*)TESTS_EDITOR_WIDGET, "version 1 asset Widget { blueprint \"" TESTS_BLUEPRINT_EDITOR_FILE "\" element { name \"title\" type WidgetElement_Label } "
	                   "timeline { name \"open\" seconds 1 } timeline { name \"title\" seconds 1 } }");
	Open("{ id 1 function \"OnWidgetTimelineEnd\" x 0 y 0 next { 2 } }"
	     "{ id 2 function \"WidgetTimelinePlay\" x 400 y 0 values { { name \"timeline\" text \"nobody\" } } }");
	blueprint_editor->widgets_seconds = 0.0f;
	blueprint_editor->widgets_seen = 0;
	Frame();
	Frame();
	CHECK_EQ(blueprint_editor->element_count, 3u);
	CHECK(TestsContains(blueprint_editor->problem, (char*)"the widget has no timeline \"nobody\""));
	ClickNode(1);
	CHECK(ShowsPart("(any)"));
	ClickNode(2);
	ClickText("nobody (not there)");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"open", true));
	ClickText("title");
	CHECK_EQ(TestsText(NameText(BlueprintNodeValue(Node(2), (char*)"timeline"))), "title");
	Frame();
	CHECK_EQ(TestsText(blueprint_editor->problem), "");
	REQUIRE(BlueprintEditorSave(blueprint_editor));

	// Its timeline is called another way, and the element is not.
	static widget_asset_t widget;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(blueprint_editor->shared_data, (char*)TESTS_EDITOR_WIDGET, &widget, error));
	editor_rename_t rename = { NameFromText(blueprint_editor->string_table, (char*)"title"), NameFromText(blueprint_editor->string_table, (char*)"close"), true };
	widget.timelines[1].name = rename.to;
	CHECK_EQ(BlueprintEditorRenameElements(blueprint_editor->shared_data, blueprint_editor->asset_registry, NameFromText(blueprint_editor->string_table, (char*)TESTS_EDITOR_WIDGET),
	                                       &widget, &rename, 1), 1u);
	CHECK(TestsContains(TestsReadTextFile(TESTS_BLUEPRINT_EDITOR_FILE).to_cstr(), (char*)"text \"close\""));
}

TEST_SUITE_END();

#endif // WITH_EDITOR
