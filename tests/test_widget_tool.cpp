/* widget_tool.h: a widget edited with a simulated mouse and with its functions: picked on the canvas, moved and resized in design
 * pixels, its tree changed (add, duplicate, delete, up, down, another parent) keeping where things are, renamed, undone and saved.
 * No GPU. The widget is 200 x 100 design pixels: the canvas shows it at 4. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("widget_tool");

#define TESTS_WIDGET_TOOL_FILE "engine_tests_widget_tool.tmp"

// Out of the order of the tree on purpose: the title (in the panel) after the other panel.
#define TESTS_WIDGET_TOOL_TEXT \
	"version 1 asset Widget { width 200 height 100 " \
	"element { name \"panel\" type WidgetElement_Panel offsets { x0 10 y0 10 x1 110 y1 60 } } " \
	"element { name \"other\" type WidgetElement_Panel anchors { min_x 1 min_y 1 max_x 1 max_y 1 } offsets { x0 -50 y0 -30 x1 -10 y1 -10 } } " \
	"element { name \"title\" parent \"panel\" type WidgetElement_Label offsets { x0 5 y0 5 x1 95 y1 20 } text \"Title\" } }"

struct tests_widget_tool_t
{
	tests_assets_scope_t assets; // its own registry and asset manager (pictures: none here)
	tests_ui_t window;
	widget_tool_t *tool;

	tests_widget_tool_t()
	{
		static widget_tool_t static_tool;
		static u8 history[WIDGET_TOOL_MEMORY + 64];
		arena_t memory = {};
		memory.data = history;
		memory.size = sizeof(history);
		tool = &static_tool;
		WidgetToolInit(tool, &memory, TestsSharedData());
		window.input.window_width = 1600.0f;
		window.input.window_height = 900.0f;
		InputReleaseAll();
		InputBeginFrame();
		TestsWriteTextFile((char*)TESTS_WIDGET_TOOL_FILE, (char*)TESTS_WIDGET_TOOL_TEXT);
		REQUIRE(WidgetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_WIDGET_TOOL_FILE)));
		Frame();
		Frame();
	}

	~tests_widget_tool_t()
	{
		InputReleaseAll();
		InputBeginFrame();
		PlatformDeleteFile((char*)TESTS_WIDGET_TOOL_FILE);
	}

	void Frame()
	{
		UIDrawClear(&g_tests_ui_draw);
		WidgetToolUpdate(tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, &window.font, 0.016f);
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

	u32 Find(const char *name)
	{
		return WidgetAssetFindElement(&tool->widget, (char*)name, cstr_size((char*)name));
	}

	widget_element_t *Element(const char *name)
	{
		u32 idx = Find(name);
		REQUIRE(idx < tool->widget.element_count);
		return &tool->widget.elements[idx];
	}

	ui_rect_t Design(const char *name)
	{
		ui_rect_t rects[WIDGET_ELEMENTS_MAX];
		WidgetAssetLayout(&tool->widget, ui_rect_t{ 0.0f, 0.0f, tool->widget.width, tool->widget.height }, 1.0f, rects);
		return rects[Find(name)];
	}
};

TEST_CASE_FIXTURE(tests_widget_tool_t, "open: the elements in the order of the tree, the first one picked, drawn at a whole scale")
{
	REQUIRE_EQ(tool->widget.element_count, 3u);
	CHECK_EQ(Find("panel"), 0u);
	CHECK_EQ(Find("title"), 1u); // right after its parent
	CHECK_EQ(Find("other"), 2u);
	CHECK_EQ(tool->selected, 0u);
	CHECK_EQ(tool->scale, 4.0f);
	CHECK(tool->error[0] == 0);
	CHECK_FALSE(WidgetToolIsDirty(tool));
	ui_rect_t panel = tool->element_rects[Find("panel")];
	CHECK_EQ(panel.x1 - panel.x0, 400.0f); // 100 design pixels at 4
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "the canvas: a click picks what is on top under the mouse; dragging moves it in design pixels, Ctrl in steps")
{
	ui_rect_t title = tool->element_rects[Find("title")];
	Click(title.x0 + 10.0f, title.y0 + 10.0f);
	CHECK_EQ(tool->selected, Find("title")); // over the panel: the title is drawn on top

	ui_rect_t panel = tool->element_rects[Find("panel")];
	Click(panel.x1 - 10.0f, panel.y1 - 10.0f); // the panel where the title is not
	REQUIRE_EQ(tool->selected, Find("panel"));
	panel = tool->element_rects[Find("panel")];
	Drag(panel.x0 + 200.0f, panel.y0 + 100.0f, panel.x0 + 241.0f, panel.y0 + 118.0f); // 41 x 18 pixels: 10.25 x 4.5 design
	widget_element_t *element = Element("panel");
	CHECK_EQ(element->offsets.x0, 20.0f); // whole design pixels
	CHECK_EQ(element->offsets.x1, 120.0f);
	CHECK_EQ(element->offsets.y0, 15.0f);  // 14.5 rounds up
	CHECK_EQ(element->offsets.y1, 65.0f);
	CHECK(WidgetToolIsDirty(tool));
	CHECK_EQ(tool->history.count, 2u); // the whole drag: one change

	SetKeyState(InputKey_Ctrl, true);
	window.input.b_ctrl = true;
	panel = tool->element_rects[Find("panel")];
	Drag(panel.x0 + 200.0f, panel.y0 + 100.0f, panel.x0 + 205.0f, panel.y0 + 100.0f); // 1.25 design: Ctrl snaps the corner to 4
	window.input.b_ctrl = false;
	SetKeyState(InputKey_Ctrl, false);
	CHECK_EQ(element->offsets.x0, 20.0f);
	CHECK_EQ(element->offsets.x1, 120.0f);

	Click(tool->canvas_rect.x0 + 2.0f, tool->canvas_rect.y0 + 2.0f); // nothing there
	CHECK_EQ(tool->selected, (u32)WIDGET_ELEMENTS_MAX);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "a corner of the one picked resizes it: those two sides follow the mouse")
{
	ui_rect_t panel = tool->element_rects[Find("panel")];
	Drag(panel.x1, panel.y1, panel.x1 + 40.0f, panel.y1 - 20.0f);
	widget_element_t *element = Element("panel");
	CHECK_EQ(element->offsets.x0, 10.0f);
	CHECK_EQ(element->offsets.y0, 10.0f);
	CHECK_EQ(element->offsets.x1, 120.0f);
	CHECK_EQ(element->offsets.y1, 55.0f);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "the tree: add in the one picked, duplicate, delete with what is in it, up and down among brothers")
{
	tool->selected = Find("panel");
	u32 added = WidgetToolAddElement(tool, WidgetElement_Button);
	REQUIRE(added < tool->widget.element_count);
	CHECK_EQ(added, 2u); // after the panel and the title, in the panel
	CHECK(TestsText(NameText(tool->widget.elements[added].name)) == "button");
	CHECK(NameEquals(tool->widget.elements[added].parent, Element("panel")->name));
	CHECK(WidgetToolAddElement(tool, WidgetElement_Button) == 3u); // in the button now: it is the one picked
	CHECK(TestsText(NameText(tool->widget.elements[3].name)) == "button_2");
	CHECK(tool->error[0] == 0);

	u32 copy = WidgetToolDuplicateElement(tool, Find("other"));
	REQUIRE(copy < tool->widget.element_count);
	CHECK(TestsText(NameText(tool->widget.elements[copy].name)) == "other_copy");

	// Up: the title goes before its brother the button (and what is in it).
	tool->selected = Find("button");
	CHECK(WidgetToolMoveElement(tool, Find("button"), true));
	CHECK_EQ(Find("button"), 1u);
	CHECK_EQ(Find("button_2"), 2u); // with it
	CHECK_EQ(Find("title"), 3u);
	CHECK_FALSE(WidgetToolMoveElement(tool, Find("button"), true)); // first in its parent
	CHECK(WidgetToolMoveElement(tool, Find("button"), false));
	CHECK_EQ(Find("title"), 1u);
	CHECK(tool->error[0] == 0);

	Frame(); // a change of its own: the frame records it, as when it comes from the UI
	WidgetToolDeleteElement(tool, Find("panel"));
	CHECK_EQ(tool->widget.element_count, 2u); // the panel, the title and the two buttons went
	CHECK_EQ(Find("title"), (u32)WIDGET_ELEMENTS_MAX);
	CHECK(tool->error[0] == 0);

	WidgetToolUndo(tool);
	CHECK_EQ(tool->widget.element_count, 6u);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "another parent, or another preset of anchors: the element stays where it is")
{
	ui_rect_t before = Design("title");
	REQUIRE(WidgetToolSetParent(tool, Find("title"), Find("other")));
	CHECK(NameEquals(Element("title")->parent, Element("other")->name));
	CHECK(Find("title") > Find("other"));
	CHECK(tool->error[0] == 0);
	ui_rect_t after = Design("title");
	CHECK_UI_RECT(after, before.x0, before.y0, before.x1, before.y1);

	CHECK_FALSE(WidgetToolSetParent(tool, Find("other"), Find("title"))); // into what is in it

	REQUIRE(WidgetToolSetParent(tool, Find("title"), WIDGET_ELEMENTS_MAX)); // on the widget's area
	CHECK(NameIsNone(Element("title")->parent));
	after = Design("title");
	CHECK_UI_RECT(after, before.x0, before.y0, before.x1, before.y1);

	WidgetToolSetAnchors(tool, Find("title"), widget_anchors_t{ 0.5f, 0.5f, 0.5f, 0.5f });
	CHECK_EQ(Element("title")->anchors.min_x, 0.5f);
	after = Design("title");
	CHECK_UI_RECT(after, before.x0, before.y0, before.x1, before.y1);
	WidgetToolSetAnchors(tool, Find("title"), widget_anchors_t{ 0.0f, 0.0f, 1.0f, 1.0f });
	after = Design("title");
	CHECK_UI_RECT(after, before.x0, before.y0, before.x1, before.y1);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "rename: what is in it follows; a name that is taken or empty is not")
{
	REQUIRE(WidgetToolRename(tool, Find("panel"), (char*)"frame", 5));
	CHECK(TestsText(NameText(Element("title")->parent)) == "frame");
	CHECK(tool->error[0] == 0);
	CHECK_FALSE(WidgetToolRename(tool, Find("frame"), (char*)"other", 5));
	CHECK_FALSE(WidgetToolRename(tool, Find("frame"), (char*)"", 0));
	CHECK(Find("frame") < tool->widget.element_count);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "save: written as it is, read back the same; something wrong is not saved; a new one never over another")
{
	widget_element_t *panel = Element("panel");
	panel->offsets.x1 = 150.0f;
	REQUIRE(WidgetToolSave(tool));
	CHECK_FALSE(WidgetToolIsDirty(tool));
	static widget_asset_t read;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(TestsSharedData(), (char*)TESTS_WIDGET_TOOL_FILE, &read, error));
	CHECK(WidgetAssetEqual(&read, &tool->widget));

	panel->name = NAME_NONE; // nameless: what is wrong is said, and it is not saved
	Frame();
	CHECK(tool->error[0] != 0);
	CHECK_FALSE(WidgetToolSave(tool));

	CHECK_FALSE(EditorNoticeMayClose(&tool->notice, WidgetToolIsDirty(tool))); // unsaved: the first time it warns
	CHECK(EditorNoticeMayClose(&tool->notice, WidgetToolIsDirty(tool)));
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "add blueprint: by its side, beginning when the widget appears, saved in the widget and asked to be opened; undo takes it off")
{
	REQUIRE(WidgetToolAddBlueprint(tool));
	char *path = NameText(tool->widget.blueprint.path);
	CHECK(TestsContains(path, (char*)"engine_tests_widget_tool"));
	CHECK(TestsContains(path, (char*)"_blueprint"));
	CHECK(NameEquals(tool->open_asset.path, tool->widget.blueprint.path));
	CHECK(TestsContains(TestsReadTextFile(path).to_cstr(), (char*)"OnWidgetAppear"));
	CHECK_FALSE(WidgetToolIsDirty(tool));
	static widget_asset_t read;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(TestsSharedData(), (char*)TESTS_WIDGET_TOOL_FILE, &read, error));
	CHECK(NameEquals(read.blueprint.path, tool->widget.blueprint.path));

	WidgetToolUndo(tool);
	CHECK(NameIsNone(tool->widget.blueprint.path));
	CHECK(WidgetToolIsDirty(tool));
	WidgetToolRedo(tool);
	CHECK_FALSE(WidgetToolIsDirty(tool));
	Frame(); // what it asked for was for that frame
	CHECK(NameIsNone(tool->open_asset.path));

	// With something else that is not saved, the widget is not either.
	tool->widget.blueprint = SOFT_ASSET_NONE;
	Element("panel")->offsets.x1 = 150.0f;
	Frame();
	char first[PLATFORM_MAX_PATH];
	text_format(first, sizeof(first), "%s", path);
	REQUIRE(WidgetToolAddBlueprint(tool));
	CHECK(WidgetToolIsDirty(tool));
	CHECK_FALSE(cstr_compare(NameText(tool->widget.blueprint.path), first)); // never over another one
	PlatformDeleteFile(first);
	PlatformDeleteFile(NameText(tool->widget.blueprint.path));
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "the event of a button: its blueprint is asked for at that button, made if there is none; another name goes to it with the save")
{
	CHECK_FALSE(WidgetToolOpenButtonEvent(tool, Find("panel"))); // it is not a button
	u32 button = WidgetToolAddElement(tool, WidgetElement_Button);
	REQUIRE(button < tool->widget.element_count);
	name_t name = tool->widget.elements[button].name;
	REQUIRE(WidgetToolOpenButtonEvent(tool, button));
	char *path = NameText(tool->widget.blueprint.path);
	CHECK(NameEquals(tool->open_asset.path, tool->widget.blueprint.path));
	CHECK(NameEquals(tool->open_asset.button, name));
	REQUIRE(WidgetToolSave(tool));

	TestsWriteTextFile(path, TestsFormat("version 1 asset Blueprint { nodes { { id 1 function \"OnWidgetButton\" values { { name \"button\" text \"%s\" } } } } }", NameText(name)).to_cstr());
	REQUIRE(WidgetToolRename(tool, button, (char*)"accept", 6));
	CHECK(TestsContains(TestsReadTextFile(path).to_cstr(), NameText(name))); // not until it is saved
	REQUIRE(WidgetToolSave(tool));
	CHECK(TestsContains(TestsReadTextFile(path).to_cstr(), (char*)"text \"accept\""));
	CHECK_EQ(tool->rename_count, 0u);
	PlatformDeleteFile(path);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
