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

#define TESTS_CAMERA_EFFECT_FILE     "engine_tests_camera_effect.tmp"
#define TESTS_CAMERA_BLUEPRINT_FILE  "engine_tests_camera_effect_blueprint.tmp"

/* With an effect: it trembles as its class says, and looks at `whom` and zooms to `height` (7 if nobody says it), Inputs of its blueprint. */
struct tests_effect_fixture_t : tests_camera_fixture_t
{
	object_manager_t object_manager;
	tests_subsystem_scope_t object_scope;
	soft_asset_t effect;
	actor_handle_t boss;

	tests_effect_fixture_t() :
		object_scope(Subsystem_ObjectManager, &object_manager)
	{
		ObjectManagerInit(&object_manager, 0, &g_engine->shared_data);
		assets.Add(AssetType_Blueprint, TESTS_CAMERA_BLUEPRINT_FILE, "");
		effect = { assets.Add(AssetType_CameraEffect, TESTS_CAMERA_EFFECT_FILE, "") };
		WriteFile(TESTS_CAMERA_BLUEPRINT_FILE, "version 1\nasset Blueprint { properties { { name \"whom\" type BlueprintProperty_Actor b_input true }"
		          "{ name \"height\" type BlueprintProperty_Decimal text \"7\" b_input true former { \"tall\" } } { name \"mine\" type BlueprintProperty_Number text \"3\" } }"
		          "nodes { { id 1 function \"OnCameraEffect\" next { 2 } }"
		          "{ id 2 function \"CameraShake\" next { 3 } values { { name \"strength\" from 1 output \"effect.strength\" } { name \"seconds\" from 1 output \"effect.seconds\" } } }"
		          "{ id 3 function \"CameraLookAt\" next { 4 } values { { name \"look_at\" from 5 } { name \"seconds\" from 1 output \"effect.seconds\" } } }"
		          "{ id 4 function \"CameraZoomTo\" values { { name \"view_height\" from 6 } } }"
		          "{ id 5 function \"PropertyGetActor\" values { { name \"property\" text \"whom\" } } }"
		          "{ id 6 function \"PropertyGetDecimal\" values { { name \"property\" text \"height\" } } } } }");
		WriteFile(TESTS_CAMERA_EFFECT_FILE, "version 1\nasset CameraEffect { blueprint \"" TESTS_CAMERA_BLUEPRINT_FILE "\" strength 1 seconds 0.5 }");
		boss = At(7.0f, 0.0f);
		REQUIRE(ActorManagerActorAddTag(actor_manager, boss, NameFromText(TestsLevelStrings(), (char*)"Enemy.Boss")));
	}

	~tests_effect_fixture_t()
	{
		PlatformDeleteFile((char*)TESTS_CAMERA_EFFECT_FILE);
		PlatformDeleteFile((char*)TESTS_CAMERA_BLUEPRINT_FILE);
	}

	void WriteFile(const char *file, const char *text)
	{
		REQUIRE(PlatformWriteFile((char*)file, (char*)text, cstr_size((char*)text)));
	}

	// OnBegin, and the box that applies the effect with these values.
	void Apply(const char *values, const char *rest = "", const char *next = "")
	{
		string_t nodes = TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"CameraEffectApply\" %s values { { name \"effect\" text \"%s\" } %s } }"
		                             "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Enemy.Boss\" } } } %s",
		                             next, TESTS_CAMERA_EFFECT_FILE, values, rest);
		Begin(nodes.to_cstr());
	}

	u32 Objects()
	{
		u32 count = 0;
		for(u32 idx = 0;
			idx < OBJECTS_MAX;
			++idx)
		{
			count += (object_manager.objects[idx].handle.value != 0) ? 1 : 0;
		}
		return count;
	}

	string_t Problem(u32 id)
	{
		soft_asset_t soft = { path };
		blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
		REQUIRE(blueprint);
		char problem[SERIALIZER_ERROR_MAX] = {};
		BlueprintNodeProblem(blueprint, BlueprintFindNode(blueprint, id), TestsLevelStrings(), problem, assets.asset_manager);
		return TestsText(problem);
	}
};

TEST_CASE_FIXTURE(tests_effect_fixture_t, "an effect with what the box says over what its asset says, and that over its blueprint; the box waits until it is over")
{
	Apply("{ name \"effect.whom\" from 9 } { name \"effect.strength\" text \"2\" } { name \"(wait)\" text \"true\" }",
	      "{ id 3 function \"CameraReset\" next { 4 } values { { name \"seconds\" text \"0\" } } } { id 4 function \"ActorDestroy\" }", "next { 3 }");
	Frames(2, 0.1f);
	CHECK_EQ(Problem(2), "");
	CHECK_EQ(InUse()->live.shake_strength, 2.0f); // the box
	CHECK_EQ(InUse()->live.shake_seconds, 0.5f);  // the asset
	CHECK(ActorHandleEqual(InUse()->live.look_at, boss));
	CHECK_EQ(Objects(), 1u);
	Frames(5, 0.1f);
	CHECK(ActorManagerActorIsAlive(actor_manager, actor)); // it waits
	CHECK_EQ(Objects(), 1u);
	Frames(5, 0.1f);
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, actor));
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK_EQ(Objects(), 0u); // it went by itself
	CHECK_EQ(blueprint_manager.memory_count, 0u);
	camera_effect_t *asset = (camera_effect_t*)AssetManagerGet(assets.asset_manager, effect, AssetType_CameraEffect);
	CHECK_EQ(asset->strength, 1.0f); // the asset is as it was
}

TEST_CASE_FIXTURE(tests_effect_fixture_t, "an Input of the blueprint: as it begins, as the asset says, or as the box says; a wire of another type is refused")
{
	struct tests_height_t
	{
		const char *asset;
		const char *box;
		f32 height;
	};
	tests_height_t cases[] =
	{
		{ "", "", 7.0f },
		{ "inputs { { name \"height\" text \"9\" } }", "", 9.0f },
		{ "inputs { { name \"height\" text \"9\" } }", "{ name \"effect.height\" text \"11\" }", 11.0f },
		{ "inputs { { name \"tall\" text \"9\" } }", "", 9.0f }, // by a name it had
		{ "", "{ name \"effect.tall\" text \"11\" }", 11.0f },
		{ "", "{ name \"effect.height\" from 9 }", 0.0f }, // an actor is no height: refused
		{ "inputs { { name \"height\" text \"what\" } { name \"mine\" text \"4\" } }", "", 7.0f }, // it cannot be read, and that one is no Input
	};
	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		CAPTURE(idx);
		BlueprintManagerClear(&blueprint_manager);
		AssetManagerClearReflected(assets.asset_manager);
		string_t text = TestsFormat("version 1\nasset CameraEffect { blueprint \"%s\" strength 1 seconds 0 %s }", TESTS_CAMERA_BLUEPRINT_FILE, cases[idx].asset);
		WriteFile(TESTS_CAMERA_EFFECT_FILE, text.to_cstr());
		string_t nodes = TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"CameraEffectApply\" values { { name \"effect\" text \"%s\" } { name \"effect.whom\" from 9 } %s } }"
		                             "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Enemy.Boss\" } } }", TESTS_CAMERA_EFFECT_FILE, cases[idx].box);
		Write(nodes.to_cstr());
		if(idx == 0)
		{
			Attach(actor);
		}
		Frames(4, 0.1f);
		if(idx == 5)
		{
			CHECK(TestsContains(Problem(2).to_cstr(), (char*)"effect.height is f32"));
			continue;
		}
		CHECK_EQ(seen.view_height, cases[idx].height);
	}
}

TEST_CASE_FIXTURE(tests_effect_fixture_t, "from C++: an object with its values, two at once, and none too many; the ones nobody applies go")
{
	Frame(0.1f);
	engine_shared_data_t *shared_data = &g_engine->shared_data;
	camera_effect_t *one = OBJECT_CREATE(shared_data, effect, CameraEffect);
	camera_effect_t *two = OBJECT_CREATE(shared_data, effect, CameraEffect);
	REQUIRE((one && two && (one != two)));
	CHECK_EQ(one->strength, 1.0f);
	one->strength = 5.0f;
	CHECK_EQ(two->strength, 1.0f);
	CameraEffectApply(shared_data, one);
	CameraEffectApply(shared_data, two);
	CHECK_EQ(blueprint_manager.run_count, 2u);
	CameraEffectApply(shared_data, one); // still going on: once
	CHECK_EQ(blueprint_manager.run_count, 2u);
	u32 made = 0;
	while(OBJECT_CREATE(shared_data, effect, CameraEffect))
	{
		++made;
	}
	CHECK_EQ(made, OBJECTS_MAX - 2u);
	Frame(0.1f);
	CHECK_LE(Objects(), 2u);
	soft_asset_t blueprint = { NameFromText(TestsLevelStrings(), (char*)TESTS_CAMERA_BLUEPRINT_FILE) };
	CHECK(OBJECT_CREATE(shared_data, blueprint, CameraEffect) == nullptr); // of another class
	CHECK(OBJECT_CREATE(shared_data, SOFT_ASSET_NONE, CameraEffect) == nullptr);

	// The game stops: all of them go.
	REQUIRE(OBJECT_CREATE(shared_data, effect, CameraEffect));
	BlueprintManagerClear(&blueprint_manager);
	CHECK_EQ(Objects(), 0u);
}

TEST_CASE_FIXTURE(tests_effect_fixture_t, "an object by a wire is passed as it is: an effect that applies its own again; and the asset itself has nothing to give")
{
	// The one of the event goes to another box that asks for one: its strength is the one that was said.
	WriteFile(TESTS_CAMERA_BLUEPRINT_FILE, "version 1\nasset Blueprint { nodes { { id 1 function \"OnCameraEffect\" next { 2 } }"
	          "{ id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" from 1 output \"effect.seconds\" } } }"
	          "{ id 3 function \"TestsTakeEffect\" values { { name \"effect\" from 1 output \"effect\" } { name \"effect.strength\" text \"50\" } } } } }");
	static f32 g_taken;
	g_taken = 0.0f;
	blueprint_functions_added_t before = g_blueprint_functions_added;
	blueprint_function_desc_t row = {};
	row.kind = BlueprintFunction_Action;
	row.name = (char*)"TestsTakeEffect";
	row.help = (char*)"";
	row.parameters = MetaType_function_CameraEffectApply_t;
	row.asset_types[0] = AssetType_CameraEffect;
	row.loaded_count = 1;
	blueprint_function_code_t code = { (char*)"TestsTakeEffect", [](blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result) -> b32
	{
		g_taken = ((camera_effect_t*)given->assets[0])->strength;
		return true;
	} };
	BlueprintFunctionsAdd(&row, 1);
	BlueprintManagerRegister(&blueprint_manager, &code, 1, 0);
	Apply("{ name \"effect.strength\" text \"3\" }");
	Frames(9, 0.1f);
	CHECK_EQ(g_taken, 3.0f);
	CHECK_EQ(Objects(), 0u);

	g_taken = 0.0f;
	CameraEffectApply(&g_engine->shared_data, (camera_effect_t*)AssetManagerGet(assets.asset_manager, effect, AssetType_CameraEffect));
	Frames(9, 0.1f);
	CHECK_EQ(g_taken, 0.0f);
	CHECK_EQ(blueprint_manager.run_count, 0u);
	g_blueprint_functions_added = before;
}

TEST_CASE_FIXTURE(tests_effect_fixture_t, "the Inputs of a box: the ones of the asset it says; one that is not there any more, or cannot be read, is a problem")
{
	Apply("{ name \"effect.nothing\" text \"1\" }");
	CHECK(TestsContains(Problem(2).to_cstr(), (char*)"effect.nothing"));
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
	blueprint_node_t *node = BlueprintFindNode(blueprint, 2);
	blueprint_function_desc_t *function = BlueprintFunctionFind((char*)"CameraEffectApply");
	CHECK(BlueprintFunctionMayWait(function));
	blueprint_inputs_t inputs;
	BlueprintNodeInputs(blueprint, assets.asset_manager, node, function, &inputs);
	REQUIRE_EQ(inputs.count, 4u);
	const char *names[] = { "effect.strength", "effect.seconds", "effect.whom", "effect.height" };
	const char *defaults[] = { "1", "0.5", "nobody", "7" };
	for(u32 idx = 0;
		idx < ArrayCount(names);
		++idx)
	{
		CHECK_EQ(TestsText(inputs.inputs[idx].name), names[idx]);
		char text[BLUEPRINT_VALUE_TEXT_MAX];
		BlueprintInputWriteDefault(assets.asset_manager, node, function, &inputs.inputs[idx], text, sizeof(text));
		CHECK_EQ(TestsText(text), defaults[idx]);
	}

	// Without an asset, only the ones of its class are known, and nothing is said of the rest.
	node->values[0].text = NAME_NONE;
	BlueprintNodeInputs(blueprint, assets.asset_manager, node, function, &inputs);
	CHECK_EQ(inputs.count, 2u);
	CHECK_FALSE(inputs.b_all);
	AssetManagerClearReflected(assets.asset_manager);
	Apply("{ name \"effect.strength\" text \"much\" }");
	CHECK(TestsContains(Problem(2).to_cstr(), (char*)"strength"));
}

TEST_CASE_FIXTURE(tests_effect_fixture_t, "the effects that come made: the game's and a new project's are valid and do what they say")
{
	const char *folders[] = { "../data/", "../data/editor/new_project/data/" };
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
			PathsJoin(base, sizeof(base), EditorContentDir(), (char*)"new_project/data/");
		}
		Frame(0.1f);
		for(u32 idx = 0;
			idx < ArrayCount(names);
			++idx)
		{
			CAPTURE(names[idx]);
			string_t blueprint_file = TestsFormat("%sblueprints/camera/%s.asset", base, names[idx]);
			string_t effect_file = TestsFormat("%scamera_effects/%s.asset", base, names[idx]);
			soft_asset_t blueprint = { assets.Add(AssetType_Blueprint, blueprint_file.to_cstr(), "") };
			soft_asset_t file = { assets.Add(AssetType_CameraEffect, effect_file.to_cstr(), "") };
			camera_effect_t *made = OBJECT_CREATE(&g_engine->shared_data, file, CameraEffect);
			REQUIRE(made);
			CHECK_EQ(TestsText(EditorFileName(NameText(made->blueprint.path))), TestsFormat("%s.asset", names[idx]));
			made->blueprint = blueprint;
			made->seconds = 0.4f;
			if(idx == 2)
			{
				object_t *object = ObjectManagerFind(&object_manager, ObjectManagerHandleOf(&object_manager, made));
				object->values[object->value_count++] = { NameFromText(TestsLevelStrings(), (char*)"whom"), MetaType_actor_handle_t, boss.value };
			}
			CameraEffectApply(&g_engine->shared_data, made);
			CHECK_EQ(blueprint_manager.run_count, 1u);
			Frame(0.1f);
			CHECK_EQ(InUse()->live.shake_strength, (idx == 0) ? 1.0f : 0.0f);
			Frames(6, 0.1f);
			CHECK_EQ(blueprint_manager.run_count, 0u);
			CHECK_EQ(seen.view_height, (idx >= 1) ? 7.0f : 20.0f);
			CHECK_EQ(seen.target.x, (idx >= 2) ? 7.0f : 0.0f);
			CHECK_EQ(player_controller.fade.amount, (idx == 3) ? 1.0f : 0.0f);
		}
		CameraComponentReset(InUse(), 0.0f);
		Frame(0.1f);
	}
}

TEST_SUITE_END();
