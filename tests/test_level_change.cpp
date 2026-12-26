/* engine.h: another level in place of the one on screen (EngineRequestLevel, level_change_t), and what is unloaded then
 * (AssetManagerUnloadUnused). No GPU: the commands for the render thread are counted and thrown away. */

TEST_SUITE_BEGIN("level_change");

#define TESTS_LEVEL_A "engine_tests_level_a.tmp"
#define TESTS_LEVEL_B "engine_tests_level_b.tmp"
#define TESTS_LEVEL_SAVED_AS_FILE "engine_tests_saved as.level" // in LevelsDir()

struct tests_level_change_fixture_t
{
	arena_t actors_sandbox_before;
	engine_t *engine;
	tests_mailbox_fixture_t mailbox_fixture;
	arena_t mailbox_memory[RENDER_COMMAND_BUFFER_NUM]; // as they were empty
	reserver_t reserver;
	reserver_t *previous_reserver;
	camera_t camera;
	camera_t *previous_camera;
	engine_t *previous_engine;
	u32 commands; // sent by the last Frame

	tests_level_change_fixture_t()
	{
		TestsInitEngineMemory();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		static engine_t the_engine; // big: not on the stack
		static level_desc_t *coming = TestsNewLevel();
		static actor_manager_t actors;
		static asset_registry_t registry;
		static asset_manager_t manager;
		static addon_shapes_t shapes;          // empty: nothing painted, nothing to unload
		static animations_manager_t animations;
		static game_module_t game_module;       // no game loaded
		static level_t level;
		engine = &the_engine;
		bytes_set(engine, 0, sizeof(engine_t));
		// Its own subsystems; the strings, the ones every test shares. It is g_engine while it lives: the components look
		// there.
		engine->shared_data.subsystems.subsystems[Subsystem_StringTable] = TestsLevelStrings();
		engine->config = g_tests_engine->config;
		engine->shared_data.subsystems.subsystems[Subsystem_Config] = g_tests_engine->config;
		engine->shared_data.subsystems.subsystems[Subsystem_ActorManager] = &actors;
		engine->shared_data.subsystems.subsystems[Subsystem_AssetRegistry] = &registry;
		engine->shared_data.subsystems.subsystems[Subsystem_AssetManager] = &manager;
		shapes = {};
		animations = {};
		game_module = {};
		engine->shared_data.subsystems.subsystems[Subsystem_AddonShapes] = &shapes;
		engine->shared_data.subsystems.subsystems[Subsystem_AnimationsManager] = &animations;
		engine->shared_data.subsystems.subsystems[Subsystem_GameModule] = &game_module;
		level = {};
		level.lighting = LightingDefault();
		level.change.level = coming;
		engine->shared_data.subsystems.subsystems[Subsystem_Level] = &level;
		ActorManagerInit(&actors, EngineRequestMemory(enum_memory_sandbox_actor_manager), &engine->shared_data);
		AssetRegistryInit(&registry, 0, &engine->shared_data);
		AssetManagerInit(&manager, 0, &engine->shared_data);

		previous_engine = g_engine;
		previous_camera = g_engine_camera;
		previous_reserver = g_engine_reserver;
		g_engine = engine;
		CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
		g_engine_camera = &camera;
		reserver = {};
		reserver.id = -1;
		g_engine_reserver = &reserver;
		for(u32 idx = 0;
			idx < RENDER_COMMAND_BUFFER_NUM;
			++idx)
		{
			mailbox_memory[idx] = g_render_mailbox->buffer_memory[idx];
		}

		Add("tests_shared.asset", "tests_shared.png");
		Add("tests_only_a.asset", "tests_only_a.png");
		Add("tests_only_b.asset", "tests_only_b.png");
		Write(TESTS_LEVEL_A, "camera { target { x 1 y 0 z 2 } view_height 20 }\n"
		      "actor { name \"a\" component Sprite { texture_name \"tests_shared.asset\" height 1 } }\n"
		      "actor { component Sprite { texture_name \"tests_only_a.asset\" height 1 } }\n");
		Write(TESTS_LEVEL_B, "camera { target { x 5 y 0 z 5 } view_height 10 }\n"
		      "actor { name \"b\" component Sprite { texture_name \"tests_only_b.asset\" height 1 } }\n"
		      "actor { component Sprite { texture_name \"tests_shared.asset\" height 1 } }\n"
		      "actor { }\n");
	}

	~tests_level_change_fixture_t()
	{
		g_engine = previous_engine;
		g_engine_camera = previous_camera;
		g_engine_reserver = previous_reserver;
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
		PlatformDeleteFile((char*)TESTS_LEVEL_A);
		PlatformDeleteFile((char*)TESTS_LEVEL_B);
		PlatformDeleteFile((char*)"./tests_travel_a.level");
		PlatformDeleteFile((char*)"./tests_travel_b.level");
		char saved_as[PLATFORM_MAX_PATH];
		PathsJoin(saved_as, sizeof(saved_as), LevelsDir(), (char*)TESTS_LEVEL_SAVED_AS_FILE);
		PlatformDeleteFile(saved_as);
	}

	void Add(const char *path, const char *source)
	{
		asset_t *asset = &SUBSYSTEM(&engine->shared_data, AssetRegistry)->assets[SUBSYSTEM(&engine->shared_data, AssetRegistry)->count++];
		*asset = {};
		asset->type = AssetType_Texture;
		asset->path = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)path);
		asset->name = NameText(asset->path);
		asset->desc.type = AssetType_Texture;
		asset->desc.texture.source = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)source);
	}

	// The two levels as files of the project, for who asks by name.
	void AddLevels()
	{
		char *paths[] = { (char*)"./tests_travel_a.level", (char*)"./tests_travel_b.level" };
		char *files[] = { (char*)TESTS_LEVEL_A, (char*)TESTS_LEVEL_B };
		for(u32 idx = 0;
			idx < ArrayCount(paths);
			++idx)
		{
			REQUIRE(PlatformCopyFile(files[idx], paths[idx]));
			asset_t *asset = &SUBSYSTEM(&engine->shared_data, AssetRegistry)->assets[SUBSYSTEM(&engine->shared_data, AssetRegistry)->count++];
			*asset = {};
			asset->type = AssetType_Level;
			asset->path = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), paths[idx]);
			asset->name = NameText(asset->path) + 2;
		}
	}

	void Write(const char *path, const char *text)
	{
		TestsWriteTextFile((char*)path, (char*)text);
	}

	// The start of an engine frame. Its commands are thrown away: there is no GPU to run them.
	void Frame()
	{
		ActorManagerBeginFrame(SUBSYSTEM(&engine->shared_data, ActorManager));
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		EngineUpdateLevelChange(engine);
		u32 buffer = (u32)reserver.id;
		commands = g_render_mailbox->command_current[buffer];
		g_render_mailbox->command_current[buffer] = 0;
		g_render_mailbox->buffer_memory[buffer] = mailbox_memory[buffer];
		RenderMailBoxReturnReserver(&reserver);
		RenderMailBoxProcessCommands();
	}

	// Until the change is over, with the unload. Returns the frames it took.
	u32 Finish()
	{
		u32 frames = 0;
		while(SUBSYSTEM(&engine->shared_data, Level)->change.b_active || SUBSYSTEM(&engine->shared_data, Level)->change.b_unload)
		{
			REQUIRE(frames < 10);
			Frame();
			++frames;
		}
		return frames;
	}

	u32 ActorCount()
	{
		return ActorManagerLiveCount(SUBSYSTEM(&engine->shared_data, ActorManager));
	}

	b32 IsLoaded(const char *file)
	{
		name_t string = NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)file);
		for(u32 handle = 1;
			handle < SUBSYSTEM(&engine->shared_data, AssetManager)->texture_count;
			++handle)
		{
			if(NameEquals(SUBSYSTEM(&engine->shared_data, AssetManager)->textures[handle].file, string))
			{
				return true;
			}
		}
		return false;
	}
};

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "another level: the old actors go, the new ones come once their ids are free")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	CHECK_EQ(ActorCount(), 0u); // noted, not done: the frame goes on as it was
	Finish();
	REQUIRE_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(SUBSYSTEM(&engine->shared_data, Level)->live.path, TESTS_LEVEL_A));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, Level)->live.state, (u32)LiveLevel_Loaded);

	engine->view.selected_entity_id = 1;
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	CHECK_EQ(ActorCount(), 2u);
	Frame();
	CHECK_EQ(ActorCount(), 0u);
	CHECK(SUBSYSTEM(&engine->shared_data, Level)->change.b_emptied);
	CHECK_EQ(engine->view.selected_entity_id, (u32)ENTITY_ID_NONE);
	Frame();
	CHECK_EQ(ActorCount(), 0u); // the render thread may still read the old components
	Finish();
	REQUIRE_EQ(ActorCount(), 3u);
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		CHECK_EQ(TestsAliveActor(SUBSYSTEM(&engine->shared_data, ActorManager), idx)->id, idx); // as if it was the first level
	}
	CHECK(cstr_compare(NameText(TestsAliveActor(SUBSYSTEM(&engine->shared_data, ActorManager), 0)->name), "b"));
	CHECK_VEC3(camera.target, 5.0f, 0.0f, 5.0f);
	CHECK_EQ(camera.view_height, 10.0f);
	CHECK_FALSE(SUBSYSTEM(&engine->shared_data, Level)->change.b_emptied);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "another level: a persistent actor goes on, the same one, and the level's are born in order around it")
{
	actor_manager_t *actor_manager = SUBSYSTEM(&engine->shared_data, ActorManager);
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	transform_t transform = TransformIdentity();
	transform.position = { 3.0f, 0.0f, 4.0f };
	actor_handle_t persistent = ActorManagerCreateActor(actor_manager, &transform);
	REQUIRE(ActorManagerActorAddFlags(actor_manager, persistent, ActorFlag_Spawned | ActorFlag_Persistent));
	actor_t *actor = ActorManagerFindActor(actor_manager, persistent);
	u32 id = actor->id;
	REQUIRE_EQ(id, 2u); // after the two of the level

	for(u32 times = 0;
		times < 4;
		++times)
	{
		b32 b_a = (times % 2) != 0;
		REQUIRE(EngineRequestLevel(engine, (char*)(b_a ? TESTS_LEVEL_A : TESTS_LEVEL_B)));
		Finish();
		CHECK_EQ(ActorCount(), (b_a ? 2u : 3u) + 1);
		REQUIRE(ActorManagerFindActor(actor_manager, persistent) == actor);
		CHECK_EQ(actor->transform.position.x, 3.0f);

		// Alive the first; the level's take the lowest ids, without its own.
		u32 expected = 0;
		for(u32 idx = 1;
			idx < ActorCount();
			++idx)
		{
			expected += (expected == id) ? 1 : 0;
			CHECK_EQ(TestsAliveActor(actor_manager, idx)->id, expected);
			++expected;
		}
	}

	// Never saved, and it goes with the game.
	level_t *level = SUBSYSTEM(&engine->shared_data, Level);
	level_desc_t *captured = TestsLevel(0);
	REQUIRE(LevelCapture(actor_manager, &camera, &level->lighting, NAME_NONE, captured));
	CHECK_EQ(captured->actor_count, 2u);
	CHECK_EQ(ActorManagerDestroySpawned(actor_manager), 1u);
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, persistent));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "another level: what both use stays loaded, what nobody uses is unloaded")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	CHECK(IsLoaded("tests_shared.png"));
	CHECK(IsLoaded("tests_only_a.png"));
	u32 shared = AssetManagerTexture(SUBSYSTEM(&engine->shared_data, AssetManager),
	                                 NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)"tests_shared.png"));

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	CHECK_EQ(commands, 1u); // the last frame only unloads: the texture of A
	CHECK(IsLoaded("tests_only_b.png"));
	CHECK_FALSE(IsLoaded("tests_only_a.png"));
	CHECK_EQ(AssetManagerTexture(SUBSYSTEM(&engine->shared_data, AssetManager),
	                             NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), (char*)"tests_shared.png")),
	         shared); // not loaded again
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "100 changes between two levels: no handle, actor id nor memory is lost")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	u32 texture_count = SUBSYSTEM(&engine->shared_data, AssetManager)->texture_count;
	u64 actors_used = EngineRequestMemory(enum_memory_sandbox_actor_manager)->used;
	u64 transient_used = g_memory.transient.used;
	u64 permanent_used = g_memory.permanent.used;
	for(u32 idx = 0;
		idx < 100;
		++idx)
	{
		b32 b_a = (idx % 2) == 0;
		REQUIRE(EngineRequestLevel(engine, (char*)(b_a ? TESTS_LEVEL_A : TESTS_LEVEL_B)));
		Finish();
		REQUIRE_EQ(ActorCount(), b_a ? 2u : 3u);
	}
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AssetManager)->texture_count, texture_count);
	CHECK_EQ(EngineRequestMemory(enum_memory_sandbox_actor_manager)->used, actors_used);
	CHECK_EQ(g_memory.transient.used, transient_used);
	CHECK_EQ(g_memory.permanent.used, permanent_used);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "a broken or missing level changes nothing and says why")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	Write(TESTS_LEVEL_B, "actor { }\nactor { transform { position { x oops } } }\n");
	char *reason = 0;
	CHECK_FALSE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B, &reason));
	REQUIRE(reason != nullptr);
	CHECK(TestsContains(reason, "line 2"));
	CHECK_FALSE(EngineRequestLevel(engine, (char*)"engine_tests_no_such.level"));
	Frame();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(SUBSYSTEM(&engine->shared_data, Level)->live.path, TESTS_LEVEL_A));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "two requests, also half way: the last one wins")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	CHECK_EQ(ActorCount(), 3u);

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Frame();
	REQUIRE(SUBSYSTEM(&engine->shared_data, Level)->change.b_emptied);
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(SUBSYSTEM(&engine->shared_data, Level)->live.path, TESTS_LEVEL_A));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "the game asks for another level: noted, read at the start of the next frame, and only once")
{
	level_t *level = SUBSYSTEM(&engine->shared_data, Level);
	AddLevels();
	LevelRequestChange(&engine->shared_data, (char*)"tests_travel_a");
	CHECK_FALSE(level->change.b_active); // the game is still in the middle of its frame
	Frame();
	CHECK(NameIsNone(level->change.requested));
	Finish();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(level->live.path, "./tests_travel_a.level"));

	// Twice in a frame: the last one.
	LevelRequestChange(&engine->shared_data, (char*)"tests_travel_a");
	LevelRequestChange(&engine->shared_data, (char*)"tests_travel_b");
	Frame();
	Finish();
	CHECK(cstr_compare(level->live.path, "./tests_travel_b.level"));
	Frame();
	CHECK_FALSE(level->change.b_active);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "the game asks for a level that is not there, for none, or stops before it is read: the level stays")
{
	level_t *level = SUBSYSTEM(&engine->shared_data, Level);
	AddLevels();
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	CHECK_FALSE(LevelRequestChange(&engine->shared_data, (char*)"tests_no_such"));
	CHECK_FALSE(LevelRequestChange(&engine->shared_data, (char*)"tests_shared")); // an asset, but not a level
	CHECK_FALSE(LevelRequestChange(&engine->shared_data, (char*)""));
	CHECK_FALSE(LevelRequestChange(&engine->shared_data, 0));
	CHECK(NameIsNone(level->change.requested));

	// In the registry, but its file is gone: said when it is read.
	PlatformDeleteFile((char*)"./tests_travel_b.level");
	CHECK(LevelRequestChange(&engine->shared_data, (char*)"tests_travel_b"));
	Frame();
	CHECK_FALSE(level->change.b_active);
	LevelRequestChange(&engine->shared_data, (char*)"tests_travel_b");
	LevelForgetRequest(&engine->shared_data);
	Frame();
	CHECK_FALSE(level->change.b_active);
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(level->live.path, TESTS_LEVEL_A));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "a new level has no file until Save as, which never writes over another")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	engine_config_camera_t *camera_config = &CONFIG(&engine->shared_data, Engine)->camera;
	f32 default_before = camera_config->view_height_default;
	camera_config->view_height_default = 17.0f;
	EngineNewLevel(engine);
	Finish();
	camera_config->view_height_default = default_before;
	CHECK_EQ(g_engine_camera->view_height, 17.0f); // the zoom of the settings
	CHECK_EQ(ActorCount(), 0u);
	CHECK(SUBSYSTEM(&engine->shared_data, Level)->live.path == nullptr);
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, Level)->live.state, (u32)LiveLevel_New);
	char *reason = 0;
	CHECK_FALSE(EngineSaveLevel(engine, &reason));
	CHECK(TestsContains(reason, "no file"));

	CHECK_FALSE(EngineSaveLevelAs(engine, (char*)"", &reason));
	CHECK_FALSE(EngineSaveLevelAs(engine, (char*)"test_alley", &reason)); // exists
	CHECK(TestsContains(reason, "already"));
	CHECK(SUBSYSTEM(&engine->shared_data, Level)->live.path == nullptr);

	transform_t transform = TransformIdentity();
	REQUIRE_FALSE(ActorHandleIsNone(ActorManagerCreateActor(SUBSYSTEM(&engine->shared_data, ActorManager), &transform)));
	REQUIRE(EngineSaveLevelAs(engine, (char*)"engine/tests:saved as", &reason));
	char *path = SUBSYSTEM(&engine->shared_data, Level)->live.path;
	char expected[PLATFORM_MAX_PATH];
	PathsJoin(expected, sizeof(expected), LevelsDir(), (char*)TESTS_LEVEL_SAVED_AS_FILE);
	CHECK(TestsContains(path, expected));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, Level)->live.state, (u32)LiveLevel_Loaded);
	CHECK(PlatformFileExists(path));
	CHECK(EngineSaveLevel(engine, &reason)); // from now on, Ctrl+S is enough
	CHECK(AssetRegistryFind(SUBSYSTEM(&engine->shared_data, AssetRegistry), NameFromText(SUBSYSTEM(&engine->shared_data, StringTable), path)) != nullptr);
	PlatformDeleteFile((char*)path);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "a captured level comes back with its path and its state")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(SUBSYSTEM(&engine->shared_data, ActorManager), &camera, &SUBSYSTEM(&engine->shared_data, Level)->lighting, NAME_NONE, captured));
	live_level_t live = SUBSYSTEM(&engine->shared_data, Level)->live;
	live.state = LiveLevel_LoadedWithWarnings; // still refused by Ctrl+S afterwards

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	EngineRestoreLevel(engine, captured, &live);
	Finish();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(SUBSYSTEM(&engine->shared_data, Level)->live.path, TESTS_LEVEL_A));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, Level)->live.state, (u32)LiveLevel_LoadedWithWarnings);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);
}

#define TESTS_TRIP_BLUEPRINT "engine_tests_trip.tmp"
#define TESTS_TRIP_COVERS "{ id 1 function \"OnLevelAsked\" next { 2 } }" \
	"{ id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"0.3\" } } }" \
	"{ id 3 function \"LevelLoad\" }" \
	"{ id 4 function \"OnLevelReady\" next { 5 } }" \
	"{ id 5 function \"WaitSeconds\" values { { name \"seconds\" text \"0.3\" } } }"

/* The game plays, with a player controller whose actor has a blueprint. */
struct tests_trip_fixture_t : tests_level_change_fixture_t
{
	player_controller_t player_controller;
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
	level_t *level;

	tests_trip_fixture_t()
	{
		player_controller = {};
		engine_shared_data_t *shared_data = &engine->shared_data;
		shared_data->subsystems.subsystems[Subsystem_PlayerController] = &player_controller;
		shared_data->subsystems.subsystems[Subsystem_BlueprintManager] = &blueprint_manager;
		PlayerControllerInit(&player_controller, 0, shared_data);
		BlueprintManagerInit(&blueprint_manager, 0, shared_data);
		arena_t memory = TestsReflectedAssetMemory();
		REQUIRE(AssetManagerInit(SUBSYSTEM(shared_data, AssetManager), &memory, shared_data));
		SUBSYSTEM(shared_data, GameModule)->shared_data = shared_data;
		SUBSYSTEM(shared_data, GameModule)->b_running = true;
		level = SUBSYSTEM(shared_data, Level);
		AddLevels();
		asset_t *asset = &SUBSYSTEM(shared_data, AssetRegistry)->assets[SUBSYSTEM(shared_data, AssetRegistry)->count++];
		*asset = {};
		asset->type = AssetType_Blueprint;
		asset->path = NameFromText(TestsLevelStrings(), (char*)TESTS_TRIP_BLUEPRINT);
		asset->name = NameText(asset->path);
		REQUIRE(EngineRequestLevel(engine, (char*)"./tests_travel_a.level"));
		Finish();
		PlayerControllerEnsureActor(&player_controller, SUBSYSTEM(shared_data, ActorManager), NAME_NONE);
	}

	~tests_trip_fixture_t()
	{
		SUBSYSTEM(&engine->shared_data, GameModule)->b_running = false;
		AssetManagerClearReflected(SUBSYSTEM(&engine->shared_data, AssetManager));
		PlatformDeleteFile((char*)TESTS_TRIP_BLUEPRINT);
	}

	void Blueprint(const char *nodes)
	{
		TestsWriteTextFile((char*)TESTS_TRIP_BLUEPRINT, TestsFormat("version 1 asset Blueprint { nodes { %s } }", nodes).to_cstr());
		blueprint_component_t component = { NameFromText(TestsLevelStrings(), (char*)TESTS_TRIP_BLUEPRINT) };
		REQUIRE(ActorManagerActorAddComponent(SUBSYSTEM(&engine->shared_data, ActorManager), player_controller.actor, ComponentType_Blueprint, &component));
		Play(1);
	}

	// Frames of the game, as EngineGameUpdate: between two levels nothing of it runs.
	void Play(u32 frames, f32 dt = 0.1f)
	{
		for(u32 idx = 0;
			idx < frames;
			++idx)
		{
			Frame();
			if(!level->change.b_emptied)
			{
				BlueprintManagerUpdate(&blueprint_manager, dt);
				PlayerControllerUpdateTravel(&engine->shared_data, dt);
			}
		}
	}

	b32 Go(const char *name)
	{
		return PlayerControllerGoToLevel(&engine->shared_data, (char*)name);
	}

	b32 IsReady()
	{
		return BlueprintManagerIsDoing(&blueprint_manager, player_controller.actor, (char*)"OnLevelReady");
	}

	string_t Where()
	{
		return TestsText(level->live.path ? level->live.path : (char*)"");
	}
};

TEST_CASE_FIXTURE(tests_trip_fixture_t, "a trip: it is said, the level is loaded when it is told to, and it is said that it is ready; there and back")
{
	Blueprint(TESTS_TRIP_COVERS);
	for(u32 trip = 0;
		trip < 2;
		++trip)
	{
		const char *from = trip ? "./tests_travel_b.level" : "./tests_travel_a.level";
		const char *to = trip ? "./tests_travel_a.level" : "./tests_travel_b.level";
		REQUIRE(Go(trip ? "tests_travel_a" : "tests_travel_b"));
		CHECK(PlayerControllerIsLeaving(&player_controller));
		Play(2);
		CHECK_EQ(Where(), from); // still the one of before, alive
		CHECK_GT(ActorCount(), 1u);
		CHECK_FALSE(level->change.b_active);
		u32 frames = 0;
		while(PlayerControllerIsLeaving(&player_controller) && (frames < 30))
		{
			CHECK_FALSE(IsReady());
			Play(1);
			++frames;
		}
		CHECK_LT(frames, 30u);
		CHECK_EQ(Where(), to);
		CHECK(IsReady());
		Play(10);
		CHECK_FALSE(IsReady());
	}
	CHECK_EQ(blueprint_manager.error_count, 0u);
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "a trip that nobody hears: the level changes at once")
{
	SUBCASE("no blueprint")
	{
	}
	SUBCASE("one that hears something else")
	{
		Blueprint("{ id 1 function \"OnBegin\" }");
	}
	SUBCASE("only of another level")
	{
		Blueprint("{ id 1 function \"OnLevelAsked\" next { 2 } values { { name \"level\" text \"tests_travel_a\" } } } { id 2 function \"WaitSeconds\" values { { name \"seconds\" text \"9\" } } }");
	}
	REQUIRE(Go("tests_travel_b"));
	CHECK_FALSE(NameIsNone(level->change.requested));
	Play(10);
	CHECK_EQ(Where(), "./tests_travel_b.level");
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "whoever takes long to load the level is waited for, and it is said")
{
	Blueprint("{ id 1 function \"OnLevelAsked\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"7\" } } } { id 3 function \"LevelLoad\" }");
	REQUIRE(Go("tests_travel_b"));
	Play(40);
	CHECK_FALSE(player_controller.travel.b_said);
	Play(20);
	CHECK_EQ(Where(), "./tests_travel_a.level");
	CHECK(player_controller.travel.b_said);
	Play(25);
	CHECK_EQ(Where(), "./tests_travel_b.level");
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "a level that is not there does not begin a trip; one that cannot be read: it is ready with the one there was")
{
	Blueprint(TESTS_TRIP_COVERS);
	CHECK_FALSE(Go("tests_no_such"));
	CHECK_FALSE(PlayerControllerGoToLevel(&engine->shared_data, 0));
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));

	Write("./tests_travel_b.level", "actor { transform { position { x oops } } }\n");
	REQUIRE(Go("tests_travel_b"));
	b32 b_ready = false;
	for(u32 idx = 0;
		idx < 20;
		++idx)
	{
		Play(1);
		b_ready = b_ready || IsReady();
	}
	CHECK(b_ready);
	CHECK_EQ(Where(), "./tests_travel_a.level");
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));
	CHECK_EQ(ActorCount(), 3u); // and the player controller's
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "another level asked for in a trip goes in its place; when the last one is being uncovered, it is another trip")
{
	Blueprint(TESTS_TRIP_COVERS);

	// Not loaded yet.
	REQUIRE(Go("tests_travel_a"));
	Play(1);
	REQUIRE(Go("tests_travel_b"));
	Play(20);
	CHECK_EQ(Where(), "./tests_travel_b.level");

	// Loading.
	REQUIRE(Go("tests_travel_b"));
	while(player_controller.travel.phase == PlayerTravel_Asked)
	{
		Play(1);
	}
	REQUIRE(Go("tests_travel_a"));
	Play(20);
	CHECK_EQ(Where(), "./tests_travel_a.level");
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));

	// Uncovering.
	REQUIRE(Go("tests_travel_a"));
	while(!IsReady())
	{
		Play(1);
	}
	REQUIRE(Go("tests_travel_b"));
	CHECK_EQ(player_controller.travel.phase, (u32)PlayerTravel_Asked);
	Play(20);
	CHECK_EQ(Where(), "./tests_travel_b.level");
	CHECK_FALSE(PlayerControllerIsLeaving(&player_controller));
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "a change of level without a trip says nothing, and a trip right after it is covered")
{
	Blueprint(TESTS_TRIP_COVERS);
	REQUIRE(LevelRequestChange(&engine->shared_data, (char*)"tests_travel_b"));
	b32 b_ready = false;
	for(u32 idx = 0;
		idx < 12;
		++idx)
	{
		Play(1);
		b_ready = b_ready || IsReady();
	}
	CHECK_FALSE(b_ready);
	CHECK_EQ(Where(), "./tests_travel_b.level");
	REQUIRE(Go("tests_travel_a"));
	CHECK_EQ(player_controller.travel.phase, (u32)PlayerTravel_Asked);
}

TEST_CASE_FIXTURE(tests_trip_fixture_t, "Load the level when nobody asked for one: it says so and goes on")
{
	Blueprint("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"LevelLoad\" next { 3 } } { id 3 function \"WaitSeconds\" values { { name \"seconds\" text \"1000\" } } }");
	Play(2);
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, NameFromText(TestsLevelStrings(), (char*)TESTS_TRIP_BLUEPRINT), 2);
	REQUIRE(error);
	CHECK(TestsContains(error->text, (char*)"no level was asked for"));
	CHECK_EQ(blueprint_manager.run_count, 1u);
	CHECK_EQ(Where(), "./tests_travel_a.level");
}

TEST_SUITE_END();
