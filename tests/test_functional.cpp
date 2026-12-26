/* Functional tests: launch the real game (bin/engine + the game's library, built by build.bat / build.sh) with a level, let it run a few frames
 * and check what it left behind: exit code and --dump (the live actors and camera, as a level file).
 * The game window opens minimized, without taking the focus. */

TEST_SUITE_BEGIN("functional");

#define TESTS_ENGINE_EXE        TESTS_PROGRAM("engine")
#define TESTS_EDITOR_EXE        TESTS_PROGRAM("editor")
#define TESTS_ENGINE_TIMEOUT_MS 30000
#define TESTS_ENGINE_KILLED     -1 // returned when the game did not quit in time
#define TESTS_FUNCTIONAL_LEVEL  "engine_tests_functional_level.tmp"
#define TESTS_FUNCTIONAL_DUMP   "engine_tests_functional_dump.tmp"
#define TESTS_FUNCTIONAL_FRAMES "10"
#define TESTS_FUNCTIONAL_LOG    "engine_tests_functional.log"
#define TESTS_FUNCTIONAL_OUTPUT "engine_tests_functional_output.tmp" // what it writes to its console: out of the test report

/** Launches bin/<executable> with these arguments and does not wait: TestsWaitEngine does. Minimized and without the focus
 * (--window minimized), so it does not get in the way of whoever is working; starting minimized used to crash the game, and
 * this also keeps checking it. */
/** Launches bin/<executable> (the engine by default) with these arguments, its own log, the configuration's defaults (--config none), and
 * its window minimized (out of the way of whoever works) or "normal" (the performance tests: a GPU that presents as in the game). */
static platform_process_t*
TestsStartEngine(char *arguments, const char *executable = TESTS_ENGINE_EXE, const char *window = "minimized")
{
	TestsInitPlatform();
	REQUIRE_MESSAGE(PlatformFileExists((char*)executable), "bin/" << executable << " does not exist: build it with build.bat / build.sh");

	// Its own log file: the last session's of whoever is working stays. Not the project's configuration (config.h): what somebody
	// has in theirs does not change the tests.
	char *config = TestsContains(arguments, "--config") ? (char*)"" : (char*)"--config none "; // unless the test gives its own
	char *project = TestsContains(arguments, "--project") ? (char*)"" : (char*)"--project " TESTS_PROJECT " ";
	string_t command_line = TestsFormat("%s --window %s %s%s--log " TESTS_FUNCTIONAL_LOG " %s", executable, window, project, config, arguments);
	platform_process_t *process = PlatformProcessStart(command_line.to_cstr(), (char*)".", (char*)TESTS_FUNCTIONAL_OUTPUT);
	REQUIRE_MESSAGE(process != nullptr, "could not launch " << command_line);
	return process;
}

/** Until it quits (killed after TESTS_ENGINE_TIMEOUT_MS). Returns its exit code. */
static s32
TestsWaitEngine(platform_process_t *process)
{
	s32 result = TESTS_ENGINE_KILLED;
	u32 exit_code = 0;
	f64 give_up = PlatformNow() + TESTS_ENGINE_TIMEOUT_MS;
	b32 b_done = false;
	while(!b_done && (PlatformNow() < give_up))
	{
		b_done = PlatformProcessPoll(process, &exit_code);
		if(!b_done)
		{
			PlatformSleep(5.0);
		}
	}
	if(b_done)
	{
		result = (s32)exit_code;
	}
	else
	{
		PlatformProcessKill(process);
		while(!PlatformProcessPoll(process, &exit_code))
		{
			PlatformSleep(5.0);
		}
	}
	PlatformProcessClose(process);
	return result;
}

/** Runs bin/<executable> (the engine by default, or the editor) with these arguments and waits. Returns its exit code. */
static s32
TestsRunEngine(char *arguments, const char *executable = TESTS_ENGINE_EXE)
{
	return TestsWaitEngine(TestsStartEngine(arguments, executable));
}

static void
TestsWriteTextFile(const char *path, char *text)
{
	buffer_t buffer;
	buffer.data = (u8*)text;
	buffer.size = cstr_size(text);
	REQUIRE(SerializerDiskWrite((char*)path, buffer));
}

/** Runs the game on level_text for a few frames with --dump. Returns the exit code; dump gets what it saved. */
static s32
TestsRunLevel(char *level_text, level_desc_t *dump, const char *executable = TESTS_ENGINE_EXE)
{
	TestsWriteTextFile(TESTS_FUNCTIONAL_LEVEL, level_text);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);

	s32 exit_code = TestsRunEngine("--level " TESTS_FUNCTIONAL_LEVEL " --frames " TESTS_FUNCTIONAL_FRAMES
		" --dump " TESTS_FUNCTIONAL_DUMP, executable);

	char error[SERIALIZER_ERROR_MAX];
	b32 b_dump_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_LEVEL);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	CHECK_MESSAGE(b_dump_loaded, "the dump could not be read: " << error);
	return exit_code;
}

static string_t
TestsVec3Text(const char *name, vec3_t v)
{
	char x[TEXT_NUMBER_MAX_CHARS] = {};
	char y[TEXT_NUMBER_MAX_CHARS] = {};
	char z[TEXT_NUMBER_MAX_CHARS] = {};
	TextWriteF32(x, sizeof(x) - 1, v.x);
	TextWriteF32(y, sizeof(y) - 1, v.y);
	TextWriteF32(z, sizeof(z) - 1, v.z);
	return TestsFormat("%s { x %s y %s z %s } ", name, x, y, z);
}

static string_t
TestsCrateActorText(vec3_t position, vec3_t rotation)
{
	return TestsFormat("actor { transform { %s%sscale { x 0.45 y 0.45 z 0.45 } } component Mesh { file_name \"../data/meshes/cube_simple_uv.asset\" "
		"texture_name \"../data/textures/crate.asset\" } }\n", TestsVec3Text("position", position).to_cstr(),
		TestsVec3Text("rotation", rotation).to_cstr());
}

TEST_CASE("the log goes to its file, from the first lines to the last")
{
	REQUIRE(TestsRunEngine("--frames 3") == EngineExitCode_Ok);
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_LOG, &file));
	CHECK(TestsContains((char*)file.data, "[LogEngine] Renderer initialised" PLATFORM_LINE_END));
	CHECK(TestsContains((char*)file.data, "[LogMesh] Importing"));
}

TEST_CASE("--trace records the whole run: the frames of both threads and of the GPU, the engine's functions and the game's")
{
	char *path = (char*)"engine_tests_functional.trace";
	PlatformDeleteFile((char*)path);
	// The level of the tests, not the one of the game: water painted there would draw the meshes twice (its reflection).
	REQUIRE_EQ(TestsRunEngine("--level ../../../tests/data/test_alley.level --frames 20 --game " TESTS_LIBRARY("test_game_a")
	                          " --trace engine_tests_functional.trace"), EngineExitCode_Ok);
	static trace_file_t file;
	char *reason = 0;
	b32 b_read = TraceFileRead(TestsTraceArena(), path, &file, &reason);
	PlatformDeleteFile((char*)path);
	REQUIRE_MESSAGE(b_read, reason);
	REQUIRE_EQ(file.header->thread_count, 3u);
	CHECK(TestsText(file.threads[0].name) == TRACE_THREAD_ENGINE);
	CHECK(TestsText(file.threads[1].name) == TRACE_THREAD_RENDER);
	CHECK(TestsText(file.threads[2].name) == TRACE_THREAD_GPU);

	for(u32 thread = 0; thread < 2; ++thread)
	{
		u32 frames = 0;
		u32 updates = 0;
		u32 meshes = 0;
		for(u32 idx = 0; idx < file.threads[thread].event_count; ++idx)
		{
			trace_event_t *event = &file.events[thread][idx];
			if(event->kind == TraceKind_Frame)
			{
				++frames;
				CHECK_EQ(event->value, frames); // 1, 2, 3... in both
			}
			updates += cstr_compare(file.names[event->name], (char*)"TestGameUpdate") ? 1 : 0;
			meshes += cstr_compare(file.names[event->name], (char*)"RenderMeshes") ? 1 : 0;
		}
		CHECK(frames >= 19);
		CHECK_EQ(updates, (thread == 0) ? 20u : 0u);
		CHECK_EQ(meshes, (thread == 1) ? frames : 0u);
	}

	// The GPU answers some frames later: the last ones are not there, and one it could not measure is skipped.
	u32 last_number = 0;
	u32 gpu_frames = 0;
	u32 shadows = 0;
	for(u32 idx = 0; idx < file.threads[2].event_count; ++idx)
	{
		trace_event_t *event = &file.events[2][idx];
		CHECK(event->end - event->begin < file.header->cpu_frequency); // less than a second
		if(event->kind == TraceKind_Frame)
		{
			CHECK(event->value > last_number);
			last_number = event->value;
			++gpu_frames;
		}
		shadows += cstr_compare(file.names[event->name], (char*)"Shadow maps") ? 1 : 0;
	}
	CHECK(gpu_frames >= 5);
	CHECK_EQ(shadows, gpu_frames);

	u32 draw_calls = 0;
	for(u32 idx = 0; idx < file.threads[1].event_count; ++idx)
	{
		trace_event_t *event = &file.events[1][idx];
		if((event->kind == TraceKind_Counter) && cstr_compare(file.names[event->name], (char*)"Draw calls"))
		{
			++draw_calls;
			CHECK(event->value > 0);
		}
	}
	CHECK(draw_calls >= 19);
}

TEST_CASE("--trace to a place that does not exist is an exit code of its own")
{
	CHECK_EQ(TestsRunEngine("--frames 3 --trace engine_tests_no_such_folder/a.trace"), EngineExitCode_TraceFailed);
}

TEST_CASE("a tool that does not exist is a wrong command line; the game has none")
{
	CHECK_EQ(TestsRunEngine("--tool no_such_tool", TESTS_EDITOR_EXE), EngineExitCode_BadCommandLine);
	CHECK_EQ(TestsRunEngine("--tool telemetry", TESTS_ENGINE_EXE), EngineExitCode_BadCommandLine);
}

TEST_CASE("the X of a tool closes it")
{
	platform_process_t *tool = TestsStartEngine("--tool telemetry --frames 1200", TESTS_EDITOR_EXE);
	b32 b_asked = false;
	for(u32 idx = 0;
		(idx < 100) && !b_asked;
		++idx)
	{
		PlatformSleep(50.0);
		b_asked = TestsAskToClose(tool); // false until its window is there
	}
	CHECK(b_asked);
	f64 closed_at = PlatformNow();
	CHECK_EQ(TestsWaitEngine(tool), EngineExitCode_Ok);
	CHECK(PlatformNow() - closed_at < 5000.0); // and not at the end of its frames
}

TEST_CASE("the default level starts and is still all there when the game quits")
{
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	CHECK(TestsRunEngine("--frames " TESTS_FUNCTIONAL_FRAMES " --dump " TESTS_FUNCTIONAL_DUMP) == EngineExitCode_Ok);

	level_desc_t *expected = TestsLevel(0);
	level_desc_t *dump = TestsLevel(1);
	char error[SERIALIZER_ERROR_MAX];
	// The default the game uses: an empty command line gives it.
	char *no_arguments[] = { (char*)"engine.exe" };
	REQUIRE(CommandLineInit(1, no_arguments));
	REQUIRE(LevelFileLoad(TestsLevelArena(), CommandLineGet((char*)"level"), TestsSharedData(), expected, error));
	b32 b_dump_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_dump_loaded);

	// Same text means same level: the dump of an untouched level is the level.
	CHECK(TestsWriteLevel(dump) == TestsWriteLevel(expected));
}

/** Runs a level of one crate at (1, 0, 1) with test_game_move.dll and gives where the crate ended. */
static vec3_t
TestsRunMoveGame(const char *executable)
{
	level_desc_t *dump = TestsLevel(1);
	TestsWriteTextFile(TESTS_FUNCTIONAL_LEVEL, TestsCrateActorText({ 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }).to_cstr());
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	CHECK_EQ(TestsRunEngine("--game " TESTS_LIBRARY("test_game_move") " --level " TESTS_FUNCTIONAL_LEVEL " --frames " TESTS_FUNCTIONAL_FRAMES
		" --dump " TESTS_FUNCTIONAL_DUMP, executable), EngineExitCode_Ok);
	char error[SERIALIZER_ERROR_MAX];
	b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_LEVEL);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_loaded);
	REQUIRE_EQ(dump->actor_count, 1u);
	return dump->actors[0].transform.position;
}

TEST_CASE("opened from another folder, the engine finds everything: it starts by going to its project (paths.h)")
{
	// From engine/, "../data/levels/test_alley.level" would be a folder that does not exist: the default level must not care.
	TestsInitPlatform();
	char engine_path[PLATFORM_MAX_PATH];
	char engine_folder[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(engine_path, sizeof(engine_path), (char*)TESTS_ENGINE_EXE));
	REQUIRE(PathsAbsolute(engine_folder, sizeof(engine_folder), EngineDir()));
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	string_t command_line = TestsFormat("\"%s\" --project " TESTS_PROJECT " --window minimized --config none --log " TESTS_FUNCTIONAL_LOG " --frames " TESTS_FUNCTIONAL_FRAMES
	                                    " --dump " TESTS_FUNCTIONAL_DUMP, engine_path);
	platform_process_t *process = PlatformProcessStart(command_line.to_cstr(), engine_folder, (char*)TESTS_FUNCTIONAL_OUTPUT);
	REQUIRE_MESSAGE(process != nullptr, "could not launch " << command_line);
	CHECK_EQ(TestsWaitEngine(process), EngineExitCode_Ok);

	// Its relative paths were the project's too: the dump is here, and it is the default level.
	level_desc_t *expected = TestsLevel(0);
	level_desc_t *dump = TestsLevel(1);
	char error[SERIALIZER_ERROR_MAX];
	char *no_arguments[] = { (char*)"engine.exe" };
	REQUIRE(CommandLineInit(1, no_arguments));
	REQUIRE(LevelFileLoad(TestsLevelArena(), CommandLineGet((char*)"level"), TestsSharedData(), expected, error));
	b32 b_dump_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_dump_loaded);
	CHECK(TestsWriteLevel(dump) == TestsWriteLevel(expected));
}

TEST_CASE("a --project that does not exist, or none in the game, is an exit code of its own")
{
	CHECK_EQ(TestsRunEngine((char*)"--project engine_tests_no_such --frames 3"), (s32)EngineExitCode_ProjectFailed);
	CHECK_EQ(TestsRunEngine((char*)"--project engine_tests_no_such --frames 3", TESTS_EDITOR_EXE), (s32)EngineExitCode_ProjectFailed);
	char log[PLATFORM_MAX_PATH];
	REQUIRE(PathsAbsolute(log, sizeof(log), (char*)TESTS_FUNCTIONAL_LOG));
	platform_process_t *process = PlatformProcessStart(TestsFormat("%s --window minimized --log \"%s\"", TESTS_ENGINE_EXE, log).to_cstr(), (char*)".",
	                                                   (char*)TESTS_FUNCTIONAL_OUTPUT);
	REQUIRE(process != nullptr);
	CHECK_EQ(TestsWaitEngine(process), (s32)EngineExitCode_ProjectFailed);
	CHECK(TestsContains(TestsReadTextFile(TESTS_FUNCTIONAL_LOG).to_cstr(), "--project <its folder in projects/>"));
}

TEST_CASE("the default level: the player is born at its player start and possessed, and not saved in the --dump")
{
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(TestsRunEngine("--frames " TESTS_FUNCTIONAL_FRAMES " --dump " TESTS_FUNCTIONAL_DUMP) == EngineExitCode_Ok);
	string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "possessed")); // the game heard its player's on_possessed
	level_desc_t *dump = TestsLevel(1);
	char error[SERIALIZER_ERROR_MAX];
	b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_loaded);
	string_t text = TestsWriteLevel(dump);
	CHECK(TestsContains(text.to_cstr(), "component PlayerStart"));
	CHECK_FALSE(TestsContains(text.to_cstr(), "component Controllable")); // the one born is the game's
}

/* The game's battle levels and what each one has to start with. */
struct tests_battle_level_desc_t
{
	const char *level;
	const char *battle; // what the game says when it reads the board and the units
};

static const tests_battle_level_desc_t k_tests_battle_levels[] =
{
	{ "../data/levels/battle.level",      "Battle on 10 x 8 tiles: 2 heroes, 3 enemies"  },
	{ "../data/levels/city_battle.level", "Battle on 13 x 13 tiles: 2 heroes, 4 enemies" },
	{ "../data/examples/levels/battle_blueprint_example.level", "Battle on 10 x 8 tiles: 2 heroes, 3 enemies" },
};

TEST_CASE("the battle levels: their mode begins with its board and units read from the level, and its unit assets are in the registry")
{
	for(u32 idx = 0;
		idx < (ArrayCount(k_tests_battle_levels));
		++idx)
	{
		tests_battle_level_desc_t *desc = (tests_battle_level_desc_t*)&k_tests_battle_levels[idx];
		CAPTURE(desc->level);
		string_t arguments = TestsFormat("--level %s --frames " TESTS_FUNCTIONAL_FRAMES, desc->level);
		REQUIRE(TestsRunEngine(arguments.to_cstr()) == EngineExitCode_Ok);
		string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
		CHECK(TestsContains(log.to_cstr(), "Game mode Battle begins"));
		CHECK(TestsContains(log.to_cstr(), (char*)desc->battle));
		CHECK_FALSE(TestsContains(log.to_cstr(), "left out"));       // an actor asset with the game's components is read (they are known)
		CHECK_FALSE(TestsContains(log.to_cstr(), "does not fight")); // every unit on the board
		CHECK(TestsContains(log.to_cstr(), "The battle ends"));
	}
}

TEST_CASE("the dialog level: it starts in Explore, Jax and his DialogTrigger read with the game's types, nothing missing")
{
	REQUIRE(TestsRunEngine("--level ../data/levels/dialog_test.level --frames " TESTS_FUNCTIONAL_FRAMES " --dump " TESTS_FUNCTIONAL_DUMP)
	        == EngineExitCode_Ok);
	string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "Game mode Explore begins"));
	CHECK(TestsContains(log.to_cstr(), "2 data assets"));            // Dialog, Quest
	CHECK_FALSE(TestsContains(log.to_cstr(), "left out"));           // DialogTrigger is a component it knows
	CHECK_FALSE(TestsContains(log.to_cstr(), "is not an asset of"));  // its dialog and widget are in the registry
	level_desc_t *dump = TestsLevel(1);
	char error[SERIALIZER_ERROR_MAX];
	b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(b_loaded);
	string_t text = TestsWriteLevel(dump);
	CHECK(TestsContains(text.to_cstr(), "component DialogTrigger"));
	CHECK(TestsContains(text.to_cstr(), "dialog \"../data/dialogs/intro.asset\""));
}

TEST_CASE("the blueprint example level: Jax's blueprint runs by itself, with the functions of the engine and without a problem")
{
	REQUIRE(TestsRunEngine("--level ../data/examples/levels/blueprint_example.level --time-step 16 --frames 150") == EngineExitCode_Ok);
	string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "example_look_around.asset: 1 OnBegin"));
	CHECK(TestsContains(log.to_cstr(), "example_look_around.asset: 3 SpriteSetMirrored"));
	CHECK_FALSE(TestsContains(log.to_cstr(), "[LogBlueprint] Error"));
	CHECK_FALSE(TestsContains(log.to_cstr(), "[LogBlueprint] Warning"));
	CHECK_FALSE(TestsContains(log.to_cstr(), "left out"));
}

TEST_CASE("the game goes to another level and comes back: the engine loads each one, and the game keeps its memory")
{
	REQUIRE(TestsRunEngine("--game " TESTS_LIBRARY("test_game_travel") " --level ../data/levels/" TEST_GAME_TRAVEL_HOME ".level --frames 270")
	        == EngineExitCode_Ok);
	string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "Level: ../data/levels/" TEST_GAME_TRAVEL_AWAY ".level"));
	CHECK(TestsContains(log.to_cstr(), "Travelled: level 1 after 120 updates"));
	CHECK(TestsContains(log.to_cstr(), "Level: ../data/levels/" TEST_GAME_TRAVEL_HOME ".level"));
	CHECK(TestsContains(log.to_cstr(), "Travelled: level 2 after 240 updates"));
}

TEST_CASE("the player controller's actor survives the change of level: the same one, and its blueprint goes on where it was")
{
	// Its blueprint waits 3 seconds and tags its actor: it begins in one level (the change is at 2) and ends in the other (4).
	TestsWriteTextFile("engine_tests_functional.config",
	                   (char*)"version 1 config Engine { player { controller \"../data/tests/actors/test_player_controller.asset\" } }");
	s32 exit_code = TestsRunEngine("--config engine_tests_functional.config --game " TESTS_LIBRARY("test_game_travel") " --level ../data/levels/"
	                               TEST_GAME_TRAVEL_HOME ".level --frames 270");
	PlatformDeleteFile((char*)"engine_tests_functional.config");
	REQUIRE_EQ(exit_code, EngineExitCode_Ok);
	char *log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG).to_cstr();
	char *said = (char*)"Player controller: ";
	u32 said_size = cstr_size(said);
	char *lines[2] = {};
	u32 count = 0;
	for(char *at = log;
		*at;
		++at)
	{
		if(bytes_compare(at, said, said_size))
		{
			REQUIRE(count < ArrayCount(lines));
			lines[count++] = at + said_size;
		}
	}
	REQUIRE_EQ(count, 2u);
	CHECK_FALSE(bytes_compare(lines[0], (char*)"00000000", 8));
	CHECK(bytes_compare(lines[0], lines[1], 8)); // the handle
	CHECK(bytes_compare(lines[0] + 8, (char*)", 2 components", 14)); // its mark and its blueprint, still waiting
	CHECK(bytes_compare(lines[1] + 8, (char*)", 3 components", 14)); // and the tag
}

TEST_CASE("the game moves the level's actors in engine.exe, and never in the editor before Play")
{
	vec3_t played = TestsRunMoveGame(TESTS_ENGINE_EXE);
	CHECK_VEC3(played, TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z);
	vec3_t edited = TestsRunMoveGame(TESTS_EDITOR_EXE);
	CHECK_VEC3(edited, 1.0f, 0.0f, 1.0f);
}

TEST_CASE("without a game that loads the engine says so and quits")
{
	CHECK_EQ(TestsRunEngine("--game " TESTS_LIBRARY("engine_tests_no_such_game") " --frames 10"), EngineExitCode_GameLoadFailed);
	CHECK_EQ(TestsRunEngine("--game " TESTS_LIBRARY("test_game_old") " --frames 10"), EngineExitCode_GameLoadFailed);
}

TEST_CASE("hot reload in engine.exe: the level goes back to its file and the new game starts (slow)")
{
	level_desc_t *dump = TestsLevel(1);
	TestsWriteTextFile(TESTS_FUNCTIONAL_LEVEL, TestsCrateActorText({ 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }).to_cstr());
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	REQUIRE(PlatformCopyFile((char*)TESTS_LIBRARY("test_game_move"), (char*)TESTS_LIBRARY("engine_tests_game")));
	platform_process_t *engine = TestsStartEngine("--game " TESTS_LIBRARY("engine_tests_game") " --level " TESTS_FUNCTIONAL_LEVEL
		" --frames 480 --dump " TESTS_FUNCTIONAL_DUMP);
	PlatformSleep(1500.0); // started, and the crate moved. 480 frames are 4 seconds
	REQUIRE(PlatformCopyFile((char*)TESTS_LIBRARY("test_game_a"), (char*)TESTS_LIBRARY("engine_tests_game"))); // does not move it
	CHECK_EQ(TestsWaitEngine(engine), EngineExitCode_Ok);

	char error[SERIALIZER_ERROR_MAX];
	b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_LEVEL);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	PlatformDeleteFile((char*)TESTS_LIBRARY("engine_tests_game"));
	buffer_t log = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_LOG, &log));
	CHECK(TestsContains((char*)log.data, TESTS_LIBRARY("engine_tests_game") " reloaded"));
	REQUIRE(b_loaded);
	REQUIRE_EQ(dump->actor_count, 1u);
	CHECK_VEC3(dump->actors[0].transform.position, 1.0f, 0.0f, 1.0f);
}

TEST_CASE("actors start where the level puts them")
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

	string_t level_text = TestsText("camera { target { x 2 y 0 z -1.5 } view_height 9.5 }\n");
	for(u32 idx = 0;
		idx < ArrayCount(positions);
		++idx)
	{
		TestsAppend(&level_text, TestsCrateActorText(positions[idx], rotations[idx]).to_cstr());
	}

	level_desc_t *dump = TestsLevel(0);
	CHECK(TestsRunLevel(level_text.to_cstr(), dump) == EngineExitCode_Ok);

	REQUIRE(dump->actor_count == ArrayCount(positions));
	for(u32 idx = 0;
		idx < dump->actor_count;
		++idx)
	{
		CAPTURE(idx);
		CHECK(bytes_compare(&dump->actors[idx].transform.position, &positions[idx], sizeof(vec3_t)));
		CHECK(bytes_compare(&dump->actors[idx].transform.rotation, &rotations[idx], sizeof(vec3_t)));
		REQUIRE(dump->actors[idx].component_count == 1);
		CHECK(cstr_compare((char*)NameText(TestsMesh(&dump->actors[idx], 0)->texture_name), "../data/textures/crate.asset"));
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

	string_t level_text = TestsText("");
	for(u32 idx = 0;
		idx < ArrayCount(sprites);
		++idx)
	{
		char height[TEXT_NUMBER_MAX_CHARS] = {};
		TextWriteF32(height, sizeof(height) - 1, sprites[idx].height);
		TestsAppend(&level_text, TestsFormat("actor { transform { %s} component Sprite { texture_name "
			"\"../data/textures/sprite_test.asset\" height %s } }\n", TestsVec3Text("position", sprites[idx].position).to_cstr(),
			height).to_cstr());
	}
	// And one actor with both a mesh and a sprite.
	TestsAppend(&level_text, "actor { transform { position { x 1 y 0 z 1 } } component Mesh { file_name \"../data/meshes/cube_simple_uv.asset\" "
		"texture_name \"../data/textures/crate.asset\" } component Sprite { texture_name \"../data/textures/sprite_test.asset\" } }\n");

	level_desc_t *dump = TestsLevel(0);
	CHECK(TestsRunLevel(level_text.to_cstr(), dump) == EngineExitCode_Ok);
	REQUIRE(dump->actor_count == ArrayCount(sprites) + 1);
	for(u32 idx = 0;
		idx < ArrayCount(sprites);
		++idx)
	{
		CAPTURE(idx);
		CHECK(bytes_compare(&dump->actors[idx].transform.position, &sprites[idx].position, sizeof(vec3_t)));
		REQUIRE(dump->actors[idx].component_count == 1);
		REQUIRE(dump->actors[idx].components[0].type == ComponentType_Sprite);
		sprite_component_t *sprite = (sprite_component_t*)dump->actors[idx].components[0].data;
		CHECK(sprite->height == sprites[idx].height);
		CHECK(cstr_compare(NameText(sprite->texture_name), "../data/textures/sprite_test.asset"));
	}

	level_actor_desc_t *both = &dump->actors[ArrayCount(sprites)];
	REQUIRE(both->component_count == 2);
	CHECK(both->components[0].type == ComponentType_Mesh);
	CHECK(both->components[1].type == ComponentType_Sprite);
}

TEST_CASE("the level can fill every actor slot")
{
	string_t level_text = TestsText("");
	for(u32 idx = 0;
		idx < TESTS_MAX_ACTORS;
		++idx)
	{
		TestsAppend(&level_text, TestsCrateActorText({ (f32)(idx % 5), 0.45f, (f32)(idx / 5) }, { 0.0f, 0.0f, 0.0f }).to_cstr());
	}

	level_desc_t *dump = TestsLevel(0);
	CHECK(TestsRunLevel(level_text.to_cstr(), dump) == EngineExitCode_Ok);
	REQUIRE(dump->actor_count == TESTS_MAX_ACTORS);
	CHECK(dump->actors[TESTS_MAX_ACTORS - 1].transform.position.x == (f32)((TESTS_MAX_ACTORS - 1) % 5));
}

TEST_CASE("the configuration's limits and memory: more actors than the default with limits.max_actors raised, and not without it")
{
	u32 count = TESTS_MAX_ACTORS + 72; // 200
	string_t level_text = TestsText("");
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		TestsAppend(&level_text, TestsCrateActorText({ (f32)(idx % 10), 0.45f, (f32)(idx / 10) }, { 0.0f, 0.0f, 0.0f }).to_cstr());
	}
	TestsWriteTextFile(TESTS_FUNCTIONAL_LEVEL, level_text.to_cstr());
	TestsWriteTextFile("engine_tests_functional.config", (char*)"version 1 config Engine { limits { max_actors 300 } memory { game 96 } }");

	// The default (128): the level does not fit.
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	CHECK_EQ(TestsRunEngine("--level " TESTS_FUNCTIONAL_LEVEL " --frames " TESTS_FUNCTIONAL_FRAMES), EngineExitCode_LevelLoadFailed);
	string_t log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "too many actors (limits.max_actors"));

	// Raised to 300: every one of them starts, and is in the dump.
	CHECK_EQ(TestsRunEngine("--config engine_tests_functional.config --level " TESTS_FUNCTIONAL_LEVEL " --frames " TESTS_FUNCTIONAL_FRAMES
	                        " --dump " TESTS_FUNCTIONAL_DUMP), EngineExitCode_Ok);
	log = TestsReadTextFile(TESTS_FUNCTIONAL_LOG);
	CHECK(TestsContains(log.to_cstr(), "Engine config read from engine_tests_functional.config"));
	static level_desc_t *dump = LevelDescCreate(&g_memory.permanent, 300); // not in TestsLevelArena: the file is read there
	REQUIRE(dump != nullptr);
	char error[SERIALIZER_ERROR_MAX];
	b32 b_dump_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_FUNCTIONAL_DUMP, TestsSharedData(), dump, error);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_LEVEL);
	PlatformDeleteFile((char*)TESTS_FUNCTIONAL_DUMP);
	PlatformDeleteFile((char*)"engine_tests_functional.config");
	REQUIRE_MESSAGE(b_dump_loaded, error);
	CHECK_EQ(dump->actor_count, count);
}

TEST_CASE("an empty level runs with no actors and the default camera")
{
	level_desc_t *dump = TestsLevel(0);
	CHECK(TestsRunLevel("# empty\n", dump) == EngineExitCode_Ok);
	CHECK(dump->actor_count == 0);

	camera_t default_camera;
	CameraIsometricInit(&default_camera, { 0.0f, 0.0f, 0.0f });
	CHECK(dump->camera.view_height == default_camera.view_height);
}

TEST_CASE("a broken level: the game reports it in the exit code and runs empty, without crashing")
{
	level_desc_t *dump = TestsLevel(0);
	string_t broken = TestsCrateActorText({ 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f });
	TestsAppend(&broken, "actor { component Laser { } }\n");
	CHECK(TestsRunLevel(broken.to_cstr(), dump) == EngineExitCode_LevelLoadFailed);
	CHECK(dump->actor_count == 0); // loading is all or nothing
}

/** Width and height from the PNG header (IHDR, big endian, right after the 8 byte signature and the chunk header). */
static void
TestsReadPNGSize(const char *path, u32 *width, u32 *height)
{
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)path, &file));
	REQUIRE(file.size > 24);
	u8 *at = file.data + 16;
	*width = ((u32)at[0] << 24) | ((u32)at[1] << 16) | ((u32)at[2] << 8) | (u32)at[3];
	*height = ((u32)at[4] << 24) | ((u32)at[5] << 16) | ((u32)at[6] << 8) | (u32)at[7];
}

TEST_CASE("--width/--height render exactly that size, and the render tests' device the same image every time")
{
	const char *paths[] = { "engine_tests_render_a.tmp", "engine_tests_render_b.tmp" };
	for(u32 idx = 0;
		idx < ArrayCount(paths);
		++idx)
	{
		PlatformDeleteFile((char*)paths[idx]);
		CHECK(TestsRunEngine(TestsFormat(TESTS_RENDER_DEVICE " --width 1280 --height 720 --time-step 16 --frames 5 --screenshot %s",
		                                 paths[idx]).to_cstr()) == EngineExitCode_Ok);
	}

	u32 width = 0;
	u32 height = 0;
	TestsReadPNGSize(paths[0], &width, &height);
	CHECK(width == 1280);
	CHECK(height == 720);

	// WARP (Windows) and Metal on one Mac are deterministic: the same level gives the same bytes. The goldens count on it.
	buffer_t a = {};
	buffer_t b = {};
	arena_t *arena = TestsLevelArena();
	REQUIRE(PlatformReadFile(arena, (char*)paths[0], &a));
	REQUIRE(PlatformReadFile(arena, (char*)paths[1], &b));
	CHECK(a.size == b.size);
	CHECK(bytes_compare(a.data, b.data, (u32)a.size));

	PlatformDeleteFile((char*)paths[0]);
	PlatformDeleteFile((char*)paths[1]);
}

TEST_CASE("without a project: the editor is the list of them, the engine says it needs one")
{
	// The arguments as they are, without the project the other tests give.
	const char *programs[] = { TESTS_EDITOR_EXE, TESTS_ENGINE_EXE };
	s32 exit_codes[] = { EngineExitCode_Ok, EngineExitCode_ProjectFailed };
	for(u32 idx = 0;
		idx < ArrayCount(programs);
		++idx)
	{
		CAPTURE(programs[idx]);
		string_t command = TestsFormat("%s --window minimized --frames 5 --log " TESTS_FUNCTIONAL_LOG, programs[idx]);
		platform_process_t *process = PlatformProcessStart(command.to_cstr(), (char*)".", (char*)TESTS_FUNCTIONAL_OUTPUT);
		REQUIRE(process != nullptr);
		CHECK_EQ(TestsWaitEngine(process), exit_codes[idx]);
	}
}

/** The library of the project the tests build. */
struct tests_built_project_t : tests_new_projects_t
{
	~tests_built_project_t()
	{
		PlatformDeleteFile((char*)TESTS_LIBRARY(TESTS_PROJECT_FOLDER));
	}
};

TEST_CASE_FIXTURE(tests_built_project_t, "a new project builds as it comes, and it runs (slow)")
{
	project_t project;
	REQUIRE(ProjectCreate(&project, TestsLevelStrings(), (char*)TESTS_PROJECT_NAME));
	char command[PLATFORM_MAX_PATH];
	text_format(command, sizeof(command), (char*)PLATFORM_BUILD_GAME_COMMAND(GAME_BUILD_MODE), project.folder);
	platform_process_t *build = PlatformProcessStart(command, EngineDir(), (char*)TESTS_FUNCTIONAL_OUTPUT);
	REQUIRE(build != nullptr);
	u32 exit_code = 1;
	f64 give_up = PlatformNow() + 180000.0;
	while(!PlatformProcessPoll(build, &exit_code) && (PlatformNow() < give_up))
	{
		PlatformSleep(20.0);
	}
	PlatformProcessClose(build);
	string_t said = TestsReadTextFile(TESTS_FUNCTIONAL_OUTPUT);
	CAPTURE(said);
	REQUIRE_EQ(exit_code, 0u);

	// Its own level, with its own configuration: the crate has turned.
	CHECK_EQ(TestsRunEngine("--project " TESTS_PROJECT_FOLDER " --config ../data/engine.config --frames 20 --dump " TESTS_FUNCTIONAL_DUMP), EngineExitCode_Ok);
	string_t log = TestsReadTextFile(TestsProjectPath(TESTS_PROJECT_FOLDER, "saved/" TESTS_FUNCTIONAL_LOG).to_cstr());
	CAPTURE(log);
	CHECK(TestsContains(log.to_cstr(), "Game started"));
	const char *whose[] = { "[LogConfig] Error", "[LogLevel] Error", "[LogAssetRegistry] Error", "[LogGameModule] Error", "[LogBlueprint] Error", "[LogGame] Error" };
	for(u32 idx = 0;
		idx < ArrayCount(whose);
		++idx)
	{
		CHECK_FALSE(TestsContains(log.to_cstr(), (char*)whose[idx]));
	}
	string_t dump = TestsReadTextFile(TestsProjectPath(TESTS_PROJECT_FOLDER, "saved/" TESTS_FUNCTIONAL_DUMP).to_cstr());
	CHECK(TestsContains(dump.to_cstr(), "component Spin"));
	CHECK(TestsContains(dump.to_cstr(), "name \"Crate\""));
	CHECK_EQ(TestsRunEngine("--project " TESTS_PROJECT_FOLDER " --config ../data/engine.config --frames 5", TESTS_EDITOR_EXE), EngineExitCode_Ok);
}

TEST_CASE("a bad command line does not start the game")
{
	CHECK(TestsRunEngine("--no_such_option 1") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--frames") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--frames zero") == EngineExitCode_BadCommandLine);
	CHECK(TestsRunEngine("--device vulkan") == EngineExitCode_BadCommandLine);
}

/////////////
/// Save cycle: edit in the editor, save, start again (editor and game): the change is there.

#if WITH_EDITOR

#define TESTS_SAVE_CYCLE_LEVEL "engine_tests_save_cycle.tmp"

/** The editor test fixture, but its world is a level file loaded like the engine does (LiveLevelLoad). */
struct tests_save_cycle_fixture_t : tests_editor_fixture_t
{
	live_level_t live;

	tests_save_cycle_fixture_t()
	{
		// A crate (no components in this process: the real executables below draw it) and a character position.
		TestsWriteTextFile(TESTS_SAVE_CYCLE_LEVEL,
			"# made by the test, not canonical: the first save rewrites it\n"
			"actor { transform { position { x 1 y 0 z 0 } } }\n"
			"actor { transform { position { x -2 y 0 z 3 } } }\n");

		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
		live = {};
		REQUIRE(LiveLevelLoad(&live, (char*)TESTS_SAVE_CYCLE_LEVEL, TestsLevelArena(), TestsSharedData(), &actor_manager,
							  &camera, &lighting, 0));
		REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2);
		first = TestsAliveActor(&actor_manager, 0);
		second = TestsAliveActor(&actor_manager, 1);
		third = 0;
	}

	~tests_save_cycle_fixture_t()
	{
		PlatformDeleteFile((char*)TESTS_SAVE_CYCLE_LEVEL);
	}

	// What EditorRunFrame does with the editor's request.
	void SaveIfAsked()
	{
		if(frame.b_save_request)
		{
			REQUIRE(LiveLevelSave(&live, TestsLevelArena(), &actor_manager, &camera, &lighting, NAME_NONE));
		}
	}

	string_t SavedText()
	{
		buffer_t file = {};
		REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_SAVE_CYCLE_LEVEL, &file));
		return TestsText(file);
	}
};

TEST_CASE_FIXTURE(tests_save_cycle_fixture_t, "save cycle: move with the gizmo, Ctrl+S, the editor and the game start with it")
{
	// A first save writes the canonical text (what any later save diffs against).
	REQUIRE(LiveLevelSave(&live, TestsLevelArena(), &actor_manager, &camera, &lighting, NAME_NONE));
	string_t before = SavedText();

	// Tab selects the crate; drag its X arrow with Ctrl (snap 0.5) from 1.5 to about 3.4: x = 1 + 1.9 -> 3.0.
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == first);
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { 1.5f, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_X);
	TestsEditorPixelOf(&camera, { 3.4f, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	REQUIRE_EQ(first->transform.position.x, 3.0f);

	// Ctrl+S (Ctrl still held).
	BeginFrame();
	SetKeyState(InputKey_S, true);
	Update();
	REQUIRE(frame.b_save_request);
	SaveIfAsked();
	BeginFrame();
	SetKeyState(InputKey_S, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();

	// Only the crate's position line changed: a small diff in git, the rest of the file as it was.
	string_t after = SavedText();
	u32 before_at = 0;
	u32 after_at = 0;
	u32 changed = 0;
	string_t old_line;
	string_t new_line;
	while(TestsNextLine(&before, &before_at, &old_line))
	{
		REQUIRE(TestsNextLine(&after, &after_at, &new_line));
		if(new_line != old_line)
		{
			++changed;
			CHECK(TestsContains(new_line.to_cstr(), "position { x 3 y 0 z 0 }"));
		}
	}
	CHECK_FALSE(TestsNextLine(&after, &after_at, &new_line)); // as many lines as before
	REQUIRE_EQ(changed, 1u);

	// "Restart": the real executables open the saved file.
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_SAVE_CYCLE_LEVEL, &file));
	string_t saved = TestsText(file);
	const char *executables[] = { TESTS_EDITOR_EXE, TESTS_ENGINE_EXE };
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		CAPTURE(TestsText((char*)executables[idx]));
		level_desc_t *dump = TestsLevel(1);
		REQUIRE_EQ(TestsRunLevel(saved.to_cstr(), dump, executables[idx]), EngineExitCode_Ok);
		REQUIRE_EQ(dump->actor_count, 2);
		CHECK_VEC3(dump->actors[0].transform.position, 3.0f, 0.0f, 0.0f);
		CHECK_VEC3(dump->actors[1].transform.position, -2.0f, 0.0f, 3.0f);
	}
}

#define TESTS_PREFAB_FOLDER "engine_tests_prefabs.tmp"

TEST_CASE_FIXTURE(tests_save_cycle_fixture_t, "actor types: make one, place it, save, edit the type; the game starts with what was placed")
{
	// The sprite sends render commands: a mailbox nobody reads (no GPU here).
	tests_mailbox_fixture_t mailbox_fixture;
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	char *texture = (char*)"../data/textures/sprite_test.asset";
	asset_registry = TestsAssets({ { AssetType_Texture, texture } });

	// The first actor: a guard, 2.5 tall.
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = NameFromText(string_table, texture);
	sprite.height = 2.5f;
	component_type_desc_t *sprite_type = ComponentFindType(ComponentType_Sprite);
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(first), &sprite, sprite_type->size, sprite_type->type, sprite_type->on_attached));
	first->name = NameFromText(string_table, (char*)"guard");

	// Save as type, with the button. The file is what EngineSaveActorAsset writes, in a folder of the test.
	SelectFirst();
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, (char*)"Save as type", true);
	REQUIRE(button);
	Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	REQUIRE(frame.b_save_type_request);
	static level_actor_desc_t desc;
	REQUIRE(LevelActorCapture(EditorSelectedActor(&editor), &desc));
	name_t type = ActorAssetSaveNew(TestsSharedData(), (char*)TESTS_PREFAB_FOLDER, &desc);
	REQUIRE(!NameIsNone(type));
	EditorSetType(&editor, type);
	asset_registry = TestsAssets({ { AssetType_Actor, NameText(type) }, { AssetType_Texture, texture } });
	OpenFolder(TESTS_PREFAB_FOLDER);

	// Dragged from the browser to the floor, with Ctrl (snap).
	ui_box_t *row = TestsEditorCard(&editor.ui, NameText(type));
	REQUIRE(row);
	s32 x = (s32)row->rect.x0 + 20;
	s32 y = (s32)row->rect.y0 + 5;
	BeginFrame();
	SetMousePosition(x, y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(x + 10, y);
	Update();
	TestsEditorPixelOf(&camera, { 2.1f, 0.0f, 1.4f }, &x, &y);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	// Ctrl+S (Ctrl still held).
	BeginFrame();
	SetKeyState(InputKey_S, true);
	Update();
	REQUIRE(frame.b_save_request);
	SaveIfAsked();
	BeginFrame();
	SetKeyState(InputKey_S, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	string_t saved_text = SavedText();

	// The type is edited after, with an editor of its own as its tab does: taller. What is placed follows it; the level's file is the same, it
	// only says what is different.
	OpenAsset(NameText(type));
	REQUIRE(NameEquals(editor.selected_asset, type));
	static editor_t type_editor;
	static editor_command_t type_history[EDITOR_UNDO_MAX];
	EditorStateInit(&type_editor, 0, type_history);
	REQUIRE(EditorTypeBegin(&type_editor, &frame, type, 0));
	((sprite_component_t*)EditorTypeActor(&type_editor)->components[0].component)->height = 4.0f;
	static level_actor_desc_t before;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(ActorAssetLoad(TestsSharedData(), NameText(type), &before, error));
	REQUIRE(LevelActorCapture(EditorTypeActor(&type_editor), &desc));
	REQUIRE(ActorAssetSave(NameText(type), &desc)); // what EngineUpdateActorAsset does
	EditorTypeEnd(&type_editor);
	CHECK_EQ(EditorLevelFollowType(&editor, 0, type, &before, &desc), 2u); // the guard it was made from, and the one placed
	CHECK_EQ(((sprite_component_t*)first->components[0].component)->height, 4.0f);
	REQUIRE(LiveLevelSave(&live, TestsLevelArena(), &actor_manager, &camera, &lighting, NAME_NONE));
	CHECK(SavedText() == saved_text);

	b32 b_type_read = ActorAssetLoad(TestsSharedData(), NameText(type), &desc, error);
	string_t type_path = TestsText(NameText(type));
	g_engine_reserver = previous_reserver;
	REQUIRE(b_type_read);
	CHECK_EQ(((sprite_component_t*)desc.components[0].data)->height, 4.0f);

	// The real executables: the level and the type, together.
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_SAVE_CYCLE_LEVEL, &file));
	string_t saved = TestsText(file);
	const char *executables[] = { TESTS_EDITOR_EXE, TESTS_ENGINE_EXE };
	for(const char *executable : executables)
	{
		CAPTURE(TestsText((char*)executable));
		level_desc_t *dump = TestsLevel(1);
		REQUIRE_EQ(TestsRunLevel(saved.to_cstr(), dump, executable), EngineExitCode_Ok);
		REQUIRE_EQ(dump->actor_count, 3u);
		level_actor_desc_t *placed = &dump->actors[2];
		CHECK_VEC3(placed->transform.position, 2.0f, 0.0f, 1.5f);
		REQUIRE(!NameIsNone(placed->type));
		CHECK(TestsText(NameText(placed->type)) == type_path);
		CHECK(NameIsNone(placed->name));
		REQUIRE_EQ(placed->component_count, 1u);
		CHECK_EQ(placed->components[0].type, (u8)ComponentType_Sprite);
		CHECK_EQ(((sprite_component_t*)placed->components[0].data)->height, 4.0f);
	}
	PlatformDeleteFile((char*)type_path.to_cstr());
	TestsRemoveDirectory((char*)TESTS_PREFAB_FOLDER);
}

#endif // WITH_EDITOR

TEST_SUITE_END();
