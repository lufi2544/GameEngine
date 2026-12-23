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
#define TESTS_SCRIPT_KIRA  "../data/animations/test_kira.asset"

/** The editor following this script, at 240 frames per second: a script is counted in frames, and at 60 it would take four times as long.
 * Returns what it says when it fails ("engine_tests_script.tmp:3: expect..."), or its exit code if it says nothing. Empty: all done. */
static string_t
TestsRunScript(const char *script, const char *size = "--width 1280 --height 720")
{
	TestsWriteTextFile(TESTS_SCRIPT_FILE, (char*)script);
	TestsWriteTextFile(TESTS_SCRIPT_CONFIG, (char*)"version 1 config Engine { frame { target_fps 240 b_vsync false } }");
	s32 exit_code = TestsRunEngine(TestsFormat("--script " TESTS_SCRIPT_FILE " --config " TESTS_SCRIPT_CONFIG " %s", size).to_cstr(), TESTS_EDITOR_EXE);
	PlatformDeleteFile((char*)TESTS_SCRIPT_FILE);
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
			if(TestsContains(line.to_cstr(), TESTS_SCRIPT_FILE))
			{
				return line;
			}
		}
	}
	return TestsFormat("exit code %d", exit_code);
}

TEST_CASE("--script: opens an asset with the mouse, changes it, undoes it and closes it")
{
	CHECK(TestsRunScript("expect windows 1\n"
	                        "expect front level\n"
	                        "open " TESTS_SCRIPT_KIRA "\n"
	                        "expect tab " TESTS_SCRIPT_KIRA " window 0\n"
	                        "expect front " TESTS_SCRIPT_KIRA "\n"
	                        "expect saved " TESTS_SCRIPT_KIRA "\n"
	                        "click \"Duplicate (Ctrl+D)\"\n"
	                        "expect dirty " TESTS_SCRIPT_KIRA "\n"
	                        "show level\n"
	                        "expect front level\n"
	                        "expect no_box \"Duplicate (Ctrl+D)\"\n"
	                        "open " TESTS_SCRIPT_KIRA "\n"
	                        "expect front " TESTS_SCRIPT_KIRA "\n"
	                        "expect dirty " TESTS_SCRIPT_KIRA "\n"
	                        "key Ctrl+Z\n"
	                        "expect saved " TESTS_SCRIPT_KIRA "\n"
	                        "key Ctrl+W\n"
	                        "expect no_tab " TESTS_SCRIPT_KIRA "\n") == "");
}

TEST_CASE("--script: a tab goes to a window of its own, back to the main one, and out again, closed with its X")
{
	CHECK(TestsRunScript("open " TESTS_SCRIPT_KIRA "\n"
	                        "drag_tab " TESTS_SCRIPT_KIRA " 600 400\n"
	                        "expect windows 2\n"
	                        "expect tab " TESTS_SCRIPT_KIRA " window 1\n"
	                        "expect front level\n"
	                        "expect box \"New state\"\n" // the script is in the new window
	                        "drag_tab_to_window " TESTS_SCRIPT_KIRA " 0\n"
	                        "expect tab " TESTS_SCRIPT_KIRA " window 0\n"
	                        "expect front " TESTS_SCRIPT_KIRA "\n"
	                        "expect windows 1\n"
	                        "drag_tab " TESTS_SCRIPT_KIRA " 600 400\n"
	                        "expect windows 2\n"
	                        "close_window 1\n"
	                        "expect windows 1\n"
	                        "expect no_tab " TESTS_SCRIPT_KIRA "\n"
	                        "expect front level\n", "--width 900 --height 560") == ""); // smaller than the new one: their tabs are not in the same place
}

TEST_CASE("--script: opened with Ctrl in its window, what is done there is not done in the main one")
{
	CHECK(TestsRunScript("open_window " TESTS_SCRIPT_KIRA "\n"
	                        "expect windows 2\n"
	                        "expect tab " TESTS_SCRIPT_KIRA " window 1\n"
	                        "click \"Duplicate (Ctrl+D)\"\n"
	                        "expect dirty " TESTS_SCRIPT_KIRA "\n"
	                        "expect saved level\n"
	                        "window 0\n"
	                        "key Ctrl+Z\n"       // the level has nothing to undo
	                        "wait 5\n"
	                        "expect dirty " TESTS_SCRIPT_KIRA "\n"
	                        "window 1\n"
	                        "key Ctrl+Z\n"
	                        "expect saved " TESTS_SCRIPT_KIRA "\n"
	                        "key Ctrl+Y\n"
	                        "expect dirty " TESTS_SCRIPT_KIRA "\n"
	                        "close_window 1\n"   // not saved: it only says so
	                        "expect notice \"nsaved\"\n"
	                        "expect windows 2\n"
	                        "close_window 1\n"
	                        "expect windows 1\n") == "");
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
