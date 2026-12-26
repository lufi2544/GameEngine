/* editor_script.h: how a script is read, and the real editor following one (bin/editor, minimized). */
#if WITH_EDITOR

TEST_SUITE_BEGIN("editor_script");

/** Reads this script (a copy: it is cut in words). */
static editor_script_t*
TestsReadScript(const char *text, b32 *b_ok)
{
	TestsInitEngineMemory();
	static editor_script_t script;
	script = {};
	text_format(script.text, sizeof(script.text), "%s", (char*)text);
	*b_ok = EditorScriptRead(&script, script.text);
	return &script;
}

TEST_CASE("a script: a command per line, words or quotes, comments and empty lines")
{
	b32 b_ok = false;
	editor_script_t *script = TestsReadScript("# a comment\n\nclick \"Save (Ctrl+S)\"  # another\r\n\twait 12\n"
	                                          "expect tab ../data/a.asset window 1\nkey Ctrl+Shift+Z", &b_ok);
	REQUIRE(b_ok);
	REQUIRE(script->command_count == 4);
	CHECK(TestsText(script->commands[0].arguments[0]) == "Save (Ctrl+S)");
	CHECK_EQ(script->commands[0].line, 3u);
	CHECK_EQ(script->commands[1].numbers[0], 12);
	CHECK_EQ(script->commands[1].line, 4u);
	CHECK(TestsText(script->commands[2].arguments[0]) == "../data/a.asset");
	CHECK_EQ(script->commands[2].numbers[2], 1);
	CHECK(TestsText(script->commands[3].arguments[0]) == "Ctrl+Shift+Z");
}

TEST_CASE("a script badly written says the line and why")
{
	struct { const char *text; const char *reason; } cases[] =
	{
		{ "wait 1\njump 3", "line 2: there is no command \"jump\"" },
		{ "expect nothing", "line 1: there is no command \"expect nothing\"" },
		{ "expect", "line 1: there is no command \"expect \"" },
		{ "click", "line 1: click: something is missing" },
		{ "click \"Save", "line 1: click: its quotes do not close" },
		{ "wait soon", "line 1: wait: \"soon\" is not a number" },
		{ "key Ctrl+Hola", "line 1: key: \"Ctrl+Hola\" is not a key" },
		{ "expect tab a.asset in 1", "line 1: expect tab: \"in\" is not the word window" },
		{ "drag_tab a.asset 10", "line 1: drag_tab: something is missing" },
		{ "wait 1 2", "line 1: wait: there is something more after it" },
		{ "# nothing", "it has no commands" },
	};
	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		b32 b_ok = true;
		editor_script_t *script = TestsReadScript(cases[idx].text, &b_ok);
		CHECK_FALSE(b_ok);
		CHECK(TestsText(script->reason) == cases[idx].reason);
	}
}

TEST_SUITE_END();

// Only with "run_tests editor": they open the editor, and nothing but the editor breaks them.
TEST_SUITE_BEGIN("editor_live");

#define TESTS_SCRIPT_FILE   "engine_tests_script.tmp"
#define TESTS_SCRIPT_CONFIG "engine_tests_script_config.tmp"
#define TESTS_SCRIPTS       "../../../tests/data/editor/"
#define TESTS_SCRIPT_LEVEL  "--level ../data/levels/test_alley.level"

/** The editor following the script of this file, at 240 frames per second: a script is counted in frames, and at 60 it would take four times
 * as long. Returns what it says when it fails ("tab_to_window.script:3: expect..."), or its exit code if it says nothing. Empty: all done. */
static string_t
TestsRunScriptFile(char *file, char *options)
{
	TestsWriteTextFile(TESTS_SCRIPT_CONFIG, (char*)"version 1 config Engine { frame { target_fps 240 b_vsync false } game { start_level \"block24_plaza.level\" } }");
	char *level = TestsContains(options, (char*)"--level") ? (char*)"" : (char*)TESTS_SCRIPT_LEVEL;
	s32 exit_code = TestsRunEngine(TestsFormat("--script %s --config " TESTS_SCRIPT_CONFIG " %s %s", file, level, options).to_cstr(), TESTS_EDITOR_EXE);
	PlatformDeleteFile((char*)TESTS_SCRIPT_CONFIG);
	if(exit_code == EngineExitCode_Ok)
	{
		return TestsText((char*)"");
	}

	// The log's line that names the script and says why.
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t log = {};
	if((exit_code == EngineExitCode_ScriptFailed) && PlatformReadFile(temp_arena, (char*)TESTS_FUNCTIONAL_LOG, &log))
	{
		char *mark = (char*)"Error: ";
		u32 mark_length = cstr_size(mark);
		for(u32 at = 0;
			at + mark_length < log.size;
			++at)
		{
			char *text = (char*)log.data + at;
			if(!bytes_compare(text, mark, mark_length))
			{
				continue;
			}
			text += mark_length;
			u32 length = 0;
			while(text[length] && (text[length] != '\r') && (text[length] != '\n'))
			{
				++length;
			}
			string_t line = TestsText(text, length);
			if(TestsContains(line.to_cstr(), file))
			{
				return line;
			}
		}
	}
	return TestsFormat("exit code %d", exit_code);
}

/** The same, with a script written here. */
static string_t
TestsRunScript(const char *script)
{
	TestsWriteTextFile(TESTS_SCRIPT_FILE, (char*)script);
	string_t result = TestsRunScriptFile((char*)TESTS_SCRIPT_FILE, (char*)"--width 1280 --height 720");
	PlatformDeleteFile((char*)TESTS_SCRIPT_FILE);
	return result;
}

#define TESTS_SCRIPT_SIZE   "--width 1280 --height 720"
#define TESTS_SCRIPT_GAME   "engine_tests_script_game.tmp"
#define TESTS_SCRIPT_GAME_B "engine_tests_script_game_b.tmp"
#define TESTS_SCRIPT_COPY   "../data/animations/test_script_copy.asset"
#define TESTS_SCRIPT_BLUEPRINT "../data/blueprints/test_script_copy.asset"
#define TESTS_SCRIPT_NEW    "../data/animations/test_script_new.asset"
#define TESTS_SCRIPT_DOOR   "../data/blueprints/test_script_door.asset"
#define TESTS_SCRIPT_DOOR_2 "../data/blueprints/test_script_door_2.asset"
#define TESTS_SCRIPT_TALK   "../data/levels/test_script_talk.level"
#define TESTS_SCRIPT_DIALOG "../data/dialogs/a_test_script.asset"
#define TESTS_SCRIPT_NPC    "../data/blueprints/test_script_npc.asset"
#define TESTS_SCRIPT_TEXT   "../data/dialogs/test_script_text.txt"
#define TESTS_SCRIPT_HELLO  "../data/dialogs/test_script_hello.asset"
#define TESTS_SCRIPT_BYE    "../data/dialogs/test_script_bye.asset"
#define TESTS_SCRIPT_BOX    "../data/actors/test_script_box.asset"
#define TESTS_SCRIPT_BOX_2  "../data/actors/test_script_box_2.asset"
#define TESTS_SCRIPT_CASE   "../data/actors/test_script_case.asset"
#define TESTS_SCRIPT_BOX_LEVEL "../data/levels/test_script_box.level"
#define TESTS_SCRIPT_MOULD  "../data/actors/test_script_mould.asset"
#define TESTS_SCRIPT_MOULDED "../data/levels/test_script_moulded.level"
#define TESTS_SCRIPT_ROOM   "../data/levels/test_script_room.level"
#define TESTS_SCRIPT_TAGS_LEVEL "../data/levels/test_script_tags.level"
#define TESTS_SCRIPT_TAGS "../data/game.tags"           // the project's own: put aside, and back
#define TESTS_SCRIPT_TAGS_ASIDE "engine_tests_game_tags.tmp"
#define TESTS_SCRIPT_TAGS_HAND "../data/test_script_tags.tmp" // what somebody writes by hand
#define TESTS_SCRIPT_STATS  "../data/actors/test_script_stats.asset"

/* The files the scripts write: deleted before (one that crashed left them) and after. */
static const char *k_tests_script_files[] = { TESTS_SCRIPT_COPY, TESTS_SCRIPT_BLUEPRINT, TESTS_SCRIPT_NEW, TESTS_SCRIPT_DOOR, TESTS_SCRIPT_DOOR_2, TESTS_SCRIPT_TALK, TESTS_SCRIPT_DIALOG, TESTS_SCRIPT_NPC, TESTS_SCRIPT_TEXT, TESTS_SCRIPT_HELLO, TESTS_SCRIPT_BYE, TESTS_SCRIPT_STATS, TESTS_SCRIPT_BOX, TESTS_SCRIPT_BOX_2, TESTS_SCRIPT_CASE, TESTS_SCRIPT_BOX_LEVEL, TESTS_SCRIPT_ROOM, TESTS_SCRIPT_MOULD, TESTS_SCRIPT_MOULDED, TESTS_SCRIPT_TAGS_LEVEL, TESTS_SCRIPT_TAGS_HAND, TESTS_SCRIPT_GAME, TESTS_SCRIPT_GAME_B };

static void
TestsDeleteScriptFiles()
{
	for(u32 idx = 0;
		idx < ArrayCount(k_tests_script_files);
		++idx)
	{
		PlatformDeleteFile((char*)k_tests_script_files[idx]);
	}

	// The tags of the project, as they were.
	if(PlatformFileExists((char*)TESTS_SCRIPT_TAGS_ASIDE))
	{
		REQUIRE(PlatformCopyFile((char*)TESTS_SCRIPT_TAGS_ASIDE, (char*)TESTS_SCRIPT_TAGS));
		PlatformDeleteFile((char*)TESTS_SCRIPT_TAGS_ASIDE);
	}
}

TEST_CASE("--script: the scripts of tests/data/editor")
{
	struct { const char *name; const char *options; } scripts[] =
	{
		{ "open_each",     TESTS_SCRIPT_SIZE },
		{ "open_asset",    TESTS_SCRIPT_SIZE },
		{ "tab_to_window", "--width 900 --height 560" }, // smaller than the new window: their tabs are not in the same place
		{ "two_windows",   TESTS_SCRIPT_SIZE },
		{ "unsaved",       TESTS_SCRIPT_SIZE },
		{ "save",          TESTS_SCRIPT_SIZE },
		{ "blueprint",     TESTS_SCRIPT_SIZE },
		{ "reroutes",      TESTS_SCRIPT_SIZE },
		{ "add_blueprint", TESTS_SCRIPT_SIZE },
		{ "browser",       TESTS_SCRIPT_SIZE },
		{ "talk",          TESTS_SCRIPT_SIZE " --level " TESTS_SCRIPT_TALK },
		{ "import_text",   TESTS_SCRIPT_SIZE },
		{ "references",    TESTS_SCRIPT_SIZE },
		{ "rename",        TESTS_SCRIPT_SIZE " --level " TESTS_SCRIPT_BOX_LEVEL },
		{ "tags",          TESTS_SCRIPT_SIZE " --level " TESTS_SCRIPT_TAGS_LEVEL },
		{ "type_follow",   TESTS_SCRIPT_SIZE " --level " TESTS_SCRIPT_MOULDED },
		{ "game_mode", "--level ../data/levels/test_alley.level" },
		{ "input",         TESTS_SCRIPT_SIZE },
		{ "eight_tabs",    TESTS_SCRIPT_SIZE },
		{ "game_reload",   TESTS_SCRIPT_SIZE " --game " TESTS_SCRIPT_GAME },
		{ "game_travels",  TESTS_SCRIPT_SIZE " --game " TESTS_LIBRARY("test_game_travel") },
		{ "play",          TESTS_SCRIPT_SIZE },
		{ "main_menu",     TESTS_SCRIPT_SIZE " --level ../data/levels/main_menu.level" },
		{ "menu",          TESTS_SCRIPT_SIZE },
		{ "play_cooked",   TESTS_SCRIPT_SIZE },
		{ "layout",        TESTS_SCRIPT_SIZE },
		{ "layout",        "--width 1920 --height 1080" }, // made smaller if the screen is
		{ "layout",        "--width 900 --height 600" },
	};
	TestsDeleteScriptFiles();
	REQUIRE(PlatformCopyFile((char*)"../data/animations/test_kira.asset", (char*)TESTS_SCRIPT_COPY));
	REQUIRE(PlatformCopyFile((char*)"../data/blueprints/test_begin.asset", (char*)TESTS_SCRIPT_BLUEPRINT));
	REQUIRE(PlatformCopyFile((char*)TESTS_LIBRARY("test_game_components"), (char*)TESTS_SCRIPT_GAME));
	REQUIRE(PlatformCopyFile((char*)TESTS_LIBRARY("test_game_components_b"), (char*)TESTS_SCRIPT_GAME_B));
	TestsWriteTextFile(TESTS_SCRIPT_TALK, (char*)"version 1 camera { target { x 0 y 0 z 0 } view_height 12 } actor { name \"player_start\" "
	                   "transform { position { x 0.5 y 0 z 0.5 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } "
	                   "component PlayerStart { actor_type \"../data/actors/kira.asset\" } }");
	TestsWriteTextFile(TESTS_SCRIPT_TEXT, (char*)"Zed = #FF73BF\n== test_script_hello\nZed: Hello.\n== test_script_bye\nZed: Bye.\n");
	REQUIRE(PlatformCopyFile((char*)TESTS_SCRIPT_TAGS, (char*)TESTS_SCRIPT_TAGS_ASIDE));
	TestsWriteTextFile(TESTS_SCRIPT_TAGS, (char*)"version 1 gameplay_tags { tags { { name \"ScriptTag\" } { name \"ScriptTag.Boss\" description \"The last one\" } { name \"ScriptTagAlone\" } } }");
	TestsWriteTextFile(TESTS_SCRIPT_TAGS_HAND, (char*)"version 1 gameplay_tags { tags { { name \"ScriptTag\" } { name \"ByHand\" } { name \"ScriptTagAlone\" } { name \"Foe.Boss\" } } }");
	TestsWriteTextFile(TESTS_SCRIPT_TAGS_LEVEL, (char*)"camera { target { x 0 y 0 z 0 } view_height 12 } actor { name \"boss\" "
	                   "transform { position { x 0.5 y 0 z 0.5 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } component Tags { tags { \"ScriptTag.Boss\" } } }");
	TestsWriteTextFile(TESTS_SCRIPT_STATS, (char*)"version 1 asset Actor { component Stats { lives 4321 speed 1 team TestTeam_Red label \"a\" } }");
	REQUIRE(PlatformCopyFile((char*)"../data/actors/test_crate.asset", (char*)TESTS_SCRIPT_BOX));
	TestsWriteTextFile(TESTS_SCRIPT_BOX_LEVEL, (char*)"camera { target { x 0 y 0 z 0 } view_height 12 } actor { type \"" TESTS_SCRIPT_BOX "\" name \"box\" "
	                   "transform { position { x 0.5 y 0 z 0.5 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } }");
	TestsWriteTextFile(TESTS_SCRIPT_MOULD, (char*)"version 1 asset Actor { component Mesh { file_name \"../data/meshes/cube_simple_uv.asset\" texture_name \"../data/textures/test_kira_sheet.asset\" } component Sprite { texture_name \"../data/textures/test_kira_sheet.asset\" height 2 } }");
	TestsWriteTextFile(TESTS_SCRIPT_MOULDED, (char*)"camera { target { x 0 y 0 z 0 } view_height 12 } "
	                   "actor { name \"same\" based_on \"" TESTS_SCRIPT_MOULD "\" transform { position { x 0.5 y 0 z 0.5 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } } "
	                   "actor { name \"own\" based_on \"" TESTS_SCRIPT_MOULD "\" transform { position { x 2.5 y 0 z 0.5 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } "
	                   "without Mesh component Sprite { height 5 } }");
	for(u32 idx = 0;
		idx < ArrayCount(scripts);
		++idx)
	{
		INFO(TestsText((char*)scripts[idx].options));
		string_t file = TestsFormat(TESTS_SCRIPTS "%s.script", (char*)scripts[idx].name);
		CHECK(TestsRunScriptFile(file.to_cstr(), (char*)scripts[idx].options) == "");
	}
	TestsDeleteScriptFiles();
}

TEST_CASE("goldens of the editor: the browser's cards, an editor of each kind and a window of its own")
{
	// golden_<name>.script leaves the image. Only test_* assets in them. Of the browser only the cards: its folders and its filters say
	// what the whole of data/ has, and would change with every asset of the game.
	struct { const char *name; u32 x; u32 y; u32 width; u32 height; } goldens[] = // width 0: the whole of it
	{
		{ "editor_browser",   194, 517, 724, 193 },
		{ "editor_actor",     0, 0, 0, 0 },
		{ "editor_animation", 0, 0, 0, 0 },
		{ "editor_widget",    0, 0, 0, 0 },
		{ "editor_widget_timeline", 0, 0, 0, 0 },
		{ "editor_widget_inside", 0, 0, 0, 0 },
		{ "editor_dialog",    0, 0, 0, 0 },
		{ "editor_blueprint", 0, 0, 0, 0 },
		{ "editor_blueprint_values", 0, 0, 0, 0 },
		{ "editor_blueprint_reroutes", 0, 0, 0, 0 },
		{ "editor_blueprint_loop", 0, 0, 0, 0 },
		{ "editor_input_action", 0, 0, 0, 0 },
		{ "editor_references", 0, 0, 0, 0 },
		{ "editor_window",    0, 0, 0, 0 },
	};
	for(u32 idx = 0;
		idx < ArrayCount(goldens);
		++idx)
	{
		reset_arena(TestsImagesArena());
		PlatformDeleteFile((char*)TESTS_RENDER_SCREENSHOT);
		string_t file = TestsFormat(TESTS_SCRIPTS "golden_%s.script", (char*)goldens[idx].name);
		string_t failure = TestsRunScriptFile(file.to_cstr(), (char*)(TESTS_SCRIPT_SIZE " " TESTS_RENDER_DEVICE " --time-step 16"));
		CHECK(failure == "");
		tests_image_t image;
		b32 b_loaded = (failure == "") && TestsLoadPNG(TESTS_RENDER_SCREENSHOT, &image);
		PlatformDeleteFile((char*)TESTS_RENDER_SCREENSHOT);
		CHECK(b_loaded);
		if(b_loaded)
		{
			tests_image_t shown = goldens[idx].width ? TestsCropImage(&image, goldens[idx].x, goldens[idx].y, goldens[idx].width, goldens[idx].height) : image;
			TestsCheckGolden((char*)goldens[idx].name, &shown);
		}
	}
}

TEST_CASE("--script: what is not as it says, one badly written, and one that is not there, are an exit code of their own")
{
	CHECK(TestsRunScript("expect windows 2\n") == TESTS_SCRIPT_FILE ":1: expect windows 2: there are 1");
	CHECK(TestsRunScript("click \"No button\"\n") == TESTS_SCRIPT_FILE ":1: click No button: nothing on screen that can be pressed says it");
	CHECK(TestsRunScript("jump\n") == "--script: " TESTS_SCRIPT_FILE ", line 1: there is no command \"jump\"");
	CHECK_EQ(TestsRunEngine((char*)"--script engine_tests_no_such_script.tmp", TESTS_EDITOR_EXE), EngineExitCode_ScriptFailed);
	CHECK_EQ(TestsRunEngine((char*)"--script a.tmp", TESTS_ENGINE_EXE), EngineExitCode_BadCommandLine); // the game has none
}

TEST_SUITE_END();

#endif // WITH_EDITOR
