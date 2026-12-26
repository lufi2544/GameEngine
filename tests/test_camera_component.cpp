/* camera_component.h, the camera of player_controller.h and camera_function_library.h: the default one, changing it, what is done to one and the
 * boxes and effects of the blueprints. */

TEST_SUITE_BEGIN("camera_component");

struct tests_camera_fixture_t : tests_blueprint_fixture_t
{
	player_controller_t player_controller;
	tests_subsystem_scope_t player_scope;
	camera_t seen;
	input_t input;

	tests_camera_fixture_t() :
		player_scope(Subsystem_PlayerController, &player_controller)
	{
		player_controller = {};
		PlayerControllerInit(&player_controller, 0, &g_engine->shared_data);
		input = {};
		CameraIsometricInit(&seen, { 0.0f, 0.0f, 0.0f });
		seen.view_height = 20.0f;
	}

	actor_handle_t At(f32 x, f32 z)
	{
		transform_t transform = TransformIdentity();
		transform.position = { x, 0.0f, z };
		return ActorManagerCreateActor(actor_manager, &transform);
	}

	actor_handle_t Camera(f32 x, f32 z, u32 mode = CameraMode_Fixed, f32 view_height = 0.0f)
	{
		actor_handle_t made = At(x, z);
		camera_component_t camera = {};
		camera.mode = (enum_camera_mode)mode;
		camera.view_height = view_height;
		REQUIRE(ActorManagerActorAddComponent(actor_manager, made, ComponentType_Camera, &camera));
		return made;
	}

	actor_handle_t Player(f32 x, f32 z)
	{
		actor_handle_t player = At(x, z);
		REQUIRE(ActorManagerActorAddComponent(actor_manager, player, ComponentType_Controllable, 0));
		REQUIRE(PlayerControllerPossess(&player_controller, actor_manager, player));
		return player;
	}

	// As a frame of the game does it.
	void Frame(f32 dt, b32 b_keys = true)
	{
		PlayerControllerEnsureCamera(&player_controller, actor_manager, &seen);
		Update(dt);
		PlayerControllerUpdateCamera(&player_controller, actor_manager, TestsCameraConfig(), b_keys ? &input : 0, true, dt, &seen);
	}

	void Frames(u32 count, f32 dt)
	{
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			Frame(dt);
		}
	}

	b32 Set(actor_handle_t camera, f32 seconds = 0.0f)
	{
		return PlayerControllerSetCamera(&player_controller, actor_manager, camera, seconds);
	}

	camera_component_t *InUse()
	{
		return ACTOR_FIND_COMPONENT(ActorManagerFindActor(actor_manager, player_controller.camera), Camera);
	}
};

TEST_CASE_FIXTURE(tests_camera_fixture_t, "the default camera: born from what the level says, follows the player the same as CameraFollow, and is never saved")
{
	Player(9.0f, -3.0f);
	camera_t before = seen;
	for(u32 idx = 0;
		idx < 60;
		++idx)
	{
		CameraFollow(&before, TestsCameraConfig(), { 9.0f, 0.0f, -3.0f }, 0.016f);
		Frame(0.016f);
		REQUIRE_EQ(seen.target.x, before.target.x);
		REQUIRE_EQ(seen.target.z, before.target.z);
		REQUIRE_EQ(seen.position.x, before.position.x);
	}
	CHECK_EQ(seen.view_height, 20.0f);
	REQUIRE(ActorManagerActorIsAlive(actor_manager, player_controller.camera));
	CHECK(((u32)ActorManagerActorFlags(actor_manager, player_controller.camera) & (u32)ActorFlag_Spawned) != 0u);

	// Only one, and gone when the game stops.
	u32 count = ActorManagerLiveCount(actor_manager);
	Frame(0.016f);
	CHECK_EQ(ActorManagerLiveCount(actor_manager), count);
	PlayerControllerForgetCamera(&player_controller);
	ActorManagerDestroySpawned(actor_manager);
	CHECK_EQ(ActorManagerLiveCount(actor_manager), count - 1);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "nobody possessed: the keys move it; if they are somebody else's, nothing does")
{
	Frame(0.1f);
	f32 x = seen.target.x;
	input.mouse.wheel = 1.0f;
	Frame(0.1f, false);
	CHECK_EQ(seen.view_height, 20.0f);
	Frame(0.1f);
	CHECK_LT(seen.view_height, 20.0f);
	CHECK_EQ(seen.target.x, x);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "another camera: at once, or little by little; the player's again when it goes; what is not one is refused")
{
	Player(0.0f, 0.0f);
	Frame(0.1f);
	actor_handle_t level = player_controller.camera;
	actor_handle_t fight = Camera(30.0f, 10.0f, CameraMode_Fixed, 12.0f);
	REQUIRE(Set(fight));
	Frame(0.1f);
	CHECK_VEC3(seen.target, 30.0f, 0.0f, 10.0f);
	CHECK_EQ(seen.view_height, 12.0f);

	// Back in two seconds: half way in one.
	REQUIRE(Set(level, 2.0f));
	Frame(1.0f);
	CHECK(seen.target.x == doctest::Approx(15.0f));
	CHECK(seen.view_height == doctest::Approx(16.0f));
	Frame(1.0f);
	CHECK(seen.target.x == doctest::Approx(0.0f));
	CHECK(seen.view_height == doctest::Approx(20.0f));

	CHECK_FALSE(Set(At(1.0f, 1.0f)));
	CHECK_FALSE(Set(ACTOR_HANDLE_NONE));
	CHECK(ActorHandleEqual(player_controller.camera, level));

	// Destroyed: the level's.
	REQUIRE(Set(fight));
	Frame(0.1f);
	ActorManagerDestroyActor(actor_manager, fight);
	Frame(0.1f);
	CHECK(ActorHandleEqual(player_controller.camera, level));
	CHECK_VEC3(seen.target, 0.0f, 0.0f, 0.0f);
	CHECK_EQ(seen.view_height, 20.0f);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "one that the game asked for before its first frame stays; the offset; and one that follows begins on the player")
{
	Player(5.0f, 5.0f);
	actor_handle_t follows = Camera(-40.0f, -40.0f, CameraMode_FollowPlayer);
	ACTOR_FIND_COMPONENT(ActorManagerFindActor(actor_manager, follows), Camera)->offset = { 1.0f, 0.0f, 2.0f };
	REQUIRE(Set(follows));
	Frame(0.1f);
	CHECK(ActorHandleEqual(player_controller.camera, follows));
	CHECK_VEC3(seen.target, 6.0f, 0.0f, 7.0f);
	CHECK_EQ(seen.view_height, 20.0f); // the level's: it does not say its own
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "what is done to it: look at somebody, zoom, tremble; and back as it was")
{
	Player(0.0f, 0.0f);
	Frame(0.1f);
	actor_handle_t boss = At(10.0f, 0.0f);
	CameraComponentLookAt(InUse(), boss, 1.0f);
	CameraComponentZoomTo(InUse(), 10.0f, 1.0f);
	Frame(0.5f);
	CHECK(seen.target.x == doctest::Approx(5.0f));
	CHECK(seen.view_height == doctest::Approx(15.0f));
	Frame(0.5f);
	CHECK_VEC3(seen.target, 10.0f, 0.0f, 0.0f);
	CHECK_EQ(seen.view_height, 10.0f);

	// With it, and the wheel is not the player's.
	ActorManagerFindActor(actor_manager, boss)->transform.position.x = 12.0f;
	input.mouse.wheel = 1.0f;
	Frame(0.1f);
	CHECK_EQ(seen.target.x, 12.0f);
	CHECK_EQ(seen.view_height, 10.0f);
	input.mouse.wheel = 0.0f;

	// It trembles round the same place, and is still there after.
	CameraComponentShake(InUse(), 1.0f, 0.5f);
	Frame(0.1f);
	CHECK((seen.target.x != 12.0f || seen.target.y != 0.0f));
	CHECK_LT(F32Abs(seen.target.x - 12.0f), 1.0f);
	Frames(5, 0.1f);
	CHECK_VEC3(seen.target, 12.0f, 0.0f, 0.0f);

	CameraComponentReset(InUse(), 1.0f);
	Frame(1.0f);
	CHECK_VEC3(seen.target, 0.0f, 0.0f, 0.0f);
	CHECK_EQ(seen.view_height, 20.0f);

	// Whoever it looks at goes: to the player by itself.
	CameraComponentLookAt(InUse(), boss, 0.0f);
	Frame(0.1f);
	CHECK_EQ(seen.target.x, 12.0f);
	ActorManagerDestroyActor(actor_manager, boss);
	Frames(8, 0.1f);
	CHECK_EQ(seen.target.x, 0.0f);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "with nobody possessed (a fight), after looking at two it goes back to where it was, and is the keys' again")
{
	seen.target = { 3.0f, 0.0f, 4.0f };
	Frame(0.1f);
	CameraComponentLookAt(InUse(), At(10.0f, 0.0f), 0.0f);
	Frame(0.1f);
	CHECK_EQ(seen.target.x, 10.0f);
	CameraComponentLookAt(InUse(), At(-10.0f, 0.0f), 0.0f);
	Frame(0.1f);
	CHECK_EQ(seen.target.x, -10.0f);
	CameraComponentReset(InUse(), 1.0f);
	Frames(11, 0.1f);
	CHECK_VEC3(seen.target, 3.0f, 0.0f, 4.0f);
	input.mouse.wheel = 1.0f;
	Frame(0.1f);
	CHECK_LT(seen.view_height, 20.0f);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "the fade: it goes on from one camera to another, back, and goes with the game")
{
	Frame(0.1f);
	PlayerControllerFade(&player_controller, { 1.0f, 0.0f, 0.0f }, 1.0f, 1.0f);
	Frame(0.5f);
	CHECK(player_controller.fade.amount == doctest::Approx(0.5f));
	REQUIRE(Set(Camera(5.0f, 5.0f)));
	Frame(0.5f);
	CHECK_EQ(player_controller.fade.amount, 1.0f);
	Frame(3.0f);
	CHECK_EQ(player_controller.fade.amount, 1.0f);
	PlayerControllerFade(&player_controller, { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f);
	CHECK_EQ(player_controller.fade.amount, 0.0f);
	PlayerControllerFade(&player_controller, { 0.0f, 0.0f, 0.0f }, 1.0f, 0.0f);
	PlayerControllerForgetCamera(&player_controller);
	CHECK_EQ(player_controller.fade.amount, 0.0f);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "Set the camera from a blueprint: by its tag, it waits until it is there; without one, the rest is still done")
{
	SUBCASE("there is")
	{
		actor_handle_t fight = Camera(30.0f, 0.0f);
		REQUIRE(ActorManagerActorAddTag(actor_manager, fight, NameFromText(TestsLevelStrings(), (char*)"Camera.Battle")));
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"CameraSet\" next { 3 } values { { name \"camera\" from 9 } { name \"seconds\" text \"1\" } } }"
		      "{ id 3 function \"ActorDestroy\" }"
		      "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Camera.Battle\" } } }");
		Frame(0.1f);
		CHECK(ActorHandleEqual(player_controller.camera, fight));
		Frame(0.5f);
		CHECK(ActorManagerActorIsAlive(actor_manager, actor));
		Frames(2, 0.5f);
		CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, actor));
		CHECK_VEC3(seen.target, 30.0f, 0.0f, 0.0f);
	}
	SUBCASE("there is not")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"CameraSet\" next { 3 } values { { name \"camera\" from 9 } { name \"seconds\" text \"5\" } } }"
		      "{ id 3 function \"ActorDestroy\" }"
		      "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Camera.Battle\" } } }");
		Frame(0.1f);
		CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, actor));
		CHECK(ActorHandleEqual(player_controller.camera, player_controller.camera_default));
	}
}

#define TESTS_CAMERA_EFFECT_FILE "engine_tests_camera_effect.tmp"

TEST_CASE_FIXTURE(tests_camera_fixture_t, "an effect is a blueprint that runs on the camera in use, with what the box says; the box waits for it if asked")
{
	const char *effect = "version 1\nasset Blueprint { nodes { { id 1 function \"OnCameraEffect\" next { 2 } }"
	                     "{ id 2 function \"CameraShake\" next { 3 } values { { name \"strength\" from 1 output \"strength\" } { name \"seconds\" from 1 output \"seconds\" } } }"
	                     "{ id 3 function \"CameraLookAt\" next { 4 } values { { name \"look_at\" from 1 output \"whom\" } { name \"seconds\" from 1 output \"seconds\" } } }"
	                     "{ id 4 function \"CameraZoomTo\" values { { name \"view_height\" text \"8\" } { name \"seconds\" text \"0.5\" } } } } }";
	assets.Add(AssetType_Blueprint, TESTS_CAMERA_EFFECT_FILE, "");
	REQUIRE(PlatformWriteFile((char*)TESTS_CAMERA_EFFECT_FILE, (char*)effect, cstr_size((char*)effect)));
	actor_handle_t boss = At(7.0f, 0.0f);
	REQUIRE(ActorManagerActorAddTag(actor_manager, boss, NameFromText(TestsLevelStrings(), (char*)"Enemy.Boss")));
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"CameraEffectApply\" next { 3 } values { { name \"effect\" text \"" TESTS_CAMERA_EFFECT_FILE "\" } { name \"whom\" from 9 }"
	      "{ name \"strength\" text \"2\" } { name \"b_wait\" text \"true\" } } }"
	      "{ id 3 function \"CameraReset\" next { 4 } values { { name \"seconds\" text \"0\" } } }"
	      "{ id 4 function \"ActorDestroy\" }"
	      "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Enemy.Boss\" } } }");
	Frames(3, 0.1f);
	CHECK_EQ(InUse()->live.shake_strength, 2.0f);
	CHECK_EQ(InUse()->live.shake_seconds, 1.0f); // it said none
	CHECK(ActorHandleEqual(InUse()->live.look_at, boss));
	Frames(12, 0.1f);
	CHECK_GT(seen.target.x, 6.0f);
	CHECK(ActorManagerActorIsAlive(actor_manager, actor)); // it waits
	Frames(10, 0.1f);
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, actor));
	CHECK_EQ(seen.view_height, 20.0f);
	CHECK(ActorHandleIsNone(InUse()->live.look_at));
	CHECK_EQ(blueprint_manager.run_count, 0u);
	PlatformDeleteFile((char*)TESTS_CAMERA_EFFECT_FILE);
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "the effects that come made: the game's and a new project's are valid and do what they say")
{
	const char *folders[] = { "../data/blueprints/camera/", "../data/editor/new_project/data/blueprints/camera/" };
	const char *names[] = { "shake", "zoom_in", "look_at", "fade_out", "fade_in" };
	for(u32 folder = 0;
		folder < ArrayCount(folders);
		++folder)
	{
		// Of a new project they are the same files, read where they are.
		char base[PLATFORM_MAX_PATH];
		text_format(base, sizeof(base), "%s", folders[folder]);
		if(folder == 1)
		{
			PathsJoin(base, sizeof(base), EditorContentDir(), (char*)"new_project/data/blueprints/camera/");
		}
		Frame(0.1f);
		actor_handle_t boss = At(7.0f, 0.0f);
		for(u32 idx = 0;
			idx < ArrayCount(names);
			++idx)
		{
			string_t file = TestsFormat("%s%s.asset", base, names[idx]);
			soft_asset_t effect = { assets.Add(AssetType_Blueprint, file.to_cstr(), "") };
			CAPTURE(file);
			function_OnCameraEffect_t parameters = { boss, 1.0f, 0.4f };
			CHECK_EQ(BlueprintManagerSendEvent(&blueprint_manager, player_controller.camera, effect, (char*)"OnCameraEffect", &parameters), 1u);
			Frame(0.1f);
			CHECK_EQ(InUse()->live.shake_strength, (idx == 0) ? 1.0f : 0.0f);
			Frames(6, 0.1f);
			CHECK_EQ(blueprint_manager.run_count, 0u);
			CHECK_EQ(seen.view_height, (idx >= 1) ? 7.0f : 20.0f);
			CHECK_EQ(seen.target.x, (idx >= 2) ? 7.0f : 0.0f);
			CHECK_EQ(player_controller.fade.amount, (idx == 3) ? 1.0f : 0.0f);
		}
		CameraComponentReset(InUse(), 0.0f);
		ActorManagerDestroyActor(actor_manager, boss);
		Frame(0.1f);
	}
}

TEST_CASE_FIXTURE(tests_camera_fixture_t, "an effect without anybody: whom is the only actor that a box may not have")
{
	Write("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"CameraEffectApply\" values { { name \"effect\" text \"x.asset\" } } }");
	soft_asset_t soft = { path };
	u32 node = 0;
	char problem[SERIALIZER_ERROR_MAX] = {};
	CHECK_FALSE(BlueprintFindProblem((blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint), TestsLevelStrings(), &node, problem));
	Write("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"CameraSet\" }");
	AssetManagerClearReflected(assets.asset_manager);
	CHECK(BlueprintFindProblem((blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint), TestsLevelStrings(), &node, problem));
	CHECK(TestsContains(problem, (char*)"needs its camera"));
}

TEST_SUITE_END();
