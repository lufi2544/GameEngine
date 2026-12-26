/* game_module_data.h: the game's own components and their reflection, copied from the DLL (GameModuleData): found like the engine's ones,
 * read and written in levels, refused when they are not valid, and a level read again by name when new code changes them. With
 * the test games test_game_components / test_game_components_b (build_tests); the game module's fixture loads them. */

TEST_SUITE_BEGIN("game_module_data");

struct tests_game_module_data_fixture_t : tests_game_module_fixture_t
{
	void Load(const char *name)
	{
		Build(name);
		REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	}

	component_type_desc_t *Stats()
	{
		return ComponentFindTypeByName((char*)"Stats", 5);
	}
};

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "a game's component is found by its number and its name, and a new one is all zero")
{
	Load(TESTS_LIBRARY("test_game_components"));
	component_type_desc_t *stats = Stats();
	REQUIRE(stats != nullptr);
	CHECK_EQ(stats->type, (u8)TEST_GAME_STATS_TYPE);
	CHECK(ComponentFindType(TEST_GAME_STATS_TYPE) == stats);
	CHECK(ComponentFindType(TEST_GAME_STATS_TYPE + 1) == nullptr);
	CHECK_EQ(stats->size, (u32)sizeof(test_stats_component_t));
	// Only data: nothing of the game runs for it, but it can be edited (on_changed is not 0).
	CHECK(stats->on_attached == nullptr);
	CHECK(stats->on_destroy == nullptr);
	CHECK(stats->on_changed != nullptr);

	test_stats_component_t made;
	bytes_set(&made, 0xCD, sizeof(made));
	ComponentTypeInit(stats, &made); // no default values: what it needs is set in the editor, or by the game's code that makes it
	CHECK_EQ(made.lives, 0);
	CHECK_EQ(made.speed, 0.0f);
	CHECK_EQ(made.team, (u32)TestTeam_Blue);
	CHECK(NameIsNone(made.label));

	// In the list after the engine's ones, which are all still there.
	CHECK(ComponentTypeAt(ComponentTypeCount() - 1) == stats);
	CHECK_EQ(ComponentTypeCount(), (u32)(ComponentType_Num - 1) + 1);
	REQUIRE(ComponentFindTypeByName((char*)"Mesh", 4) != nullptr);
	CHECK_EQ(ComponentFindTypeByName((char*)"Mesh", 4)->type, (u8)ComponentType_Mesh);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "its reflection: the types the engine has are the engine's, its own come after")
{
	Load(TESTS_LIBRARY("test_game_components"));
	component_type_desc_t *stats = Stats();
	REQUIRE(stats != nullptr);
	CHECK(stats->meta_type >= MetaType_num);
	type_definition *type = ReflectionFindType(stats->meta_type);
	REQUIRE(type != nullptr);
	CHECK(TestsText(type->name) == "test_stats_component_t");
	REQUIRE_EQ(type->member_count, 4u);
	CHECK(TestsText(type->members[0].name) == "lives");
	CHECK_EQ(type->members[0].meta_type, (u32)MetaType_s32);
	CHECK_EQ(type->members[1].meta_type, (u32)MetaType_f32);
	CHECK_EQ(type->members[3].meta_type, (u32)MetaType_name_t);

	type_definition *team = ReflectionFindType(type->members[2].meta_type);
	REQUIRE(team != nullptr);
	CHECK((team->flags & TypeFlag_IsEnum) != 0);
	REQUIRE_EQ(team->member_count, 2u);
	CHECK(TestsText(team->members[1].name) == "TestTeam_Red");
	CHECK_EQ(team->members[1].offset, (u32)TestTeam_Red);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "a level names it: read, written back the same, and what the file does not say is zero")
{
	Load(TESTS_LIBRARY("test_game_components"));
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { component Stats { lives 7 speed 2.5 team TestTeam_Red label \"boss\" } }", level));
	REQUIRE_EQ(level->actor_count, 1u);
	REQUIRE_EQ(level->actors[0].component_count, 1u);
	CHECK_EQ(level->actors[0].components[0].type, (u8)TEST_GAME_STATS_TYPE);
	test_stats_component_t *read = (test_stats_component_t*)level->actors[0].components[0].data;
	CHECK_EQ(read->lives, 7);
	CHECK_EQ(read->speed, 2.5f);
	CHECK_EQ(read->team, (u32)TestTeam_Red);
	REQUIRE(!NameIsNone(read->label));
	CHECK(TestsText(NameText(read->label)) == "boss");
	CHECK_EQ(level->warning_count, 0u);

	string_t written = TestsWriteLevel(level);
	CHECK(TestsContains((char*)written.to_cstr(), (char*)"component Stats"));
	level_desc_t *again = TestsLevel(1);
	REQUIRE(TestsReadLevel((char*)written.to_cstr(), again));
	CHECK(TestsWriteLevel(again) == written);

	REQUIRE(TestsReadLevel("actor { component Stats { lives 9 } }", level));
	read = (test_stats_component_t*)level->actors[0].components[0].data;
	CHECK_EQ(read->lives, 9);
	CHECK_EQ(read->speed, 0.0f);
	CHECK(NameIsNone(read->label));
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "an actor gets it by its number like an engine one, and the level captures it")
{
	Load(TESTS_LIBRARY("test_game_components"));
	transform_t transform = TransformIdentity();
	actor_handle_t handle = ActorManagerCreateActor(&actor_manager, &transform);
	REQUIRE(ActorManagerActorAddComponent(&actor_manager, handle, TEST_GAME_STATS_TYPE, 0));
	actor_t *actor = ActorManagerFindActor(&actor_manager, handle);
	REQUIRE_EQ(actor->components_num, 1u);
	CHECK_EQ(((test_stats_component_t*)actor->components[0].component)->lives, 0); // all zero: no default values

	static level_desc_t *captured = TestsNewLevel();
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	lighting_t lighting = LightingDefault();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	REQUIRE_EQ(captured->actors[0].component_count, 1u);
	CHECK_EQ(captured->actors[0].components[0].type, (u8)TEST_GAME_STATS_TYPE);
	CHECK_EQ(((test_stats_component_t*)captured->actors[0].components[0].data)->speed, 0.0f);
	ActorManagerDestroyActor(&actor_manager, handle);
}

/* A valid set of types written here, that each case breaks in one place. */
struct tests_game_module_data_table_t
{
	member_definition members[1];
	type_definition types[3];
	type_definition *table[3];
	class_desc_t game_types[2];
	game_mode_type_desc_t modes[2];
	blueprint_function_desc_t functions[2];
	game_module_data_t types_of_game;

	tests_game_module_data_table_t()
	{
		members[0] = { (char*)"value", 1, 0, 0 };
		types[0] = {};
		types[1] = { (char*)"s32", sizeof(s32), 0, 0, TypeFlag_IsPrimitive, 0 };
		types[2] = { (char*)"tests_bad_t", sizeof(s32), members, 1, TypeFlag_IsStruct, 0 };
		table[0] = 0;
		table[1] = &types[1];
		table[2] = &types[2];
		game_types[0] = { ClassKind_Component, GAME_TYPE_FIRST,     (char*)"Bad",   2 };
		game_types[1] = { ClassKind_Component, GAME_TYPE_FIRST + 1, (char*)"Other", 2 };
		modes[0] = { 1, (char*)"One" };
		modes[1] = { 2, (char*)"Two" };
		types_of_game = {};
		types_of_game.types = game_types;
		types_of_game.type_count = 1;
		types_of_game.reflection = table;
		types_of_game.reflection_count = 3;
		types_of_game.game_modes = modes;
		types_of_game.game_mode_count = 2;
		types_of_game.game_mode_default = 2;
		functions[0] = { BlueprintFunction_Action, (char*)"BadHurt", (char*)"Hurts it.", GAME_TYPE_FIRST, 0, true, 1, 2, 0, {}, 0, 0, (char*)"Hurt it" };
		functions[1] = { BlueprintFunction_Question, (char*)"BadIsHurt", 0, 0, 0, false, 0, 0, 0, {} };
		types_of_game.functions = functions;
		types_of_game.function_count = 2;
	}

	b32 Read()
	{
		return GameModuleDataRead(TestsModuleData(), &types_of_game, (char*)"tests");
	}
};

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "types that are not valid are refused, and the ones in use stay")
{
	Load(TESTS_LIBRARY("test_game_components"));
	REQUIRE(Stats() != nullptr);

	SUBCASE("too big for a component slot (its struct's size, from the reflection)")
	{
		tests_game_module_data_table_t bad;
		bad.types[2].size = MAX_COMPONENT_SIZE + 4;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("a number below the game's")
	{
		tests_game_module_data_table_t bad;
		bad.game_types[0].id = ComponentType_Num;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("two with the same number")
	{
		tests_game_module_data_table_t bad;
		bad.game_types[1].id = bad.game_types[0].id;
		bad.types_of_game.type_count = 2;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("two with the same name")
	{
		tests_game_module_data_table_t bad;
		bad.game_types[1].name = (char*)"Bad";
		bad.types_of_game.type_count = 2;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("the name of one of the engine's")
	{
		tests_game_module_data_table_t bad;
		bad.game_types[0].name = (char*)"Mesh";
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("a type the engine has, of another size")
	{
		tests_game_module_data_table_t bad;
		bad.types[1].name = (char*)"vec3_t";
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("a member of a type that is not there")
	{
		tests_game_module_data_table_t bad;
		bad.members[0].meta_type = 7;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("a component that is not a struct")
	{
		tests_game_module_data_table_t bad;
		bad.game_types[0].meta_type = 1; // s32
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("a game mode numbered 0, or past GAME_MODE_TYPES_MAX")
	{
		tests_game_module_data_table_t bad;
		bad.modes[0].type = 0;
		CHECK_FALSE(bad.Read());
		tests_game_module_data_table_t past;
		past.modes[1].type = GAME_MODE_TYPES_MAX;
		CHECK_FALSE(past.Read());
	}
	SUBCASE("two game modes with the same number, or the same name")
	{
		tests_game_module_data_table_t bad;
		bad.modes[1].type = bad.modes[0].type;
		CHECK_FALSE(bad.Read());
		tests_game_module_data_table_t named;
		named.modes[1].name = (char*)"One";
		CHECK_FALSE(named.Read());
	}
	SUBCASE("a default that is not one of its game modes")
	{
		tests_game_module_data_table_t bad;
		bad.types_of_game.game_mode_default = 3;
		CHECK_FALSE(bad.Read());
		tests_game_module_data_table_t none;
		none.types_of_game.game_mode_default = 0;
		CHECK_FALSE(none.Read());
	}
	SUBCASE("a blueprint function without a name, of no known kind, or repeated")
	{
		tests_game_module_data_table_t unnamed;
		unnamed.functions[0].name = (char*)"";
		CHECK_FALSE(unnamed.Read());
		tests_game_module_data_table_t kind;
		kind.functions[0].kind = BlueprintFunction_Num;
		CHECK_FALSE(kind.Read());
		tests_game_module_data_table_t repeated;
		repeated.functions[1].name = (char*)"BadHurt";
		CHECK_FALSE(repeated.Read());
		tests_game_module_data_table_t engine;
		engine.functions[1].name = (char*)"WaitSeconds";
		CHECK_FALSE(engine.Read());
	}
	SUBCASE("a blueprint function of a component or a game mode that is not there, or whose parameters are not a struct")
	{
		tests_game_module_data_table_t component;
		component.functions[0].component = GAME_TYPE_FIRST + 5;
		CHECK_FALSE(component.Read());
		tests_game_module_data_table_t asset_type;
		asset_type.functions[0].asset_type = GAME_TYPE_FIRST; // a component
		CHECK_FALSE(asset_type.Read());
		tests_game_module_data_table_t asset_class;
		asset_class.functions[0].asset_types[1] = GAME_TYPE_FIRST; // the same
		CHECK_FALSE(asset_class.Read());
		tests_game_module_data_table_t loaded;
		loaded.functions[0].loaded_count = 1; // of no class
		CHECK_FALSE(loaded.Read());
		tests_game_module_data_table_t game_mode;
		game_mode.functions[0].game_mode = 3;
		CHECK_FALSE(game_mode.Read());
		tests_game_module_data_table_t parameters;
		parameters.functions[0].parameters = 1; // s32
		CHECK_FALSE(parameters.Read());
	}
	SUBCASE("a blueprint value that gives nothing or a type that is not there, or another kind that gives something")
	{
		tests_game_module_data_table_t nothing;
		nothing.functions[1].kind = BlueprintFunction_Value;
		CHECK_FALSE(nothing.Read());
		tests_game_module_data_table_t unknown;
		unknown.functions[1].kind = BlueprintFunction_Value;
		unknown.functions[1].result = 3;
		CHECK_FALSE(unknown.Read());
		tests_game_module_data_table_t question; // an action may: MY_FUNCTION(Action)
		question.functions[1].kind = BlueprintFunction_Question;
		question.functions[1].result = 1;
		CHECK_FALSE(question.Read());
	}
	CHECK_FALSE(GameModuleDataHasPending(TestsModuleData()));
	CHECK(Stats() != nullptr);
	CHECK(ComponentFindTypeByName((char*)"Bad", 3) == nullptr);
	CHECK(BlueprintFunctionFind((char*)"BadHurt") == nullptr);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "its blueprint functions are in the table with the engine's, with its component and its struct; without a game they go")
{
	Load(TESTS_LIBRARY("test_game_components"));
	tests_game_module_data_table_t good;
	REQUIRE(good.Read());
	CHECK(BlueprintFunctionFind((char*)"BadHurt") == nullptr); // not until they are in use
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	blueprint_function_desc_t *hurt = BlueprintFunctionFind((char*)"BadHurt");
	REQUIRE(hurt != nullptr);
	CHECK(TestsText(hurt->help) == "Hurts it.");
	CHECK(TestsText(hurt->title) == "Hurt it");
	CHECK_EQ(hurt->component, (u32)GAME_TYPE_FIRST);
	CHECK(hurt->b_actor);
	CHECK_EQ(hurt->game_mode, 1u);
	REQUIRE(ReflectionFindType(hurt->parameters) != nullptr);
	CHECK(TestsText(ReflectionFindType(hurt->parameters)->name) == "tests_bad_t");
	REQUIRE(BlueprintFunctionFind((char*)"BadIsHurt") != nullptr);
	CHECK(TestsText(BlueprintFunctionFind((char*)"BadIsHurt")->help) == "");
	CHECK(BlueprintFunctionFind((char*)"BadIsHurt")->title == nullptr);
	CHECK(BlueprintFunctionFind((char*)"WaitSeconds") != nullptr);

	// What a value gives, by the engine's number: an s32 is 1 for this game.
	good.functions[1].kind = BlueprintFunction_Value;
	good.functions[1].result = 1;
	REQUIRE(good.Read());
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	REQUIRE(BlueprintFunctionFind((char*)"BadIsHurt") != nullptr);
	CHECK_EQ(BlueprintFunctionFind((char*)"BadIsHurt")->result, (u32)MetaType_s32);

	good.types_of_game.function_count = 0;
	REQUIRE(good.Read());
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	CHECK(BlueprintFunctionFind((char*)"BadHurt") == nullptr);
	CHECK(BlueprintFunctionFind((char*)"WaitSeconds") != nullptr);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "valid types read aside are not in use until applied")
{
	Load(TESTS_LIBRARY("test_game_components"));
	tests_game_module_data_table_t good;
	REQUIRE(good.Read());
	CHECK(GameModuleDataHasPending(TestsModuleData()));
	CHECK_FALSE(GameModuleDataPendingIsSame(TestsModuleData()));
	CHECK(Stats() != nullptr);
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	CHECK_FALSE(GameModuleDataHasPending(TestsModuleData()));
	CHECK(Stats() == nullptr);
	REQUIRE(ComponentFindTypeByName((char*)"Bad", 3) != nullptr);
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(TestsSharedData(), GameModeManager);
	CHECK_EQ(GameModeManagerFindModeByName(game_mode_manager, NameFromText(TestsLevelStrings(), (char*)"Two")), 2u);
	CHECK_EQ(GameModeManagerDefaultMode(game_mode_manager), 2u);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "a game without game modes: none, and no default")
{
	tests_game_module_data_table_t none;
	none.types_of_game.game_mode_count = 0;
	none.types_of_game.game_mode_default = 0;
	none.functions[0].game_mode = 0;
	REQUIRE(none.Read());
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	game_mode_manager_t *game_mode_manager = SUBSYSTEM(TestsSharedData(), GameModeManager);
	CHECK_EQ(GameModeManagerModeCount(game_mode_manager), 0u);
	CHECK_EQ(GameModeManagerDefaultMode(game_mode_manager), 0u);
	CHECK(GameModeManagerModeName(game_mode_manager, 1) == nullptr);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "only the game modes changed: the types are the same, in use at once")
{
	tests_game_module_data_table_t before;
	REQUIRE(before.Read());
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	tests_game_module_data_table_t after;
	after.modes[1].name = (char*)"Twice";
	REQUIRE(after.Read());
	CHECK(GameModuleDataPendingIsSame(TestsModuleData())); // nothing in memory is laid out as the game modes say
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "a reload with the same types puts them in use at once; with other ones they wait")
{
	LoadA(); // no components
	u64 fingerprint = GameModuleDataFingerprint(&game_module.module_data);
	Build(TESTS_LIBRARY("test_game_b")); // no components either
	REQUIRE(GameModuleHotReload(&game_module));
	CHECK_FALSE(GameModuleDataHasPending(&game_module.module_data));
	CHECK_EQ(GameModuleDataFingerprint(&game_module.module_data), fingerprint);

	Build(TESTS_LIBRARY("test_game_components"));
	REQUIRE(GameModuleHotReload(&game_module));
	CHECK(GameModuleDataHasPending(&game_module.module_data));
	CHECK(Stats() == nullptr); // the level in memory is still laid out as the old ones say
	GameModuleDataApplyPending(&game_module.module_data, &g_engine->shared_data);
	CHECK(Stats() != nullptr);
	CHECK(GameModuleDataFingerprint(&game_module.module_data) != fingerprint);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "the game starts with types that changed: they are put in use first")
{
	LoadA();
	Build(TESTS_LIBRARY("test_game_components"));
	REQUIRE(GameModuleHotReload(&game_module));
	REQUIRE(GameModuleDataHasPending(&game_module.module_data));
	Update();
	CHECK_FALSE(GameModuleDataHasPending(&game_module.module_data));
	CHECK(Stats() != nullptr);
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "new code with other types: the level is read again with them, by name")
{
	Load(TESTS_LIBRARY("test_game_components"));
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { name \"boss\" component Stats { lives 7 speed 2.5 team TestTeam_Red label \"big\" } }", level));

	Build(TESTS_LIBRARY("test_game_components_b"));
	REQUIRE(GameModuleHotReload(&game_module));
	REQUIRE(GameModuleDataHasPending(&game_module.module_data));

	// Where the engine leaves the level to restore: a Level of the test's own.
	static level_t screen_level;
	screen_level = {};
	static level_desc_t *restored = TestsNewLevel();
	screen_level.change.level = restored;
	tests_subsystem_scope_t level_scope(Subsystem_Level, &screen_level);
	live_level_t live = {};
	live.path = (char*)"boss.level";
	CHECK(EngineReadLevelWithNewGameModuleData(g_tests_engine, level, &live));

	CHECK_FALSE(GameModuleDataHasPending(&game_module.module_data));
	CHECK(screen_level.change.b_active);
	CHECK(TestsText(screen_level.change.live.path) == "boss.level");
	REQUIRE_EQ(restored->actor_count, 1u);
	REQUIRE(!NameIsNone(restored->actors[0].name));
	CHECK(TestsText(NameText(restored->actors[0].name)) == "boss");
	REQUIRE_EQ(restored->actors[0].component_count, 1u);
	CHECK_EQ(restored->actors[0].components[0].type, (u8)TEST_GAME_STATS_TYPE);
	test_stats_component_b_t *stats = (test_stats_component_b_t*)restored->actors[0].components[0].data;
	CHECK_EQ(stats->lives, 7);              // by name, though it moved
	CHECK_EQ(stats->shield, 0);             // new: zero (no default values)
	CHECK_EQ(stats->team, (u32)TestTeam_Red);
	REQUIRE(!NameIsNone(stats->label));
	CHECK(TestsText(NameText(stats->label)) == "big");
	CHECK_EQ(restored->warning_count, 1u);   // speed is gone
}

TEST_CASE_FIXTURE(tests_game_module_data_fixture_t, "new code without a component the level has: what could be read stays, and it cannot be saved over its file")
{
	Load(TESTS_LIBRARY("test_game_components"));
	level_desc_t *level = TestsLevel(0);
	static level_t screen_level;
	screen_level = {};
	static level_desc_t *restored = TestsNewLevel();
	screen_level.change.level = restored;
	tests_subsystem_scope_t level_scope(Subsystem_Level, &screen_level);
	live_level_t live = {};
	live.path = (char*)"boss.level";
	live.state = LiveLevel_Loaded;

	SUBCASE("the component is gone")
	{
		REQUIRE(TestsReadLevel("actor { name \"first\" }\nactor { name \"boss\" component Stats { lives 7 } }\nactor { name \"last\" }", level));
		Build(TESTS_LIBRARY("test_game_a"));
		REQUIRE(GameModuleHotReload(&game_module));
		REQUIRE(GameModuleDataHasPending(&game_module.module_data));
		CHECK_FALSE(EngineReadLevelWithNewGameModuleData(g_tests_engine, level, &live));
		CHECK_LT(restored->actor_count, 3u);
	}
	SUBCASE("it does not fit written: its old bytes are not read with the new types")
	{
		REQUIRE(TestsReadLevel("actor { name \"boss\" component Stats { lives 7 } }", level));
		static char long_name[1500];
		bytes_set(long_name, 'x', sizeof(long_name) - 1);
		name_t name = NameFromText(TestsLevelStrings(), long_name);
		REQUIRE(!NameIsNone(name));
		level->actor_count = level->actor_capacity;
		for(u32 idx = 1;
			idx < level->actor_capacity;
			++idx)
		{
			level->actors[idx] = level->actors[0];
		}
		for(u32 idx = 0;
			idx < level->actor_capacity;
			++idx)
		{
			level->actors[idx].name = name;
			level->actors[idx].type = name;
		}
		Build(TESTS_LIBRARY("test_game_components_b"));
		REQUIRE(GameModuleHotReload(&game_module));
		serializer_writer_t writer = SerializerWriterBegin(TestsLevelArena(), LEVEL_FILE_MAX_SIZE);
		LevelFileWrite(&writer, level);
		CHECK(writer.b_error); // so big it is
		CHECK_FALSE(EngineReadLevelWithNewGameModuleData(g_tests_engine, level, &live));
		CHECK_EQ(restored->actor_count, 0u);
	}
	CHECK(screen_level.change.b_active);
	CHECK_EQ(screen_level.change.live.state, (u32)LiveLevel_Failed);
	CHECK_FALSE(GameModuleDataHasPending(&game_module.module_data));

	// What LiveLevelSave says of one like that.
	char *reason = 0;
	static actor_manager_t *no_actors = 0;
	CHECK_FALSE(LiveLevelSave(&screen_level.change.live, TestsLevelArena(), no_actors, 0, 0, NAME_NONE, &reason));
	CHECK(reason != nullptr);
}

TEST_CASE("its arrays: copied with how many fit; an array of no elements or of pointers is refused")
{
	// Valid: in use, each array with its flag, its count and the element's type by the engine's number.
	{
		tests_arrays_types_scope_t arrays_types;
		type_definition *arrays = ReflectionFindType(TestsArraysMetaType((char*)"tests_arrays_t"));
		REQUIRE(arrays != nullptr);
		member_definition *lines = (member_definition*)&arrays->members[2];
		CHECK(cstr_compare(lines->name, "lines"));
		CHECK(lines->meta_type == TestsArraysMetaType((char*)"tests_line_t"));
		CHECK(lines->flags == MemberFlag_IsArray);
		CHECK(lines->array_count == 3u);
	}

	// Not valid (reflection written by hand): an array of nothing, an array of pointers.
	SUBCASE("an array of no elements")
	{
		tests_arrays_types_t bad;
		bad.arrays_members[1].array_count = 0;
		CHECK_FALSE(bad.Read());
	}
	SUBCASE("an array of pointers")
	{
		tests_arrays_types_t bad;
		bad.arrays_members[1].flags = MemberFlag_IsArray | MemberFlag_IsPointer;
		CHECK_FALSE(bad.Read());
	}
	CHECK_FALSE(GameModuleDataHasPending(TestsModuleData()));
}

TEST_CASE("a component with arrays is a component: they are inside it, copied with it")
{
	tests_arrays_types_t arrays_types;
	class_desc_t component = { ClassKind_Component, GAME_TYPE_FIRST, (char*)"Arrays", TestsArraysMeta_arrays };
	arrays_types.types_of_game.types = &component;
	arrays_types.types_of_game.type_count = 1;
	CHECK(arrays_types.Read());
	TestsUseRealGameModuleData();
}

TEST_SUITE_END();
