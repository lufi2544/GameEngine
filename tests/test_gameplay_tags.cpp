/* date = December 26th 2026 */

/* gameplay_tags.h: how a tag is written, the levels, the list and its file (written by hand too), the component Tags in a level, and asking
 * the actors. tests_spawn_fixture_t (test_level_file.cpp): an actor manager of its own. */

TEST_SUITE_BEGIN("gameplay_tags");

#define TESTS_TAGS_FILE "engine_tests_tags.tags"

struct tests_tags_t : tests_spawn_fixture_t
{
	gameplay_tags_t *tags;
	char reason[GAMEPLAY_TAGS_REASON_MAX];

	tests_tags_t()
	{
		static gameplay_tags_t static_tags;
		tags = &static_tags;
		*tags = {};
		tags->string_table = TestsLevelStrings();
		text_format(tags->path, sizeof(tags->path), "%s", TESTS_TAGS_FILE);
		reason[0] = 0;
	}

	~tests_tags_t()
	{
		PlatformDeleteFile((char*)TESTS_TAGS_FILE);
	}

	name_t Name(char *text)
	{
		return NameFromText(TestsLevelStrings(), text);
	}

	string_t All()
	{
		string_t all = TestsText((char*)"");
		for(u32 idx = 0;
			idx < tags->count;
			++idx)
		{
			all = TestsFormat((char*)"%s%s ", all.to_cstr(), NameText(tags->list.tags[idx].name));
		}
		return all;
	}

	actor_handle_t Actor(char *tag)
	{
		transform_t transform = TransformIdentity();
		actor_handle_t actor = ActorManagerCreateActor(actor_manager, &transform);
		if(tag)
		{
			REQUIRE(ActorManagerActorAddTag(actor_manager, actor, Name(tag)));
		}
		return actor;
	}
};

TEST_CASE("a tag: letters, numbers and _, with a dot between levels")
{
	char *good[] = { "Enemy", "Enemy.Boss", "camera_2.Battle", "A.B.C" };
	char *bad[] = { "", ".", "Enemy.", ".Boss", "Enemy..Boss", "Enemy Boss", "Enemy-Boss", "Enemy\"", "Se\xC3\xB1or",
		"A23456789_123456789_123456789_123456789_123456789_123456789_1234" };
	for(u32 idx = 0;
		idx < ArrayCount(good);
		++idx)
	{
		CHECK_MESSAGE(GameplayTagIsValid(good[idx]), good[idx]);
	}
	for(u32 idx = 0;
		idx < ArrayCount(bad);
		++idx)
	{
		CHECK_FALSE_MESSAGE(GameplayTagIsValid(bad[idx]), bad[idx]);
	}
}

TEST_CASE("a tag is under the ones above it, and only them")
{
	CHECK(GameplayTagIsUnder((char*)"Enemy", (char*)"Enemy"));
	CHECK(GameplayTagIsUnder((char*)"Enemy.Boss", (char*)"Enemy"));
	CHECK(GameplayTagIsUnder((char*)"Enemy.Boss.Final", (char*)"Enemy.Boss"));
	CHECK_FALSE(GameplayTagIsUnder((char*)"Enemy", (char*)"Enemy.Boss"));
	CHECK_FALSE(GameplayTagIsUnder((char*)"EnemyBase", (char*)"Enemy"));
	CHECK_FALSE(GameplayTagIsUnder((char*)"Enemy", (char*)""));
}

TEST_CASE_FIXTURE(tests_tags_t, "the list: in order, each one once, with the ones above it")
{
	CHECK(NameEquals(GameplayTagsAdd(tags, (char*)"Enemy.Boss", reason), Name((char*)"Enemy.Boss")));
	CHECK_FALSE(NameIsNone(GameplayTagsAdd(tags, (char*)"EnemyBase", reason)));
	CHECK_FALSE(NameIsNone(GameplayTagsAdd(tags, (char*)"Camera.Battle", reason)));
	CHECK_FALSE(NameIsNone(GameplayTagsAdd(tags, (char*)"Enemy", reason))); // there already
	CHECK(All() == "Camera Camera.Battle Enemy Enemy.Boss EnemyBase ");
	CHECK(NameIsNone(GameplayTagsAdd(tags, (char*)"Enemy boss", reason)));
	CHECK(TestsContains(reason, "is not a tag"));
	CHECK_EQ(tags->count, 5u);
}

TEST_CASE_FIXTURE(tests_tags_t, "one with others under it is not removed; full, one more does not fit")
{
	GameplayTagsAdd(tags, (char*)"Enemy.Boss", reason);
	CHECK_FALSE(GameplayTagsRemove(tags, Name((char*)"Enemy"), reason));
	CHECK(TestsContains(reason, "Enemy.Boss"));
	CHECK(GameplayTagsRemove(tags, Name((char*)"Enemy.Boss"), reason));
	CHECK(GameplayTagsRemove(tags, Name((char*)"Enemy"), reason));
	CHECK_FALSE(GameplayTagsRemove(tags, Name((char*)"Enemy"), reason));
	CHECK_EQ(tags->count, 0u);
	for(u32 idx = 0;
		idx < GAMEPLAY_TAGS_MAX;
		++idx)
	{
		REQUIRE_FALSE(NameIsNone(GameplayTagsAdd(tags, TestsFormat((char*)"T%u", idx).to_cstr(), reason)));
	}
	CHECK(NameIsNone(GameplayTagsAdd(tags, (char*)"OneMore", reason)));
	CHECK(TestsContains(reason, "no room"));
	CHECK_EQ(tags->count, (u32)GAMEPLAY_TAGS_MAX);
}

TEST_CASE_FIXTURE(tests_tags_t, "renaming one takes the ones under it, with their descriptions; what cannot be changes nothing")
{
	GameplayTagsAdd(tags, (char*)"Enemy.Boss", reason);
	GameplayTagsAdd(tags, (char*)"EnemyBase", reason);
	GameplayTagsFind(tags, Name((char*)"Enemy.Boss"))->description = Name((char*)"The big one");
	CHECK(GameplayTagsRename(tags, Name((char*)"Enemy"), (char*)"Foe", reason));
	CHECK(All() == "EnemyBase Foe Foe.Boss ");
	CHECK(NameEquals(GameplayTagsFind(tags, Name((char*)"Foe.Boss"))->description, Name((char*)"The big one")));

	CHECK_FALSE(GameplayTagsRename(tags, Name((char*)"Foe"), (char*)"EnemyBase", reason));
	CHECK_FALSE(GameplayTagsRename(tags, Name((char*)"Foe"), (char*)"Foe.Boss.Foe", reason));
	CHECK_FALSE(GameplayTagsRename(tags, Name((char*)"Foe"), (char*)"Foe bad", reason));
	CHECK_FALSE(GameplayTagsRename(tags, Name((char*)"Nobody"), (char*)"Some", reason));
	CHECK_FALSE(GameplayTagsRename(tags, Name((char*)"Foe"), (char*)"A23456789_123456789_123456789_123456789_123456789_123456789_1", reason)); // with .Boss, too long
	CHECK(All() == "EnemyBase Foe Foe.Boss ");
}

TEST_CASE_FIXTURE(tests_tags_t, "saved and read back the same; written by hand it is read by itself, and a wrong one changes nothing")
{
	GameplayTagsAdd(tags, (char*)"Camera.Battle", reason);
	GameplayTagsFind(tags, Name((char*)"Camera.Battle"))->description = Name((char*)"Of the fights");
	REQUIRE(GameplayTagsSave(tags));
	CHECK_FALSE(GameplayTagsUpdate(tags, 1.0f)); // its own save is not a change
	tags->list = {};
	tags->count = 0;
	REQUIRE(GameplayTagsLoad(tags));
	CHECK(All() == "Camera Camera.Battle ");
	CHECK(NameEquals(GameplayTagsFind(tags, Name((char*)"Camera.Battle"))->description, Name((char*)"Of the fights")));

	// By hand: out of order, twice, without the ones above, and one that is not a tag.
	TestsWriteTextFile((char*)TESTS_TAGS_FILE, (char*)"version 1 gameplay_tags { tags { { name \"Z\" } { name \"Enemy.Boss\" description \"Big\" } { name \"no way\" } { name \"Z\" } } }");
	tags->write_time = 0; // as if its date changed (some file systems count whole seconds)
	CHECK_FALSE(GameplayTagsUpdate(tags, GAMEPLAY_TAGS_WATCH_SECONDS * 0.5f)); // not yet
	CHECK(GameplayTagsUpdate(tags, GAMEPLAY_TAGS_WATCH_SECONDS));
	CHECK(All() == "Enemy Enemy.Boss Z ");

	TestsWriteTextFile((char*)TESTS_TAGS_FILE, (char*)"version 1 gameplay_tags { tags { { name ");
	CHECK_FALSE(GameplayTagsLoad(tags));
	TestsWriteTextFile((char*)TESTS_TAGS_FILE, (char*)"version 9 gameplay_tags { }");
	CHECK_FALSE(GameplayTagsLoad(tags));
	TestsWriteTextFile((char*)TESTS_TAGS_FILE, (char*)"version 1");
	CHECK_FALSE(GameplayTagsLoad(tags));
	PlatformDeleteFile((char*)TESTS_TAGS_FILE);
	CHECK_FALSE(GameplayTagsLoad(tags));
	CHECK(All() == "Enemy Enemy.Boss Z ");
}

TEST_CASE_FIXTURE(tests_tags_t, "the actor with a tag: the first one alive, by the tag or by one above it")
{
	Actor(0);
	actor_handle_t boss = Actor((char*)"Enemy.Boss");
	actor_handle_t thug = Actor((char*)"Enemy.Thug");
	Actor((char*)"EnemyBase");
	CHECK(ActorHandleEqual(ActorManagerFindActorByTag(actor_manager, Name((char*)"Enemy")), boss));
	CHECK(ActorHandleEqual(ActorManagerFindActorByTag(actor_manager, Name((char*)"Enemy.Thug")), thug));
	CHECK(ActorHandleIsNone(ActorManagerFindActorByTag(actor_manager, Name((char*)"Camera"))));
	CHECK(ActorHandleIsNone(ActorManagerFindActorByTag(actor_manager, NAME_NONE)));
	ActorManagerDestroyActor(actor_manager, boss);
	CHECK(ActorHandleEqual(ActorManagerFindActorByTag(actor_manager, Name((char*)"Enemy")), thug));
	CHECK_FALSE(ActorManagerActorAddTag(actor_manager, boss, Name((char*)"Enemy"))); // it is gone
}

TEST_CASE_FIXTURE(tests_tags_t, "putting and taking tags: once each, as many as fit, and a tag takes the ones under it")
{
	actor_handle_t handle = Actor((char*)"Enemy.Boss");
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	CHECK(ActorManagerActorAddTag(actor_manager, handle, Name((char*)"Enemy.Boss")));
	CHECK(ActorManagerActorAddTag(actor_manager, handle, Name((char*)"Stunned")));
	CHECK(ActorManagerActorAddTag(actor_manager, handle, Name((char*)"Enemy.Fire")));
	CHECK_EQ(actor->components_num, 1u);
	tags_component_t *component = ACTOR_FIND_COMPONENT(actor, Tags);
	CHECK(NameEquals(component->tags[1], Name((char*)"Stunned")));
	CHECK(NameEquals(component->tags[2], Name((char*)"Enemy.Fire")));

	CHECK(ActorManagerActorRemoveTag(actor_manager, handle, Name((char*)"Enemy")));
	CHECK_FALSE(ActorManagerActorRemoveTag(actor_manager, handle, Name((char*)"Enemy")));
	CHECK(NameEquals(component->tags[0], Name((char*)"Stunned")));
	CHECK(NameIsNone(component->tags[1]));
	for(u32 idx = 1;
		idx < ACTOR_TAGS_MAX;
		++idx)
	{
		CHECK(ActorManagerActorAddTag(actor_manager, handle, Name(TestsFormat((char*)"T%u", idx).to_cstr())));
	}
	CHECK_FALSE(ActorManagerActorAddTag(actor_manager, handle, Name((char*)"OneMore")));
	CHECK_FALSE(ActorHasTag(actor, Name((char*)"OneMore")));
	CHECK_FALSE(ActorHasTag(0, Name((char*)"Stunned")));
}

TEST_CASE("the Tags component: written in the level and read back")
{
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel((char*)"actor { component Tags { tags { \"Enemy.Boss\" \"Stunned\" } } }", original));
	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "component Tags"));
	CHECK(TestsContains(text.to_cstr(), "\"Enemy.Boss\""));
	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	tags_component_t *component = (tags_component_t*)read->actors[0].components[0].data;
	CHECK(TestsText(NameText(component->tags[0])) == "Enemy.Boss");
	CHECK(TestsText(NameText(component->tags[1])) == "Stunned");
	CHECK(NameIsNone(component->tags[2]));
}

TEST_CASE("the project's game.tags is well written, and in order")
{
	static gameplay_tags_t static_tags;
	gameplay_tags_t *tags = &static_tags;
	*tags = {};
	tags->string_table = TestsLevelStrings();
	REQUIRE(PathsJoin(tags->path, sizeof(tags->path), AssetsDir(), (char*)GAMEPLAY_TAGS_FILE));
	REQUIRE(GameplayTagsLoad(tags));
	CHECK(GameplayTagsFind(tags, NameFromText(TestsLevelStrings(), (char*)"Camera.Battle")) != nullptr);
}

TEST_SUITE_END();
