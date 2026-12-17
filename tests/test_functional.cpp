/* Functional tests: launch the real game (bin/engine.exe, built by build.bat) with a scene, let it run a few frames
 * and check what it left behind: exit code and --dump (the live actors and camera, as a scene file).
 * The game window opens minimized, without taking the focus. */

TEST_SUITE_BEGIN("functional");

#define TESTS_ENGINE_EXE        "engine.exe"
#define TESTS_ENGINE_TIMEOUT_MS 30000
#define TESTS_ENGINE_KILLED     -1 // returned when the game did not quit in time
#define TESTS_FUNCTIONAL_SCENE  "engine_tests_functional_scene.tmp"
#define TESTS_FUNCTIONAL_DUMP   "engine_tests_functional_dump.tmp"
#define TESTS_FUNCTIONAL_FRAMES "10"

/** Runs bin/engine.exe with these arguments and waits. Returns its exit code. */
static s32
TestsRunEngine(const std::string &arguments)
{
	REQUIRE_MESSAGE(PlatformFileExists((char*)TESTS_ENGINE_EXE), "bin/engine.exe does not exist: build it with build.bat");

	std::string command_line = std::string(TESTS_ENGINE_EXE) + " " + arguments;
	std::vector<char> command_line_buffer(command_line.begin(), command_line.end());
	command_line_buffer.push_back(0);

	STARTUPINFOA startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process = {};
	// The game logs a lot: keep its output out of the test report. Minimized without focus, so it does not get in the
	// way of whoever is working (starting minimized used to crash the game: this also keeps checking it).
	startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	startup.wShowWindow = SW_SHOWMINNOACTIVE;
	startup.hStdInput = 0;
	startup.hStdOutput = 0;
	startup.hStdError = 0;

	BOOL b_created = CreateProcessA(0, command_line_buffer.data(), 0, 0, FALSE, 0, 0, 0, &startup, &process);
	REQUIRE_MESSAGE(b_created, "could not launch " << command_line);

	s32 result = TESTS_ENGINE_KILLED;
	if(WaitForSingleObject(process.hProcess, TESTS_ENGINE_TIMEOUT_MS) == WAIT_OBJECT_0)
	{
		DWORD exit_code = 0;
		GetExitCodeProcess(process.hProcess, &exit_code);
		result = (s32)exit_code;
	}
	else
	{
		TerminateProcess(process.hProcess, 1);
		WaitForSingleObject(process.hProcess, INFINITE);
	}

	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return result;
}

static void
TestsWriteTextFile(const char *path, const std::string &text)
{
	buffer_t buffer;
	buffer.data = (u8*)text.data();
	buffer.size = text.size();
	REQUIRE(SerializerDiskWrite((char*)path, buffer));
}

/** Runs the game on scene_text for a few frames with --dump. Returns the exit code; dump gets what it saved. */
static s32
TestsRunScene(const std::string &scene_text, scene_desc_t *dump)
{
	TestsWriteTextFile(TESTS_FUNCTIONAL_SCENE, scene_text);
	DeleteFileA(TESTS_FUNCTIONAL_DUMP);

	s32 exit_code = TestsRunEngine(std::string("--scene ") + TESTS_FUNCTIONAL_SCENE + " --frames " TESTS_FUNCTIONAL_FRAMES
		" --dump " TESTS_FUNCTIONAL_DUMP);

	char error[SERIALIZER_ERROR_MAX];
	b32 b_dump_loaded = SceneFileLoad(TestsSceneArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSceneStrings(), dump, error);
	DeleteFileA(TESTS_FUNCTIONAL_SCENE);
	DeleteFileA(TESTS_FUNCTIONAL_DUMP);
	CHECK_MESSAGE(b_dump_loaded, "the dump could not be read: " << error);
	return exit_code;
}

static std::string
TestsVec3Text(const char *name, vec3_t v)
{
	char x[TEXT_NUMBER_MAX_CHARS] = {};
	char y[TEXT_NUMBER_MAX_CHARS] = {};
	char z[TEXT_NUMBER_MAX_CHARS] = {};
	TextWriteF32(x, sizeof(x) - 1, v.x);
	TextWriteF32(y, sizeof(y) - 1, v.y);
	TextWriteF32(z, sizeof(z) - 1, v.z);
	return std::string(name) + " { x " + x + " y " + y + " z " + z + " } ";
}

static std::string
TestsCrateActorText(vec3_t position, vec3_t rotation)
{
	return "actor { transform { " + TestsVec3Text("position", position) + TestsVec3Text("rotation", rotation) +
		"scale { x 0.45 y 0.45 z 0.45 } } component Mesh { file_name \"../data/cube_simple_uv.obj\" "
		"texture_name \"../data/crate.png\" } }\n";
}

TEST_CASE("the default scene starts and is still all there when the game quits")
{
	DeleteFileA(TESTS_FUNCTIONAL_DUMP);
	CHECK(TestsRunEngine("--frames " TESTS_FUNCTIONAL_FRAMES " --dump " TESTS_FUNCTIONAL_DUMP) == EngineExitCode_Ok);

	scene_desc_t *expected = TestsScene(0);
	scene_desc_t *dump = TestsScene(1);
	char error[SERIALIZER_ERROR_MAX];
	// The default the game uses: an empty command line gives it.
	char *no_arguments[] = { (char*)"engine.exe" };
	REQUIRE(CommandLineInit(1, no_arguments));
	REQUIRE(SceneFileLoad(TestsSceneArena(), CommandLineGet((char*)"scene"), TestsSceneStrings(), expected, error));
	b32 b_dump_loaded = SceneFileLoad(TestsSceneArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSceneStrings(), dump, error);
	DeleteFileA(TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_dump_loaded);

	// Same text means same scene: the dump of an untouched scene is the scene.
	CHECK(TestsWriteScene(dump) == TestsWriteScene(expected));
}

TEST_CASE("actors start where the scene puts them")
{
	vec3_t positions[] =
	{
		{  0.0f,   0.0f,   0.0f  },
		{ -3.5f,   0.45f,  2.25f },
		{  1.0f / 3.0f, 7.0f, -0.1f },
		{  1000.5f, -20.0f, 0.001f },
	};
	vec3_t rotations[] =
	{
		{ 0.0f, 0.0f,  0.0f },
		{ 0.0f, 0.785398f, 0.0f },
		{ 0.1f, -1.0f, 3.0f },
		{ 0.0f, 0.0f,  0.0f },
	};

	std::string scene_text = "camera { target { x 2 y 0 z -1.5 } view_height 9.5 }\n";
	for(u32 idx = 0;
		idx < ArrayCount(positions);
		++idx)
	{
		scene_text += TestsCrateActorText(positions[idx], rotations[idx]);
	}

	scene_desc_t *dump = TestsScene(0);
	CHECK(TestsRunScene(scene_text, dump) == EngineExitCode_Ok);

	REQUIRE(dump->actor_count == ArrayCount(positions));
	for(u32 idx = 0;
		idx < dump->actor_count;
		++idx)
	{
		CAPTURE(idx);
		CHECK(memcmp(&dump->actors[idx].transform.position, &positions[idx], sizeof(vec3_t)) == 0);
		CHECK(memcmp(&dump->actors[idx].transform.rotation, &rotations[idx], sizeof(vec3_t)) == 0);
		REQUIRE(dump->actors[idx].component_count == 1);
		CHECK(strcmp(TestsMesh(&dump->actors[idx], 0)->texture_name->to_cstr(), "../data/crate.png") == 0);
	}
	CHECK(dump->camera.target.x == 2.0f);
	CHECK(dump->camera.target.z == -1.5f);
	CHECK(dump->camera.view_height == 9.5f);
}

TEST_CASE("sprites start on their actors and keep their texture and height")
{
	struct sprite_case_t
	{
		vec3_t position;
		f32 height;
	};
	sprite_case_t sprites[] =
	{
		{ {  0.5f, 0.0f, -1.5f }, 1.8f },
		{ { -3.5f, 0.0f,  3.5f }, 1.0f },
		{ {  2.25f, 1.0f, 0.75f }, 3.0f },
	};

	std::string scene_text;
	for(u32 idx = 0;
		idx < ArrayCount(sprites);
		++idx)
	{
		char height[TEXT_NUMBER_MAX_CHARS] = {};
		TextWriteF32(height, sizeof(height) - 1, sprites[idx].height);
		scene_text += "actor { transform { " + TestsVec3Text("position", sprites[idx].position) +
			"} component Sprite { texture_name \"../data/sprite_test.png\" height " + height + " } }\n";
	}
	// And one actor with both a mesh and a sprite.
	scene_text += "actor { transform { position { x 1 y 0 z 1 } } component Mesh { file_name \"../data/cube_simple_uv.obj\" "
		"texture_name \"../data/crate.png\" } component Sprite { texture_name \"../data/sprite_test.png\" } }\n";

	scene_desc_t *dump = TestsScene(0);
	CHECK(TestsRunScene(scene_text, dump) == EngineExitCode_Ok);
	REQUIRE(dump->actor_count == ArrayCount(sprites) + 1);
	for(u32 idx = 0;
		idx < ArrayCount(sprites);
		++idx)
	{
		CAPTURE(idx);
		CHECK(memcmp(&dump->actors[idx].transform.position, &sprites[idx].position, sizeof(vec3_t)) == 0);
		REQUIRE(dump->actors[idx].component_count == 1);
		REQUIRE(dump->actors[idx].components[0].type == ComponentType_Sprite);
		sprite_component_t *sprite = (sprite_component_t*)dump->actors[idx].components[0].data;
		CHECK(sprite->height == sprites[idx].height);
		CHECK(strcmp(sprite->texture_name->to_cstr(), "../data/sprite_test.png") == 0);
	}

	scene_actor_desc_t *both = &dump->actors[ArrayCount(sprites)];
	REQUIRE(both->component_count == 2);
	CHECK(both->components[0].type == ComponentType_Mesh);
	CHECK(both->components[1].type == ComponentType_Sprite);
}

TEST_CASE("the scene can fill every actor slot")
{
	std::string scene_text;
	for(u32 idx = 0;
		idx < MAX_ACTORS;
		++idx)
	{
		scene_text += TestsCrateActorText({ (f32)(idx % 5), 0.45f, (f32)(idx / 5) }, { 0.0f, 0.0f, 0.0f });
	}

	scene_desc_t *dump = TestsScene(0);
	CHECK(TestsRunScene(scene_text, dump) == EngineExitCode_Ok);
	REQUIRE(dump->actor_count == MAX_ACTORS);
	CHECK(dump->actors[MAX_ACTORS - 1].transform.position.x == (f32)((MAX_ACTORS - 1) % 5));
}

TEST_CASE("an empty scene runs with no actors and the default camera")
{
	scene_desc_t *dump = TestsScene(0);
	CHECK(TestsRunScene("# empty\n", dump) == EngineExitCode_Ok);
	CHECK(dump->actor_count == 0);

	camera_t default_camera;
	CameraIsometricInit(&default_camera, { 0.0f, 0.0f, 0.0f });
	CHECK(dump->camera.view_height == default_camera.view_height);
}

TEST_CASE("a broken scene: the game reports it in the exit code and runs empty, without crashing")
{
	scene_desc_t *dump = TestsScene(0);
	std::string broken = TestsCrateActorText({ 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }) + "actor { component Laser { } }\n";
	CHECK(TestsRunScene(broken, dump) == EngineExitCode_SceneLoadFailed);
	CHECK(dump->actor_count == 0); // loading is all or nothing
}

/** Width and height from the PNG header (IHDR, big endian, right after the 8 byte signature and the chunk header). */
static void
TestsReadPNGSize(const char *path, u32 *width, u32 *height)
{
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsSceneArena(), (char*)path, &file));
	REQUIRE(file.size > 24);
	u8 *at = file.data + 16;
	*width = ((u32)at[0] << 24) | ((u32)at[1] << 16) | ((u32)at[2] << 8) | (u32)at[3];
	*height = ((u32)at[4] << 24) | ((u32)at[5] << 16) | ((u32)at[6] << 8) | (u32)at[7];
}

TEST_CASE("--device warp with --width/--height renders exactly that size, and the same image every time")
{
	const char *paths[] = { "engine_tests_warp_a.tmp", "engine_tests_warp_b.tmp" };
	for(u32 idx = 0;
		idx < ArrayCount(paths);
		++idx)
	{
		DeleteFileA(paths[idx]);
		CHECK(TestsRunEngine(std::string("--device warp --width 1280 --height 720 --frames 5 --screenshot ") + paths[idx]) ==
			EngineExitCode_Ok);
	}

	u32 width = 0;
	u32 height = 0;
	TestsReadPNGSize(paths[0], &width, &height);
	CHECK(width == 1280);
	CHECK(height == 720);

	// WARP is deterministic: the same scene gives the same bytes.
	buffer_t a = {};
	buffer_t b = {};
	arena_t *arena = TestsSceneArena();
	REQUIRE(PlatformReadFile(arena, (char*)paths[0], &a));
	REQUIRE(PlatformReadFile(arena, (char*)paths[1], &b));
	CHECK(a.size == b.size);
	CHECK(memcmp(a.data, b.data, (size_t)a.size) == 0);

	DeleteFileA(paths[0]);
	DeleteFileA(paths[1]);
}

TEST_CASE("a bad command line does not start the game")
{
	CHECK(TestsRunEngine("--no_such_option 1") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--frames") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--frames zero") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--device vulkan") == EngineExitCode_BadCommandLine);
}

TEST_SUITE_END();
