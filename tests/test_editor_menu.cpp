/* editor_menu.h: the bar by itself, with a UI without window; what each item does is in tests/data/editor/menu.script. And the cook, as the
 * engine runs it (EngineCookGame), with other commands in the place of cook.sh. No GPU. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("editor_menu");

struct tests_editor_menu_t : tests_ui_t
{
	editor_menu_state_t state;
	editor_menu_asked_t asked;

	tests_editor_menu_t()
	{
		state = {};
		state.b_file = true;
		Step();
		Step();
	}

	void Step()
	{
		Begin();
		asked = EditorMenuBuild(&ui, input.window_width, &state);
		End();
	}

	ui_box_t *Find(const char *text)
	{
		return UIFindBoxByText(&ui, (char*)text, false, 0);
	}

	void MoveTo(const char *text)
	{
		ui_box_t *box = Find(text);
		REQUIRE(box);
		MoveMouse((box->rect.x0 + box->rect.x1) * 0.5f, (box->rect.y0 + box->rect.y1) * 0.5f);
		Step();
	}

	// What was asked for with it.
	editor_menu_asked_t Click(const char *text)
	{
		MoveTo(text);
		Press();
		Step();
		Release();
		Step();
		editor_menu_asked_t result = asked;
		Step();
		return result;
	}
};

TEST_CASE_FIXTURE(tests_editor_menu_t, "a menu opens with a click, its item is asked for once, and it closes")
{
	CHECK(Find("Save (Ctrl+S)") == nullptr);
	CHECK_EQ(Click("File").item, (u32)EditorMenuItem_None);
	REQUIRE(Find("Save (Ctrl+S)"));
	CHECK_EQ(Click("Save (Ctrl+S)").item, (u32)EditorMenuItem_Save);
	CHECK_EQ(asked.item, (u32)EditorMenuItem_None);
	CHECK(Find("Save (Ctrl+S)") == nullptr);
}

TEST_CASE_FIXTURE(tests_editor_menu_t, "with one open the mouse on another opens that one; its own title closes it")
{
	MoveTo("Edit");
	CHECK(Find("Undo (Ctrl+Z)") == nullptr); // only over it, nothing
	Click("File");
	MoveTo("Edit");
	Step();
	CHECK(Find("Undo (Ctrl+Z)"));
	CHECK(Find("Save (Ctrl+S)") == nullptr);
	Click("Edit");
	CHECK(Find("Undo (Ctrl+Z)") == nullptr);
}

TEST_CASE_FIXTURE(tests_editor_menu_t, "what cannot be asked for now is there and does nothing")
{
	state.b_file = false;
	Click("File");
	CHECK_EQ(Click("Save (Ctrl+S)").item, (u32)EditorMenuItem_None);
	CHECK(Find("Save (Ctrl+S)")); // still open

	// Cooking: neither another cook nor the game's code; and it says so.
	Click("File");
	state.b_cooking = true;
	Click("Actions");
	CHECK(Find("Cooking..."));
	CHECK_EQ(Click("Cook the game").item, (u32)EditorMenuItem_None);
	CHECK_EQ(Click("Build game (F10)").item, (u32)EditorMenuItem_None);
	CHECK_EQ(Click("Play (P)").item, (u32)EditorMenuItem_Play);

	// Playing: it is stopped here too, and there is no cook.
	state.b_cooking = false;
	state.b_playing = true;
	Click("Actions");
	CHECK(Find("Play (P)") == nullptr);
	CHECK_EQ(Click("Cook the game").item, (u32)EditorMenuItem_None);
	CHECK_EQ(Click("Stop (P)").item, (u32)EditorMenuItem_Play);
}

TEST_CASE_FIXTURE(tests_editor_menu_t, "Tools has the tools, but not the hidden ones")
{
	Click("Tools");
	CHECK(Find("Projects") == nullptr);
	editor_menu_asked_t tool = Click("Telemetry");
	CHECK_EQ(tool.item, (u32)EditorMenuItem_Tool);
	CHECK_EQ(tool.tool, (u32)EditorTool_Telemetry);
}

TEST_CASE("the cook runs in the background, one thing at a time, and it is known how it ended")
{
	TestsSharedData(); // it makes the engine of the tests
	engine_t *engine = g_tests_engine;
	game_build_t before = engine->game_build;
	engine->game_build = {};
	struct { const char *command; u32 result; } cooks[] =
	{
		{ TESTS_SHELL_EXIT_0, GameBuild_Succeeded },
		{ TESTS_SHELL_ECHO,   GameBuild_Failed }, // it ends with a 3
	};
	for(u32 idx = 0;
		idx < ArrayCount(cooks);
		++idx)
	{
		REQUIRE(EngineStartGameBuild(engine, true, (char*)cooks[idx].command));
		CHECK(engine->game_build.b_cook);
		CHECK_FALSE(EngineBuildGame(engine)); // not both
		CHECK(engine->game_build.b_cook);
		for(u32 tries = 0;
			(tries < 1000) && engine->game_build.process;
			++tries)
		{
			EngineUpdateGameBuild(engine);
			PlatformSleep(10.0);
		}
		REQUIRE(engine->game_build.process == nullptr);
		CHECK_EQ(engine->game_build.result, cooks[idx].result);
		CHECK_EQ(engine->game_build.finished_count, idx + 1);
	}

	// What it said is in its own file.
	char path[PLATFORM_MAX_PATH];
	EngineGameBuildOutputPath(&engine->game_build, path, sizeof(path));
	CHECK(TestsContains(path, (char*)GAME_COOK_OUTPUT_FILE));
	CHECK(TestsContains(TestsReadWholeFile(path).to_cstr(), (char*)"hello from "));
	PlatformDeleteFile(path);
	engine->game_build = before;
}

TEST_SUITE_END();

#endif // WITH_EDITOR
