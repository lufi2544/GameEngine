/* project_selector.h: its window, with a simulated mouse. What it does to the projects is in test_project.cpp. */

TEST_SUITE_BEGIN("project_selector");

/** The selector with memory of its own, and its frames. */
struct tests_project_selector_t : tests_new_projects_t
{
	tests_ui_t resources;
	project_selector_t selector;

	tests_project_selector_t()
	{
		static arena_t list = push_arena(&g_memory.permanent, PROJECT_SELECTOR_LIST_MEMORY + Kilobyte(1));
		static arena_t strings = push_arena(&g_memory.permanent, PROJECT_STRINGS_MEMORY);
		ProjectSelectorInit(&selector, &list, &strings);
		InputReleaseAll();
		InputBeginFrame();
		Frame();
	}

	void Frame()
	{
		UIDrawClear(&g_tests_ui_draw);
		ProjectSelectorUpdate(&selector, &resources.ui, &resources.input, &g_tests_ui_draw, &resources.font, 0.016f);
		CHECK_FALSE(g_tests_ui_draw.b_full);
		resources.input.b_left_pressed = false;
		resources.input.b_left_released = false;
		resources.input.b_enter_pressed = false;
		resources.input.b_escape_pressed = false;
		resources.input.text = 0;
		resources.input.text_count = 0;
	}

	ui_box_t* Find(const char *text)
	{
		return TestsEditorFindUIBox(&resources.ui, (char*)text, true);
	}

	// Presses and lets go on what says this. open_folder is of the last frame: the one of the click.
	void Click(const char *text)
	{
		CAPTURE(text);
		ui_box_t *box = Find(text);
		REQUIRE(box);
		resources.MoveMouse(box->rect.x0 + 5.0f, box->rect.y0 + 5.0f);
		Frame();
		resources.Press();
		Frame();
		resources.Release();
		Frame();
	}

	void Type(const char *text)
	{
		resources.Type((char*)text);
		Frame();
	}

	b32 Shows(const char *text)
	{
		return UIFindBoxByText(&resources.ui, (char*)text, false, 0) != 0;
	}

	u32 IndexOf(const char *folder)
	{
		for(u32 idx = 0;
			idx < selector.count;
			++idx)
		{
			if(cstr_compare(selector.projects[idx].folder, (char*)folder))
			{
				return idx;
			}
		}
		return selector.count;
	}
};

TEST_CASE_FIXTURE(tests_project_selector_t, "New project: its name is typed, Enter makes it and it is the picked one; Open asks for it once")
{
	u32 before = selector.count;
	Click("New project...");
	Frame();
	Type(TESTS_PROJECT_NAME);
	Frame();
	CHECK(Shows("Its folder: projects/" TESTS_PROJECT_FOLDER));
	CHECK(selector.count == before); // nothing yet
	resources.input.b_enter_pressed = true;
	Frame();
	Frame();
	REQUIRE(selector.count == before + 1);
	CHECK_EQ(selector.picked, IndexOf(TESTS_PROJECT_FOLDER));
	CHECK_EQ(selector.ask, (u32)ProjectSelectorAsk_None);
	CHECK(Shows(TESTS_PROJECT_NAME));

	Click("Open");
	CHECK(TestsText(selector.open_folder) == TESTS_PROJECT_FOLDER);
	Frame();
	CHECK(selector.open_folder[0] == 0);
	resources.input.b_enter_pressed = true;
	Frame();
	CHECK(TestsText(selector.open_folder) == TESTS_PROJECT_FOLDER);
}

TEST_CASE_FIXTURE(tests_project_selector_t, "what cannot be made is said and is still asked; Escape leaves it")
{
	u32 before = selector.count;
	Click("New project...");
	Frame();
	Type("ProjectPhoenix");
	resources.input.b_enter_pressed = true;
	Frame();
	CHECK_EQ(selector.count, before);
	CHECK_EQ(selector.ask, (u32)ProjectSelectorAsk_New);
	CHECK(TestsContains(selector.notice.text, "There is already a projects/projectphoenix"));
	resources.input.b_escape_pressed = true;
	Frame();
	resources.input.b_escape_pressed = true; // the first one may only leave the field
	Frame();
	CHECK_EQ(selector.ask, (u32)ProjectSelectorAsk_None);
}

TEST_CASE_FIXTURE(tests_project_selector_t, "Rename: starts with the name it has, and it is still the picked one")
{
	project_t project;
	REQUIRE(ProjectCreate(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NAME));
	ProjectSelectorFind(&selector, (char*)TESTS_PROJECT_FOLDER);
	Frame();
	Click("Rename...");
	Frame();
	CHECK(TestsText(selector.name) == TESTS_PROJECT_NAME);
	text_format(selector.name, sizeof(selector.name), "%s", TESTS_PROJECT_OTHER_NAME);
	ProjectSelectorDoAsked(&selector);
	Frame();
	CHECK_EQ(IndexOf(TESTS_PROJECT_FOLDER), selector.count);
	CHECK_EQ(selector.picked, IndexOf(TESTS_PROJECT_OTHER_FOLDER));
	CHECK(Shows(TESTS_PROJECT_OTHER_NAME));
}

TEST_CASE_FIXTURE(tests_project_selector_t, "one that does not read is in the list with why, and it does not open")
{
	char folder[PLATFORM_MAX_PATH];
	REQUIRE(PathsJoin(folder, sizeof(folder), ProjectsDir(), (char*)TESTS_PROJECT_FOLDER));
	REQUIRE(PlatformCreateDirectory(folder));
	TestsWriteTextFile(TestsProjectPath(TESTS_PROJECT_FOLDER, "a" PROJECT_FILE_EXTENSION).to_cstr(), (char*)"version 9 project { }");
	ProjectSelectorFind(&selector, (char*)TESTS_PROJECT_FOLDER);
	Frame();
	CHECK_EQ(selector.picked, IndexOf(TESTS_PROJECT_FOLDER));
	resources.input.b_enter_pressed = true;
	Frame();
	CHECK(selector.open_folder[0] == 0);
	CHECK(TestsContains(selector.notice.text, "cannot be opened"));
}

TEST_CASE("the selector is a tool that the Tools list does not show")
{
	editor_tool_desc_t *desc = EditorToolDesc(EditorTool_Projects);
	REQUIRE(desc);
	CHECK(desc->b_hidden);
	CHECK_FALSE(EditorToolDesc(EditorTool_Telemetry)->b_hidden);
}

TEST_SUITE_END();
