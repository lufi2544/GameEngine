/* date = December 20th 2026 */

/* player_start.h: where the player is born and what; what is born for the game goes with it; the editor's Stop leaves it out;
 * the whole start in engine.exe. tests_spawn_fixture_t (test_level_file.cpp): an actor manager of its own and an actor asset
 * with a Controllable on disk (TESTS_SPAWN_ASSET). */

TEST_SUITE_BEGIN("player_start");

struct tests_player_start_t : tests_spawn_fixture_t
{
	/* An actor; with a PlayerStart if actor_type is given (0: a player start that says nothing). */
	actor_handle_t Actor(vec3_t position, b32 b_player_start, char *actor_type)
	{
		transform_t transform = TransformIdentity();
		transform.position = position;
		actor_handle_t actor = ActorManagerCreateActor(actor_manager, &transform);
		if(b_player_start)
		{
			player_start_component_t player_start;
			PlayerStartComponentInit(&player_start);
			player_start.actor_type = actor_type ? NameFromText(TestsLevelStrings(), actor_type) : NAME_NONE;
			REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_PlayerStart, &player_start));
		}
		return actor;
	}
};

TEST_CASE_FIXTURE(tests_player_start_t, "the player is born at the first player start, as its actor_type says, at its place")
{
	CHECK(ActorHandleIsNone(ActorManagerSpawnAtPlayerStart(actor_manager, TestsLevelStrings()))); // no player start
	Actor(vec3_t{ 9.0f, 0.0f, 9.0f }, false, 0);
	Actor(vec3_t{ 1.0f, 0.0f, 2.0f }, true, (char*)TESTS_SPAWN_ASSET);
	Actor(vec3_t{ 5.0f, 0.0f, 5.0f }, true, (char*)TESTS_SPAWN_ASSET); // a second one: not used
	actor_handle_t player = ActorManagerSpawnAtPlayerStart(actor_manager, TestsLevelStrings());
	actor_t *actor = ActorManagerFindActor(actor_manager, player);
	REQUIRE(actor);
	CHECK_EQ(actor->transform.position.x, 1.0f);
	CHECK(actor->transform.position.y == doctest::Approx(0.45f)); // plus the asset's
	CHECK_EQ(actor->transform.position.z, 2.0f);
	CHECK(ACTOR_FIND_COMPONENT(actor, Controllable) != nullptr);
	CHECK((ActorManagerActorFlags(actor_manager, player) & ActorFlag_Spawned) != 0);
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 4u);
}

TEST_CASE_FIXTURE(tests_player_start_t, "a player start that says no actor_type, or a wrong one: nobody is born")
{
	Actor(vec3_t{ 0.0f, 0.0f, 0.0f }, true, 0);
	CHECK(ActorHandleIsNone(ActorManagerSpawnAtPlayerStart(actor_manager, TestsLevelStrings())));
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 1u);
}

TEST_CASE_FIXTURE(tests_player_start_t, "what was born for the game goes with it; the level's actors stay")
{
	actor_handle_t level_actor = Actor(vec3_t{ 0.0f, 0.0f, 0.0f }, true, (char*)TESTS_SPAWN_ASSET);
	transform_t place = TransformIdentity();
	REQUIRE_FALSE(ActorHandleIsNone(ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), (char*)TESTS_SPAWN_ASSET, &place)));
	REQUIRE_FALSE(ActorHandleIsNone(ActorManagerSpawnAtPlayerStart(actor_manager, TestsLevelStrings())));
	CHECK_EQ(ActorManagerDestroySpawned(actor_manager), 2u);
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 1u);
	CHECK(ActorManagerActorIsAlive(actor_manager, level_actor));
}

TEST_CASE("the PlayerStart component: its actor_type is an actor asset, written in the level and read back")
{
	CHECK_EQ(ComponentAssetPropertyType(ComponentType_PlayerStart, (char*)"actor_type"), (u32)AssetType_Actor);
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel((char*)"actor { component PlayerStart { actor_type \"../data/actors/kira.asset\" } }", original));
	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "component PlayerStart"));
	CHECK(TestsContains(text.to_cstr(), "actor_type \"../data/actors/kira.asset\""));
	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	player_start_component_t *player_start = (player_start_component_t*)read->actors[0].components[0].data;
	REQUIRE(!NameIsNone(player_start->actor_type));
	CHECK(TestsText(NameText(player_start->actor_type)) == "../data/actors/kira.asset");
}

TEST_SUITE_END();
