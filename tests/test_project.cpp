/* project.h: the .project of a game, and opening one with --project. */

TEST_SUITE_BEGIN("project");

#define TESTS_PROJECT_NEW "engine_tests_project"

/** A folder of its own in projects/, with this text in its .project (0 = without one). Gone at the end. */
struct tests_project_t
{
	char folder[PLATFORM_MAX_PATH];
	char path[PLATFORM_MAX_PATH];

	tests_project_t()
	{
		TestsInitPlatform();
		PathsJoin(folder, sizeof(folder), ProjectsDir(), (char*)TESTS_PROJECT_NEW);
		PathsJoin(path, sizeof(path), folder, (char*)"game" PROJECT_FILE_EXTENSION);
		Remove();
		REQUIRE(PlatformCreateDirectory(folder));
	}

	~tests_project_t()
	{
		Remove();
	}

	void Remove()
	{
		PlatformDeleteFile(path);
		TestsRemoveDirectory(folder);
	}

	string_t ErrorOf(const char *text)
	{
		TestsWriteTextFile(path, (char*)text);
		project_t project;
		CHECK_FALSE(ProjectRead(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NEW));
		return TestsText(project.error);
	}
};

TEST_CASE("the project of the tests reads: its name and its code, which is built")
{
	project_t project;
	REQUIRE(ProjectRead(&project, TestsLevelStrings(), (char*)TESTS_PROJECT));
	CHECK(TestsText(project.folder) == TESTS_PROJECT);
	CHECK(TestsText(NameText(project.file.name)) == "ProjectPhoenix");
	char library[PLATFORM_MAX_PATH];
	char *no_arguments[] = { (char*)"engine" };
	REQUIRE(CommandLineInit(1, no_arguments));
	REQUIRE(ProjectLibraryPath(&project, library, sizeof(library)));
	CHECK(PlatformFileExists(library));
	CHECK(TestsText(ProjectLibraryPath(0, library, sizeof(library))) == TestsFormat("%s" COOKED_GAME_LIBRARY PLATFORM_LIBRARY_EXTENSION, BinDir()));

	// --game goes first, as it is given.
	char *arguments[] = { (char*)"engine", (char*)"--game", (char*)"other.lib" };
	REQUIRE(CommandLineInit(3, arguments));
	CHECK(TestsText(ProjectLibraryPath(&project, library, sizeof(library))) == "other.lib");
	REQUIRE(CommandLineInit(1, no_arguments));
}

TEST_CASE_FIXTURE(tests_project_t, "a .project is saved and read back the same, whatever the file is called")
{
	project_t saved = {};
	bytes_copy(saved.path, path, cstr_size(path) + 1);
	saved.file.name = NameFromText(TestsLevelStrings(), (char*)"El Mu\xC3\xB1oz \"2\"");
	saved.file.library = NameFromText(TestsLevelStrings(), (char*)"some_game");
	REQUIRE(ProjectSave(&saved));
	project_t read;
	REQUIRE(ProjectRead(&read, TestsLevelStrings(), (char*)TESTS_PROJECT_NEW));
	CHECK(TestsText(NameText(read.file.name)) == TestsText(NameText(saved.file.name)));
	CHECK(TestsText(NameText(read.file.library)) == "some_game");
	CHECK(TestsText(read.path) == TestsText(path));
}

TEST_CASE_FIXTURE(tests_project_t, "one that cannot be opened says why")
{
	project_t project;
	CHECK_FALSE(ProjectRead(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NEW));
	CHECK(TestsContains(project.error, "there is no .project in projects/" TESTS_PROJECT_NEW));
	CHECK_FALSE(ProjectRead(&project, TestsLevelStrings(), (char*)"engine_tests_no_such"));
	CHECK(TestsContains(project.error, "there is no .project"));

	CHECK(TestsContains(ErrorOf("version 1 project { library \"game\" }").to_cstr(), "its name"));
	CHECK(TestsContains(ErrorOf("version 1 project { name \"A\" }").to_cstr(), "its library"));
	CHECK(TestsContains(ErrorOf("version 9 project { name \"A\" library \"game\" }").to_cstr(), "version 9"));
	CHECK(TestsContains(ErrorOf("version 1 level { }").to_cstr(), "expected 'project'"));
	CHECK_FALSE(ErrorOf("what").size == 0);
	CHECK_FALSE(ErrorOf("version 1 project { name ").size == 0);
}

TEST_CASE("a project's folder is one name: nothing that leaves projects/")
{
	const char *good[] = { "block24", "My-Game_2", "a" };
	const char *bad[] = { "", ".", "..", "../data", "a/b", "a\\b", "a b", "a.b", "C:", "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz" };
	for(u32 idx = 0;
		idx < ArrayCount(good);
		++idx)
	{
		CAPTURE(good[idx]);
		CHECK(ProjectFolderIsValid((char*)good[idx]));
	}
	for(u32 idx = 0;
		idx < ArrayCount(bad);
		++idx)
	{
		CAPTURE(bad[idx]);
		CHECK_FALSE(ProjectFolderIsValid((char*)bad[idx]));
	}
}

/////////////
/// The list, new ones and other names

/** A folder of projects/ and everything in it: only the tests' own. */
static void
TestsDeleteFolder(char *path)
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, path, &list))
	{
		return;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char entry[PLATFORM_MAX_PATH];
		REQUIRE(PathsJoin(entry, sizeof(entry), path, list.entries[idx].name));
		if(list.entries[idx].b_directory)
		{
			TestsDeleteFolder(entry);
		}
		else
		{
			PlatformDeleteFile(entry);
		}
	}
	TestsRemoveDirectory(path);
}

/** The path of something in projects/. */
static string_t
TestsProjectPath(const char *folder, const char *file)
{
	return TestsFormat("%s%s/%s", ProjectsDir(), folder, file);
}

#define TESTS_PROJECT_NAME         "Engine tests: Mine!"
#define TESTS_PROJECT_FOLDER       "engine_tests_mine"
#define TESTS_PROJECT_OTHER_NAME   "Engine tests other"
#define TESTS_PROJECT_OTHER_FOLDER "engine_tests_other"

/** The projects the tests make: none before, none after. */
struct tests_new_projects_t
{
	tests_new_projects_t()
	{
		TestsInitPlatform();
		Remove();
	}

	~tests_new_projects_t()
	{
		Remove();
	}

	void Remove()
	{
		const char *folders[] = { TESTS_PROJECT_FOLDER, TESTS_PROJECT_OTHER_FOLDER, ".new" };
		for(u32 idx = 0;
			idx < ArrayCount(folders);
			++idx)
		{
			char path[PLATFORM_MAX_PATH];
			REQUIRE(PathsJoin(path, sizeof(path), ProjectsDir(), (char*)folders[idx]));
			TestsDeleteFolder(path);
		}
	}
};

TEST_CASE("a project's folder comes from its name")
{
	const char *names[][2] =
	{
		{ "My game!", "my_game" }, { "  Block   24 ", "block_24" }, { "a", "a" }, { "__x__", "x" }, { "Mu\xC3\xB1oz", "mu_oz" },
	};
	char folder[PROJECT_FOLDER_MAX];
	for(u32 idx = 0;
		idx < ArrayCount(names);
		++idx)
	{
		CAPTURE(names[idx][0]);
		CHECK(ProjectFolderFromName((char*)names[idx][0], folder));
		CHECK(TestsText(folder) == names[idx][1]);
		CHECK(ProjectFolderIsValid(folder));
	}
	CHECK_FALSE(ProjectFolderFromName((char*)"", folder));
	CHECK_FALSE(ProjectFolderFromName((char*)"!?", folder));
	CHECK_FALSE(ProjectFolderFromName((char*)"abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz", folder));
}

TEST_CASE_FIXTURE(tests_project_t, "the list: by folder, the broken ones too with why, and not a folder without a .project")
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	project_t *projects = ProjectsFind(temp_arena, TestsLevelStrings(), &count);
	REQUIRE(count >= 1u);
	u32 without = count;

	TestsWriteTextFile(path, (char*)"version 9 project { }");
	projects = ProjectsFind(temp_arena, TestsLevelStrings(), &count);
	REQUIRE(count == without + 1);
	b32 b_found = false;
	b32 b_phoenix = false;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		CHECK((idx == 0 || ProjectFolderGoesAfter(projects[idx].folder, projects[idx - 1].folder)));
		if(cstr_compare(projects[idx].folder, (char*)TESTS_PROJECT_NEW))
		{
			b_found = true;
			CHECK(TestsContains(projects[idx].error, "version 9"));
		}
		if(cstr_compare(projects[idx].folder, (char*)TESTS_PROJECT))
		{
			b_phoenix = true;
			CHECK(projects[idx].error[0] == 0);
		}
	}
	CHECK(b_found);
	CHECK(b_phoenix);
}

TEST_CASE_FIXTURE(tests_new_projects_t, "a new project: its content, and its code with its name; never over another one")
{
	project_t project;
	REQUIRE(ProjectCreate(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NAME));
	CHECK(TestsText(project.folder) == TESTS_PROJECT_FOLDER);
	project_t read;
	REQUIRE(ProjectRead(&read, TestsLevelStrings(), (char*)TESTS_PROJECT_FOLDER));
	CHECK(TestsText(NameText(read.file.name)) == TESTS_PROJECT_NAME);
	CHECK(TestsText(NameText(read.file.library)) == TESTS_PROJECT_FOLDER);
	const char *files[] =
	{
		"data/engine.config", "data/game.tags", "data/game_sizes.config", "data/cook.config", "data/levels/start.level", "data/meshes/cube.asset", "data/textures/crate.png",
		"source/game/game_main.cpp", "source/game/game_components.h", "source/game/" TESTS_PROJECT_FOLDER ".cpp", "source/game/" TESTS_PROJECT_FOLDER ".h",
	};
	for(u32 idx = 0;
		idx < ArrayCount(files);
		++idx)
	{
		CAPTURE(files[idx]);
		CHECK(PlatformFileExists(TestsProjectPath(TESTS_PROJECT_FOLDER, files[idx]).to_cstr()));
	}
	string_t code = TestsReadTextFile(TestsProjectPath(TESTS_PROJECT_FOLDER, "source/game/" TESTS_PROJECT_FOLDER ".cpp").to_cstr());
	CHECK(TestsContains(code.to_cstr(), "ENGINE_TESTS_MINE_API GAME_INIT(GameInit)"));
	CHECK(TestsContains(code.to_cstr(), TESTS_PROJECT_FOLDER "_state_t"));
	CHECK_FALSE(TestsContains(code.to_cstr(), PROJECT_TEMPLATE_WORD));
	CHECK_FALSE(TestsContains(code.to_cstr(), PROJECT_TEMPLATE_WORD_CAPITALS));

	// The same name again, no name, one that is not a macro's, and the library of another one.
	struct refused_t
	{
		const char *name;
		const char *says;
	};
	refused_t refused[] = { { TESTS_PROJECT_NAME, "There is already" }, { "", "needs a name" }, { "24 hours", "start with a letter" }, { "Game", "Another project has its code" } };
	for(u32 idx = 0;
		idx < ArrayCount(refused);
		++idx)
	{
		CAPTURE(refused[idx].name);
		CHECK_FALSE(ProjectCreate(&project, TestsLevelStrings(), (char*)refused[idx].name));
		CHECK(TestsContains(project.error, (char*)refused[idx].says));
	}
}

TEST_CASE_FIXTURE(tests_new_projects_t, "another name for a project: its folder too, its library stays; not over another one, not while it is open")
{
	project_t project;
	project_t other;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(ProjectCreate(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NAME));
	REQUIRE(ProjectRename(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_OTHER_NAME, error));
	CHECK(TestsText(project.folder) == TESTS_PROJECT_OTHER_FOLDER);
	REQUIRE(ProjectRead(&other, TestsLevelStrings(), (char*)TESTS_PROJECT_OTHER_FOLDER));
	CHECK(TestsText(NameText(other.file.name)) == TESTS_PROJECT_OTHER_NAME);
	CHECK(TestsText(NameText(other.file.library)) == TESTS_PROJECT_FOLDER);
	CHECK_FALSE(ProjectRead(&other, TestsLevelStrings(), (char*)TESTS_PROJECT_FOLDER));
	// Its .project keeps its name: its code is called like it.
	CHECK(PlatformFileExists(TestsProjectPath(TESTS_PROJECT_OTHER_FOLDER, TESTS_PROJECT_FOLDER PROJECT_FILE_EXTENSION).to_cstr()));

	// The same folder, another name.
	REQUIRE(ProjectRename(&project, TestsLevelStrings(), (char*)"ENGINE tests, other", error));
	CHECK(TestsText(project.folder) == TESTS_PROJECT_OTHER_FOLDER);

	// Over another one.
	CHECK_FALSE(ProjectRename(&project, TestsLevelStrings(), (char*)"ProjectPhoenix", error));
	CHECK(TestsContains(error, "There is already"));

	// While somebody has it open.
	CHECK_FALSE(ProjectIsOpen(project.folder));
	REQUIRE(PlatformCreateDirectory(TestsProjectPath(TESTS_PROJECT_OTHER_FOLDER, "saved").to_cstr()));
	platform_append_file_t open;
	REQUIRE(PlatformAppendFileOpen(TestsProjectPath(TESTS_PROJECT_OTHER_FOLDER, "saved/" PROJECT_OPEN_FILE).to_cstr(), &open));
	CHECK(ProjectIsOpen(project.folder));
	CHECK_FALSE(ProjectRename(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NAME, error));
	CHECK(TestsContains(error, "is open"));
	CHECK(TestsText(project.folder) == TESTS_PROJECT_OTHER_FOLDER);
	PlatformAppendFileClose(&open);
	CHECK_FALSE(ProjectIsOpen(project.folder));
}

TEST_SUITE_END();
