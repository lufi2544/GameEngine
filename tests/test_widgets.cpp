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
	return TestsArenaReset(&arena, Megabyte(1));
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

TEST_SUITE_END();
