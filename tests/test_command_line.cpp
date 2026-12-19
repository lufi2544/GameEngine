/* command_line.h: parsed once, then asked by name. */

TEST_SUITE_BEGIN("command_line");

/** CommandLineInit on a list of arguments (without the program name, which is added). */
template<size_t count>
static b32
TestsCommandLine(const char* const (&arguments)[count])
{
	char *args[1 + count];
	args[0] = (char*)"engine.exe";
	for(size_t idx = 0;
		idx < count;
		++idx)
	{
		args[1 + idx] = (char*)arguments[idx];
	}
	return CommandLineInit((s32)(1 + count), args);
}

static b32
TestsCommandLine()
{
	char *args[] = { (char*)"engine.exe" };
	return CommandLineInit(1, args);
}

TEST_CASE("no arguments: every option gives its default")
{
	REQUIRE(TestsCommandLine());
	CHECK(TestsText(CommandLineGet((char*)"level")) == "../data/levels/test_alley.level");
	CHECK(CommandLineGet((char*)"dump") == nullptr);
	CHECK_FALSE(CommandLineHas((char*)"level"));

	u32 frames = 7;
	CHECK_FALSE(CommandLineGetU32((char*)"frames", &frames));
	CHECK(frames == 7); // untouched
}

TEST_CASE("given options are returned by name, in any order")
{
	REQUIRE(TestsCommandLine({ "--dump", "out.level", "--frames", "30", "--level", "a b.level" }));
	CHECK(TestsText(CommandLineGet((char*)"level")) == "a b.level");
	CHECK(TestsText(CommandLineGet((char*)"dump")) == "out.level");
	CHECK(CommandLineHas((char*)"level"));
	CHECK_FALSE(CommandLineHas((char*)"screenshot"));

	u32 frames = 0;
	REQUIRE(CommandLineGetU32((char*)"frames", &frames));
	CHECK(frames == 30);
}

TEST_CASE("the text of the command line is cut like Windows does")
{
	struct { const char *text; s32 count; const char *args[4]; } cases[] =
	{
		{ "game.exe",                                  1, { "game.exe" } },
		{ "",                                          0, {} },
		{ "game.exe  --frames\t30 ",                   3, { "game.exe", "--frames", "30" } },
		{ "\"C:\\my games\\game.exe\" --level \"a b\"", 3, { "C:\\my games\\game.exe", "--level", "a b" } },
		{ "\"C:\\bin\\\" x",                          2, { "C:\\bin\\", "x" } }, // no escapes in the program's path
		{ "g a\\b \\\\c",                             3, { "g", "a\\b", "\\\\c" } },
		{ "g \"c:\\dir\\\\\" x",                      3, { "g", "c:\\dir\\", "x" } },
		{ "g a\\\"b \"say \\\"hi\\\"\"",               3, { "g", "a\"b", "say \"hi\"" } },
		{ "g \"\" \"a\"\"b\"",                          3, { "g", "", "a\"b" } },
		{ "g --dump=\"a b\"c",                         2, { "g", "--dump=a bc" } },
		{ "g \"not closed",                            2, { "g", "not closed" } },
	};
	for(auto &item : cases)
	{
		CAPTURE(item.text);
		char storage[64];
		bytes_set(storage, 0x7F, sizeof(storage));
		char *args[4] = {};
		REQUIRE_EQ(CommandLineSplit((char*)item.text, storage, args, 4), item.count);
		for(s32 idx = 0;
			idx < item.count;
			++idx)
		{
			CHECK(TestsText(args[idx]) == item.args[idx]);
		}
		CHECK_EQ(storage[cstr_size((char*)item.text) + 1], 0x7F); // never more than the text and its 0
	}

	char storage[64];
	char *args[2] = {};
	CHECK_EQ(CommandLineSplit((char*)"a b c", storage, args, 2), -1);
}

TEST_CASE("invalid command lines are rejected")
{
	CHECK_FALSE(TestsCommandLine({ "--no_such_option", "1" }));
	CHECK_FALSE(TestsCommandLine({ "--frames" }));
	CHECK_FALSE(TestsCommandLine({ "--frames", "ten" }));
	CHECK_FALSE(TestsCommandLine({ "--frames", "-1" }));
	CHECK_FALSE(TestsCommandLine({ "level", "a.level" }));
	CHECK_FALSE(TestsCommandLine({ "--level", "a.level", "--level", "b.level" }));
}

TEST_CASE("options with a list of choices accept only those")
{
	// --window has the same choices on every platform (--device's depend on it: warp is only Windows').
	REQUIRE(TestsCommandLine());
	CHECK(TestsText(CommandLineGet((char*)"window")) == "normal");
	CHECK(TestsText(CommandLineGet((char*)"device")) == "hardware");

	REQUIRE(TestsCommandLine({ "--window", "minimized" }));
	CHECK(TestsText(CommandLineGet((char*)"window")) == "minimized");
	REQUIRE(TestsCommandLine({ "--window", "normal" }));
	REQUIRE(TestsCommandLine({ "--device", "hardware" }));

	CHECK_FALSE(TestsCommandLine({ "--window", "minimize" }));
	CHECK_FALSE(TestsCommandLine({ "--window", "minimizedd" }));
	CHECK_FALSE(TestsCommandLine({ "--window", "" }));
	CHECK_FALSE(TestsCommandLine({ "--window", "normal|minimized" }));
	CHECK_FALSE(TestsCommandLine({ "--device", "hardwar" }));
}

TEST_CASE("--view: every render view by its name, nothing else")
{
	REQUIRE(TestsCommandLine());
	u32 view = RenderView_Num;
	REQUIRE(RenderViewFindByName(CommandLineGet((char*)"view"), &view));
	CHECK_EQ(view, (u32)RenderView_Normal);

	// The choices of the option and k_render_views have to agree.
	for(u32 idx = 0;
		idx < (ArrayCount(k_render_views));
		++idx)
	{
		char *name = k_render_views[idx].name;
		CAPTURE(TestsText(name));
		REQUIRE(TestsCommandLine({ "--view", name }));
		REQUIRE(RenderViewFindByName(CommandLineGet((char*)"view"), &view));
		CHECK_EQ(view, k_render_views[idx].view);
	}

	CHECK_FALSE(TestsCommandLine({ "--view", "id" }));
	CHECK_FALSE(TestsCommandLine({ "--view", "wireframe" }));
	CHECK_FALSE(RenderViewFindByName((char*)"id", &view));
}

TEST_CASE("asking for an option that is not declared gives nothing")
{
	REQUIRE(TestsCommandLine());
	CHECK(CommandLineGet((char*)"no_such_option") == nullptr);
}

TEST_SUITE_END();
