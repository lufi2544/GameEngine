/* game_loader.h: loading, starting, stopping and hot reloading the game's library (game.dll / game.dylib), with the test games
 * of tests/game/ (build_tests.bat / build_tests.sh build them). No window nor GPU: the actors have no components. */

TEST_SUITE_BEGIN("game_loader");

#include "game/test_game.h"

#define TESTS_GAME_DLL TESTS_LIBRARY("engine_tests_game") // what the loader watches: the tests put one game or another there

struct tests_game_loader_fixture_t
{
	u64 transient_used_before;
	arena_t actors_sandbox_before;
	arena_t memory;
	actor_manager_t actors;
	game_loader_t loader;
	input_t input;

	tests_game_loader_fixture_t()
	{
		TestsInitEngineMemory();
		TestsInitPlatform();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actors);
		ActorManagerInit(&actors);

		transient_used_before = g_memory.transient.used;
		memory = {};
		memory.size = Megabyte(18);
		memory.data = (u8*)push_size(&g_memory.transient, memory.size);
		bytes_set(memory.data, 0, (u32)memory.size); // the engine's is zero the first time (VirtualAlloc)

		input = {};
		PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");
		GameLoaderInit(&loader, &memory, &actors);
	}

	~tests_game_loader_fixture_t()
	{
		GameLoaderUnload(&loader);
		PlatformDeleteFile((char*)TESTS_GAME_DLL);
		PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");
		g_memory.transient.used = transient_used_before;
		*EngineRequestMemory(enum_memory_sandbox_actors) = actors_sandbox_before;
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
		REQUIRE(GameLoaderLoad(&loader, (char*)TESTS_GAME_DLL));
	}

	void Update()
	{
		GameLoaderUpdate(&loader, &input, 0.01f);
	}

	test_game_state_t *State()
	{
		return (test_game_state_t*)loader.memory.permanent.data;
	}
};

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "loading does not start the game: its first frame does")
{
	LoadA();
	CHECK(GameLoaderIsLoaded(&loader));
	CHECK_FALSE(loader.b_running);
	CHECK_EQ(State()->code, 0u);

	Update();
	Update();
	CHECK(loader.b_running);
	CHECK_EQ(State()->code, 1u);
	CHECK_EQ(State()->updates, 2u);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "Play, Stop, Play: every start finds its memory empty")
{
	LoadA();
	Update();
	Update();
	push_size(&loader.memory.transient, 100);

	GameLoaderStop(&loader);
	CHECK_FALSE(loader.b_running);
	CHECK(State()->b_stopped);
	State()->b_stopped = 0;
	GameLoaderStop(&loader); // stopped already: GameShutdown does not run again
	CHECK_FALSE(State()->b_stopped);

	State()->b_stopped = true;
	Update();
	CHECK_FALSE(State()->b_dirty_start);
	CHECK_EQ(State()->updates, 1u);
	CHECK_EQ(loader.memory.permanent.used, (u64)sizeof(test_game_state_t));
	CHECK_EQ(loader.memory.transient.used, 0u);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "another level: only a game that runs is told")
{
	LoadA();
	GameLoaderLevelLoaded(&loader);
	CHECK_EQ(State()->levels_loaded, 0u);
	Update();
	CHECK_EQ(State()->levels_loaded, 0u);
	GameLoaderLevelLoaded(&loader);
	CHECK_EQ(State()->levels_loaded, 1u);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "hot reload: the old code stops the game and the new one starts from zero")
{
	LoadA();
	Update();
	Update();
	CHECK_FALSE(GameLoaderHotReload(&loader)); // nothing new

	Build(TESTS_LIBRARY("test_game_b"));
	CHECK(GameLoaderHotReload(&loader));
	CHECK_FALSE(loader.b_running);
	CHECK_EQ(State()->stopped_by, 1u);
	CHECK_FALSE(GameLoaderHotReload(&loader)); // once

	Update();
	CHECK_EQ(State()->code, 2u);
	CHECK_EQ(State()->updates, 1u);
	CHECK_FALSE(State()->b_dirty_start);

	// And back: the names of the copies take turns.
	Build(TESTS_LIBRARY("test_game_a"));
	CHECK(GameLoaderHotReload(&loader));
	Update();
	CHECK_EQ(State()->code, 1u);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "hot reload of a DLL that does not load: the game goes on with the code it had")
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
		CHECK_FALSE(GameLoaderHotReload(&loader));
		CHECK_EQ(loader.failed_count, ++failed);
		CHECK_FALSE(GameLoaderHotReload(&loader)); // tried once, not every frame
		CHECK_EQ(loader.failed_count, failed);
		Update();
		CHECK_EQ(State()->updates, 1 + failed);
	}

	REQUIRE(PlatformWriteFile((char*)TESTS_GAME_DLL, (void*)"not a library", 13));
	CHECK_FALSE(GameLoaderHotReload(&loader));
	CHECK_EQ(loader.failed_count, ++failed);
	Update();
	CHECK_EQ(State()->code, 1u);
	CHECK_EQ(State()->updates, 1 + failed);

	Build(TESTS_LIBRARY("test_game_b"));
	CHECK(GameLoaderHotReload(&loader));
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "hot reload waits: for the build to end, and for who has the DLL open")
{
	LoadA();
	Update();
	Build(TESTS_LIBRARY("test_game_b"));

	REQUIRE(PlatformWriteFile((char*)TESTS_GAME_DLL ".lock", (void*)"x", 1));
	CHECK_FALSE(GameLoaderHotReload(&loader));
	PlatformDeleteFile((char*)TESTS_GAME_DLL ".lock");

	tests_file_block_t block = {};
	REQUIRE(TestsBlockFile((char*)TESTS_GAME_DLL, &block));
	CHECK_FALSE(GameLoaderHotReload(&loader));
	CHECK_FALSE(GameLoaderHotReload(&loader));
	CHECK_EQ(loader.failed_count, 0u);
	Update();
	CHECK_EQ(State()->code, 1u);
	TestsUnblockFile(&block);

	CHECK(GameLoaderHotReload(&loader));
	Update();
	CHECK_EQ(State()->code, 2u);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "a first load that fails leaves the stubs, which can be called")
{
	CHECK_FALSE(GameLoaderLoad(&loader, (char*)TESTS_LIBRARY("engine_tests_no_such_game")));
	CHECK_FALSE(GameLoaderIsLoaded(&loader));
	Update();
	GameLoaderLevelLoaded(&loader);
	GameLoaderStop(&loader);

	Build(TESTS_LIBRARY("test_game_old"));
	CHECK_FALSE(GameLoaderLoad(&loader, (char*)TESTS_GAME_DLL));
	CHECK_FALSE(GameLoaderIsLoaded(&loader));
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "loading deletes the copies left behind, and nothing else in the folder")
{
	REQUIRE(PlatformCreateDirectory(GAME_LOADED_FOLDER));
	REQUIRE(PlatformWriteFile((char*)GAME_LOADED_FOLDER "/game_1_0" PLATFORM_LIBRARY_EXTENSION, (void*)"x", 1));
	REQUIRE(PlatformWriteFile((char*)GAME_LOADED_FOLDER "/engine_tests_notes.tmp", (void*)"x", 1));
	LoadA();
	CHECK_FALSE(PlatformFileExists(GAME_LOADED_FOLDER "/game_1_0" PLATFORM_LIBRARY_EXTENSION));
	CHECK(PlatformFileExists(GAME_LOADED_FOLDER "/engine_tests_notes.tmp"));
	PlatformDeleteFile((char*)GAME_LOADED_FOLDER "/engine_tests_notes.tmp");

	char copy[GAME_PATH_MAX];
	text_format(copy, sizeof(copy), (char*)"%s", loader.code.path);
	CHECK(PlatformFileExists(copy));
	GameLoaderUnload(&loader);
	CHECK_FALSE(PlatformFileExists(copy));
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "actors: the game moves them while it runs, and not while it stops")
{
	transform_t transform = TransformIdentity();
	transform.position = { 1.0f, 0.0f, 1.0f };
	actor_t *actor = ActorManagerCreateActor(&actors, &transform);
	REQUIRE(actor != nullptr);

	Build(TESTS_LIBRARY("test_game_move"));
	REQUIRE(GameLoaderLoad(&loader, (char*)TESTS_GAME_DLL));
	CHECK_VEC3(actor->transform.position, 1.0f, 0.0f, 1.0f); // loaded, not started
	Update();
	CHECK_VEC3(actor->transform.position, TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z);

	engine_api_t *api = &loader.api;
	u32 id = 99;
	CHECK_EQ(api->ActorCount(), 1u);
	CHECK(api->ActorAt(0, &id));
	CHECK_EQ(id, actor->id);
	CHECK_FALSE(api->ActorAt(1, &id));
	CHECK_FALSE(api->ActorTransform(id + 1, &transform)); // free id
	CHECK_FALSE(api->ActorTransform(0xFFFFFFFF, &transform));

	GameLoaderStop(&loader);
	CHECK_FALSE(State()->b_moved_while_stopping);
	CHECK_EQ(State()->actors_while_stopping, 0u);
	CHECK_EQ(api->AddonAt(transform.position, AddonEffect_Water), 0.0f); // nothing is there for it either
	CHECK_VEC3(actor->transform.position, TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z);
}

TEST_CASE_FIXTURE(tests_game_loader_fixture_t, "actors: the game puts them in a state of their animation with one call, and knows when it ends")
{
	tests_animation_fixture_t animated;
	animation_component_t component = {};
	component.animation = animated.Write("initial 1 state { id 1 } state { id 2 b_loop false frame_count 2 fps 100 }");
	animated.assets.Add(AssetType_Animation, TESTS_ANIMATION_FILE, "");
	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerCreateActor(&actors, &transform);
	actor_t *other = ActorManagerCreateActor(&actors, &transform);
	REQUIRE(ATTACH_COMPONENT(actor, animation_component_t, component, ComponentType_Animation));

	Build(TESTS_LIBRARY("test_game_animate"));
	REQUIRE(GameLoaderLoad(&loader, (char*)TESTS_GAME_DLL));
	CHECK_EQ(ACTOR_FIND_COMPONENT(actor, Animation)->player.state, 1u);
	Update();
	CHECK(State()->b_animation_set);
	CHECK(State()->b_animation_missing);
	CHECK_EQ(State()->animation_state, (u32)TEST_GAME_ANIMATION_STATE);
	CHECK_FALSE(State()->b_animation_finished);
	CHECK_EQ(ACTOR_FIND_COMPONENT(actor, Animation)->player.state, 2u);

	AnimationsUpdate(&animated.animations, &actors, 1.0f);
	Update();
	CHECK(State()->b_animation_finished);

	engine_api_t *api = &loader.api;
	CHECK_FALSE(api->ActorAnimationState(other->id, 0, 0)); // it plays nothing
	CHECK_FALSE(api->ActorSetAnimationState(other->id, 1));
	CHECK(api->ActorAnimationState(actor->id, 0, 0));
	GameLoaderStop(&loader);
	CHECK_FALSE(State()->b_animated_while_stopping);
}

TEST_SUITE_END();
