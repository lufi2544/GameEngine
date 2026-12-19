/* engine.h: another level in place of the one on screen (EngineRequestLevel, level_change_t), and what is unloaded then
 * (AssetManagerUnloadUnused). No GPU: the commands for the render thread are counted and thrown away. */

TEST_SUITE_BEGIN("level_change");

#define TESTS_LEVEL_A "engine_tests_level_a.tmp"
#define TESTS_LEVEL_B "engine_tests_level_b.tmp"
#define TESTS_LEVEL_SAVED_AS ASSETS_LEVELS_FOLDER "/engine_tests_saved as.level"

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
	asset_registry_t *previous_assets;
	asset_manager_t *previous_manager;
	u32 commands; // sent by the last Frame

	tests_level_change_fixture_t()
	{
		TestsInitEngineMemory();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actors);
		static engine_t the_engine; // big: not on the stack
		static level_desc_t coming;
		engine = &the_engine;
		bytes_set(engine, 0, sizeof(engine_t));
		engine->level_change.level = &coming;
		engine->shared_data.memory = &g_memory;
		engine->shared_data.string_table = *TestsLevelStrings();
		ActorManagerInit(&engine->managers.actor_manager);
		AssetRegistryInit(&engine->assets);
		AssetManagerInit(&engine->asset_manager, &engine->shared_data);

		previous_assets = g_assets;
		previous_manager = g_asset_manager;
		previous_camera = g_engine_camera;
		previous_reserver = g_engine_reserver;
		g_assets = &engine->assets;
		g_asset_manager = &engine->asset_manager;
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
		*TestsLevelStrings() = engine->shared_data.string_table;
		g_assets = previous_assets;
		g_asset_manager = previous_manager;
		g_engine_camera = previous_camera;
		g_engine_reserver = previous_reserver;
		*EngineRequestMemory(enum_memory_sandbox_actors) = actors_sandbox_before;
		PlatformDeleteFile((char*)TESTS_LEVEL_A);
		PlatformDeleteFile((char*)TESTS_LEVEL_B);
		PlatformDeleteFile((char*)TESTS_LEVEL_SAVED_AS);
	}

	void Add(const char *path, const char *source)
	{
		asset_t *asset = &engine->assets.assets[engine->assets.count++];
		*asset = {};
		asset->type = AssetType_Texture;
		asset->path = StringTableRequestString(&engine->shared_data.string_table, (char*)path);
		asset->name = asset->path->to_cstr();
		asset->desc.type = AssetType_Texture;
		asset->desc.texture.source = StringTableRequestString(&engine->shared_data.string_table, (char*)source);
	}

	void Write(const char *path, const char *text)
	{
		REQUIRE(PlatformWriteFile((char*)path, (void*)text, cstr_size((char*)text)));
	}

	// The start of an engine frame. Its commands are thrown away: there is no GPU to run them.
	void Frame()
	{
		ActorManagerBeginFrame(&engine->managers.actor_manager);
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
		while(engine->level_change.b_active || engine->level_change.b_unload)
		{
			REQUIRE(frames < 10);
			Frame();
			++frames;
		}
		return frames;
	}

	u32 ActorCount()
	{
		return ActorManagerLiveCount(&engine->managers.actor_manager);
	}

	b32 IsLoaded(const char *file)
	{
		string_t *string = StringTableRequestString(&engine->shared_data.string_table, (char*)file);
		for(u32 handle = 1;
			handle < engine->asset_manager.texture_count;
			++handle)
		{
			if(engine->asset_manager.textures[handle].file == string)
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
	CHECK(cstr_compare(engine->level.path, TESTS_LEVEL_A));
	CHECK_EQ(engine->level.state, (u32)LiveLevel_Loaded);

	engine->selected_entity_id = 1;
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	CHECK_EQ(ActorCount(), 2u);
	Frame();
	CHECK_EQ(ActorCount(), 0u);
	CHECK(engine->level_change.b_emptied);
	CHECK_EQ(engine->selected_entity_id, (u32)ENTITY_ID_NONE);
	Frame();
	CHECK_EQ(ActorCount(), 0u); // the render thread may still read the old components
	Finish();
	REQUIRE_EQ(ActorCount(), 3u);
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		CHECK_EQ(ActorManagerLiveActor(&engine->managers.actor_manager, idx)->id, idx); // as if it was the first level
	}
	CHECK(cstr_compare(ActorManagerLiveActor(&engine->managers.actor_manager, 0)->name->to_cstr(), "b"));
	CHECK_VEC3(camera.target, 5.0f, 0.0f, 5.0f);
	CHECK_EQ(camera.view_height, 10.0f);
	CHECK_FALSE(engine->level_change.b_emptied);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "another level: what both use stays loaded, what nobody uses is unloaded")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	CHECK(IsLoaded("tests_shared.png"));
	CHECK(IsLoaded("tests_only_a.png"));
	u32 shared = AssetManagerTexture(&engine->asset_manager,
	                                 StringTableRequestString(&engine->shared_data.string_table, (char*)"tests_shared.png"));

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	CHECK_EQ(commands, 1u); // the last frame only unloads: the texture of A
	CHECK(IsLoaded("tests_only_b.png"));
	CHECK_FALSE(IsLoaded("tests_only_a.png"));
	CHECK_EQ(AssetManagerTexture(&engine->asset_manager,
	                             StringTableRequestString(&engine->shared_data.string_table, (char*)"tests_shared.png")),
	         shared); // not loaded again
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "100 changes between two levels: no handle, actor id nor memory is lost")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	u32 texture_count = engine->asset_manager.texture_count;
	u64 actors_used = EngineRequestMemory(enum_memory_sandbox_actors)->used;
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
	CHECK_EQ(engine->asset_manager.texture_count, texture_count);
	CHECK_EQ(EngineRequestMemory(enum_memory_sandbox_actors)->used, actors_used);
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
	CHECK(cstr_compare(engine->level.path, TESTS_LEVEL_A));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "two requests, also half way: the last one wins")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	CHECK_EQ(ActorCount(), 3u);

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Frame();
	REQUIRE(engine->level_change.b_emptied);
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(engine->level.path, TESTS_LEVEL_A));
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "a new level has no file until Save as, which never writes over another")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	EngineNewLevel(engine);
	Finish();
	CHECK_EQ(ActorCount(), 0u);
	CHECK(engine->level.path == nullptr);
	CHECK_EQ(engine->level.state, (u32)LiveLevel_New);
	char *reason = 0;
	CHECK_FALSE(EngineSaveLevel(engine, &reason));
	CHECK(TestsContains(reason, "no file"));

	CHECK_FALSE(EngineSaveLevelAs(engine, (char*)"", &reason));
	CHECK_FALSE(EngineSaveLevelAs(engine, (char*)"test_alley", &reason)); // exists
	CHECK(TestsContains(reason, "already"));
	CHECK(engine->level.path == nullptr);

	transform_t transform = TransformIdentity();
	REQUIRE(ActorManagerCreateActor(&engine->managers.actor_manager, &transform) != nullptr);
	REQUIRE(EngineSaveLevelAs(engine, (char*)"engine/tests:saved as", &reason));
	char *path = engine->level.path;
	CHECK(TestsContains(path, ASSETS_LEVELS_FOLDER "/engine_tests_saved as.level"));
	CHECK_EQ(engine->level.state, (u32)LiveLevel_Loaded);
	CHECK(PlatformFileExists(path));
	CHECK(EngineSaveLevel(engine, &reason)); // from now on, Ctrl+S is enough
	CHECK(AssetRegistryFind(&engine->assets, StringTableRequestString(&engine->shared_data.string_table, path)) != nullptr);
	PlatformDeleteFile((char*)path);
}

TEST_CASE_FIXTURE(tests_level_change_fixture_t, "a captured level comes back with its path and its state")
{
	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_A));
	Finish();
	static level_desc_t captured;
	REQUIRE(LevelCapture(&engine->managers.actor_manager, &camera, &engine->lighting, &captured));
	live_level_t live = engine->level;
	live.state = LiveLevel_LoadedWithWarnings; // still refused by Ctrl+S afterwards

	REQUIRE(EngineRequestLevel(engine, (char*)TESTS_LEVEL_B));
	Finish();
	EngineRestoreLevel(engine, &captured, &live);
	Finish();
	CHECK_EQ(ActorCount(), 2u);
	CHECK(cstr_compare(engine->level.path, TESTS_LEVEL_A));
	CHECK_EQ(engine->level.state, (u32)LiveLevel_LoadedWithWarnings);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);
}

TEST_SUITE_END();
