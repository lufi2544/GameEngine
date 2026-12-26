/* game_module.h: loading, starting, stopping and hot reloading the game's library (game.dll / game.dylib), with the test games
 * of tests/game/ (build_tests.bat / build_tests.sh build them). No window nor GPU: the actors have no components. */

TEST_SUITE_BEGIN("game_module");

#define TESTS_GAME_DLL TESTS_LIBRARY("engine_tests_game") // what the game_module watches: the tests put one game or another there

struct tests_game_module_fixture_t
{
	arena_t actors_sandbox_before;
	arena_t game_sandbox_before;
	actor_manager_t actor_manager;
	tests_subsystem_scope_t actors_scope; // the game module moves these
	game_module_t game_module;
	tests_subsystem_scope_t module_scope; // the engine's GameModule while it lives (what reads a level again asks it)
	input_t input;

	tests_game_module_fixture_t() :
		actors_scope(Subsystem_ActorManager, &actor_manager),
		module_scope(Subsystem_GameModule, &game_module)
	{
		TestsInitPlatform();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);

		// The game's memory is the game sandbox, all of it: given back at the end. The engine's is zero the first time
		// (VirtualAlloc), and so is this one for every test.
		arena_t *game_sandbox = EngineRequestMemory(enum_memory_sandbox_game);
		game_sandbox_before = *game_sandbox;
		bytes_set(game_sandbox->data, 0, (u32)game_sandbox->size);

		input = {};
		PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");
		arena_t module_memory = TestsGameModuleMemory(); // a copy: GameModuleInit cuts what it takes
		GameModuleInit(&game_module, &module_memory, &g_engine->shared_data);
	}

	~tests_game_module_fixture_t()
	{
		GameModuleUnload(&game_module);
		TestsUseRealGameModuleData(); // a test game's types (none, or Stats) are in use now
		PlatformDeleteFile((char*)TESTS_GAME_DLL);
		PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");
		*EngineRequestMemory(enum_memory_sandbox_game) = game_sandbox_before;
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
	}

	/** As a build that ends: this test game is the DLL now. */
	void Build(const char *name)
	{
		REQUIRE_MESSAGE(PlatformFileExists(name), "bin/" << name << " does not exist: build it with build_tests.bat / build_tests.sh");
		REQUIRE(PlatformCopyFile((char*)name, (char*)TESTS_GAME_DLL));
	}

	void LoadA()
	{
		Build(TESTS_LIBRARY("test_game_a"));
		REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	}

	void Update()
	{
		GameModuleUpdate(&game_module, &input, 0.01f);
	}

	test_game_state_t *State()
	{
		return (test_game_state_t*)game_module.memory.permanent.data;
	}
};

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "loading does not start the game: its first frame does")
{
	LoadA();
	CHECK(GameModuleIsLoaded(&game_module));
	CHECK_FALSE(game_module.b_running);
	CHECK_EQ(State()->code, 0u);

	Update();
	Update();
	CHECK(game_module.b_running);
	CHECK_EQ(State()->code, 1u);
	CHECK_EQ(State()->updates, 2u);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "Play, Stop, Play: every start finds its memory empty")
{
	LoadA();
	Update();
	Update();
	push_size(&game_module.memory.transient, 100);

	GameModuleStop(&game_module);
	CHECK_FALSE(game_module.b_running);
	CHECK(State()->b_stopped);
	State()->b_stopped = 0;
	GameModuleStop(&game_module); // stopped already: GameShutdown does not run again
	CHECK_FALSE(State()->b_stopped);

	State()->b_stopped = true;
	Update();
	CHECK_FALSE(State()->b_dirty_start);
	CHECK_EQ(State()->updates, 1u);
	CHECK_EQ(game_module.memory.permanent.used, (u64)sizeof(test_game_state_t));
	CHECK_EQ(game_module.memory.transient.used, 0u);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "the game asks to be over: only one that runs, and it is forgotten when it stops")
{
	LoadA();
	GameModuleAskQuit(0);
	GameModuleAskQuit(&game_module);
	CHECK_FALSE(game_module.b_quit_asked);
	Update();
	GameQuit(game_module.shared_data);
	CHECK(game_module.b_quit_asked);
	CHECK(game_module.b_running); // whoever runs it stops it
	GameModuleStop(&game_module);
	CHECK_FALSE(game_module.b_quit_asked);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "another level: only a game that runs is told")
{
	LoadA();
	GameModuleLevelLoaded(&game_module);
	CHECK_EQ(State()->levels_loaded, 0u);
	Update();
	CHECK_EQ(State()->levels_loaded, 0u);
	GameModuleLevelLoaded(&game_module);
	CHECK_EQ(State()->levels_loaded, 1u);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "hot reload: the old code stops the game and the new one starts from zero")
{
	LoadA();
	Update();
	Update();
	CHECK_FALSE(GameModuleHotReload(&game_module)); // nothing new

	Build(TESTS_LIBRARY("test_game_b"));
	CHECK(GameModuleHotReload(&game_module));
	CHECK_FALSE(game_module.b_running);
	CHECK_EQ(State()->stopped_by, 1u);
	CHECK_FALSE(GameModuleHotReload(&game_module)); // once

	Update();
	CHECK_EQ(State()->code, 2u);
	CHECK_EQ(State()->updates, 1u);
	CHECK_FALSE(State()->b_dirty_start);

	// And back: the names of the copies take turns.
	Build(TESTS_LIBRARY("test_game_a"));
	CHECK(GameModuleHotReload(&game_module));
	Update();
	CHECK_EQ(State()->code, 1u);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "hot reload of a DLL that does not load: the game goes on with the code it had")
{
	LoadA();
	Update();

	u32 failed = 0;
	const char *bad_games[] = { TESTS_LIBRARY("test_game_old"), TESTS_LIBRARY("test_game_other_structs"), TESTS_LIBRARY("test_game_incomplete") };
	for(u32 idx = 0;
		idx < ArrayCount(bad_games);
		++idx)
	{
		CAPTURE(TestsText((char*)bad_games[idx]));
		Build(bad_games[idx]);
		CHECK_FALSE(GameModuleHotReload(&game_module));
		CHECK_EQ(game_module.failed_count, ++failed);
		CHECK_FALSE(GameModuleHotReload(&game_module)); // tried once, not every frame
		CHECK_EQ(game_module.failed_count, failed);
		Update();
		CHECK_EQ(State()->updates, 1 + failed);
	}

	REQUIRE(PlatformWriteFile((char*)TESTS_GAME_DLL, (void*)"not a library", 13));
	CHECK_FALSE(GameModuleHotReload(&game_module));
	CHECK_EQ(game_module.failed_count, ++failed);
	Update();
	CHECK_EQ(State()->code, 1u);
	CHECK_EQ(State()->updates, 1 + failed);

	Build(TESTS_LIBRARY("test_game_b"));
	CHECK(GameModuleHotReload(&game_module));
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "hot reload waits: for the build to end, and for who has the DLL open")
{
	LoadA();
	Update();
	Build(TESTS_LIBRARY("test_game_b"));

	REQUIRE(PlatformWriteFile((char*)TESTS_GAME_DLL ".lock", (void*)"x", 1));
	CHECK_FALSE(GameModuleHotReload(&game_module));
	PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");

	tests_file_block_t block = {};
	REQUIRE(TestsBlockFile((char*)TESTS_GAME_DLL, &block));
	CHECK_FALSE(GameModuleHotReload(&game_module));
	CHECK_FALSE(GameModuleHotReload(&game_module));
	CHECK_EQ(game_module.failed_count, 0u);
	Update();
	CHECK_EQ(State()->code, 1u);
	TestsUnblockFile(&block);

	CHECK(GameModuleHotReload(&game_module));
	Update();
	CHECK_EQ(State()->code, 2u);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "a first load that fails leaves the stubs, which can be called")
{
	CHECK_FALSE(GameModuleLoad(&game_module, (char*)TESTS_LIBRARY("engine_tests_no_such_game")));
	CHECK_FALSE(GameModuleIsLoaded(&game_module));
	Update();
	GameModuleLevelLoaded(&game_module);
	GameModuleStop(&game_module);

	Build(TESTS_LIBRARY("test_game_old"));
	CHECK_FALSE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	CHECK_FALSE(GameModuleIsLoaded(&game_module));
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "loading deletes the copies left behind, and nothing else in the folder")
{
	char left_behind[GAME_PATH_MAX];
	char notes[GAME_PATH_MAX];
	PathsJoin(left_behind, sizeof(left_behind), LoadedDir(), (char*)"game_1_0" PLATFORM_LIBRARY_EXTENSION);
	PathsJoin(notes, sizeof(notes), LoadedDir(), (char*)"engine_tests_notes.tmp");
	REQUIRE(PlatformCreateDirectory(LoadedDir()));
	REQUIRE(PlatformWriteFile(left_behind, (void*)"x", 1));
	REQUIRE(PlatformWriteFile(notes, (void*)"x", 1));
	LoadA();
	CHECK_FALSE(PlatformFileExists(left_behind));
	CHECK(PlatformFileExists(notes));
	PlatformDeleteFile(notes);

	char copy[GAME_PATH_MAX];
	text_format(copy, sizeof(copy), (char*)"%s", game_module.code.path);
	CHECK(PlatformFileExists(copy));
	GameModuleUnload(&game_module);
	CHECK_FALSE(PlatformFileExists(copy));
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "actors: the game moves them while it runs, and not while it stops")
{
	transform_t transform = TransformIdentity();
	transform.position = { 1.0f, 0.0f, 1.0f };
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);

	Build(TESTS_LIBRARY("test_game_move"));
	REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	CHECK_VEC3(actor->transform.position, 1.0f, 0.0f, 1.0f); // loaded, not started
	Update();
	CHECK_VEC3(actor->transform.position, TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z);

	// What the game calls are the engine's own functions, with the engine's shared_data.
	engine_api_t *api = &game_module.api;
	actor_manager_t *game_actor_manager = SUBSYSTEM(game_module.shared_data, ActorManager);
	CHECK_EQ(game_actor_manager, &actor_manager);
	CHECK_EQ(api->ActorManagerLiveCount(game_actor_manager), 1u);
	static u8 handles_memory[sizeof(actor_handle_t) * 4];
	arena_t handles_arena = {};
	handles_arena.data = handles_memory;
	handles_arena.size = sizeof(handles_memory);
	u32 alive_count = 0;
	actor_handle_t *alive = api->ActorManagerAliveActors(&handles_arena, game_actor_manager, &alive_count);
	REQUIRE_EQ(alive_count, 1u);
	CHECK_EQ(alive[0].value, ActorHandleOf(actor).value);
	CHECK_EQ(api->ActorManagerFindActor(game_actor_manager, ActorHandleOf(actor)), actor);
	CHECK_EQ(api->ActorManagerFindActor(game_actor_manager, ACTOR_HANDLE_NONE), nullptr);

	GameModuleStop(&game_module);
	CHECK_FALSE(State()->b_moved_while_stopping);
	CHECK_EQ(State()->actors_while_stopping, 0u);
	// Without actors (shared_data 0 while it stops) nothing is anywhere.
	CHECK_EQ(api->AddonAt(0, 0, transform.position, AddonEffect_Water), 0.0f);
	CHECK_VEC3(actor->transform.position, TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z);
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "actors: the game puts them in a state of their animation with one call, and knows when it ends")
{
	tests_animation_fixture_t animated;
	animation_component_t component = {};
	component.animation = animated.Write("initial 1 state { id 1 } state { id 2 b_loop false frame_count 2 fps 100 }");
	animated.assets.Add(AssetType_Animation, TESTS_ANIMATION_FILE, "");
	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	actor_t *other = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(ATTACH_COMPONENT(&actor_manager, ActorHandleOf(actor), animation_component_t, component, ComponentType_Animation));

	Build(TESTS_LIBRARY("test_game_animate"));
	REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	CHECK_EQ(ACTOR_FIND_COMPONENT(actor, Animation)->player.state, 1u);
	Update();
	CHECK(State()->b_animation_set);
	CHECK(State()->b_animation_missing);
	CHECK_EQ(State()->animation_state, (u32)TEST_GAME_ANIMATION_STATE);
	CHECK_FALSE(State()->b_animation_finished);
	CHECK_EQ(ACTOR_FIND_COMPONENT(actor, Animation)->player.state, 2u);

	AnimationsManagerUpdate(&animated.animations_manager, &actor_manager, 1.0f);
	Update();
	CHECK(State()->b_animation_finished);

	engine_api_t *api = &game_module.api;
	animations_manager_t *animations_manager = SUBSYSTEM(game_module.shared_data, AnimationsManager);
	CHECK_FALSE(api->AnimationsManagerActorState(animations_manager, &actor_manager, ActorHandleOf(other), 0, 0)); // it plays nothing
	CHECK_FALSE(api->AnimationsManagerActorSetState(animations_manager, &actor_manager, ActorHandleOf(other), 1));
	CHECK(api->AnimationsManagerActorState(animations_manager, &actor_manager, ActorHandleOf(actor), 0, 0));
	GameModuleStop(&game_module);
	CHECK_FALSE(State()->b_animated_while_stopping);
}

TEST_SUITE_END();
