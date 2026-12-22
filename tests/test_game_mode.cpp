/* game_mode.h: the engine ticks the game mode in use; the game declares them (GameModuleData) and registers what each one does. With
 * test_game_modes (build_tests): Walk (the default) and Fight count their begins, updates and ends, and check their frames. */

TEST_SUITE_BEGIN("game_mode");

struct tests_game_mode_fixture_t : tests_game_module_fixture_t
{
	game_mode_manager_t game_mode_manager;
	tests_subsystem_scope_t game_mode_scope;
	level_t screen_level;
	tests_subsystem_scope_t level_scope;

	tests_game_mode_fixture_t() :
		game_mode_scope(Subsystem_GameModeManager, &game_mode_manager),
		level_scope(Subsystem_Level, &screen_level)
	{
		GameModeManagerInit(&game_mode_manager, 0, &g_engine->shared_data);
		screen_level = {};
		Build(TESTS_LIBRARY("test_game_modes"));
		REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	}

	void LevelSays(const char *name)
	{
		screen_level.game_mode = name ? NameFromText(TestsLevelStrings(), (char*)name) : NAME_NONE;
	}
};

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "the game's modes are by number and name, and one is its default")
{
	// The game module added them to the game mode manager when it loaded the DLL.
	CHECK(TestsText(GameModeManagerModeName(&game_mode_manager, TestGameMode_Fight)) == "Fight");
	CHECK(GameModeManagerModeName(&game_mode_manager, TestGameMode_Unregistered + 1) == nullptr);
	CHECK_EQ(GameModeManagerFindModeByName(&game_mode_manager, NameFromText(TestsLevelStrings(), (char*)"Fight")), (u32)TestGameMode_Fight);
	CHECK_EQ(GameModeManagerFindModeByName(&game_mode_manager, NameFromText(TestsLevelStrings(), (char*)"Figh")), 0u);
	CHECK_EQ(GameModeManagerDefaultMode(&game_mode_manager), (u32)TestGameMode_Walk);
	REQUIRE_EQ(GameModeManagerModeCount(&game_mode_manager), 3u);
	CHECK_EQ(GameModeManagerModeAt(&game_mode_manager, 1), (u32)TestGameMode_Fight);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "a level that says nothing: the default begins with the game, is updated every frame, and ends when it stops")
{
	Update();
	CHECK_EQ(State()->modes_registered, 2u); // the row of a mode it does not declare and the one that does not fit are left out
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk);
	CHECK_EQ(State()->mode_begins[TestGameMode_Walk], 1u);
	CHECK_EQ(State()->mode_updates[TestGameMode_Walk], 1u);
	Update();
	CHECK_EQ(State()->mode_updates[TestGameMode_Walk], 2u);
	CHECK(State()->mode_dt == doctest::Approx(0.02f));
	CHECK_FALSE(State()->b_mode_frame_wrong);

	test_game_state_t *state = State();
	GameModuleStop(&game_module);
	CHECK_EQ(state->mode_ends[TestGameMode_Walk], 1u);
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), 0u);
	// Forgotten: its callbacks are code of the DLL.
	CHECK_FALSE(game_mode_manager.registered.modes[TestGameMode_Walk].b_registered);
	CHECK(game_mode_manager.registered.state_memory == nullptr);
	CHECK_FALSE(GameModeManagerRequest(&game_mode_manager, TestGameMode_Walk));
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "the level names the one it is played with")
{
	LevelSays("Fight");
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Fight);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 1u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Walk], 0u);
	CHECK_FALSE(State()->b_mode_frame_wrong);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "a name the game does not have: the default; one with nothing registered: nothing runs")
{
	LevelSays("Swim");
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk);
	GameModuleStop(&game_module);

	LevelSays("Unregistered");
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), 0u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Walk] + State()->mode_begins[TestGameMode_Fight], 0u);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "a request changes it at the next update: the old one ends, the new one begins with its state zero")
{
	Update();
	Update(); // Walk has dirtied the block
	REQUIRE(GameModeManagerRequest(&game_mode_manager, TestGameMode_Fight));
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk); // not yet
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Fight);
	CHECK_EQ(State()->mode_ends[TestGameMode_Walk], 1u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 1u);
	CHECK_EQ(State()->mode_updates[TestGameMode_Fight], 1u);
	CHECK_FALSE(State()->b_mode_state_dirty_at_begin);

	// The same one again starts it over.
	REQUIRE(GameModeManagerRequest(&game_mode_manager, TestGameMode_Fight));
	Update();
	CHECK_EQ(State()->mode_ends[TestGameMode_Fight], 1u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 2u);
	CHECK_FALSE(State()->b_mode_state_dirty_at_begin);

	CHECK_FALSE(GameModeManagerRequest(&game_mode_manager, TestGameMode_Unregistered));
	CHECK_FALSE(GameModeManagerRequest(&game_mode_manager, 9));
	CHECK_FALSE(State()->b_mode_frame_wrong);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "another level: the mode of the last one ends, the new one's begins")
{
	Update();
	LevelSays("Fight");
	GameModuleLevelLoaded(&game_module);
	CHECK_EQ(State()->mode_ends[TestGameMode_Walk], 1u);
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Fight);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 1u);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "new code: the mode ends with the old code, and the new one registers its own")
{
	Update();
	Build(TESTS_LIBRARY("test_game_a")); // no modes
	REQUIRE(GameModuleHotReload(&game_module));
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), 0u);
	CHECK_FALSE(game_mode_manager.registered.modes[TestGameMode_Walk].b_registered);
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), 0u); // it has none
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "a mode draws where the engine says this frame: the world overlay and the debug shapes")
{
	Build(TESTS_LIBRARY("test_game_overlay"));
	REQUIRE(GameModuleHotReload(&game_module));
	static debug_draw_list_t world_overlay;
	static debug_draw_list_t debug_draw;
	DebugDrawClear(&world_overlay);
	DebugDrawClear(&debug_draw);
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	GameModeManagerSetDraw(&game_mode_manager, &camera, &world_overlay, &debug_draw);
	Update();
	CHECK_EQ(world_overlay.vertex_count, (u32)(TEST_GAME_BOARD_SIDE * TEST_GAME_BOARD_SIDE * 6));
	CHECK_EQ(debug_draw.vertex_count, 0u);
	// The game stopping does not take the engine's lists away.
	GameModuleStop(&game_module);
	CHECK(game_mode_manager.world_overlay == &world_overlay);
	GameModeManagerSetDraw(&game_mode_manager, 0, 0, 0);
}

TEST_SUITE_END();
