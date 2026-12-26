/* game_mode.h: the engine ticks the game mode in use; the game declares them (GameModuleData) and registers what each one does. With
 * test_game_modes (build_tests): Walk (the default) and Fight count their begins, updates and ends, and check their frames. */

TEST_SUITE_BEGIN("game_mode");

#define TESTS_GAME_MODE_FIGHT "engine_tests_mode_fight.asset"
#define TESTS_GAME_MODE_BOSS  "engine_tests_mode_boss.asset" // the same rules as the fight's
#define TESTS_MODE_BLUEPRINT  "engine_tests_mode_blueprint.asset"

struct tests_game_mode_fixture_t : tests_game_module_fixture_t
{
	tests_assets_scope_t assets;
	game_mode_manager_t game_mode_manager;
	tests_subsystem_scope_t game_mode_scope;
	level_t screen_level;
	tests_subsystem_scope_t level_scope;

	tests_game_mode_fixture_t() :
		game_mode_scope(Subsystem_GameModeManager, &game_mode_manager),
		level_scope(Subsystem_Level, &screen_level)
	{
		GameModeManagerInit(&game_mode_manager, 0, &g_engine->shared_data);
		arena_t reflected_memory = TestsReflectedAssetMemory();
		AssetManagerInit(assets.asset_manager, &reflected_memory, &g_engine->shared_data);
		screen_level = {};
		Mode(TESTS_GAME_MODE_FIGHT, "Fight");
		Mode(TESTS_GAME_MODE_BOSS, "Fight");
		Build(TESTS_LIBRARY("test_game_modes"));
		REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	}

	~tests_game_mode_fixture_t()
	{
		CONFIG(&g_engine->shared_data, Engine)->game.game_mode = NAME_NONE;
		PlatformDeleteFile((char*)TESTS_GAME_MODE_FIGHT);
		PlatformDeleteFile((char*)TESTS_GAME_MODE_BOSS);
	}

	/** A GameMode asset with these rules. */
	soft_asset_t Mode(const char *file, const char *mode, const char *blueprint = "")
	{
		char text[256];
		text_format(text, sizeof(text), "version 1 asset GameMode { mode \"%s\" blueprint \"%s\" }", mode, blueprint);
		TestsWriteTextFile((char*)file, text);
		soft_asset_t soft = { assets.Add(AssetType_GameMode, file, "") };
		return soft;
	}

	void LevelSays(const char *path)
	{
		screen_level.game_mode = path ? NameFromText(TestsLevelStrings(), (char*)path) : NAME_NONE;
	}

	char *Asset()
	{
		soft_asset_t asset = GameModeManagerActiveAsset(&game_mode_manager);
		return NameIsNone(asset.path) ? (char*)"(none)" : NameText(asset.path);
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

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "the level names the asset it is played with, and the asset its rules")
{
	LevelSays(TESTS_GAME_MODE_FIGHT);
	Update();
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_FIGHT);
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Fight);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 1u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Walk], 0u);
	CHECK_FALSE(State()->b_mode_frame_wrong);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "an asset that is not there, or with rules the game does not have: the default; with nothing registered: nothing runs")
{
	LevelSays("engine_tests_not_there.asset");
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk);
	CHECK(TestsText(Asset()) == "(none)");
	GameModuleStop(&game_module);

	Mode("engine_tests_mode_swim.asset", "Swim");
	LevelSays("engine_tests_mode_swim.asset");
	Update();
	PlatformDeleteFile((char*)"engine_tests_mode_swim.asset");
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk);
	State()->mode_begins[TestGameMode_Walk] = 0;
	GameModuleStop(&game_module);

	Mode("engine_tests_mode_empty.asset", "Unregistered");
	LevelSays("engine_tests_mode_empty.asset");
	Update();
	PlatformDeleteFile((char*)"engine_tests_mode_empty.asset");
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
	LevelSays(TESTS_GAME_MODE_FIGHT);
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

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "a level that says nothing: the configuration's asset; the level's goes first")
{
	config_t *config = SUBSYSTEM(&g_engine->shared_data, Config);
	CONFIG(&g_engine->shared_data, Engine)->game.game_mode = NameFromText(&config->string_table, (char*)TESTS_GAME_MODE_FIGHT);
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Fight);
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_FIGHT);

	LevelSays(TESTS_GAME_MODE_BOSS);
	GameModuleLevelLoaded(&game_module);
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_BOSS);
}

TEST_CASE_FIXTURE(tests_game_mode_fixture_t, "an asset asked for while it runs: the same rules by another asset start over; by their number, no asset")
{
	LevelSays(TESTS_GAME_MODE_FIGHT);
	Update();
	soft_asset_t boss = { NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_MODE_BOSS) };
	REQUIRE(GameModeManagerRequestAsset(&game_mode_manager, boss));
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_FIGHT); // not yet
	Update();
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_BOSS);
	CHECK_EQ(State()->mode_ends[TestGameMode_Fight], 1u);
	CHECK_EQ(State()->mode_begins[TestGameMode_Fight], 2u);

	// One that is not there asks for nothing.
	soft_asset_t nobody = { NameFromText(TestsLevelStrings(), (char*)"engine_tests_not_there.asset") };
	CHECK_FALSE(GameModeManagerRequestAsset(&game_mode_manager, nobody));
	Update();
	CHECK(TestsText(Asset()) == TESTS_GAME_MODE_BOSS);

	REQUIRE(GameModeManagerRequest(&game_mode_manager, TestGameMode_Walk));
	Update();
	CHECK_EQ(GameModeManagerActive(&game_mode_manager), (u32)TestGameMode_Walk);
	CHECK(TestsText(Asset()) == "(none)");
	GameModuleStop(&game_module);
	CHECK(TestsText(Asset()) == "(none)");
}

/* The fight has a blueprint; the boss, with the same rules, has none. The fight says one event, "TestsOnFight". The blueprint says what it did by the
 * actors it destroys. */
struct tests_mode_blueprint_t : tests_game_mode_fixture_t
{
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
	tests_subsystem_scope_t blueprint_scope;
	blueprint_functions_added_t functions_before;
	blueprint_function_desc_t row;

	tests_mode_blueprint_t() :
		blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager)
	{
		BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
		row = {};
		row.kind = BlueprintFunction_Event;
		row.name = (char*)"TestsOnFight";
		row.help = (char*)"";
		row.asset_type = AssetType_GameMode;
		row.game_mode = TestGameMode_Fight;
		functions_before = g_blueprint_functions_added;
		BlueprintFunctionsAdd(&row, 1);
		Mode(TESTS_GAME_MODE_FIGHT, "Fight", TESTS_MODE_BLUEPRINT);
		assets.Add(AssetType_Blueprint, TESTS_MODE_BLUEPRINT, "");
	}

	~tests_mode_blueprint_t()
	{
		GameModuleUnload(&game_module); // while the blueprint manager is there
		g_blueprint_functions_added = functions_before;
		PlatformDeleteFile((char*)TESTS_MODE_BLUEPRINT);
	}

	void Blueprint(const char *text)
	{
		string_t file = TestsFormat("version 1\nasset Blueprint { %s }", text);
		TestsWriteTextFile(TESTS_MODE_BLUEPRINT, file.to_cstr());
	}

	actor_handle_t Actor(const char *name)
	{
		transform_t transform = {};
		transform.scale = { 1.0f, 1.0f, 1.0f };
		actor_handle_t handle = ActorManagerCreateActor(&actor_manager, &transform);
		ActorManagerFindActor(&actor_manager, handle)->name = NameFromText(TestsLevelStrings(), (char*)name);
		return handle;
	}

	b32 IsThere(actor_handle_t actor)
	{
		return ActorManagerFindActor(&actor_manager, actor) != 0;
	}

	/** What the body of a MY_FUNCTION(Event, Class=Fight) does. */
	u32 SayFight()
	{
		soft_asset_t blueprint = GameModeManagerActiveBlueprint(&game_mode_manager, TestGameMode_Fight);
		return NameIsNone(blueprint.path) ? 0 : BlueprintManagerSendEvent(&blueprint_manager, ACTOR_HANDLE_NONE, blueprint, (char*)"TestsOnFight", 0);
	}

	/** A frame, as the engine's: the game and then its blueprints. */
	void Frame()
	{
		Update();
		BlueprintManagerUpdate(&blueprint_manager, 0.01f);
	}
};

TEST_CASE_FIXTURE(tests_mode_blueprint_t, "the blueprint of the asset in use hears its mode: it begins, what its rules say, it ends; nobody else's does")
{
	actor_handle_t begun = Actor("begun");
	actor_handle_t fought = Actor("fought");
	actor_handle_t ended = Actor("ended");
	Blueprint("nodes { { id 1 function \"OnModeBegin\" next { 2 } } { id 2 function \"ActorDestroy\" target \"begun\" }"
	          "{ id 3 function \"TestsOnFight\" next { 4 } } { id 4 function \"ActorDestroy\" target \"fought\" }"
	          "{ id 5 function \"OnModeEnd\" next { 6 } } { id 6 function \"ActorDestroy\" target \"ended\" } }");

	// Another mode, and the same rules by another asset: it is not told.
	Frame();
	CHECK_EQ(SayFight(), 0u);
	LevelSays(TESTS_GAME_MODE_BOSS);
	GameModuleLevelLoaded(&game_module);
	CHECK_EQ(SayFight(), 0u);
	Frame();
	CHECK(IsThere(begun));
	CHECK(IsThere(ended));

	LevelSays(TESTS_GAME_MODE_FIGHT);
	GameModuleLevelLoaded(&game_module);
	Frame();
	CHECK_FALSE(IsThere(begun));
	CHECK(IsThere(fought));
	CHECK_EQ(SayFight(), 1u);
	Frame();
	CHECK_FALSE(IsThere(fought));

	// The end is done there and then: nothing of it is left for the next mode.
	CHECK(IsThere(ended));
	LevelSays(TESTS_GAME_MODE_BOSS);
	GameModuleLevelLoaded(&game_module);
	CHECK_FALSE(IsThere(ended));
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_mode_blueprint_t, "when the mode ends, what its blueprint was doing is cut and its properties begin again; the end does not wait")
{
	actor_handle_t never = Actor("never");
	Blueprint("properties { { name \"times\" type BlueprintProperty_Number text \"5\" } }"
	          "nodes { { id 1 function \"OnModeBegin\" next { 2 } }"
	          "{ id 2 function \"PropertyAddNumber\" next { 3 } values { { name \"property\" text \"times\" } { name \"amount\" text \"1\" } } }"
	          "{ id 3 function \"WaitSeconds\" next { 4 } values { { name \"seconds\" text \"0.03\" } } } { id 4 function \"ActorDestroy\" target \"never\" }"
	          "{ id 5 function \"OnModeEnd\" next { 6 } } { id 6 function \"WaitSeconds\" next { 4 } values { { name \"seconds\" text \"0.01\" } } } }");
	name_t path = NameFromText(TestsLevelStrings(), (char*)TESTS_MODE_BLUEPRINT);
	name_t times = NameFromText(TestsLevelStrings(), (char*)"times");
	LevelSays(TESTS_GAME_MODE_FIGHT);
	Frame();
	blueprint_memory_t *memory = BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE);
	REQUIRE(memory);
	CHECK_EQ(*(s32*)BlueprintMemoryValue(memory, times), 6);
	CHECK_EQ(blueprint_manager.run_count, 1u);

	// Asked for while it runs: the other one.
	soft_asset_t boss = { NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_MODE_BOSS) };
	REQUIRE(GameModeManagerRequestAsset(&game_mode_manager, boss));
	for(u32 idx = 0;
		idx < 10;
		++idx)
	{
		Frame();
	}
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK(BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE) == nullptr);
	CHECK(IsThere(never));

	// Again: from the start.
	soft_asset_t fight = { NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_MODE_FIGHT) };
	REQUIRE(GameModeManagerRequestAsset(&game_mode_manager, fight));
	Frame();
	memory = BlueprintManagerFindMemory(&blueprint_manager, path, ACTOR_HANDLE_NONE);
	REQUIRE(memory);
	CHECK_EQ(*(s32*)BlueprintMemoryValue(memory, times), 6);

	// The game stops: the same.
	GameModuleStop(&game_module);
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK(IsThere(never));
}

TEST_CASE_FIXTURE(tests_mode_blueprint_t, "a box changes the game mode, the next frame; one that is not there changes nothing, and in the editor only a GameMode can be picked")
{
	Blueprint("nodes { { id 1 function \"OnModeBegin\" next { 2 } }"
	          "{ id 2 function \"GameModeChange\" values { { name \"mode\" text \"" TESTS_GAME_MODE_BOSS "\" } } } }");
	LevelSays(TESTS_GAME_MODE_FIGHT);
	GameModuleLevelLoaded(&game_module);
	Frame();
	CHECK(TestsText(NameText(GameModeManagerActiveAsset(&game_mode_manager).path)) == TESTS_GAME_MODE_FIGHT);
	Frame();
	CHECK(TestsText(NameText(GameModeManagerActiveAsset(&game_mode_manager).path)) == TESTS_GAME_MODE_BOSS);

	soft_asset_t nobody = { NameFromText(TestsLevelStrings(), (char*)"../data/game_modes/nobody.asset") };
	GameModeChange(&g_engine->shared_data, nobody);
	Frame();
	CHECK(TestsText(NameText(GameModeManagerActiveAsset(&game_mode_manager).path)) == TESTS_GAME_MODE_BOSS);

	CHECK_EQ(EditorSoftAssetClass(MetaType_function_GameModeChange_t, (char*)"mode"), (u32)AssetType_GameMode);
}

TEST_CASE_FIXTURE(tests_mode_blueprint_t, "an event that a mode never says is found: an actor's, another mode's")
{
	blueprint_asset_t *blueprint = push_struct_zeroed(&g_memory.transient, blueprint_asset_t);
	blueprint->nodes[0].id = 1;
	blueprint->nodes[0].function = NameFromText(TestsLevelStrings(), (char*)"OnModeBegin");
	blueprint->nodes[1].id = 2;
	blueprint->nodes[1].function = NameFromText(TestsLevelStrings(), (char*)"TestsOnFight");
	CHECK(BlueprintFindEventNotOfMode(blueprint, TestGameMode_Fight) == nullptr);
	CHECK(TestsText(BlueprintFindEventNotOfMode(blueprint, TestGameMode_Walk)) == "TestsOnFight");
	blueprint->nodes[1].function = NameFromText(TestsLevelStrings(), (char*)"OnBegin");
	CHECK(TestsText(BlueprintFindEventNotOfMode(blueprint, TestGameMode_Fight)) == "OnBegin");
}

TEST_CASE("the project's game modes: every one has rules the game has, and the levels and the configurations name one that is there")
{
	TestsInitEngineMemory();
	tests_assets_scope_t assets;
	arena_t reflected_memory = TestsReflectedAssetMemory();
	AssetManagerInit(assets.asset_manager, &reflected_memory, &g_engine->shared_data);
	AssetRegistryScan(assets.asset_registry, AssetsDir(), TestsSharedData());
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(TestsSharedData(), GameModeManager);
	u32 modes = 0;
	for(u32 idx = 0;
		idx < assets.asset_registry->count;
		++idx)
	{
		asset_t *asset = &assets.asset_registry->assets[idx];
		CAPTURE(NameText(asset->path));
		SCRATCH_ARENA(&g_memory.transient);
		if(asset->type == AssetType_GameMode)
		{
			soft_asset_t soft = { asset->path };
			game_mode_asset_t *game_mode = (game_mode_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_GameMode);
			REQUIRE(game_mode);
			u32 type = GameModeManagerFindModeByName(game_mode_manager, game_mode->mode);
			CHECK(type != 0);
			if(!NameIsNone(game_mode->blueprint.path))
			{
				blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, game_mode->blueprint, AssetType_Blueprint);
				REQUIRE(blueprint);
				CHECK(BlueprintFindEventNotOfMode(blueprint, type) == nullptr);
			}
			++modes;
		}
		else if(asset->type == AssetType_Level)
		{
			level_desc_t *level = TestsLevel(0);
			char error[SERIALIZER_ERROR_MAX];
			REQUIRE(LevelFileLoad(TestsLevelArena(), NameText(asset->path), TestsSharedData(), level, error));
			asset_t *named = NameIsNone(level->game_mode) ? 0 : AssetRegistryFind(assets.asset_registry, level->game_mode);
			CHECK((NameIsNone(level->game_mode) || (named && (named->type == AssetType_GameMode))));
		}
	}
	CHECK(modes >= 2);
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		// As it is written in the project's files.
		SCRATCH_ARENA(&g_memory.transient);
		buffer_t text = {};
		REQUIRE(PlatformReadFile(temp_arena, (char*)(idx ? "../data/game.config" : "../data/engine.config"), &text));
		char *path = (char*)(idx ? "../data/game_modes/battle.asset" : "../data/game_modes/explore.asset");
		CHECK(PlatformFileExists(path));
		bool b_named = false;
		u32 length = cstr_size(path);
		for(u64 at = 0;
			at + length <= text.size;
			++at)
		{
			b_named = b_named || bytes_compare((char*)text.data + at, path, length);
		}
		CHECK(b_named);
	}
}

TEST_SUITE_END();
