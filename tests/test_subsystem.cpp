/* subsystem.h: the collection of subsystems, each one in its own sandbox. It runs on the tests' engine memory: every
 * sandbox is put back as it was at the end. */

TEST_SUITE_BEGIN("subsystem");

/** Starts a whole collection on an engine of its own, the sandboxes given back at the end. */
struct tests_subsystem_fixture_t
{
	arena_t sandboxes_before[enum_memory_sandbox_num];
	engine_t *engine;

	tests_subsystem_fixture_t()
	{
		TestsInitEngineMemory();
		for(u32 idx = 0;
			idx < enum_memory_sandbox_num;
			++idx)
		{
			sandboxes_before[idx] = *EngineRequestMemory(idx);
		}
		static engine_t the_engine; // big: not on the stack
		engine = &the_engine;
		bytes_set(engine, 0, sizeof(engine_t));
	}

	~tests_subsystem_fixture_t()
	{
		for(u32 idx = 0;
			idx < enum_memory_sandbox_num;
			++idx)
		{
			*EngineRequestMemory(idx) = sandboxes_before[idx];
		}
	}

	/** Where the struct of the subsystem went: the start of what was free in its sandbox. */
	void *SandboxStart(u32 sandbox)
	{
		return sandboxes_before[sandbox].data + sandboxes_before[sandbox].used;
	}
};

TEST_CASE_FIXTURE(tests_subsystem_fixture_t, "every subsystem starts, its struct at the start of its own sandbox; the config is the one given")
{
	// Read before the rest (ConfigBoot): the engine gives it, and the others read it in their init (the actor manager its limits).
	REQUIRE(SubsystemCollectionInit(&engine->shared_data, false, g_tests_engine->config));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, Config), g_tests_engine->config);

	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, StringTable), SandboxStart(enum_memory_sandbox_string_table));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, ActorManager), SandboxStart(enum_memory_sandbox_actor_manager));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, AssetRegistry), SandboxStart(enum_memory_sandbox_asset_registry));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, AssetManager), SandboxStart(enum_memory_sandbox_asset_manager));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, AddonShapes), SandboxStart(enum_memory_sandbox_addon_shapes));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, AnimationsManager), SandboxStart(enum_memory_sandbox_animations_manager));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, GameModule), SandboxStart(enum_memory_sandbox_game_module));
	CHECK_EQ((void*)SUBSYSTEM(&engine->shared_data, Level), SandboxStart(enum_memory_sandbox_level));
	for(u32 type = 0;
		type < Subsystem_Num;
		++type)
	{
		CHECK_NE(engine->shared_data.subsystems.subsystems[type], nullptr);
	}
}

TEST_CASE_FIXTURE(tests_subsystem_fixture_t, "a subsystem gets the ones above it in its init")
{
	REQUIRE(SubsystemCollectionInit(&engine->shared_data, false, g_tests_engine->config));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AnimationsManager)->shared_data, &engine->shared_data);
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AddonShapes)->string_table, SUBSYSTEM(&engine->shared_data, StringTable));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, GameModule)->shared_data, &engine->shared_data);
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AssetManager)->shared_data, &engine->shared_data);
	// The game's memory is the game sandbox, not the module's.
	arena_t *game_sandbox = EngineRequestMemory(enum_memory_sandbox_game);
	u8 *permanent = SUBSYSTEM(&engine->shared_data, GameModule)->memory.permanent.data;
	CHECK(permanent >= game_sandbox->data);
	CHECK(permanent < game_sandbox->data + game_sandbox->size);
	// The level: no file, the default light, and the level_desc_t of a change in its own sandbox.
	level_t *level = SUBSYSTEM(&engine->shared_data, Level);
	arena_t *level_sandbox = EngineRequestMemory(enum_memory_sandbox_level);
	CHECK_EQ(level->live.path, nullptr);
	lighting_t lighting = LightingDefault();
	CHECK_EQ(level->lighting.ambient.r, lighting.ambient.r);
	CHECK_EQ(level->lighting.ambient.g, lighting.ambient.g);
	CHECK_EQ(level->lighting.ambient.b, lighting.ambient.b);
	CHECK((u8*)level->change.level > (u8*)level);
	CHECK((u8*)level->change.level < level_sandbox->data + level_sandbox->size);
}

TEST_CASE_FIXTURE(tests_subsystem_fixture_t, "a tool starts only the subsystems it uses")
{
	REQUIRE(SubsystemCollectionInit(&engine->shared_data, true, g_tests_engine->config));
	CHECK_NE(SUBSYSTEM(&engine->shared_data, StringTable), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, AssetRegistry), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, AssetManager), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, Level), nullptr); // its frame takes the light from it
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, ActorManager), nullptr);
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AddonShapes), nullptr);
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AnimationsManager), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, GameModule), nullptr); // a tool reads what the game declares (GameModuleReadTypes)
}

TEST_CASE_FIXTURE(tests_subsystem_fixture_t, "a sandbox without room: that one stays 0, the others start")
{
	arena_t *sandbox = EngineRequestMemory(enum_memory_sandbox_animations_manager);
	sandbox->used = sandbox->size; // full
	CHECK_FALSE(SubsystemCollectionInit(&engine->shared_data, false, g_tests_engine->config));
	CHECK_EQ(SUBSYSTEM(&engine->shared_data, AnimationsManager), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, AddonShapes), nullptr);
	CHECK_NE(SUBSYSTEM(&engine->shared_data, GameModule), nullptr); // the ones after it too
}

TEST_CASE("no engine, or a subsystem out of range: 0")
{
	CHECK_EQ(SUBSYSTEM((engine_shared_data_t*)0, AssetManager), nullptr);
	TestsInitEngineMemory();
	CHECK_EQ(SubsystemGet(&g_engine->shared_data, Subsystem_Num), nullptr);
}

TEST_SUITE_END();
