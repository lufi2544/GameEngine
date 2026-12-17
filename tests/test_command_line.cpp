/* command_line.h: parsed once, then asked by name. */

TEST_SUITE_BEGIN("command_line");

/** CommandLineInit on a list of arguments (without the program name, which is added). */
static b32
TestsCommandLine(std::vector<const char*> arguments)
{
	std::vector<char*> args;
	args.push_back((char*)"engine.exe");
	for(const char *argument : arguments)
	{
		args.push_back((char*)argument);
	}
	return CommandLineInit((s32)args.size(), args.data());
}

TEST_CASE("no arguments: every option gives its default")
{
	REQUIRE(TestsCommandLine({}));
	CHECK(std::string(CommandLineGet((char*)"scene")) == "../data/scenes/test_alley.scene");
	CHECK(CommandLineGet((char*)"dump") == nullptr);
	CHECK_FALSE(CommandLineHas((char*)"scene"));

	u32 frames = 7;
	CHECK_FALSE(CommandLineGetU32((char*)"frames", &frames));
	CHECK(frames == 7); // untouched
}

TEST_CASE("given options are returned by name, in any order")
{
	REQUIRE(TestsCommandLine({ "--dump", "out.scene", "--frames", "30", "--scene", "a b.scene" }));
	CHECK(std::string(CommandLineGet((char*)"scene")) == "a b.scene");
	CHECK(std::string(CommandLineGet((char*)"dump")) == "out.scene");
	CHECK(CommandLineHas((char*)"scene"));
	CHECK_FALSE(CommandLineHas((char*)"screenshot"));

	u32 frames = 0;
	REQUIRE(CommandLineGetU32((char*)"frames", &frames));
	CHECK(frames == 30);
}

TEST_CASE("invalid command lines are rejected")
{
	CHECK_FALSE(TestsCommandLine({ "--no_such_option", "1" }));
	CHECK_FALSE(TestsCommandLine({ "--frames" }));
	CHECK_FALSE(TestsCommandLine({ "--frames", "ten" }));
	CHECK_FALSE(TestsCommandLine({ "--frames", "-1" }));
	CHECK_FALSE(TestsCommandLine({ "scene", "a.scene" }));
	CHECK_FALSE(TestsCommandLine({ "--scene", "a.scene", "--scene", "b.scene" }));
}

TEST_CASE("options with a list of choices accept only those")
{
	REQUIRE(TestsCommandLine({}));
	CHECK(std::string(CommandLineGet((char*)"device")) == "hardware");

	REQUIRE(TestsCommandLine({ "--device", "warp" }));
	CHECK(std::string(CommandLineGet((char*)"device")) == "warp");
	REQUIRE(TestsCommandLine({ "--device", "hardware" }));

	CHECK_FALSE(TestsCommandLine({ "--device", "war" }));
	CHECK_FALSE(TestsCommandLine({ "--device", "warpp" }));
	CHECK_FALSE(TestsCommandLine({ "--device", "" }));
	CHECK_FALSE(TestsCommandLine({ "--device", "hardware|warp" }));
}

TEST_CASE("asking for an option that is not declared gives nothing")
{
	REQUIRE(TestsCommandLine({}));
	CHECK(CommandLineGet((char*)"no_such_option") == nullptr);
}

TEST_SUITE_END();
