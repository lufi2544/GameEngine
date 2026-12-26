/* date = December 23rd 2026 */

/* content.h (the folders, or game.pack), cook_settings.h (what is marked) and cook.h (the pack). And cook_live: the game as cook.sh /
 * cook.bat leave it, copied to another folder nobody can write in (run_tests cook, only when asked for). */

TEST_SUITE_BEGIN("cook");

#define TESTS_COOK_ROOT     "engine_tests_cook.tmp"
#define TESTS_COOK_TEXTURE  TESTS_COOK_ROOT "/crate.asset"
#define TESTS_COOK_OUT      TESTS_COOK_ROOT "/props/box.asset"
#define TESTS_COOK_LEVEL    TESTS_COOK_ROOT "/first.level"
#define TESTS_COOK_PACK     "engine_tests_cook_pack.tmp"
#define TESTS_COOK_SETTINGS "engine_tests_cook_config.tmp"

struct tests_cook_fixture_t
{
	asset_registry_t *asset_registry;
	tests_subsystem_scope_t *registry_scope;
	cook_settings_t *settings;
	arena_t *arena;

	tests_cook_fixture_t()
	{
		TestsInitEngineMemory();
		PlatformCreateDirectory((char*)TESTS_COOK_ROOT);
		PlatformCreateDirectory((char*)TESTS_COOK_ROOT "/props");
		TestsWriteTextFile(TESTS_COOK_TEXTURE, (char*)"version 1 asset Texture { source \"../data/textures/crate.png\" }");
		TestsWriteTextFile(TESTS_COOK_OUT, (char*)"version 1 asset Texture { source \"../data/textures/crate.png\" }");
		TestsWriteTextFile(TESTS_COOK_LEVEL, (char*)"version 1\n");
		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_COOK_ROOT, TestsSharedData()));
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);

		static cook_settings_t static_settings;
		settings = &static_settings;
		*settings = {};
		settings->start_level = Name(TESTS_COOK_LEVEL);
		arena = TestsLevelArena();
	}

	~tests_cook_fixture_t()
	{
		ContentSetFilter(0, 0);
		ContentClosePack();
		registry_scope->~tests_subsystem_scope_t();
		PlatformDeleteFile((char*)TESTS_COOK_TEXTURE);
		PlatformDeleteFile((char*)TESTS_COOK_OUT);
		PlatformDeleteFile((char*)TESTS_COOK_LEVEL);
		PlatformDeleteFile((char*)TESTS_COOK_PACK);
		PlatformDeleteFile((char*)TESTS_COOK_PACK ".tmp");
		PlatformDeleteFile((char*)TESTS_COOK_SETTINGS);
		TestsRemoveDirectory((char*)TESTS_COOK_ROOT "/props");
		TestsRemoveDirectory((char*)TESTS_COOK_ROOT);
	}

	name_t Name(const char *text)
	{
		return NameFromText(TestsLevelStrings(), (char*)text);
	}

	b32 Marked(const char *path)
	{
		return CookIsMarked(settings, (char*)path);
	}

	b32 Cook()
	{
		return CookRun(TestsSharedData(), settings, (char*)TESTS_COOK_PACK);
	}
};

TEST_CASE_FIXTURE(tests_cook_fixture_t, "what is marked: the most precise rule decides, a new asset does as its folder, the first level always in")
{
	CHECK_FALSE(Marked("../data/a.asset")); // nothing said: out
	CHECK(Marked(TESTS_COOK_LEVEL));

	REQUIRE(CookMark(settings, Name("../data/"), true));
	CHECK(Marked("../data/a.asset"));
	CHECK(Marked("../data/textures/"));
	REQUIRE(CookMark(settings, Name("../data/textures/"), false));
	CHECK(Marked("../data/a.asset"));
	CHECK_FALSE(Marked("../data/textures/one_that_is_new.asset"));
	REQUIRE(CookMark(settings, Name("../data/textures/crate.asset"), true));
	CHECK(Marked("../data/textures/crate.asset"));
	CHECK_FALSE(Marked("../data/textures/crate.asset_b")); // a file is itself, not what starts like it
	CHECK_EQ(CookCountRules(settings), 3u);

	// The folder as a whole takes away what was said of what it has; as its own folder says, no rule is needed.
	REQUIRE(CookMark(settings, Name("../data/textures/"), true));
	CHECK(Marked("../data/textures/crate.asset"));
	CHECK(Marked("../data/textures/one_that_is_new.asset"));
	CHECK_EQ(CookCountRules(settings), 1u);

	// The first level cannot be taken out.
	REQUIRE(CookMark(settings, Name(TESTS_COOK_LEVEL), false));
	CHECK(Marked(TESTS_COOK_LEVEL));
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "no room for another rule: it says so, and all stays as it was")
{
	for(u32 idx = 0;
		idx < COOK_RULES_MAX;
		++idx)
	{
		string_t path = TestsFormat("../data/%u.asset", idx);
		REQUIRE(CookMark(settings, Name(path.to_cstr()), true));
	}
	CHECK_FALSE(CookMark(settings, Name("../data/one_more.asset"), true));
	CHECK_FALSE(Marked("../data/one_more.asset"));
	CHECK(Marked("../data/0.asset"));
	REQUIRE(CookMark(settings, Name("../data/0.asset"), false)); // one out: its rule goes
	CHECK_EQ(CookCountRules(settings), (u32)COOK_RULES_MAX - 1);
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "cook.config: saved and read the same; without it, everything but test_*; a wrong one marks nothing")
{
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(CookMark(settings, Name("../data/"), true));
	REQUIRE(CookMark(settings, Name("../data/levels/old.level"), false));
	REQUIRE(CookSettingsSave(settings, (char*)TESTS_COOK_SETTINGS));
	static cook_settings_t read;
	REQUIRE(CookSettingsLoad(&read, TestsSharedData(), (char*)TESTS_COOK_SETTINGS, error));
	CHECK_EQ(CookCountRules(&read), 2u);
	CHECK(CookIsMarked(&read, (char*)"../data/a.asset"));
	CHECK_FALSE(CookIsMarked(&read, (char*)"../data/levels/old.level"));

	TestsWriteTextFile(TESTS_COOK_SETTINGS, (char*)"version 99 cook { }");
	CHECK_FALSE(CookSettingsLoad(&read, TestsSharedData(), (char*)TESTS_COOK_SETTINGS, error));
	CHECK(error[0] != 0);
	CHECK_FALSE(CookIsMarked(&read, (char*)"../data/a.asset"));

	PlatformDeleteFile((char*)TESTS_COOK_SETTINGS);
	asset_registry->assets[0].path = Name("../data/test_thing.asset");
	asset_registry->assets[0].name = NameText(asset_registry->assets[0].path) + 8;
	REQUIRE(CookSettingsLoad(&read, TestsSharedData(), (char*)TESTS_COOK_SETTINGS, error));
	CHECK(CookIsMarked(&read, (char*)"../data/a.asset"));
	CHECK_FALSE(CookIsMarked(&read, (char*)"../data/test_thing.asset"));
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "the pack: what is marked with its image, what always goes, and nothing else")
{
	REQUIRE(CookMark(settings, Name(TESTS_COOK_TEXTURE), true));
	REQUIRE(Cook());
	CHECK_FALSE(PlatformFileExists((char*)TESTS_COOK_PACK ".tmp"));
	CHECK_FALSE(ContentIsCooked()); // made, but not open
	REQUIRE(ContentOpenPack((char*)TESTS_COOK_PACK));
	CHECK(ContentIsCooked());

	CHECK(ContentExists((char*)TESTS_COOK_TEXTURE));
	CHECK(ContentExists((char*)TESTS_COOK_LEVEL));
	CHECK(ContentExists((char*)"../data/textures/crate.png"));
	CHECK(ContentExists((char*)"../DATA\\Textures\\crate.PNG")); // any way to write it
	CHECK(ContentExists((char*)"../data/engine.config"));
	CHECK_FALSE(ContentExists((char*)TESTS_COOK_OUT)); // on disk, not marked
	CHECK_FALSE(ContentExists((char*)"../data/textures/crate.asset"));
	CHECK_FALSE(ContentExists((char*)"../data/textures")); // a folder is not a file

	// The same bytes as on disk, with a 0 after them.
	buffer_t packed = {};
	buffer_t disk = {};
	REQUIRE(ContentRead(arena, (char*)"../data/textures/crate.png", &packed));
	REQUIRE(PlatformReadFile(arena, (char*)"../data/textures/crate.png", &disk));
	REQUIRE_EQ(packed.size, disk.size);
	u32 different = 0;
	for(u64 idx = 0;
		idx < disk.size;
		++idx)
	{
		different += (packed.data[idx] != disk.data[idx]);
	}
	CHECK_EQ(different, 0u);
	CHECK_EQ(packed.data[packed.size], 0);
	CHECK_FALSE(ContentRead(arena, (char*)TESTS_COOK_OUT, &packed));

	// Its folders: right under each one, a folder once.
	platform_directory_list_t list = {};
	REQUIRE(ContentListDirectory(arena, (char*)TESTS_COOK_ROOT, &list));
	CHECK_EQ(list.count, 2u);
	REQUIRE(ContentListDirectory(arena, (char*)"../data/", &list));
	u32 folders = 0;
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		folders += (list.entries[idx].b_directory && cstr_compare(list.entries[idx].name, (char*)"textures"));
	}
	CHECK_EQ(folders, 1u);
	CHECK_FALSE(ContentListDirectory(arena, (char*)TESTS_COOK_ROOT "/props", &list));

	// And the assets are found in it as in the folders.
	REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_COOK_ROOT, TestsSharedData()));
	CHECK_EQ(asset_registry->count, 2u);
	CHECK_EQ(asset_registry->broken_count, 0u);
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "the program: its name and its icon next to the pack, the project's and the engine's if it does not say them")
{
	char *name_path = (char*)TESTS_COOK_ROOT "/" COOK_NAME_FILE;
	char *icon_path = (char*)TESTS_COOK_ROOT "/" COOK_ICON_FILE;
	char *pack = (char*)TESTS_COOK_ROOT "/game.pack";
	REQUIRE(CookWriteExecutable(TestsSharedData(), settings, (char*)"Block 24", pack));
	CHECK(TestsReadTextFile(name_path) == "Block 24");
	u64 engine_size = 0;
	u64 size = 0;
	char engine_icon[PLATFORM_MAX_PATH];
	REQUIRE(PathsJoin(engine_icon, sizeof(engine_icon), EngineContentDir(), (char*)"engine.ico"));
	REQUIRE(PlatformFileSize(engine_icon, &engine_size));
	REQUIRE(PlatformFileSize(icon_path, &size));
	CHECK(size == engine_size);

	// Its own: kept in cook.config, also when something is marked.
	settings->executable.name = Name("Mu\xC3\xB1oz & Co");
	settings->executable.icon.path = Name(TESTS_COOK_TEXTURE);
	REQUIRE(CookMark(settings, Name("../data/"), true));
	REQUIRE(CookSettingsSave(settings, (char*)TESTS_COOK_SETTINGS));
	static cook_settings_t read;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(CookSettingsLoad(&read, TestsSharedData(), (char*)TESTS_COOK_SETTINGS, error));
	REQUIRE(CookWriteExecutable(TestsSharedData(), &read, (char*)"Block 24", pack));
	CHECK(TestsReadTextFile(name_path) == "Mu\xC3\xB1oz & Co");

	// An .ico of six sizes, each one a PNG that reads and measures what its row says.
	buffer_t icon = {};
	REQUIRE(PlatformReadFile(arena, icon_path, &icon));
	REQUIRE(icon.size > 6 + 16 * 6);
	CHECK_EQ((u32)icon.data[2], 1u);
	REQUIRE_EQ((u32)icon.data[4], 6u);
	u32 sizes[] = { 256, 128, 64, 48, 32, 16 };
	for(u32 idx = 0;
		idx < ArrayCount(sizes);
		++idx)
	{
		CAPTURE(idx);
		u8 *row = icon.data + 6 + 16 * idx;
		CHECK_EQ((u32)row[0], sizes[idx] & 0xFF);
		u32 bytes = 0;
		u32 at = 0;
		bytes_copy(&bytes, row + 8, 4);
		bytes_copy(&at, row + 12, 4);
		REQUIRE((u64)at + bytes <= icon.size);
		image_t image = {};
		CHECK(ImageDecodePNG(arena, icon.data + at, bytes, &image) == nullptr);
		CHECK_EQ(image.width, sizes[idx]);
		CHECK_EQ(image.height, sizes[idx]);
	}

	// What cannot be: said, and nothing is cooked.
	const char *refused[] = { "a/b", "a:b", "a\\b", "100%", ".hidden", "ends.", "what?", " a" };
	for(u32 idx = 0;
		idx < ArrayCount(refused);
		++idx)
	{
		CAPTURE(refused[idx]);
		CHECK(CookExecutableNameError((char*)refused[idx]) != nullptr);
		settings->executable.name = Name(refused[idx]);
		CHECK_FALSE(CookWriteExecutable(TestsSharedData(), settings, (char*)"Block 24", pack));
	}
	CHECK(CookExecutableNameError((char*)"") != nullptr);
	settings->executable.name = NAME_NONE;
	settings->executable.icon.path = Name(TESTS_COOK_LEVEL); // not a texture
	CHECK_FALSE(CookWriteExecutable(TestsSharedData(), settings, (char*)"Block 24", pack));
	settings->executable = {};
	PlatformDeleteFile(name_path);
	PlatformDeleteFile(icon_path);
}

TEST_CASE("the icon's sizes: averaged, what is seen through does not count, and one that is not a square in the middle")
{
	// 4 x 2: red and clear, and all of it blue below.
	u8 pixels[4 * 2 * 4] =
	{
		255, 0, 0, 255,   0, 255, 0, 0,   255, 0, 0, 255,   0, 255, 0, 0,
		0, 0, 255, 255,   0, 0, 255, 255,   0, 0, 255, 255,   0, 0, 255, 255,
	};
	image_t image = { 4, 2, pixels };
	u8 out_pixels[2 * 2 * 4];
	image_t out = { 2, 2, out_pixels };
	CookScaleIcon(&image, &out);
	// Its square is 4 x 4 with an empty row above and another below: half of each quarter.
	CHECK_EQ((u32)out_pixels[0], 255u);
	CHECK_EQ((u32)out_pixels[1], 0u); // the green nobody sees
	CHECK_EQ((u32)out_pixels[3], 63u);
	CHECK_EQ((u32)out_pixels[2 * 4 + 4 + 2], 255u);
	CHECK_EQ((u32)out_pixels[2 * 4 + 4 + 3], 127u);
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "a pack that is cut, or is not one, does not open")
{
	REQUIRE(Cook());
	buffer_t pack = {};
	REQUIRE(PlatformReadFile(arena, (char*)TESTS_COOK_PACK, &pack));
	buffer_t cut = pack;
	cut.size -= 100;
	REQUIRE(SerializerDiskWrite((char*)TESTS_COOK_PACK, cut));
	CHECK_FALSE(ContentOpenPack((char*)TESTS_COOK_PACK));
	pack.data += 8; // its footer whole, but not its beginning
	pack.size -= 8;
	REQUIRE(SerializerDiskWrite((char*)TESTS_COOK_PACK, pack));
	CHECK_FALSE(ContentOpenPack((char*)TESTS_COOK_PACK));
	TestsWriteTextFile(TESTS_COOK_PACK, (char*)"no");
	CHECK_FALSE(ContentOpenPack((char*)TESTS_COOK_PACK));
	CHECK_FALSE(ContentOpenPack((char*)"engine_tests_no_such_pack.tmp"));
	CHECK_FALSE(ContentIsCooked());
	CHECK(ContentExists((char*)TESTS_COOK_OUT)); // still the folders
}

#define TESTS_ALONE_ROOT    "engine_tests_alone.tmp"
#define TESTS_ALONE_BIN     TESTS_ALONE_ROOT "/bin"
#define TESTS_ALONE_NAME    "engine_tests_alone"
#define TESTS_ALONE_PROGRAM TESTS_ALONE_BIN "/" PLATFORM_EXE(TESTS_ALONE_NAME)
#define TESTS_ALONE_PACK    TESTS_ALONE_BIN "/" PLATFORM_PACK_FILE
#define TESTS_ALONE_LIBRARY TESTS_ALONE_BIN "/" COOKED_GAME_LIBRARY PLATFORM_LIBRARY_EXTENSION
#define TESTS_ALONE_LOADED  TESTS_ALONE_BIN "/loaded" // the copies of the game's code, for the hot reload
#define TESTS_ALONE_LOG     "engine_tests_alone.log"

/** The game's executable copied to a folder of its own, as the one that is given: no data/ next to it. Its pack is put by each test. */
struct tests_alone_fixture_t
{
	tests_alone_fixture_t()
	{
		TestsInitPlatform();
		PlatformCreateDirectory((char*)TESTS_ALONE_ROOT);
		PlatformCreateDirectory((char*)TESTS_ALONE_BIN);
		PlatformCreateDirectory((char*)TESTS_ALONE_ROOT "/Resources"); // where the pack goes on macOS
		REQUIRE(PlatformCopyFile((char*)TESTS_ENGINE_EXE, (char*)TESTS_ALONE_PROGRAM));
	}

	~tests_alone_fixture_t()
	{
		PlatformDeleteFile((char*)TESTS_ALONE_PACK);
		PlatformDeleteFile((char*)TESTS_ALONE_PROGRAM);
		PlatformDeleteFile((char*)TESTS_ALONE_LOG);
		TestsRemoveDirectory((char*)TESTS_ALONE_ROOT "/data");
		TestsRemoveDirectory((char*)TESTS_ALONE_ROOT "/Resources");
		PlatformDeleteFile((char*)TESTS_ALONE_LIBRARY);
		TestsRemoveDirectory((char*)TESTS_ALONE_LOADED); // the game that is not cooked makes it
		TestsRemoveDirectory((char*)TESTS_ALONE_BIN);
		TestsRemoveDirectory((char*)TESTS_ALONE_ROOT);

		// The user's folder it makes for itself.
		char user_dir[PLATFORM_MAX_PATH];
		char game_dir[PLATFORM_MAX_PATH];
		if(PlatformUserDir(user_dir, sizeof(user_dir)) && PathsJoin(game_dir, sizeof(game_dir), user_dir, (char*)TESTS_ALONE_NAME))
		{
			TestsRemoveDirectory(game_dir);
		}
	}

	s32 Run()
	{
		char program[PLATFORM_MAX_PATH];
		char log[PLATFORM_MAX_PATH];
		REQUIRE(PathsAbsolute(program, sizeof(program), (char*)TESTS_ALONE_PROGRAM));
		REQUIRE(PathsAbsolute(log, sizeof(log), (char*)TESTS_ALONE_LOG));
		string_t command_line = TestsFormat("\"%s\" --window minimized --frames 3 --log \"%s\"", program, log);
		platform_process_t *process = PlatformProcessStart(command_line.to_cstr(), (char*)".", (char*)TESTS_FUNCTIONAL_OUTPUT);
		REQUIRE(process != nullptr);
		return TestsWaitEngine(process);
	}
};

TEST_CASE_FIXTURE(tests_alone_fixture_t, "the game finds out at start whether it is cooked: by its pack, and a broken one is an error also with data/")
{
	SUBCASE("neither a pack nor data/")
	{
		CHECK_EQ(Run(), (s32)EngineExitCode_PackFailed);
	}
	SUBCASE("a broken pack")
	{
		TestsWriteTextFile(TESTS_ALONE_PACK, (char*)"no");
		CHECK_EQ(Run(), (s32)EngineExitCode_PackFailed);
	}
	SUBCASE("a broken pack, with data/")
	{
		PlatformCreateDirectory((char*)TESTS_ALONE_ROOT "/data");
		TestsWriteTextFile(TESTS_ALONE_PACK, (char*)"no");
		CHECK_EQ(Run(), (s32)EngineExitCode_PackFailed);
	}
	SUBCASE("no pack, with data/: it is not cooked, and it needs a project")
	{
		PlatformCreateDirectory((char*)TESTS_ALONE_ROOT "/data");
		CHECK_EQ(Run(), (s32)EngineExitCode_ProjectFailed);
	}
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "an asset that is broken stops the cook, and the pack of before stays")
{
	REQUIRE(CookMark(settings, Name(TESTS_COOK_ROOT "/"), true));
	REQUIRE(Cook());
	SUBCASE("a texture without its image")
	{
		asset_registry->assets[0].desc = asset_registry->assets[1].desc;
		TestsWriteTextFile(TESTS_COOK_TEXTURE, (char*)"version 1 asset Texture { source \"../data/no_such.png\" }");
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_COOK_ROOT, TestsSharedData()));
	}
	SUBCASE("a level that does not read")
	{
		TestsWriteTextFile(TESTS_COOK_LEVEL, (char*)"version 1 actor { transform {");
	}
	SUBCASE("an .asset that is not one")
	{
		TestsWriteTextFile(TESTS_COOK_TEXTURE, (char*)"what");
		AssetRegistryScan(asset_registry, (char*)TESTS_COOK_ROOT, TestsSharedData());
		CHECK_EQ(asset_registry->broken_count, 1u);
	}
	SUBCASE("a first level that does not exist")
	{
		settings->start_level = Name("../data/levels/no_such.level");
	}
	CHECK_FALSE(Cook());
	CHECK_FALSE(PlatformFileExists((char*)TESTS_COOK_PACK ".tmp"));
	CHECK(ContentOpenPack((char*)TESTS_COOK_PACK));
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "what is marked and uses something that is not, or does not exist, is counted: not added")
{
	TestsWriteTextFile(TESTS_COOK_LEVEL, (char*)"version 1 actor { component Mesh { file_name \"../data/no_such.asset\" "
		"texture_name \"../data/textures/crate.asset\" } }");
	CHECK_EQ(CookWarnMissing(TestsSharedData(), settings), 2u); // the registry of this test has neither
}

TEST_CASE_FIXTURE(tests_cook_fixture_t, "Play cooked's filter: an asset not marked does not exist, the rest of the files do")
{
	REQUIRE(CookMark(settings, Name(TESTS_COOK_TEXTURE), true));
	ContentSetFilter(CookContentFilter, settings);
	CHECK(ContentExists((char*)TESTS_COOK_TEXTURE));
	CHECK_FALSE(ContentExists((char*)TESTS_COOK_OUT));
	CHECK(ContentExists((char*)"../data/textures/crate.png"));
	buffer_t file = {};
	CHECK_FALSE(ContentRead(arena, (char*)TESTS_COOK_OUT, &file));
	REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_COOK_ROOT, TestsSharedData()));
	CHECK_EQ(asset_registry->count, 2u); // it and the first level
	ContentSetFilter(0, 0);
	CHECK(ContentExists((char*)TESTS_COOK_OUT));
}

TEST_SUITE_END();

/////////////
/// The cooked game itself

TEST_SUITE_BEGIN("cook_live");

#define TESTS_COOKED_LOG    "engine_tests_cooked.log"
#define TESTS_COOKED_IMAGE  "engine_tests_cooked.png"
#define TESTS_COOKED_IMAGE_B "engine_tests_cooked_b.png"
#define TESTS_COOKED_SCREEN "--width 960 --height 540 --time-step 16 " TESTS_RENDER_DEVICE " --frames 40"

/** The executable of the copy run_tests cook left in cooked/. */
static string_t
TestsCookedProgram()
{
	TestsInitPlatform();
	// Called what the settings say, or as the project.
	project_t project;
	REQUIRE(ProjectRead(&project, TestsLevelStrings(), (char*)TESTS_PROJECT));
	static cook_settings_t settings;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(CookSettingsLoad(&settings, TestsSharedData(), (char*)"../data/" COOK_SETTINGS_FILE, error));
	string_t game = TestsText(NameText(NameIsNone(settings.executable.name) ? project.file.name : settings.executable.name));
	string_t program = TestsFormat(TESTS_COOKED_PROGRAM, game.to_cstr(), game.to_cstr());
	REQUIRE_MESSAGE(PlatformFileExists(program.to_cstr()), "it is not there: run_tests cook makes it");
	return program;
}

/** Runs it. What it writes is asked for with whole paths: its own folder is not to be written. */
static s32
TestsRunCooked(char *arguments)
{
	string_t program = TestsCookedProgram();
	char log[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(log, sizeof(log), (char*)TESTS_COOKED_LOG));
	string_t command_line = TestsFormat("\"%s\" --window minimized --log \"%s\" %s", program.to_cstr(), log, arguments);
	platform_process_t *process = PlatformProcessStart(command_line.to_cstr(), (char*)".", (char*)TESTS_FUNCTIONAL_OUTPUT);
	REQUIRE(process != nullptr);
	return TestsWaitEngine(process);
}

TEST_CASE("the cooked game loads each of its levels without an error, and does not know the ones left out")
{
	static asset_registry_t registry; // big: not on the stack
	AssetRegistryInit(&registry, 0, 0);
	AssetRegistryScan(&registry, LevelsDir(), TestsSharedData());
	tests_subsystem_scope_t scope(Subsystem_AssetRegistry, &registry);
	static cook_settings_t settings;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(CookSettingsLoad(&settings, TestsSharedData(), (char*)"../data/" COOK_SETTINGS_FILE, error));
	u32 cooked = 0;
	for(u32 idx = 0;
		idx < registry.count;
		++idx)
	{
		char *level = NameText(registry.assets[idx].path);
		CAPTURE(level);
		reset_arena(TestsImagesArena());
		string_t arguments = TestsFormat("--level %s --frames 10", level);
		s32 exit_code = TestsRunCooked(arguments.to_cstr());
		if(cstr_compare(level, (char*)"../data/levels/test_alley.level"))
		{
			CHECK_NE(exit_code, (s32)EngineExitCode_Ok); // left out: also when the tests' configuration starts in it
			continue;
		}
		++cooked;
		CHECK_EQ(exit_code, (s32)EngineExitCode_Ok);
		buffer_t log = {};
		REQUIRE(PlatformReadFile(TestsImagesArena(), (char*)TESTS_COOKED_LOG, &log));
		// All but the commands that are lost at start, which happens in every build (cleaning.md, phase 2).
		for(char *line = (char*)log.data;
			*line;
			)
		{
			u32 length = 0;
			while(line[length] && (line[length] != '\n'))
			{
				++length;
			}
			string_t text = TestsText(line, length);
			b32 b_bad = TestsContains(text.to_cstr(), "Error: ") || TestsContains(text.to_cstr(), "is not in the game's pack");
			CHECK_MESSAGE((!b_bad || TestsContains(text.to_cstr(), "[LogRenderCommands]")), text.to_cstr());
			line += length + (line[length] == '\n');
		}
	}
	CHECK_GT(cooked, 5u);
	CHECK_NE(TestsRunCooked((char*)"--level ../data/examples/levels/blueprint_example.level --frames 10"), (s32)EngineExitCode_Ok); // the examples are not given
	PlatformDeleteFile((char*)TESTS_COOKED_LOG);
}

TEST_CASE("the cooked game looks the same as the one that is worked on, from its first level")
{
	reset_arena(TestsImagesArena());
	char image[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(image, sizeof(image), (char*)TESTS_COOKED_IMAGE));
	string_t arguments = TestsFormat(TESTS_COOKED_SCREEN " --screenshot \"%s\"", image);
	REQUIRE_EQ(TestsRunCooked(arguments.to_cstr()), (s32)EngineExitCode_Ok);
	REQUIRE_EQ(TestsRunEngine((char*)TESTS_COOKED_SCREEN " --config ../data/engine.config --screenshot " TESTS_COOKED_IMAGE_B), (s32)EngineExitCode_Ok);
	buffer_t cooked = {};
	buffer_t worked = {};
	REQUIRE(PlatformReadFile(TestsImagesArena(), (char*)TESTS_COOKED_IMAGE, &cooked));
	REQUIRE(PlatformReadFile(TestsImagesArena(), (char*)TESTS_COOKED_IMAGE_B, &worked));
	REQUIRE_EQ(cooked.size, worked.size);
	u64 different = 0;
	for(u64 idx = 0;
		idx < cooked.size;
		++idx)
	{
		different += (cooked.data[idx] != worked.data[idx]);
	}
	CHECK_EQ(different, 0u);
	PlatformDeleteFile((char*)TESTS_COOKED_IMAGE);
	PlatformDeleteFile((char*)TESTS_COOKED_IMAGE_B);
	PlatformDeleteFile((char*)TESTS_COOKED_LOG);
}

TEST_CASE_FIXTURE(tests_alone_fixture_t, "the engine that is worked on, with a pack in its place, is the cooked game too: also in debug")
{
	reset_arena(TestsImagesArena());

	// The pack of the cooked game: from its executable's folder, as the engine looks for it.
	string_t program = TestsCookedProgram();
	char *text = program.to_cstr();
	u32 folder_length = cstr_size(text);
	while((folder_length > 0) && (text[folder_length - 1] != '/') && (text[folder_length - 1] != '\\'))
	{
		--folder_length;
	}
	string_t folder = TestsText(text, folder_length);
	string_t pack = TestsFormat("%s%s", folder.to_cstr(), PLATFORM_PACK_FILE);
	REQUIRE(PlatformCopyFile(pack.to_cstr(), (char*)TESTS_ALONE_PACK));
	REQUIRE(PlatformCopyFile((char*)TESTS_LIBRARY("game"), (char*)TESTS_ALONE_LIBRARY));

	CHECK_EQ(Run(), (s32)EngineExitCode_Ok);
	CHECK_FALSE(PlatformFileExists((char*)TESTS_ALONE_LOADED)); // its code is loaded as it is, not copied for the hot reload
}

TEST_CASE("the cooked game with a level that does not exist, or an option of the editor, says it with its exit code")
{
	CHECK_EQ(TestsRunCooked((char*)"--level ../data/levels/no_such.level --frames 3"), (s32)EngineExitCode_LevelLoadFailed);
	CHECK_EQ(TestsRunCooked((char*)"--script a.tmp"), (s32)EngineExitCode_BadCommandLine);
	PlatformDeleteFile((char*)TESTS_COOKED_LOG);
}

TEST_SUITE_END();
