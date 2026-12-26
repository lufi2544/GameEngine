/* widget_asset.h, widget_manager.h: widget assets (read, written, checked) and the game's widgets built on a UI (the UI tests' own,
 * no GPU): the tree of children, what the game sets by its ids, events with a simulated mouse, following an actor, reading an asset
 * again. The assets are tests/data/widgets/ (out of data/: not the project's). */

TEST_SUITE_BEGIN("widgets");

#define TESTS_WIDGET_HUD   "../../../tests/data/widgets/test_hud.asset"
#define TESTS_WIDGET_BADGE "../../../tests/data/widgets/test_badge.asset"
#define TESTS_WIDGET_BAR   "../../../tests/data/widgets/test_bar.asset"

enum enum_tests_hud_element
{
	TestsHud_Panel,
	TestsHud_Title,
	TestsHud_Bar,
	TestsHud_Button,
	TestsHud_Slot,
	TestsHud_Missing,
};

static widget_element_name_desc_t g_tests_hud_names[] =
{
	{ TestsHud_Panel,   "panel"   },
	{ TestsHud_Title,   "title"   },
	{ TestsHud_Bar,     "bar"     },
	{ TestsHud_Button,  "button"  },
	{ TestsHud_Slot,    "slot"    },
	{ TestsHud_Missing, "nothing" }, // the asset has no such element: logged, the others work
};

static widget_element_name_desc_t g_tests_badge_names[] =
{
	{ 0, "icon"  },
	{ 1, "count" },
};

/* The widget manager's memory for a test: whole again every time (push_arena cuts from the end: reset_arena does not give that back). */
static arena_t*
TestsWidgetMemory()
{
	static arena_t arena;
	return TestsArenaReset(&arena, Megabyte(2));
}

static widget_manager_t*
TestsWidgetManager()
{
	static widget_manager_t widget_manager; // big: not on the stack
	return &widget_manager;
}

static event_manager_t*
TestsWidgetEventManager()
{
	static event_manager_t event_manager;
	return &event_manager;
}

struct tests_widgets_t
{
	tests_ui_t ui;
	tests_subsystem_scope_t event_scope;
	tests_subsystem_scope_t widget_scope;
	event_manager_t *event_manager;
	widget_manager_t *widget_manager;
	camera_t camera;
	widget_event_t received[16];
	u32 received_count;

	tests_widgets_t() :
		event_scope(Subsystem_EventManager, TestsWidgetEventManager()),
		widget_scope(Subsystem_WidgetManager, TestsWidgetManager())
	{
		event_manager = TestsWidgetEventManager();
		*event_manager = {};
		REQUIRE(EventManagerInit(event_manager, 0, 0));
		widget_manager = TestsWidgetManager();
		REQUIRE(WidgetManagerInit(widget_manager, TestsWidgetMemory(), &g_engine->shared_data));
		REQUIRE(EventManagerBind(event_manager, WidgetManagerEvent(widget_manager), OnWidget, this, EventOwner_Engine).value != 0);
		received_count = 0;
		CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
		ui.input.window_width = 1280.0f; // the UI's scale is 2: 720 / 360
		ui.input.window_height = 720.0f;
	}

	~tests_widgets_t()
	{
		WidgetManagerClear(widget_manager);
		WidgetAssetUnloadUnused(&g_engine->shared_data);
	}

	static void OnWidget(void *context, void *payload)
	{
		tests_widgets_t *tests = (tests_widgets_t*)context;
		if(tests->received_count < ArrayCount(tests->received))
		{
			tests->received[tests->received_count++] = *(widget_event_t*)payload;
		}
	}

	void Frame(actor_manager_t *actor_manager = 0, f32 dt = 0.016f, f32 top = 0.0f)
	{
		ui.Begin();
		WidgetManagerProcess(widget_manager, &ui.ui, &camera, actor_manager, 1280, 720, top, dt);
		ui.End();
	}

	widget_handle_t Hud()
	{
		return WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_HUD, WIDGET_HANDLE_NONE, 0, g_tests_hud_names,
		                          ArrayCount(g_tests_hud_names));
	}

	/** The box of a widget's element this frame (0 if it was not built). */
	ui_box_t *Box(widget_handle_t widget, u32 element)
	{
		char text[48];
		text_format(text, sizeof(text), (char*)"###widget_%u_%u", widget.value & 0xFFFF, element);
		u64 key = UIKeyFromString(UIKeyFromString(0, "###ui_root"), text);
		for(u32 idx = 0;
			idx < UI_MAX_BOXES;
			++idx)
		{
			ui_box_t *box = &ui.ui.boxes[idx];
			if(box->b_in_use && (box->key == key) && (box->last_frame_touched == ui.ui.frame_index))
			{
				return box;
			}
		}
		return 0;
	}
};

TEST_CASE("a widget asset: read, written back the same, and its parents found; what is wrong is refused")
{
	static widget_asset_t asset;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(TestsSharedData(), (char*)TESTS_WIDGET_HUD, &asset, error));
	REQUIRE_EQ(asset.element_count, 5u);
	CHECK_EQ(asset.width, 640.0f);
	CHECK_EQ(asset.elements[1].type, (u32)WidgetElement_Label);
	CHECK_EQ(asset.parent_of[0], (u8)WIDGET_NO_PARENT);
	CHECK_EQ(asset.parent_of[1], 0);
	CHECK_EQ(asset.elements[1].text_scale, 1u); // nothing said: 1
	CHECK_EQ(asset.elements[2].value, 0.5f);
	CHECK(asset.elements[0].b_visible);         // its default
	CHECK_EQ(WidgetAssetFindElement(&asset, (char*)"button", 6), 3u);
	CHECK_EQ(WidgetAssetFindElement(&asset, (char*)"butto", 5), (u32)WIDGET_ELEMENTS_MAX);

	REQUIRE(WidgetAssetSave((char*)"engine_tests_widget.tmp", &asset));
	static widget_asset_t again;
	REQUIRE(WidgetAssetLoad(TestsSharedData(), (char*)"engine_tests_widget.tmp", &again, error));
	string_t first = TestsReadTextFile("engine_tests_widget.tmp");
	REQUIRE(WidgetAssetSave((char*)"engine_tests_widget.tmp", &again));
	CHECK(TestsReadTextFile("engine_tests_widget.tmp") == first);

	const char *broken[] =
	{
		"version 1 asset Widget { element { type WidgetElement_Panel } }",                                    // no name
		"version 1 asset Widget { element { name \"a\" } element { name \"a\" } }",                             // two "a"
		"version 1 asset Widget { element { name \"child\" parent \"later\" } element { name \"later\" } }", // parent after it
		"version 1 asset Widget { element { name \"a\" parent \"nobody\" } }",                                 // no such parent
	};
	for(u32 idx = 0;
		idx < ArrayCount(broken);
		++idx)
	{
		CAPTURE(idx);
		REQUIRE(PlatformWriteFile((char*)"engine_tests_widget.tmp", (void*)broken[idx], cstr_size((char*)broken[idx])));
		CHECK_FALSE(WidgetAssetLoad(TestsSharedData(), (char*)"engine_tests_widget.tmp", &again, error));
	}
	PlatformDeleteFile((char*)"engine_tests_widget.tmp");
}

TEST_CASE_FIXTURE(tests_widgets_t, "a widget is built where its anchors say, times the UI's scale; its asset shared; a handle of one gone names nobody")
{
	widget_handle_t hud = Hud();
	REQUIRE(WidgetManagerIsAlive(widget_manager, hud));
	widget_handle_t other = Hud();
	CHECK_EQ(widget_manager->assets[widget_manager->widgets[hud.value & 0xFFFF].asset].ref_count, 2u); // one copy of the asset
	Frame();
	ui_box_t *panel = Box(hud, 0);
	REQUIRE(panel);
	CHECK_UI_RECT(panel->rect, 16.0f, 16.0f, 256.0f, 152.0f); // offsets 8 8 128 76, times 2
	ui_box_t *bar = Box(hud, 2);
	REQUIRE(bar);
	CHECK_UI_RECT(bar->rect, 24.0f, 60.0f, 248.0f, 76.0f);   // in the panel: 16 + 4 * 2...
	ui_box_t *slot = Box(hud, 4);
	REQUIRE(slot);
	CHECK_UI_RECT(slot->rect, 1104.0f, 16.0f, 1264.0f, 144.0f); // pinned to the right of the screen
	ui_box_t *title = Box(hud, 1);
	REQUIRE(title);
	CHECK_EQ(title->text_scale, 2.0f);
	CHECK(TestsText(title->text, title->text_length) == "HUD");

	// With something over the top of the view, it begins under it.
	Frame(0, 0.016f, 30.0f);
	CHECK_UI_RECT(Box(hud, 0)->rect, 16.0f, 46.0f, 256.0f, 182.0f);
	Frame();

	WidgetManagerDestroy(widget_manager, hud);
	CHECK_FALSE(WidgetManagerIsAlive(widget_manager, hud));
	CHECK_FALSE(WidgetManagerSetText(widget_manager, hud, TestsHud_Title, (char*)"x"));
	widget_handle_t reused = Hud(); // the same slot again, another version
	CHECK(reused.value != hud.value);
	CHECK_FALSE(WidgetManagerIsAlive(widget_manager, hud));
	CHECK(WidgetManagerIsAlive(widget_manager, other));
}

TEST_CASE_FIXTURE(tests_widgets_t, "what the game sets by its ids wins over the asset: text, value, colour, visibility")
{
	widget_handle_t hud = Hud();
	CHECK(WidgetManagerSetText(widget_manager, hud, TestsHud_Title, (char*)"Turn 3"));
	CHECK(WidgetManagerSetValue(widget_manager, hud, TestsHud_Bar, 0.25f));
	CHECK(WidgetManagerSetColor(widget_manager, hud, TestsHud_Panel, color_t{ 1.0f, 0.0f, 0.0f, 1.0f }));
	CHECK_FALSE(WidgetManagerSetText(widget_manager, hud, TestsHud_Missing, (char*)"x")); // it named nothing there
	CHECK_FALSE(WidgetManagerSetText(widget_manager, hud, WIDGET_IDS_MAX, (char*)"x"));
	Frame();
	ui_box_t *title = Box(hud, 1);
	REQUIRE(title);
	CHECK(TestsText(title->text, title->text_length) == "Turn 3");
	CHECK_EQ(Box(hud, 0)->background_color, UI_COLOR(255, 0, 0, 255));
	ui_box_t *back = Box(hud, 2);
	REQUIRE(back);
	// The fill is a box of its own after the back one: a quarter of 224 pixels.
	b32 b_fill = false;
	for(u32 idx = 0;
		idx < UI_MAX_BOXES;
		++idx)
	{
		ui_box_t *box = &ui.ui.boxes[idx];
		if((box->last_frame_touched == ui.ui.frame_index) && (box->rect.x0 == back->rect.x0) && (box->rect.y0 == back->rect.y0) &&
		   (box != back) && (box->rect.x1 == back->rect.x0 + 56.0f))
		{
			b_fill = true;
		}
	}
	CHECK(b_fill);

	// Hidden: it, and what is in it, are not built.
	CHECK(WidgetManagerSetVisible(widget_manager, hud, TestsHud_Panel, false));
	Frame();
	CHECK(Box(hud, 0) == nullptr);
	CHECK(Box(hud, 1) == nullptr); // in the panel
	CHECK(Box(hud, 4) != nullptr); // not in it
	CHECK(WidgetManagerSetWidgetVisible(widget_manager, hud, false));
	Frame();
	CHECK(Box(hud, 4) == nullptr);
}

TEST_CASE_FIXTURE(tests_widgets_t, "a tree: a child lives in its parent's element, is hidden with it, and goes with it")
{
	widget_handle_t hud = Hud();
	widget_handle_t badge = WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_BADGE, hud, TestsHud_Slot, g_tests_badge_names,
	                                           ArrayCount(g_tests_badge_names));
	REQUIRE(WidgetManagerIsAlive(widget_manager, badge));
	CHECK_FALSE(WidgetManagerIsAlive(widget_manager, WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_BADGE, hud, TestsHud_Missing,
	                                                                    0, 0))); // an element it did not name
	CHECK(WidgetManagerSetText(widget_manager, badge, 1, (char*)"7"));
	CHECK(WidgetManagerSetPosition(widget_manager, badge, 2.0f, 0.0f));
	Frame();
	ui_box_t *icon = Box(badge, 0);
	REQUIRE(icon);
	// The slot is 1104 16 1264 144; the icon 4 in from it, moved 2 design pixels: 2 * 2 on screen.
	CHECK_UI_RECT(icon->rect, 1116.0f, 24.0f, 1260.0f, 136.0f);
	ui_box_t *count = Box(badge, 1);
	REQUIRE(count);
	CHECK(TestsText(count->text, count->text_length) == "7");

	CHECK(WidgetManagerSetVisible(widget_manager, hud, TestsHud_Slot, false));
	Frame();
	CHECK(Box(badge, 0) == nullptr); // its parent's element is hidden
	CHECK(WidgetManagerIsAlive(widget_manager, badge)); // it still is, and ticks

	WidgetManagerDestroy(widget_manager, hud);
	CHECK_FALSE(WidgetManagerIsAlive(widget_manager, badge));
	CHECK_EQ(widget_manager->root_count, 0u);
}

TEST_CASE_FIXTURE(tests_widgets_t, "a button: the mouse over it and off it, and a click, are events of the widget with the game's id")
{
	widget_handle_t hud = Hud();
	Frame();
	ui_box_t *button = Box(hud, 3);
	REQUIRE(button);
	f32 x = (button->rect.x0 + button->rect.x1) * 0.5f;
	f32 y = (button->rect.y0 + button->rect.y1) * 0.5f;
	ui.MoveMouse(x, y);
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].type, (u32)WidgetEvent_HoverBegin);
	CHECK_EQ(received[0].id, (u32)TestsHud_Button);
	CHECK_EQ(received[0].widget.value, hud.value);

	received_count = 0;
	ui.Press();
	Frame();
	ui.Release();
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].type, (u32)WidgetEvent_Clicked);

	received_count = 0;
	CHECK(WidgetManagerSetWidgetVisible(widget_manager, hud, false)); // not shown: the mouse is not over it any more
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].type, (u32)WidgetEvent_HoverEnd);
}

TEST_CASE_FIXTURE(tests_widgets_t, "following an actor: its area is the actor's point on screen; while the actor is gone it is not shown")
{
	tests_one_actor_t one;
	widget_element_name_desc_t names[] = { { 0, "health" } };
	widget_handle_t bar = WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_BAR, WIDGET_HANDLE_NONE, 0, names, 1);
	transform_t transform = one.actor->transform;
	transform.position = { 2.0f, 0.0f, -1.0f };
	ActorManagerActorSetTransform(&one.actor_manager, ActorHandleOf(one.actor), &transform);
	REQUIRE(WidgetManagerFollowActor(widget_manager, bar, ActorHandleOf(one.actor), vec3_t{ 0.0f, 2.0f, 0.0f }));
	Frame(&one.actor_manager);
	ui_box_t *health = Box(bar, 0);
	REQUIRE(health);
	f32 x = 0.0f;
	f32 y = 0.0f;
	CameraWorldToScreen(&camera, vec3_t{ 2.0f, 2.0f, -1.0f }, 1280, 720, &x, &y);
	CHECK(health->rect.x0 == doctest::Approx(F32Floor(x + 0.5f) - 24.0f)); // offset -12, times 2
	CHECK(health->rect.y1 == doctest::Approx(F32Floor(y + 0.5f) - 2.0f));

	ActorManagerDestroyActor(&one.actor_manager, ActorHandleOf(one.actor));
	Frame(&one.actor_manager);
	CHECK(Box(bar, 0) == nullptr);
}

TEST_CASE_FIXTURE(tests_widgets_t, "an asset saved while it is in use is read again; its widgets keep what the game set, by name")
{
	buffer_t original = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_WIDGET_HUD, &original));
	REQUIRE(PlatformWriteFile((char*)"engine_tests_widget_hud.tmp", original.data, (u32)original.size));
	widget_handle_t hud = WidgetManagerSpawn(widget_manager, 0, (char*)"engine_tests_widget_hud.tmp", WIDGET_HANDLE_NONE, 0,
	                                         g_tests_hud_names, ArrayCount(g_tests_hud_names));
	REQUIRE(WidgetManagerIsAlive(widget_manager, hud));
	CHECK(WidgetManagerSetText(widget_manager, hud, TestsHud_Title, (char*)"kept"));

	// The title before the panel's other children, and the panel bigger: ids by name still find them.
	const char *changed =
		"version 1 asset Widget { "
		"element { name \"panel\" type WidgetElement_Panel offsets { x0 0 y0 0 x1 200 y1 100 } } "
		"element { name \"title\" parent \"panel\" type WidgetElement_Label text \"asset\" } }";
	PlatformSleep(20); // a newer date than the file's
	TestsWriteTextFile((char*)"engine_tests_widget_hud.tmp", (char*)changed);
	Frame(0, WIDGET_RELOAD_SECONDS);
	Frame();
	ui_box_t *panel = Box(hud, 0);
	REQUIRE(panel);
	CHECK_UI_RECT(panel->rect, 0.0f, 0.0f, 400.0f, 200.0f);
	ui_box_t *title = Box(hud, 1);
	REQUIRE(title);
	CHECK(TestsText(title->text, title->text_length) == "kept");
	CHECK_FALSE(WidgetManagerSetValue(widget_manager, hud, TestsHud_Bar, 1.0f)); // gone from the asset

	// Broken: the one there was goes on.
	PlatformSleep(20);
	REQUIRE(PlatformWriteFile((char*)"engine_tests_widget_hud.tmp", (void*)"version 1 asset Widget {", 24));
	Frame(0, WIDGET_RELOAD_SECONDS);
	CHECK(Box(hud, 0) != nullptr);
	WidgetManagerDestroy(widget_manager, hud);
	PlatformDeleteFile((char*)"engine_tests_widget_hud.tmp");
}

TEST_CASE_FIXTURE(tests_widgets_t, "a child stays in its parent's element when that asset is read again with another one before it; without it, it is not shown")
{
	const char *slot = "element { name \"slot\" type WidgetElement_Panel offsets { x0 0 y0 0 x1 100 y1 50 } } }";
	const char *moved = "version 1 asset Widget { element { name \"other\" type WidgetElement_Panel offsets { x0 0 y0 0 x1 300 y1 300 } } "
	                    "element { name \"slot\" type WidgetElement_Panel offsets { x0 200 y0 0 x1 300 y1 50 } } }";
	static widget_element_name_desc_t k_names[] = { { 0, (char*)"slot" } };
	TestsWriteTextFile((char*)"engine_tests_widget_hud.tmp", TestsFormat("version 1 asset Widget { %s", slot).to_cstr());
	widget_handle_t hud = WidgetManagerSpawn(widget_manager, 0, (char*)"engine_tests_widget_hud.tmp", WIDGET_HANDLE_NONE, 0, k_names, 1);
	widget_handle_t badge = WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_BADGE, hud, 0, 0, 0);
	REQUIRE(WidgetManagerIsAlive(widget_manager, badge));
	Frame();
	REQUIRE(Box(badge, 0));
	f32 before = Box(badge, 0)->rect.x0;

	PlatformSleep(20); // a newer date than the file's
	TestsWriteTextFile((char*)"engine_tests_widget_hud.tmp", (char*)moved);
	Frame(0, WIDGET_RELOAD_SECONDS);
	Frame();
	REQUIRE(Box(badge, 0));
	CHECK_EQ(Box(badge, 0)->rect.x0, before + 400.0f); // 200 to the right, times the UI's scale

	PlatformSleep(20);
	TestsWriteTextFile((char*)"engine_tests_widget_hud.tmp", (char*)"version 1 asset Widget { element { name \"other\" type WidgetElement_Panel } }");
	Frame(0, WIDGET_RELOAD_SECONDS);
	Frame();
	CHECK(Box(badge, 0) == nullptr);
	WidgetManagerDestroy(widget_manager, hud);
	PlatformDeleteFile((char*)"engine_tests_widget_hud.tmp");
}

TEST_CASE_FIXTURE(tests_widgets_t, "an image takes its texture from the asset registry while somebody uses its asset")
{
	tests_assets_scope_t assets;
	assets.Add(AssetType_Texture, "../data/textures/sprite_test.asset", "../data/textures/sprite_test.png");
	u32 texture = assets.AddLoadedTexture("../data/textures/sprite_test.png");
	widget_handle_t badge = WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_BADGE, WIDGET_HANDLE_NONE, 0, g_tests_badge_names,
	                                           ArrayCount(g_tests_badge_names));
	REQUIRE(WidgetManagerIsAlive(widget_manager, badge));
	Frame();
	ui_box_t *icon = Box(badge, 0);
	REQUIRE(icon);
	CHECK_EQ(icon->image_texture, texture);
	CHECK_EQ(assets.asset_manager->textures[texture].ref_count, 1u);
	WidgetManagerDestroy(widget_manager, badge);
	CHECK_EQ(assets.asset_manager->textures[texture].ref_count, 0u); // nobody uses its asset: let go
}

TEST_CASE_FIXTURE(tests_widgets_t, "the game stops: its widgets go")
{
	Hud();
	Hud();
	WidgetManagerClear(widget_manager);
	CHECK_EQ(widget_manager->root_count, 0u);
	CHECK_EQ(WidgetAssetUnloadUnused(&g_engine->shared_data), 1u); // nobody holds the asset: it goes with the next level
}

/////////////
/// With a blueprint

#define TESTS_WIDGET_WITH_BLUEPRINT "engine_tests_widget_blueprint.tmp"

/* A widget with a blueprint: tests_blueprint_fixture_t's file, that is given with Begin(...). */
struct tests_widget_blueprint_t : tests_blueprint_fixture_t
{
	tests_ui_t ui;
	tests_subsystem_scope_t event_scope;
	tests_subsystem_scope_t widget_scope;
	widget_manager_t *widget_manager;
	camera_t camera;

	tests_widget_blueprint_t() :
		event_scope(Subsystem_EventManager, TestsWidgetEventManager()),
		widget_scope(Subsystem_WidgetManager, TestsWidgetManager())
	{
		*TestsWidgetEventManager() = {};
		REQUIRE(EventManagerInit(TestsWidgetEventManager(), 0, 0));
		widget_manager = TestsWidgetManager();
		REQUIRE(WidgetManagerInit(widget_manager, TestsWidgetMemory(), &g_engine->shared_data));
		CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
		ui.input.window_width = 1280.0f;
		ui.input.window_height = 720.0f;
		TestsWriteTextFile((char*)TESTS_WIDGET_WITH_BLUEPRINT, "version 1 asset Widget { width 200 height 100 blueprint \"" TESTS_BLUEPRINT_FILE "\" "
		                   "element { name \"title\" type WidgetElement_Label offsets { x0 0 y0 0 x1 100 y1 20 } text \"Hello\" } "
		                   "element { name \"yes\" type WidgetElement_Button offsets { x0 0 y0 20 x1 100 y1 40 } } "
		                   "element { name \"no\" type WidgetElement_Button offsets { x0 0 y0 40 x1 100 y1 60 } } "
		                   "element { name \"life\" type WidgetElement_ProgressBar offsets { x0 0 y0 60 x1 100 y1 80 } } }");
	}

	~tests_widget_blueprint_t()
	{
		WidgetManagerClear(widget_manager);
		WidgetAssetUnloadUnused(&g_engine->shared_data);
		PlatformDeleteFile((char*)TESTS_WIDGET_WITH_BLUEPRINT);
	}

	widget_handle_t Spawn(widget_handle_t parent = WIDGET_HANDLE_NONE)
	{
		static widget_element_name_desc_t names[] = { { 0, "title" } }; // the rest are only its blueprint's
		return WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_WITH_BLUEPRINT, parent, 0, names, ArrayCount(names));
	}

	void Build()
	{
		ui.Begin();
		WidgetManagerProcess(widget_manager, &ui.ui, &camera, actor_manager, 1280, 720, 0.0f, 0.016f);
		ui.End();
	}

	void Click(f32 x, f32 y)
	{
		ui.MoveMouse(x, y);
		Build();
		ui.Press();
		Build();
		ui.Release();
		Build();
	}

	widget_value_t *Value(widget_handle_t widget, const char *element)
	{
		return WidgetManagerElementValue(widget_manager, WidgetManagerFindWidget(widget_manager, widget), NameFromText(TestsLevelStrings(), (char*)element));
	}
};

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "a widget's blueprint begins when it is on screen, and again when it is shown again; hidden, or in one that is, not yet")
{
	Write("{ id 1 function \"OnWidgetAppear\" }");
	widget_handle_t widget = Spawn();
	WidgetManagerSetWidgetVisible(widget_manager, widget, false);
	Update(0.1f);
	CHECK_EQ(Way(), "");
	WidgetManagerSetWidgetVisible(widget_manager, widget, true);
	Update(0.1f);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnWidgetAppear");

	// One that lives in it: with the one it is in.
	WidgetManagerSetWidgetVisible(widget_manager, widget, false);
	widget_handle_t child = Spawn(widget);
	REQUIRE(child.value != 0);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnWidgetAppear");
	WidgetManagerSetWidgetVisible(widget_manager, widget, true);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnWidgetAppear > 1 OnWidgetAppear > 1 OnWidgetAppear");
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "its boxes set its elements by their names: over the asset, in the same place as the game, and they stay when the file is read again")
{
	Write("{ id 1 function \"OnWidgetAppear\" next { 2 } }"
	      "{ id 2 function \"WidgetElementSetText\" next { 3 } values { { name \"element\" text \"title\" } { name \"text\" text \"Goodbye\" } } }"
	      "{ id 3 function \"WidgetElementSetValue\" next { 4 } values { { name \"element\" text \"life\" } { name \"value\" text \"0.25\" } } }"
	      "{ id 4 function \"WidgetElementShow\" next { 5 } values { { name \"element\" text \"no\" } } }"
	      "{ id 5 function \"WidgetElementSetText\" next { 6 } values { { name \"element\" text \"nobody\" } { name \"text\" text \"x\" } } }"
	      "{ id 6 function \"WidgetHide\" }");
	widget_handle_t widget = Spawn();
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnWidgetAppear > 2 WidgetElementSetText > 3 WidgetElementSetValue > 4 WidgetElementShow > 5 WidgetElementSetText > 6 WidgetHide");
	widget_t *it = WidgetManagerFindWidget(widget_manager, widget);
	REQUIRE(it);
	CHECK_FALSE(it->b_visible);
	CHECK_EQ(TestsText(it->values[0].text), "Goodbye"); // the game's id of the title
	CHECK_EQ(Value(widget, "life")->value, 0.25f);
	CHECK(Value(widget, "no")->b_visible_set);
	CHECK_FALSE(Value(widget, "no")->b_visible);
	CHECK(Value(widget, "nobody") == nullptr);
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, path, 5);
	REQUIRE(error);
	CHECK(TestsContains(error->text, (char*)"the widget has no element \"nobody\""));

	// What the blueprint set is not the game's: an id that it did not name still names nothing.
	for(u32 id = 1;
		id < WIDGET_IDS_MAX;
		++id)
	{
		CHECK_FALSE(WidgetManagerSetText(widget_manager, widget, id, (char*)"x"));
	}

	// The file with another element before them: what was set goes with each one.
	widget_asset_slot_t *slot = &widget_manager->assets[it->asset];
	slot->write_time = 0;
	TestsWriteTextFile((char*)TESTS_WIDGET_WITH_BLUEPRINT, "version 1 asset Widget { blueprint \"" TESTS_BLUEPRINT_FILE "\" element { name \"new\" } element { name \"life\" } element { name \"title\" } }");
	WidgetManagerReload(widget_manager);
	CHECK_EQ(slot->asset.element_count, 3u);
	CHECK_EQ(Value(widget, "life")->value, 0.25f);
	CHECK_EQ(Value(widget, "life")->element, 1u);
	CHECK_EQ(TestsText(Value(widget, "title")->text), "Goodbye");
	CHECK_FALSE(Value(widget, "new")->b_value);
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "every element of a full widget can be set by its name, also with the game's ids")
{
	string_t elements = TestsText("");
	for(u32 idx = 0;
		idx < WIDGET_ELEMENTS_MAX;
		++idx)
	{
		elements = TestsFormat("%s element { name \"e%u\" }", elements.to_cstr(), idx);
	}
	TestsWriteTextFile((char*)TESTS_WIDGET_WITH_BLUEPRINT, TestsFormat("version 1 asset Widget { %s }", elements.to_cstr()).to_cstr());
	static widget_element_name_desc_t names[] = { { 0, "e3" }, { 9, "e20" } };
	widget_handle_t widget = WidgetManagerSpawn(widget_manager, 0, (char*)TESTS_WIDGET_WITH_BLUEPRINT, WIDGET_HANDLE_NONE, 0, names, ArrayCount(names));
	for(u32 idx = 0;
		idx < WIDGET_ELEMENTS_MAX;
		++idx)
	{
		widget_value_t *value = Value(widget, TestsFormat("e%u", idx).to_cstr());
		REQUIRE(value);
		CHECK_EQ(value->element, idx);
	}
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "a button pressed: only the box that asks for it, or for any, and each widget has its own properties")
{
	TestsWriteTextFile((char*)TESTS_BLUEPRINT_FILE, "version 1 asset Blueprint { properties { { name \"times\" type BlueprintProperty_Number } } nodes {"
	                   "{ id 1 function \"OnWidgetButton\" next { 2 } values { { name \"button\" text \"no\" } } }"
	                   "{ id 2 function \"PropertyAddNumber\" values { { name \"property\" text \"times\" } { name \"amount\" text \"1\" } } }"
	                   "{ id 3 function \"OnWidgetButton\" } } }");
	widget_handle_t first = Spawn();
	widget_handle_t second = Spawn();
	WidgetManagerSetPosition(widget_manager, second, 200.0f, 0.0f);
	Build();
	Click(20.0f, 50.0f); // "yes" of the first, at twice its size
	Update(0.1f);
	CHECK_EQ(Way(), "3 OnWidgetButton");
	Click(20.0f, 90.0f); // "no"
	Update(0.1f);
	Click(420.0f, 90.0f); // "no" of the second
	Update(0.1f);
	Click(420.0f, 90.0f);
	Update(0.1f);
	blueprint_memory_t *of_first = BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE, {}, first);
	blueprint_memory_t *of_second = BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE, {}, second);
	REQUIRE(of_first);
	REQUIRE(of_second);
	CHECK_EQ(*BlueprintMemoryValue(of_first, NameFromText(TestsLevelStrings(), (char*)"times")), 1u);
	CHECK_EQ(*BlueprintMemoryValue(of_second, NameFromText(TestsLevelStrings(), (char*)"times")), 2u);

	// They go with their widget.
	WidgetManagerDestroy(widget_manager, first);
	Update(0.1f);
	CHECK(BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE, {}, first) == nullptr);
	CHECK(BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE, {}, second) != nullptr);
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "a button of a widget inside: all the ones it is in hear it, each from its own element, and not as their own button")
{
	Write("{ id 1 function \"OnWidgetChildButton\" values { { name \"element\" text \"title\" } { name \"child_button\" text \"yes\" } } }"
	      "{ id 2 function \"OnWidgetChildButton\" values { { name \"element\" text \"life\" } } }"
	      "{ id 3 function \"OnWidgetChildButton\" values { { name \"child_button\" text \"no\" } } }"
	      "{ id 4 function \"OnWidgetButton\" }");
	widget_handle_t top = Spawn();
	widget_handle_t middle = Spawn(top);
	widget_handle_t inside = Spawn(middle);
	REQUIRE(inside.value != 0);
	WidgetManagerSetPosition(widget_manager, inside, 300.0f, 0.0f);
	Build();
	Click(620.0f, 50.0f); // "yes" of the one inside, at twice its size
	Update(0.1f);
	CHECK_EQ(Way(), "4 OnWidgetButton > 1 OnWidgetChildButton > 1 OnWidgetChildButton"); // itself, the middle one and the top one
	Click(620.0f, 90.0f); // "no"
	Update(0.1f);
	CHECK_EQ(Way(), "4 OnWidgetButton > 1 OnWidgetChildButton > 1 OnWidgetChildButton > 4 OnWidgetButton > 3 OnWidgetChildButton > 3 OnWidgetChildButton");
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "one box for any button, that says which one it was to the boxes after it")
{
	Write("{ id 1 function \"OnWidgetButton\" next { 2 } }"
	      "{ id 2 function \"WidgetElementSetText\" values { { name \"element\" text \"title\" } { name \"text\" from 1 output \"button\" } } }");
	widget_handle_t widget = Spawn();
	Build();
	Click(20.0f, 90.0f);
	Update(0.1f);
	CHECK_EQ(TestsText(Value(widget, "title")->text), "no");
	Click(20.0f, 50.0f);
	Update(0.1f);
	CHECK_EQ(TestsText(Value(widget, "title")->text), "yes");
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "what a widget's blueprint was doing ends with it: destroyed by somebody while it waits, or by itself")
{
	Write("{ id 1 function \"OnWidgetAppear\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"0.1\" } } }"
	      "{ id 3 function \"WidgetDestroy\" next { 4 } } { id 4 function \"WidgetHide\" }");
	widget_handle_t first = Spawn();
	widget_handle_t second = Spawn();
	Update(0.05f);
	CHECK_EQ(blueprint_manager.run_count, 2u);
	WidgetManagerDestroy(widget_manager, first);
	Update(0.05f);
	CHECK_EQ(blueprint_manager.run_count, 1u);
	Update(0.1f);
	CHECK_FALSE(WidgetManagerIsAlive(widget_manager, second));
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK_EQ(Way(), "1 OnWidgetAppear > 1 OnWidgetAppear > 2 WaitSeconds > 3 WidgetDestroy");
	CHECK(BlueprintManagerLastError(&blueprint_manager, path, 0) == nullptr);
}

TEST_CASE_FIXTURE(tests_widget_blueprint_t, "a box about a widget in the blueprint of an actor: it is wrong, and running it says why")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WidgetHide\" }");
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
	REQUIRE(blueprint);
	char problem[SERIALIZER_ERROR_MAX];
	u32 node = 0;
	CHECK(BlueprintFindProblem(blueprint, TestsLevelStrings(), &node, problem));
	CHECK(TestsContains(problem, (char*)"\"Hide the widget\" is only for the blueprint of a widget"));
	Update(0.1f);
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, path, 2);
	REQUIRE(error);
	CHECK(TestsContains(error->text, (char*)"nobody that is a widget runs it"));
}

//////////////////////////
/// Animations

#define TESTS_WIDGET_ANIMATION_FILE      "engine_tests_widget_animation.tmp"
#define TESTS_WIDGET_ANIMATION_BLUEPRINT "engine_tests_widget_animation_blueprint.tmp"

/* With an animation: it fades in its element, and moves it from `distance` (40), an Input of its blueprint. */
struct tests_widget_animation_t : tests_widget_blueprint_t
{
	object_manager_t object_manager;
	tests_subsystem_scope_t object_scope;
	soft_asset_t animation;

	tests_widget_animation_t() :
		object_scope(Subsystem_ObjectManager, &object_manager)
	{
		ObjectManagerInit(&object_manager, 0, &g_engine->shared_data);
		assets.Add(AssetType_Blueprint, TESTS_WIDGET_ANIMATION_BLUEPRINT, "");
		animation = { assets.Add(AssetType_WidgetAnimation, TESTS_WIDGET_ANIMATION_FILE, "") };
		TestsWriteTextFile((char*)TESTS_WIDGET_ANIMATION_BLUEPRINT, "version 1 asset Blueprint { properties { { name \"distance\" type BlueprintProperty_Decimal text \"40\" b_input true } } nodes {"
		                   "{ id 1 function \"OnWidgetAnimation\" next { 2 } }"
		                   "{ id 2 function \"WidgetElementFade\" values { { name \"element\" from 1 output \"animation.element\" } { name \"to\" text \"1\" } { name \"seconds\" from 1 output \"animation.seconds\" } } }"
		                   "{ id 3 function \"OnWidgetAnimation\" next { 4 } }"
		                   "{ id 4 function \"WidgetElementMove\" values { { name \"element\" from 3 output \"animation.element\" } { name \"from_y\" from 5 } { name \"seconds\" from 3 output \"animation.seconds\" } } }"
		                   "{ id 5 function \"PropertyGetDecimal\" values { { name \"property\" text \"distance\" } } } } }");
		TestsWriteTextFile((char*)TESTS_WIDGET_ANIMATION_FILE, "version 1 asset WidgetAnimation { blueprint \"" TESTS_WIDGET_ANIMATION_BLUEPRINT "\" seconds 1 }");
	}

	~tests_widget_animation_t()
	{
		PlatformDeleteFile((char*)TESTS_WIDGET_ANIMATION_FILE);
		PlatformDeleteFile((char*)TESTS_WIDGET_ANIMATION_BLUEPRINT);
	}

	// The game's frame: the blueprints, then the widgets.
	void Frame(f32 dt)
	{
		Update(dt);
		ui.Begin();
		WidgetManagerProcess(widget_manager, &ui.ui, &camera, actor_manager, 1280, 720, 0.0f, dt);
		ui.End();
	}

	widget_t *It(widget_handle_t widget)
	{
		return WidgetManagerFindWidget(widget_manager, widget);
	}

	b32 Animate(widget_handle_t widget, const char *element, u32 what, f32 from, f32 to, f32 seconds)
	{
		return WidgetManagerAnimate(widget_manager, It(widget), element[0] ? NameFromText(TestsLevelStrings(), (char*)element) : NAME_NONE, what, from, to, seconds);
	}

	/** The box of an element this frame, 0 if it was not built. */
	ui_box_t *Box(widget_handle_t widget, u32 element)
	{
		u64 key = UIKeyFromString(UIKeyFromString(0, "###ui_root"), TestsFormat("###widget_%u_%u", widget.value & 0xFFFF, element).to_cstr());
		for(u32 idx = 0;
			idx < UI_MAX_BOXES;
			++idx)
		{
			ui_box_t *box = &ui.ui.boxes[idx];
			if(box->b_in_use && (box->key == key) && (box->last_frame_touched == ui.ui.frame_index))
			{
				return box;
			}
		}
		return 0;
	}
};

TEST_CASE_FIXTURE(tests_widget_animation_t, "an element goes from one number to another, slower at both ends, and stays there; another of the same goes on from where it is")
{
	widget_handle_t widget = Spawn();
	REQUIRE(Animate(widget, "life", WidgetAnimated_Value, 0.0f, 1.0f, 1.0f));
	REQUIRE(Animate(widget, "life", WidgetAnimated_X, 10.0f, 0.0f, 2.0f)); // two at once, each its time
	CHECK_EQ(Value(widget, "life")->value, 0.0f);
	CHECK_EQ(Value(widget, "life")->shift.x, 10.0f);
	Frame(0.25f);
	CHECK(Value(widget, "life")->value < 0.25f);
	Frame(0.25f);
	CHECK(Value(widget, "life")->value == doctest::Approx(0.5f));

	// It changes its mind halfway: no jump.
	REQUIRE(Animate(widget, "life", WidgetAnimated_Value, 1.0f, 0.0f, 1.0f));
	CHECK(Value(widget, "life")->value == doctest::Approx(0.5f));
	CHECK_EQ(It(widget)->motion_count, 2u);
	Frame(0.5f);
	CHECK(Value(widget, "life")->value == doctest::Approx(0.25f));
	Frame(0.6f);
	CHECK_EQ(Value(widget, "life")->value, 0.0f);
	CHECK_EQ(It(widget)->motion_count, 1u);
	Frame(0.6f);
	CHECK_EQ(Value(widget, "life")->shift.x, 0.0f);
	CHECK_EQ(It(widget)->motion_count, 0u);

	// At once; and what there is not.
	REQUIRE(Animate(widget, "", WidgetAnimated_Opacity, 1.0f, 0.5f, 0.0f));
	Frame(0.01f);
	CHECK(It(widget)->shift.transparency == doctest::Approx(0.5f));
	CHECK_FALSE(Animate(widget, "nobody", WidgetAnimated_X, 0.0f, 1.0f, 1.0f));
	CHECK_FALSE(Animate(widget, "", WidgetAnimated_Value, 0.0f, 1.0f, 1.0f));
	CHECK_EQ(It(widget)->motion_count, 0u);
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "as many at a time as fit; one of an element that its file has not any more ends")
{
	widget_handle_t widget = Spawn();
	const char *elements[] = { "title", "yes", "no", "life" };
	for(u32 idx = 0;
		idx < WIDGET_MOTIONS_MAX;
		++idx)
	{
		REQUIRE(Animate(widget, elements[idx / 2], (idx % 2) ? WidgetAnimated_X : WidgetAnimated_Y, 0.0f, 10.0f, 1.0f));
	}
	CHECK_FALSE(Animate(widget, "", WidgetAnimated_X, 0.0f, 10.0f, 1.0f));
	CHECK_EQ(It(widget)->shift.x, 0.0f);

	// The file is read again: the ones it has go on, over the same.
	Frame(0.5f);
	widget_manager->assets[It(widget)->asset].write_time = 0;
	TestsWriteTextFile((char*)TESTS_WIDGET_WITH_BLUEPRINT, "version 1 asset Widget { element { name \"new\" } element { name \"title\" } }");
	WidgetManagerReload(widget_manager);
	CHECK(Value(widget, "title")->shift.x == doctest::Approx(5.0f));
	Frame(0.1f);
	CHECK_EQ(It(widget)->motion_count, 2u);
	Frame(0.5f);
	CHECK_EQ(Value(widget, "title")->shift.x, 10.0f);
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "what is moved or faded: with what is in it, and the widgets inside; not seen at all, its buttons are not there")
{
	TestsWriteTextFile((char*)TESTS_WIDGET_WITH_BLUEPRINT, "version 1 asset Widget { width 200 height 100 "
	                   "element { name \"title\" type WidgetElement_Panel offsets { x0 0 y0 0 x1 100 y1 50 } color { r 1 g 1 b 1 a 1 } } "
	                   "element { name \"yes\" parent \"title\" type WidgetElement_Button offsets { x0 10 y0 10 x1 60 y1 30 } color { r 1 g 1 b 1 a 0.5 } text \"Yes\" } }");
	widget_handle_t widget = Spawn();
	widget_handle_t inside = Spawn(widget); // in "title"
	Frame(0.01f);
	REQUIRE(Box(widget, 1));
	CHECK_EQ(Box(widget, 1)->rect.x0, 20.0f); // twice its size
	u32 text_alpha = Box(widget, 1)->text_color >> 24;

	Animate(widget, "title", WidgetAnimated_X, 5.0f, 5.0f, 0.0f);
	Animate(widget, "title", WidgetAnimated_Opacity, 0.5f, 0.5f, 0.0f);
	Animate(widget, "", WidgetAnimated_Y, 3.0f, 3.0f, 0.0f);
	Frame(0.01f);
	CHECK_EQ(Box(widget, 0)->rect.x0, 10.0f);
	CHECK_EQ(Box(widget, 1)->rect.x0, 30.0f);
	CHECK_EQ(Box(widget, 1)->rect.y0, 26.0f);
	CHECK_EQ(Box(widget, 0)->background_color >> 24, 128u);
	CHECK_EQ(Box(widget, 1)->background_color >> 24, 64u);
	CHECK_EQ(Box(widget, 1)->text_color >> 24, (text_alpha + 1) / 2);
	REQUIRE(Box(inside, 1));
	CHECK_EQ(Box(inside, 1)->rect.x0, 30.0f);
	CHECK_EQ(Box(inside, 0)->background_color >> 24, 128u);

	Animate(widget, "title", WidgetAnimated_Opacity, 0.0f, 0.0f, 0.0f);
	Frame(0.01f);
	CHECK(Box(widget, 1) == nullptr);
	CHECK(Box(inside, 1) == nullptr);
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "an animation played by its widget: with what the box says, from the first frame, and it is waited for")
{
	Write(TestsFormat("{ id 1 function \"OnWidgetAppear\" next { 2 } }"
	                  "{ id 2 function \"WidgetAnimationPlay\" next { 3 } values { { name \"animation\" text \"%s\" } { name \"animation.element\" text \"yes\" }"
	                  " { name \"animation.distance\" text \"20\" } { name \"(wait)\" text \"true\" } } }"
	                  "{ id 3 function \"WidgetHide\" }", TESTS_WIDGET_ANIMATION_FILE).to_cstr());
	widget_handle_t widget = Spawn();
	widget_handle_t other = Spawn();
	WidgetManagerSetWidgetVisible(widget_manager, other, false);
	Frame(0.0f);
	CHECK(Box(widget, 1) == nullptr); // not seen yet, not even a frame as it is
	CHECK_EQ(Value(widget, "yes")->shift.y, 20.0f);
	Frame(0.5f);
	REQUIRE(Box(widget, 1));
	CHECK(Value(widget, "yes")->shift.y == doctest::Approx(10.0f));
	CHECK(Value(widget, "yes")->shift.transparency == doctest::Approx(0.5f));
	CHECK_EQ(It(widget)->shift.transparency, 0.0f);
	CHECK(It(widget)->b_visible);
	CHECK_EQ(It(other)->motion_count, 0u);
	Frame(0.6f);
	Frame(0.1f);
	Frame(0.1f);
	CHECK_EQ(Value(widget, "yes")->shift.y, 0.0f);
	CHECK_FALSE(It(widget)->b_visible);
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "from C++ an animation is made and played on a widget; it ends with it, and on none it says why")
{
	widget_handle_t widget = Spawn();
	Frame(0.01f);
	widget_animation_t *made = OBJECT_CREATE(&g_engine->shared_data, animation, WidgetAnimation);
	REQUIRE(made);
	WidgetAnimationPlay(&g_engine->shared_data, made, widget);
	CHECK_EQ(blueprint_manager.run_count, 2u);
	Frame(0.01f);
	CHECK(It(widget)->motion_count == 3); // opacity, x, y: of the whole widget
	CHECK(It(widget)->shift.y > 30.0f);
	WidgetManagerDestroy(widget_manager, widget);
	Frame(0.01f);
	Frame(0.01f);
	CHECK_EQ(blueprint_manager.run_count, 0u);

	made = OBJECT_CREATE(&g_engine->shared_data, animation, WidgetAnimation);
	WidgetAnimationPlay(&g_engine->shared_data, made, widget); // it is gone
	CHECK_EQ(blueprint_manager.run_count, 0u);
	widget = Spawn();
	WidgetAnimationPlay(&g_engine->shared_data, (widget_animation_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), animation, AssetType_WidgetAnimation), widget);
	CHECK_EQ(blueprint_manager.run_count, 0u); // the asset itself, of everybody
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "this widget, for the box that asks for one; an element that is not there does not stop the rest")
{
	Write(TestsFormat("{ id 1 function \"OnWidgetAppear\" next { 2 } }"
	                  "{ id 2 function \"WidgetAnimationPlay\" next { 3 } values { { name \"animation\" text \"%s\" } { name \"widget\" from 9 } { name \"animation.element\" text \"nobody\" } { name \"(wait)\" text \"true\" } } }"
	                  "{ id 3 function \"WidgetElementSetNumber\" next { 4 } values { { name \"element\" text \"title\" } { name \"number\" text \"-12\" } } }"
	                  "{ id 4 function \"WidgetElementSetText\" values { { name \"element\" text \"yes\" } } }"
	                  "{ id 9 function \"WidgetSelf\" }", TESTS_WIDGET_ANIMATION_FILE).to_cstr());
	widget_handle_t widget = Spawn();
	Frame(0.01f);
	name_t animation_path = NameFromText(TestsLevelStrings(), (char*)TESTS_WIDGET_ANIMATION_BLUEPRINT);
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, animation_path, 2);
	REQUIRE(error);
	CHECK(TestsContains(error->text, (char*)"\"nobody\""));
	Frame(0.01f);
	Frame(0.01f);
	CHECK_EQ(TestsText(Value(widget, "title")->text), "-12");
	CHECK(Value(widget, "yes")->b_text);
	CHECK_EQ(TestsText(Value(widget, "yes")->text), "");
}

TEST_CASE_FIXTURE(tests_widget_animation_t, "the four animations of the game and of a new project: they begin and end as they say")
{
	const char *names[] = { "fade_in", "fade_out", "slide_in", "slide_out" };
	const char *folders[] = { "../data/", "new" };
	for(u32 idx = 0;
		idx < ArrayCount(names) * ArrayCount(folders);
		++idx)
	{
		u32 which = idx % ArrayCount(names);
		CAPTURE(names[which]);
		CAPTURE(idx);
		char base[PLATFORM_MAX_PATH];
		text_format(base, sizeof(base), "%s", folders[0]);
		if(idx >= ArrayCount(names))
		{
			PathsJoin(base, sizeof(base), EditorContentDir(), (char*)"new_project/data/");
		}
		soft_asset_t blueprint = { assets.Add(AssetType_Blueprint, TestsFormat("%sblueprints/widget/%s.asset", base, names[which]).to_cstr(), "") };
		soft_asset_t file = { assets.Add(AssetType_WidgetAnimation, TestsFormat("%swidget_animations/%s.asset", base, names[which]).to_cstr(), "") };
		widget_handle_t widget = Spawn();
		widget_animation_t *made = OBJECT_CREATE(&g_engine->shared_data, file, WidgetAnimation);
		REQUIRE(made);
		CHECK_EQ(TestsText(EditorFileName(NameText(made->blueprint.path))), TestsFormat("%s.asset", names[which]));
		made->blueprint = blueprint;
		WidgetAnimationPlay(&g_engine->shared_data, made, widget);
		b32 b_out = (which % 2) == 1;
		b32 b_slide = (which >= 2);
		Frame(0.0f);
		CHECK_EQ(It(widget)->shift.transparency, b_out ? 0.0f : 1.0f);
		CHECK_EQ(It(widget)->shift.y, (b_slide && !b_out) ? 40.0f : 0.0f);
		Frame(0.2f);
		Frame(0.2f);
		Frame(0.2f);
		CHECK_EQ(It(widget)->shift.transparency, b_out ? 1.0f : 0.0f);
		CHECK_EQ(It(widget)->shift.y, (b_slide && b_out) ? 40.0f : 0.0f);
		CHECK_EQ(blueprint_manager.run_count, 0u);
		WidgetManagerDestroy(widget_manager, widget);
	}
}

TEST_SUITE_END();
