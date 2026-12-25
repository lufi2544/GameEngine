/* date = December 19th 2026 */

/* paths.h: the engine's folders, joining paths and making them whole. engine_tests starts like the engine (PathsInit): its
 * working folder is its project's, projects/projectphoenix/saved/. */

TEST_SUITE_BEGIN("paths");

struct tests_engine_dir_t
{
	char *(*dir)();
	char *name;
};

static tests_engine_dir_t k_tests_engine_dirs[] =
{
	{ EngineDir,        "EngineDir" },
	{ BinDir,           "BinDir" },
	{ ProjectsDir,      "ProjectsDir" },
	{ AssetsDir,        "AssetsDir" },
	{ LevelsDir,        "LevelsDir" },
	{ ActorsDir,        "ActorsDir" },
	{ AddonsDir,        "AddonsDir" },
	{ AnimationsDir,    "AnimationsDir" },
	{ WidgetsDir,       "WidgetsDir"    },
	{ BlueprintsDir,    "BlueprintsDir" },
	{ ShadersDir,       "ShadersDir" },
	{ EngineContentDir, "EngineContentDir" },
	{ EditorContentDir, "EditorContentDir" },
	{ LogsDir,          "LogsDir" },
	{ ScreenshotsDir,   "ScreenshotsDir" },
	{ TracesDir,        "TracesDir" },
	{ LoadedDir,        "LoadedDir" },
};

TEST_CASE("every folder is relative and ends in '/', ready to put a file name after it")
{
	for(u32 idx = 0;
		idx < ArrayCount(k_tests_engine_dirs);
		++idx)
	{
		char *dir = k_tests_engine_dirs[idx].dir();
		u32 length = cstr_size(dir);
		CAPTURE(k_tests_engine_dirs[idx].name);
		REQUIRE(length > 0);
		CHECK_EQ(dir[length - 1], '/');
		CHECK_NE(dir[0], '/'); // relative: it holds wherever the project is
	}
}

TEST_CASE("the working folder is the project's, and the folders of the engine and of the project are there")
{
	CHECK(PlatformFileExists((char*)TESTS_PROGRAM("engine_tests")));
	char *(*k_shipped[])() = { EngineDir, BinDir, ProjectsDir, AssetsDir, LevelsDir, ActorsDir, AddonsDir, AnimationsDir, BlueprintsDir, ShadersDir,
	                           EngineContentDir, EditorContentDir };
	for(u32 idx = 0;
		idx < ArrayCount(k_shipped);
		++idx)
	{
		CAPTURE(k_shipped[idx]());
		CHECK(PlatformFileExists(k_shipped[idx]()));
	}
	char path[PLATFORM_MAX_PATH];
	CHECK(PlatformFileExists(PathsJoin(path, sizeof(path), EngineContentDir(), (char*)"engine.ico")));
	CHECK(PlatformFileExists(PathsJoin(path, sizeof(path), LevelsDir(), (char*)"test_alley.level")));
}

TEST_CASE("without a project the relative paths start in bin/, with one in its saved/; the cooked game asks for what is in its pack by the paths of a project")
{
	char whole[PLATFORM_MAX_PATH];
	char shaders[PLATFORM_MAX_PATH];
	char bin[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(shaders, sizeof(shaders), ShadersDir()));
	REQUIRE(PathsAbsolute(bin, sizeof(bin), BinDir()));
	string_t project_shaders = TestsText(ShadersDir());
	CHECK(TestsText(PathsProjectFolder()) == TESTS_PROJECT);

	// As it starts: the same folders of the engine, from another place.
	REQUIRE(PathsInit());
	CHECK(TestsText(PathsProjectFolder()) == "");
	CHECK(TestsText(PathsAbsolute(whole, sizeof(whole), (char*)".")) == TestsText(bin));
	CHECK(TestsText(PathsAbsolute(whole, sizeof(whole), ShadersDir())) == TestsText(shaders));
	CHECK(PlatformFileExists(ProjectsDir()));

	// The pack says its paths as a project does: a cook made in one is read by them.
	PathsSetCooked();
	CHECK(TestsText(ShadersDir()) == project_shaders);
	CHECK(TestsText(BinDir()) == "./"); // its library, next to it

	REQUIRE(PathsInit());
	REQUIRE(PathsSetProject((char*)TESTS_PROJECT));
	CHECK(TestsText(ShadersDir()) == project_shaders);
}

TEST_CASE("PathsJoin puts one '/' between folder and file, and says when it does not fit")
{
	char path[16];
	CHECK(TestsText(PathsJoin(path, sizeof(path), (char*)"a/", (char*)"b.txt")) == "a/b.txt");
	CHECK(TestsText(PathsJoin(path, sizeof(path), (char*)"a", (char*)"b.txt")) == "a/b.txt");
	CHECK(TestsText(PathsJoin(path, sizeof(path), (char*)"a\\", (char*)"b.txt")) == "a\\b.txt");
	CHECK(TestsText(PathsJoin(path, sizeof(path), (char*)"", (char*)"b.txt")) == "b.txt");
	CHECK(TestsText(PathsJoin(path, 8, (char*)"a/", (char*)"b.txt")) == "a/b.txt"); // 7 chars and the 0: just fits
	CHECK(PathsJoin(path, 7, (char*)"a/", (char*)"b.txt") == nullptr);
	CHECK(PathsJoin(path, 7, (char*)"a", (char*)"b.txt") == nullptr); // the '/' it adds counts
}

TEST_CASE("PathsAbsolute resolves '.' and '..' and keeps what starts the path")
{
	char path[PLATFORM_MAX_PATH];
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"/x/./y/../z/")) == "/x/z");
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"/x//y")) == "/x/y");
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"/../x")) == "/x"); // never above the root
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"/")) == "/");
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"C:\\a\\..\\b")) == "C:\\b");
	CHECK(TestsText(PathsAbsolute(path, sizeof(path), (char*)"C:/..")) == "C:/");
	CHECK(PathsAbsolute(path, 4, (char*)"/abc/def") == nullptr);
}

TEST_CASE("PathsAbsolute of a relative path starts at the working folder: the same file, whole")
{
	char bin[PLATFORM_MAX_PATH];
	char engine[PLATFORM_MAX_PATH];
	char data[PLATFORM_MAX_PATH];
	char executable[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(bin, sizeof(bin), BinDir()));
	REQUIRE(PathsAbsolute(engine, sizeof(engine), EngineDir()));
	REQUIRE(PathsAbsolute(data, sizeof(data), AssetsDir()));
	char executable_native[PLATFORM_MAX_PATH]; // as the system says it: with \ on Windows
	REQUIRE(PlatformExecutablePath(executable_native, sizeof(executable_native)));
	REQUIRE(PathsAbsolute(executable, sizeof(executable), executable_native));

	// bin/ is where engine_tests is, with the engine's folder above it; the project's content is in its own.
	u32 bin_length = cstr_size(bin);
	CHECK(bytes_compare(executable, bin, bin_length));
	CHECK(TestsText(data) == TestsFormat("%s/projects/" TESTS_PROJECT "/data", engine));
	CHECK(TestsText(bin) == TestsFormat("%s/bin", engine));
	CHECK(PlatformFileExists(data));
}

TEST_SUITE_END();
