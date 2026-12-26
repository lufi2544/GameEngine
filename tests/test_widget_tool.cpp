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

	/** Whether a box says this now. */
	b32 Says(const char *text)
	{
		for(u32 idx = 0;
			idx < UI_MAX_BOXES;
			++idx)
		{
			ui_box_t *box = &window.ui.boxes[idx];
			if(box->b_in_use && (box->last_frame_touched == window.ui.frame_index) && (box->text_length > 0) && (TestsText(box->text, box->text_length) == text))
			{
				return true;
			}
		}
		return false;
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

TEST_CASE_FIXTURE(tests_widget_tool_t, "the tree: add in the panel picked or by the side of what is, duplicate, delete with what is in it, up and down among brothers")
{
	tool->selected = Find("panel");
	u32 added = WidgetToolAddElement(tool, WidgetElement_Button);
	REQUIRE(added < tool->widget.element_count);
	CHECK_EQ(added, 2u); // after the panel and the title, in the panel
	CHECK(TestsText(NameText(tool->widget.elements[added].name)) == "button");
	CHECK(NameEquals(tool->widget.elements[added].parent, Element("panel")->name));
	CHECK(WidgetToolAddElement(tool, WidgetElement_Button) == 3u); // the button is picked now: by its side, not in it, and not over it
	CHECK(TestsText(NameText(tool->widget.elements[3].name)) == "button_2");
	CHECK(NameEquals(tool->widget.elements[3].parent, Element("panel")->name));
	CHECK_NE(tool->widget.elements[3].offsets.x0, tool->widget.elements[2].offsets.x0);
	CHECK_NE(tool->widget.elements[3].offsets.y0, tool->widget.elements[2].offsets.y0);
	CHECK_EQ(tool->widget.elements[3].offsets.x1 - tool->widget.elements[3].offsets.x0, tool->widget.elements[2].offsets.x1 - tool->widget.elements[2].offsets.x0);
	WidgetToolSetParent(tool, 3, 2); // the rest is with one in the other
	CHECK(tool->error[0] == 0);

	u32 copy = WidgetToolDuplicateElement(tool, Find("other"));
	REQUIRE(copy < tool->widget.element_count);
	CHECK(TestsText(NameText(tool->widget.elements[copy].name)) == "other_copy");
	CHECK_NE(tool->widget.elements[copy].offsets.x0, Element("other")->offsets.x0); // both are seen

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

TEST_CASE_FIXTURE(tests_widget_tool_t, "the first picture of a button: its size, its own colours and no text; what somebody chose stays, and the next ones change nothing")
{
	// A picture of 48 x 24.
	char *picture = (char*)"engine_tests_widget_tool_picture.png";
	SCRATCH_ARENA(&g_memory.transient);
	image_t image = {};
	image.width = 48;
	image.height = 24;
	image.pixels = push_array_zeroed(temp_arena, 48 * 24 * 4, u8);
	REQUIRE(ImageWritePNG(temp_arena, &image, picture));
	name_t texture = assets.Add(AssetType_Texture, "engine_tests_widget_tool_texture.asset", picture);

	tool->selected = Find("panel");
	u32 button = WidgetToolAddElement(tool, WidgetElement_Button);
	widget_element_t *it = &tool->widget.elements[button];
	WidgetToolSetTexture(tool, button, texture);
	CHECK(NameEquals(it->texture, texture));
	CHECK_EQ(it->offsets.x1 - it->offsets.x0, 48.0f);
	CHECK_EQ(it->offsets.y1 - it->offsets.y0, 24.0f);
	CHECK_EQ(it->color.r, 1.0f);
	CHECK(NameIsNone(it->text));

	// Another one in its place: as it is now.
	it->color.r = 0.5f;
	it->offsets.x1 += 10.0f;
	WidgetToolSetTexture(tool, button, NameFromText(TestsLevelStrings(), (char*)"another.asset"));
	CHECK_EQ(it->offsets.x1 - it->offsets.x0, 58.0f);
	CHECK_EQ(it->color.r, 0.5f);

	// With a size, a colour and a text of its own before the first one: they stay.
	u32 chosen = WidgetToolAddElement(tool, WidgetElement_Button);
	it = &tool->widget.elements[chosen];
	it->offsets.x1 += 10.0f;
	it->color.r = 0.9f;
	it->text = NameFromText(TestsLevelStrings(), (char*)"Go");
	WidgetToolSetTexture(tool, chosen, texture);
	CHECK_EQ(it->offsets.x1 - it->offsets.x0, 110.0f);
	CHECK_EQ(it->color.r, 0.9f);
	CHECK(TestsText(NameText(it->text)) == "Go");
	PlatformDeleteFile(picture);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "a widget inside: drawn as its file is, the first one as big as it is; never itself, nor one that this one is in; a double click opens it")
{
	char *in = (char*)"engine_tests_widget_tool_in.tmp";
	char *round = (char*)"engine_tests_widget_tool_round.tmp";
	TestsWriteTextFile(in, "version 1 asset Widget { width 40 height 20 element { name \"text\" type WidgetElement_Label offsets { x0 0 y0 0 x1 40 y1 20 } text \"Inside\" } }");
	TestsWriteTextFile(round, "version 1 asset Widget { width 40 height 20 element { name \"slot\" type WidgetElement_Widget widget \"" TESTS_WIDGET_TOOL_FILE "\" } }");
	name_t in_file = NameFromText(TestsLevelStrings(), in);

	tool->selected = Find("other");
	u32 slot = WidgetToolAddElement(tool, WidgetElement_Widget);
	REQUIRE_LT(slot, WIDGET_ELEMENTS_MAX);
	CHECK(WidgetToolSetInside(tool, slot, in_file));
	widget_element_t *it = &tool->widget.elements[slot];
	CHECK_EQ(it->offsets.x1 - it->offsets.x0, 40.0f);
	CHECK_EQ(it->offsets.y1 - it->offsets.y0, 20.0f);
	Frame();
	CHECK_EQ(tool->insides.count, 1u);

	// Itself, or one that has it: no, and the one there was stays.
	CHECK_FALSE(WidgetToolSetInside(tool, slot, tool->file));
	CHECK_FALSE(WidgetToolSetInside(tool, slot, NameFromText(TestsLevelStrings(), round)));
	CHECK(NameEquals(it->widget.path, in_file));

	// Its text is drawn in the canvas, and what is saved in its file is seen.
	Frame();
	CHECK(Says("Inside"));
	PlatformSleep(20);
	TestsWriteTextFile(in, "version 1 asset Widget { width 40 height 20 element { name \"text\" type WidgetElement_Label offsets { x0 0 y0 0 x1 40 y1 20 } text \"Again\" } }");
	Frame();
	CHECK(Says("Again"));

	// Twice on it: it is asked to be opened.
	ui_rect_t rect = tool->element_rects[slot];
	f32 x = (rect.x0 + rect.x1) * 0.5f;
	f32 y = (rect.y0 + rect.y1) * 0.5f;
	b32 b_asked = false;
	window.MoveMouse(x, y);
	Frame();
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		window.Press();
		Frame();
		window.Release();
		Frame();
		b_asked = b_asked || NameEquals(tool->open_asset.path, in_file);
	}
	CHECK(b_asked);
	CHECK_EQ(tool->selected, slot);
	PlatformDeleteFile(in);
	PlatformDeleteFile(round);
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

	// With something else that is not saved, all of it is: the blueprint reads the file. Not one with something wrong, that says so.
	tool->widget.blueprint = SOFT_ASSET_NONE;
	Element("panel")->offsets.x1 = 150.0f;
	Frame();
	char first[PLATFORM_MAX_PATH];
	text_format(first, sizeof(first), "%s", path);
	REQUIRE(WidgetToolAddBlueprint(tool));
	CHECK_FALSE(WidgetToolIsDirty(tool));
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
	CHECK_FALSE(WidgetToolIsDirty(tool)); // the blueprint finds it in the file

	// Another one, with the blueprint made: saved too.
	u32 second = WidgetToolAddElement(tool, WidgetElement_Button);
	REQUIRE(WidgetToolOpenButtonEvent(tool, second));
	CHECK(TestsContains(TestsReadTextFile((char*)TESTS_WIDGET_TOOL_FILE).to_cstr(), NameText(tool->widget.elements[second].name)));

	TestsWriteTextFile(path, TestsFormat("version 1 asset Blueprint { nodes { { id 1 function \"OnWidgetButton\" values { { name \"button\" text \"%s\" } } } } }", NameText(name)).to_cstr());
	REQUIRE(WidgetToolRename(tool, button, (char*)"accept", 6));
	CHECK(TestsContains(TestsReadTextFile(path).to_cstr(), NameText(name))); // not until it is saved
	REQUIRE(WidgetToolSave(tool));
	CHECK(TestsContains(TestsReadTextFile(path).to_cstr(), (char*)"text \"accept\""));
	CHECK_EQ(tool->rename_count, 0u);
	PlatformDeleteFile(path);
}

/* The same widget with a bar and a timeline of 1 second: the title comes down, the bar fills. */
struct tests_timeline_panel_t : tests_widget_tool_t
{
	tests_timeline_panel_t()
	{
		TestsWriteTextFile((char*)TESTS_WIDGET_TOOL_FILE, "version 1 asset Widget { width 200 height 100 "
		                   "element { name \"panel\" type WidgetElement_Panel offsets { x0 10 y0 10 x1 110 y1 60 } } "
		                   "element { name \"title\" parent \"panel\" type WidgetElement_Label offsets { x0 5 y0 5 x1 95 y1 20 } text \"Title\" } "
		                   "element { name \"life\" type WidgetElement_ProgressBar offsets { x0 10 y0 70 x1 110 y1 80 } value 0.5 } "
		                   "timeline { name \"open\" seconds 1 } timeline { name \"other\" seconds 1 } "
		                   "track { timeline \"open\" element \"title\" what WidgetAnimated_Y key_count 2 keys { { value -20 } { time 1 } } } "
		                   "track { timeline \"other\" element \"title\" what WidgetAnimated_X key_count 1 } "
		                   "track { timeline \"open\" element \"life\" what WidgetAnimated_Value key_count 2 keys { { } { time 0.5 value 1 } } } }");
		REQUIRE(WidgetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_WIDGET_TOOL_FILE)));
		Frame();
		Frame();
	}

	f32 X(f32 second)
	{
		return WidgetTimelineSecondToX(tool, second);
	}

	f32 Y(u32 row)
	{
		return tool->timelines.lanes.y0 + WIDGET_TIMELINE_RULER + WIDGET_TIMELINE_ROW * ((f32)row + 0.5f);
	}

	void ClickText(const char *text)
	{
		ui_box_t *box = TestsEditorFindUIBox(&window.ui, (char*)text, true);
		CAPTURE(text);
		REQUIRE(box);
		Click((box->rect.x0 + box->rect.x1) * 0.5f, (box->rect.y0 + box->rect.y1) * 0.5f);
		Frame();
	}

	widget_track_t *Track(u32 track)
	{
		return &tool->widget.tracks[track];
	}
};

TEST_CASE_FIXTURE(tests_timeline_panel_t, "the timelines: under the drawing; the second dragged and Play show the widget as it is then, and none of it is written")
{
	CHECK(tool->canvas_rect.y1 < tool->timelines.lanes.y0);
	CHECK_EQ(tool->timelines.timeline, 0u);
	f32 y = tool->timelines.lanes.y0 + 5.0f;
	Drag(X(0.0f), y, X(0.5f), y);
	CHECK(tool->timelines.b_seen);
	CHECK(tool->timelines.b_picked);
	CHECK_EQ(tool->selected, (u32)WIDGET_ELEMENTS_MAX);
	CHECK(tool->timelines.second == doctest::Approx(0.5f).epsilon(0.02));
	widget_moment_t moment;
	WidgetAssetMomentAt(&tool->widget, 0, 0.5f, &moment);
	CHECK_EQ(moment.shifts[Find("title")].y, -10.0f);
	CHECK_EQ(moment.values[Find("life")], 1.0f);
	CHECK_EQ(moment.shifts[Find("title")].x, 0.0f); // of the other timeline
	CHECK_FALSE(WidgetToolIsDirty(tool));

	// Played to its end, and there it stays.
	ClickText("Play");
	CHECK(tool->timelines.b_playing);
	for(u32 idx = 0;
		idx < 80;
		++idx)
	{
		Frame();
	}
	CHECK_FALSE(tool->timelines.b_playing);
	CHECK_EQ(tool->timelines.second, 1.0f);
	CHECK(tool->timelines.b_seen);

	// A click on the drawing: the widget as it is, what is there picked, and it does not move.
	ui_rect_t panel = tool->element_rects[Find("panel")];
	Drag(panel.x1 - 10.0f, panel.y1 - 10.0f, panel.x1 + 40.0f, panel.y1);
	CHECK_FALSE(tool->timelines.b_seen);
	CHECK_FALSE(tool->timelines.b_picked);
	CHECK_EQ(tool->selected, Find("panel"));
	CHECK_FALSE(WidgetToolIsDirty(tool));

	// Folded, the drawing has its room.
	f32 bottom = tool->canvas_rect.y1;
	ClickText("Fold");
	Frame();
	CHECK(tool->canvas_rect.y1 > bottom);
	ClickText("Unfold");
	Frame();
	CHECK_EQ(tool->canvas_rect.y1, bottom);
}

TEST_CASE_FIXTURE(tests_timeline_panel_t, "keys: picked and dragged between the ones around, a whole drag undone at once; made with a double click where the line is; deleted")
{
	// Its second line is the third track: the one in between is of the other timeline.
	Drag(X(0.5f), Y(1), X(0.7f), Y(1));
	CHECK_EQ(tool->timelines.track, 2u);
	CHECK_EQ(tool->timelines.key, 1u);
	CHECK(Track(2)->keys[1].time == doctest::Approx(0.7f).epsilon(0.02));
	CHECK(tool->timelines.second == Track(2)->keys[1].time); // seen where it is
	CHECK_EQ(tool->history.count, 2u);
	WidgetToolUndo(tool);
	CHECK_EQ(Track(2)->keys[1].time, 0.5f);
	Drag(X(0.5f), Y(1), X(0.0f) - 100.0f, Y(1));
	CHECK_EQ(Track(2)->keys[1].time, 0.01f); // not over the one before
	WidgetToolUndo(tool);

	// A key halfway: it says what the line said, nothing changes.
	window.input.time = 10.0;
	Click(X(0.5f), Y(0));
	window.input.time = 10.1;
	Click(X(0.5f), Y(0));
	REQUIRE_EQ(Track(0)->key_count, 3u);
	CHECK(Track(0)->keys[1].value == doctest::Approx(-10.0f).epsilon(0.02));
	CHECK_EQ(tool->timelines.key, 1u);
	CHECK(tool->error[0] == 0);

	// Backspace: the key, and with none picked the track. Never an element.
	SetKeyState(InputKey_Backspace, true);
	Frame();
	SetKeyState(InputKey_Backspace, false);
	Frame();
	CHECK_EQ(Track(0)->key_count, 2u);
	CHECK_EQ(tool->widget.element_count, 3u);
	SetKeyState(InputKey_Backspace, true);
	Frame();
	SetKeyState(InputKey_Backspace, false);
	Frame();
	CHECK_EQ(tool->widget.track_count, 2u);
	CHECK_EQ(tool->widget.element_count, 3u);
	REQUIRE(WidgetToolSave(tool));
}

TEST_CASE_FIXTURE(tests_timeline_panel_t, "tracks: a new one says what its element is now, only what can move and is not moved yet; its keys are as many as fit")
{
	u32 made = WidgetTimelineAddTrack(tool, Find("title"));
	REQUIRE(made < WIDGET_TRACKS_MAX);
	CHECK_EQ(Track(made)->what, WidgetAnimated_Opacity);
	CHECK_EQ(Track(made)->keys[0].value, 0.0f); // it appears: Play shows something already
	CHECK_EQ(Track(made)->keys[1].value, 1.0f);
	CHECK_EQ(Track(made)->keys[1].time, 1.0f);
	CHECK_FALSE(WidgetTimelineSetWhat(tool, made, WidgetAnimated_Y));     // the first track moves it
	CHECK_FALSE(WidgetTimelineSetWhat(tool, made, WidgetAnimated_Value)); // it is not a bar
	CHECK(WidgetTimelineSetWhat(tool, made, WidgetAnimated_X));
	CHECK_EQ(Track(made)->keys[0].value, 0.0f);
	CHECK(WidgetTimelineAddTrack(tool, Find("title")) < WIDGET_TRACKS_MAX);
	CHECK_EQ(WidgetTimelineAddTrack(tool, Find("title")), (u32)WIDGET_TRACKS_MAX); // all of it moves
	REQUIRE(WidgetTimelineAddTrack(tool, WIDGET_ELEMENTS_MAX) < WIDGET_TRACKS_MAX);  // the whole widget
	for(u32 idx = 0;
		idx < WIDGET_KEYS_MAX - 2;
		++idx)
	{
		CHECK(WidgetTimelineAddKey(tool, made, 0.1f * (f32)(idx + 1)));
	}
	CHECK_FALSE(WidgetTimelineAddKey(tool, made, 0.95f));
	CHECK(WidgetTimelineAddKey(tool, made, 0.1f)); // it is there: picked
	CHECK_EQ(tool->timelines.key, 1u);
	WidgetToolCheck(tool);
	CHECK_EQ(TestsText(tool->error), "");
}

TEST_CASE_FIXTURE(tests_timeline_panel_t, "a timeline is made, called another way and deleted with its tracks; it does not last less than its keys")
{
	ClickText("+ New");
	CHECK_EQ(tool->widget.timeline_count, 3u);
	CHECK_EQ(tool->timelines.timeline, 2u);
	CHECK_EQ(TestsText(NameText(tool->widget.timelines[2].name)), "timeline");
	CHECK_FALSE(WidgetTimelineRename(tool, 2, (char*)"open", 4));
	CHECK_FALSE(WidgetTimelineRename(tool, 2, (char*)"", 0));
	CHECK(WidgetTimelineRename(tool, 0, (char*)"enter", 5));
	CHECK_EQ(TestsText(NameText(Track(0)->timeline)), "enter");
	CHECK_EQ(tool->rename_count, 1u);
	CHECK(tool->renames[0].b_timeline);
	WidgetTimelineSetSeconds(tool, 0, 0.2f);
	CHECK_EQ(tool->widget.timelines[0].seconds, 1.0f); // its last key
	WidgetTimelineSetSeconds(tool, 0, 2.0f);
	CHECK_EQ(tool->widget.timelines[0].seconds, 2.0f);
	WidgetTimelineDelete(tool, 0);
	CHECK_EQ(tool->widget.timeline_count, 2u);
	CHECK_EQ(tool->widget.track_count, 1u); // the one of the other
	WidgetToolCheck(tool);
	CHECK_EQ(TestsText(tool->error), "");
	Frame();
	WidgetToolUndo(tool);
	CHECK_EQ(tool->widget.track_count, 3u);
}

TEST_CASE_FIXTURE(tests_timeline_panel_t, "an element with another name keeps its tracks; deleted, with what is in it, they go")
{
	REQUIRE(WidgetToolRename(tool, Find("title"), (char*)"head", 4));
	CHECK_EQ(TestsText(NameText(Track(0)->element)), "head");
	CHECK(tool->error[0] == 0);
	WidgetToolDeleteElement(tool, Find("panel")); // the title is in it
	CHECK_EQ(tool->widget.track_count, 1u);
	CHECK_EQ(TestsText(NameText(Track(0)->element)), "life");
	CHECK(tool->error[0] == 0);
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "a widget with a blueprint is opened, and saved, with it")
{
	TestsWriteTextFile((char*)TESTS_WIDGET_TOOL_FILE, "version 1 asset Widget { blueprint \"../data/blueprints/some.asset\" element { name \"panel\" } }");
	REQUIRE(WidgetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_WIDGET_TOOL_FILE)));
	CHECK_EQ(TestsText(NameText(tool->widget.blueprint.path)), "../data/blueprints/some.asset");
	Element("panel")->offsets.x1 = 50.0f;
	REQUIRE(WidgetToolSave(tool));
	CHECK(TestsContains(TestsReadTextFile(TESTS_WIDGET_TOOL_FILE).to_cstr(), (char*)"some.asset"));
}

TEST_CASE_FIXTURE(tests_widget_tool_t, "without timelines: only the button that makes the first one")
{
	Click(tool->canvas_rect.x0 + 40.0f, tool->canvas_rect.y1 + WIDGET_TOOL_MARGIN + 14.0f); // + New timeline
	Frame();
	CHECK_EQ(tool->widget.timeline_count, 1u);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Play", true));
	Frame();
	WidgetToolUndo(tool);
	Frame();
	CHECK_EQ(tool->widget.timeline_count, 0u);
	CHECK_EQ(tool->timelines.timeline, (u32)WIDGET_TIMELINES_MAX);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
