/* actor_difference.h: an actor of a level is its type (an asset Actor) plus what it has different. */

TEST_SUITE_BEGIN("actor_difference");

#define TESTS_DIFFERENCE_TYPE  "engine_tests_difference_type.asset"
#define TESTS_DIFFERENCE_LEVEL "engine_tests_difference.tmp"

#define TESTS_DIFFERENCE_TRANSFORM "transform { position { x 1 y 2 z 3 } rotation { x 0 y 0 z 0 } scale { x 1 y 1 z 1 } } "

struct tests_difference_t
{
	level_desc_t *level;
	level_desc_t *again;
	char error[SERIALIZER_ERROR_MAX];

	tests_difference_t()
	{
		TestsInitEngineMemory();
		level = TestsLevel(0);
		again = TestsLevel(1);
		// Two addons: components of the same type are told apart by their order.
		WriteType("component Sprite { height 2 texture_name \"one.asset\" } component Addon { strength 0.25 } component Addon { strength 0.5 }");
	}

	~tests_difference_t()
	{
		PlatformDeleteFile((char*)TESTS_DIFFERENCE_TYPE);
		PlatformDeleteFile((char*)TESTS_DIFFERENCE_LEVEL);
	}

	void WriteType(const char *components)
	{
		TestsWriteTextFile((char*)TESTS_DIFFERENCE_TYPE, TestsFormat("version 1 asset Actor { " TESTS_DIFFERENCE_TRANSFORM "%s }", (char*)components).to_cstr());
	}

	/* A level of one actor of that type, with this in its block. */
	void Load(const char *differences)
	{
		TestsWriteTextFile((char*)TESTS_DIFFERENCE_LEVEL,
		                   TestsFormat("actor { name \"one\" based_on \"" TESTS_DIFFERENCE_TYPE "\" " TESTS_DIFFERENCE_TRANSFORM "%s }",
		                               (char*)differences).to_cstr());
		b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, TestsSharedData(), level, error);
		INFO(TestsText(error));
		REQUIRE(b_loaded);
		REQUIRE_EQ(level->actor_count, 1u);
	}

	/* Saved, what the file says. */
	string_t Save()
	{
		REQUIRE(LevelFileSave(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, level, TestsSharedData()));
		return TestsReadTextFile(TESTS_DIFFERENCE_LEVEL);
	}

	/* Saved and read again, the actor is the same. */
	void CheckReadsBack()
	{
		Save();
		REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, TestsSharedData(), again, error));
		REQUIRE_EQ(again->actor_count, 1u);
		CHECK(EditorActorDescEqual(&level->actors[0], &again->actors[0]));
	}

	sprite_component_t *Sprite(level_actor_desc_t *actor)
	{
		level_component_desc_t *component = ActorDescFindComponent(actor, ComponentType_Sprite, 0);
		REQUIRE(component);
		return (sprite_component_t*)component->data;
	}

	f32 AddonStrength(level_actor_desc_t *actor, u32 number)
	{
		level_component_desc_t *component = ActorDescFindComponent(actor, ComponentType_Addon, number);
		REQUIRE(component);
		return ((addon_component_t*)component->data)->strength;
	}
};

TEST_CASE_FIXTURE(tests_difference_t, "as its type: nothing of its components is in the file, and changing the type changes it")
{
	Load("");
	REQUIRE_EQ(level->actors[0].component_count, 3u);
	CHECK_EQ(Sprite(&level->actors[0])->height, 2.0f);
	string_t text = Save();
	CHECK(TestsContains(text.to_cstr(), "based_on \"" TESTS_DIFFERENCE_TYPE "\""));
	CHECK_FALSE(TestsContains(text.to_cstr(), "component"));
	CheckReadsBack();

	WriteType("component Sprite { height 9 }");
	Load("");
	CHECK_EQ(level->actors[0].component_count, 1u);
	CHECK_EQ(Sprite(&level->actors[0])->height, 9.0f);
}

TEST_CASE_FIXTURE(tests_difference_t, "a value of its own: only that one is written, and the others follow the type")
{
	Load("component Sprite { height 5 }");
	CHECK_EQ(Sprite(&level->actors[0])->height, 5.0f);
	string_t text = Save();
	CHECK(TestsContains(text.to_cstr(), "height 5"));
	CHECK_FALSE(TestsContains(text.to_cstr(), "texture_name"));
	CHECK_FALSE(TestsContains(text.to_cstr(), "Addon"));
	CheckReadsBack();

	WriteType("component Sprite { height 9 texture_name \"three.asset\" }");
	Load("component Sprite { height 5 }");
	CHECK_EQ(Sprite(&level->actors[0])->height, 5.0f);
	CHECK(TestsText(NameText(Sprite(&level->actors[0])->texture_name)) == "three.asset");
}

TEST_CASE_FIXTURE(tests_difference_t, "a component more, a component less, and the second of two of the same type")
{
	Load("without Sprite component Addon { } component Addon { strength 0.75 } component Light { light { radius 4 } }");
	level_actor_desc_t *actor = &level->actors[0];
	REQUIRE_EQ(actor->component_count, 3u);
	CHECK(ActorDescFindComponent(actor, ComponentType_Sprite, 0) == nullptr);
	CHECK_EQ(AddonStrength(actor, 0), 0.25f);
	CHECK_EQ(AddonStrength(actor, 1), 0.75f);
	CHECK(ActorDescFindComponent(actor, ComponentType_Light, 0) != nullptr);
	CHECK(TestsContains(Save().to_cstr(), "without Sprite"));
	CheckReadsBack();

	// One less of two, and one more than its type.
	Load("without Addon");
	CHECK_EQ(AddonStrength(&level->actors[0], 0), 0.25f);
	CHECK(ActorDescFindComponent(&level->actors[0], ComponentType_Addon, 1) == nullptr);
	CheckReadsBack();
	Load("component Addon { } component Addon { } component Addon { strength 0.125 }");
	CHECK_EQ(AddonStrength(&level->actors[0], 2), 0.125f);
	CheckReadsBack();
}

TEST_CASE_FIXTURE(tests_difference_t, "a whole actor (type) is read as it is, and saved as what it has different")
{
	TestsWriteTextFile((char*)TESTS_DIFFERENCE_LEVEL, (char*)"actor { type \"" TESTS_DIFFERENCE_TYPE "\" " TESTS_DIFFERENCE_TRANSFORM
	                   "component Sprite { height 5 texture_name \"one.asset\" } component Addon { strength 0.25 } }");
	REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, TestsSharedData(), level, error));
	CHECK_EQ(level->actors[0].component_count, 2u);
	string_t text = Save();
	CHECK(TestsContains(text.to_cstr(), "based_on"));
	CHECK(TestsContains(text.to_cstr(), "without Addon"));
	CheckReadsBack();
}

TEST_CASE_FIXTURE(tests_difference_t, "a type that is not there: the level opens without what comes from it and is not saved over; whole actors lose nothing")
{
	PlatformDeleteFile((char*)TESTS_DIFFERENCE_TYPE);
	Load("component Sprite { height 5 }");
	CHECK_EQ(level->missing_type_count, 1u);
	CHECK_EQ(level->actors[0].component_count, 1u);

	level->missing_type_count = 0;
	string_t text = Save();
	CHECK(TestsContains(text.to_cstr(), "\ttype \"" TESTS_DIFFERENCE_TYPE "\"")); // whole
	CHECK(TestsContains(text.to_cstr(), "texture_name"));
}

TEST_CASE_FIXTURE(tests_difference_t, "the type changes: what the actor had the same follows it, what it had different stays")
{
	static level_actor_desc_t before;
	static level_actor_desc_t after;
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)TESTS_DIFFERENCE_TYPE, &before, error));
	WriteType("component Sprite { height 9 texture_name \"three.asset\" } component Light { light { radius 7 } } component Addon { strength 1 }");
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)TESTS_DIFFERENCE_TYPE, &after, error));

	// Its own height; its second addon goes with the type's; the light is new.
	WriteType("component Sprite { height 2 texture_name \"one.asset\" } component Addon { strength 0.25 } component Addon { strength 0.5 }");
	Load("component Sprite { height 5 }");
	level_actor_desc_t *actor = &level->actors[0];
	CHECK(ActorDescFollowType(actor, &before, &after));
	CHECK_EQ(actor->component_count, 3u);
	CHECK_EQ(Sprite(actor)->height, 5.0f);
	CHECK(TestsText(NameText(Sprite(actor)->texture_name)) == "three.asset");
	CHECK_EQ(AddonStrength(actor, 0), 1.0f);
	CHECK(ActorDescFindComponent(actor, ComponentType_Light, 0) != nullptr);
	CHECK_EQ(actor->transform.position.x, 1.0f);
	CHECK_FALSE(ActorDescFollowType(actor, &after, &after)); // nothing changes

	// Without a component of the type, it goes on without it; a changed one that the type loses stays.
	Load("without Sprite component Addon { } component Addon { strength 0.75 }");
	CHECK(ActorDescFollowType(actor, &before, &after));
	CHECK(ActorDescFindComponent(actor, ComponentType_Sprite, 0) == nullptr);
	CHECK_EQ(AddonStrength(actor, 0), 1.0f);
	CHECK_EQ(AddonStrength(actor, 1), 0.75f);
}

TEST_CASE_FIXTURE(tests_difference_t, "inside a struct too: a light with its own radius follows the intensity of its type")
{
	static level_actor_desc_t before;
	static level_actor_desc_t after;
	WriteType("component Light { light { radius 7 intensity 3 } }");
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)TESTS_DIFFERENCE_TYPE, &after, error));
	WriteType("component Light { light { radius 7 intensity 1 } }");
	REQUIRE(ActorAssetLoad(TestsSharedData(), (char*)TESTS_DIFFERENCE_TYPE, &before, error));
	Load("component Light { light { radius 4 } }");
	string_t text = Save();
	CHECK(TestsContains(text.to_cstr(), "radius 4"));
	CHECK_FALSE(TestsContains(text.to_cstr(), "intensity"));
	CheckReadsBack();

	CHECK(ActorDescFollowType(&level->actors[0], &before, &after));
	light_t *light = &((light_component_t*)level->actors[0].components[0].data)->light;
	CHECK_EQ(light->radius, 4.0f);
	CHECK_EQ(light->intensity, 3.0f);
}

TEST_CASE_FIXTURE(tests_difference_t, "every level of the game, saved and read again, is the same")
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	REQUIRE(PlatformListDirectory(temp_arena, (char*)"../data/levels", &list));
	u32 count = 0;
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		if(!AssetsHasExtension(list.entries[idx].name, (char*)".level"))
		{
			continue;
		}
		CAPTURE(TestsText(list.entries[idx].name));
		string_t path = TestsFormat("../data/levels/%s", list.entries[idx].name);
		REQUIRE(LevelFileLoad(TestsLevelArena(), path.to_cstr(), TestsSharedData(), level, error));
		CHECK_EQ(level->missing_type_count, 0u);
		REQUIRE(LevelFileSave(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, level, TestsSharedData()));
		REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_DIFFERENCE_LEVEL, TestsSharedData(), again, error));
		REQUIRE_EQ(again->actor_count, level->actor_count);
		for(u32 actor = 0;
			actor < level->actor_count;
			++actor)
		{
			CAPTURE(actor);
			CHECK(EditorActorDescEqual(&level->actors[actor], &again->actors[actor]));
		}
		++count;
	}
	CHECK(count > 0);
}

TEST_SUITE_END();
