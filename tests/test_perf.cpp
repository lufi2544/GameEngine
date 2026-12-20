/* The performance tests (context/perf_budgets.md): the real game (bin/engine + game) runs scenarios made to load the CPU and the GPU in
 * different ways, records a time of each (--trace, --seconds), and every part of the frame is measured against the budgets the game
 * declares (game/game_perf_budgets.h). Any frame over a section's most is listed at the end of its report, and fails.
 *
 * NOT run by the quick check nor by `all`: only when asked, `run_tests performance` (or `run_tests performance -tc="perf: meshes"`). Only a release
 * build is measured (build.sh|bat all release first). The window is a normal one at 1920 x 1080: the GPU presents as in the game. The
 * recordings stay in traces/perf/<scenario>.trace (open them in Tools > Telemetry) with their report next to them (.txt).
 *
 * The scenarios are written here, from the engine's limits (TESTS_MAX_ACTORS, MAX_LIGHTS, MAX_SHADOW_LIGHTS): they load it as far as it goes
 * today, and grow with it. The battle is the real level. */

TEST_SUITE_BEGIN("performance"); // not "perf": that one is the performance overlay's (core)

#define TESTS_PERF_SECONDS        10   // recorded
#define TESTS_PERF_WARMUP_SECONDS 2.0f // of them, the level loading: not measured
#define TESTS_PERF_LEVEL          "engine_tests_perf_level.tmp"
#define TESTS_PERF_REPORT_SIZE    Kilobyte(64)

enum enum_tests_perf_scenario
{
	TestsPerfScenario_Empty,
	TestsPerfScenario_Meshes,
	TestsPerfScenario_SpritesAnimated,
	TestsPerfScenario_LightsShadows,
	TestsPerfScenario_Battle,
	TestsPerfScenario_Everything,

	TestsPerfScenario_Num
};

struct tests_perf_scenario_desc_t
{
	u32 scenario;      // enum_tests_perf_scenario
	const char *name;
	const char *level; // a level of the game; 0 = written here from the counts
	u32 crates;        // meshes
	u32 sprites;       // animated characters
	u32 lights;
	u32 shadow_lights; // of the lights, the ones with shadows
};

// Every written level has a floor too (one actor).
static const tests_perf_scenario_desc_t k_tests_perf_scenarios[] =
{
	{ TestsPerfScenario_Empty,           "empty",            0,                                  0,              0,              0,          0                 },
	{ TestsPerfScenario_Meshes,          "meshes",           0,                                  TESTS_MAX_ACTORS - 1, 0,              0,          0                 },
	{ TestsPerfScenario_SpritesAnimated, "sprites_animated", 0,                                  0,              TESTS_MAX_ACTORS - 1, 0,          0                 },
	{ TestsPerfScenario_LightsShadows,   "lights_shadows",   0,                                  40,             0,              MAX_LIGHTS, MAX_SHADOW_LIGHTS },
	{ TestsPerfScenario_Battle,          "battle",           "../data/levels/city_battle.level", 0,              0,              0,          0                 },
	{ TestsPerfScenario_Everything,      "everything",       0,                                  40,             40,             40,         MAX_SHADOW_LIGHTS },
};
static_assert((ArrayCount(k_tests_perf_scenarios)) == TestsPerfScenario_Num, "A row per performance scenario, in enum order");
static_assert(1 + TESTS_MAX_ACTORS - 1 <= TESTS_MAX_ACTORS, "A written scenario fits in the level");
static_assert(1 + 40 + MAX_LIGHTS <= TESTS_MAX_ACTORS, "lights_shadows fits in the level");
static_assert(1 + 40 + 40 + 40 <= TESTS_MAX_ACTORS, "everything fits in the level");

static arena_t*
TestsPerfArena()
{
	static arena_t arena; // a recording of seconds of three threads
	if(!arena.data)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(96));
	}
	reset_arena(&arena);
	return &arena;
}

/* Where the idx-th of count things goes: a square grid, a tile apart, around the middle. */
static vec3_t
TestsPerfGridPosition(u32 idx, u32 count, f32 y)
{
	u32 side = 1;
	while(side * side < count)
	{
		++side;
	}
	f32 half = 0.5f * (f32)(side - 1);
	vec3_t position = { (f32)(idx % side) - half, y, (f32)(idx / side) - half };
	return position;
}

/* The text of a written scenario's level: a floor, its crates, its characters and its lights, all on grids over the same floor. */
static string_t
TestsPerfLevelText(tests_perf_scenario_desc_t *desc)
{
	u32 biggest = (desc->crates > desc->sprites) ? desc->crates : desc->sprites;
	biggest = (desc->lights > biggest) ? desc->lights : biggest;
	u32 side = 1;
	while(side * side < biggest)
	{
		++side;
	}
	f32 floor_half = 0.5f * (f32)side + 1.0f;
	string_t text = TestsFormat("camera { target { x 0 y 0 z 0 } view_height %.1f }\n"
		"actor { transform { position { x 0 y -0.1 z 0 } scale { x %.1f y 0.1 z %.1f } } component Mesh { file_name "
		"\"../data/meshes/cube_simple_uv.asset\" texture_name \"../data/textures/floor_tiles.asset\" } }\n",
		2.2f * floor_half, floor_half, floor_half);
	for(u32 idx = 0;
		idx < desc->crates;
		++idx)
	{
		vec3_t at = TestsPerfGridPosition(idx, desc->crates, 0.45f);
		text = TestsFormat("%sactor { transform { position { x %.2f y %.2f z %.2f } scale { x 0.3 y 0.3 z 0.3 } } component Mesh { file_name "
			"\"../data/meshes/cube_simple_uv.asset\" texture_name \"../data/textures/crate.asset\" } }\n", text.to_cstr(), at.x, at.y, at.z);
	}
	for(u32 idx = 0;
		idx < desc->sprites;
		++idx)
	{
		// Between the crates (half a tile off): every one of them animated.
		vec3_t at = TestsPerfGridPosition(idx, desc->sprites, 0.0f);
		text = TestsFormat("%sactor { transform { position { x %.2f y 0 z %.2f } } component Sprite { texture_name \"../data/textures/kira.asset\" "
			"height 1.8 } component Animation { animation \"../data/animations/kira.asset\" } }\n", text.to_cstr(), at.x + 0.5f, at.z + 0.5f);
	}
	for(u32 idx = 0;
		idx < desc->lights;
		++idx)
	{
		vec3_t at = TestsPerfGridPosition(idx, desc->lights, 1.5f);
		f32 colors[3][3] = { { 1.0f, 0.3f, 0.8f }, { 0.2f, 0.8f, 1.0f }, { 1.0f, 0.7f, 0.25f } };
		f32 *color = colors[idx % 3];
		text = TestsFormat("%sactor { transform { position { x %.2f y %.2f z %.2f } } component Light { light { color { r %.2f g %.2f b %.2f } "
			"intensity 2 radius 3 b_shadows %s } } }\n", text.to_cstr(), at.x, at.y, at.z, color[0], color[1], color[2],
			(idx < desc->shadow_lights) ? "true" : "false");
	}
	return text;
}

/* The budgets of the real game, as the engine reads them when it loads it. */
struct tests_perf_t : tests_game_module_fixture_t
{
	perf_budget_table_t budgets;

	tests_perf_t()
	{
		Build(TESTS_LIBRARY("game"));
		REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
		budgets = *GameModulePerfBudgets(&game_module);
		GameModuleUnload(&game_module);
		REQUIRE_MESSAGE(budgets.b_declared, "the game declares no performance budgets (game/game_perf_budgets.h)");
	}

	/** Runs a scenario, records it, measures it and says its report. Fails if a frame went over a section's most. */
	void Run(u32 scenario)
	{
		tests_perf_scenario_desc_t *desc = (tests_perf_scenario_desc_t*)&k_tests_perf_scenarios[scenario];
		CAPTURE(desc->name);
		const char *level = desc->level;
		if(!level)
		{
			TestsWriteTextFile(TESTS_PERF_LEVEL, TestsPerfLevelText(desc).to_cstr());
			level = TESTS_PERF_LEVEL;
		}
		string_t folder = TestsFormat("%s/perf", TracesDir());
		PlatformCreateDirectory(TracesDir());
		PlatformCreateDirectory(folder.to_cstr());
		string_t trace_path = TestsFormat("%s/%s.trace", folder.to_cstr(), desc->name);
		string_t report_path = TestsFormat("%s/%s.txt", folder.to_cstr(), desc->name);
		PlatformDeleteFile(trace_path.to_cstr());

		string_t arguments = TestsFormat("--level %s --width 1920 --height 1080 --seconds %u --trace %s", level, TESTS_PERF_SECONDS,
		                                 trace_path.to_cstr());
		s32 exit_code = TestsWaitEngine(TestsStartEngine(arguments.to_cstr(), TESTS_ENGINE_EXE, "normal"));
		PlatformDeleteFile((char*)TESTS_PERF_LEVEL);
		REQUIRE(exit_code == EngineExitCode_Ok);

		static trace_file_t file;
		char *reason = 0;
		arena_t *arena = TestsPerfArena();
		REQUIRE_MESSAGE(TraceFileRead(arena, trace_path.to_cstr(), &file, &reason), reason);
		REQUIRE_MESSAGE(file.header->b_release, "a debug build was measured: its times say nothing. Build release first (build.sh|bat all release)");

		perf_report_t report;
		REQUIRE(PerfBudgetMeasure(arena, &g_memory.transient, &file, &budgets, TESTS_PERF_WARMUP_SECONDS, &report));
		static char text[TESTS_PERF_REPORT_SIZE];
		u32 used = text_format(text, sizeof(text), (char*)"Scenario %s (%s)\n", desc->name, level);
		PerfBudgetWriteReport(&report, text + used, sizeof(text) - used);
		PlatformWriteFile(report_path.to_cstr(), text, cstr_size(text));
		MESSAGE(text);
		CHECK_MESSAGE(report.b_passed, desc->name << " is over budget: its report says where (also in " << report_path.to_cstr() << ")");
	}
};

TEST_CASE_FIXTURE(tests_perf_t, "perf: empty")
{
	Run(TestsPerfScenario_Empty);
}

TEST_CASE_FIXTURE(tests_perf_t, "perf: meshes")
{
	Run(TestsPerfScenario_Meshes);
}

TEST_CASE_FIXTURE(tests_perf_t, "perf: sprites_animated")
{
	Run(TestsPerfScenario_SpritesAnimated);
}

TEST_CASE_FIXTURE(tests_perf_t, "perf: lights_shadows")
{
	Run(TestsPerfScenario_LightsShadows);
}

TEST_CASE_FIXTURE(tests_perf_t, "perf: battle")
{
	Run(TestsPerfScenario_Battle);
}

TEST_CASE_FIXTURE(tests_perf_t, "perf: everything")
{
	Run(TestsPerfScenario_Everything);
}

TEST_SUITE_END();
