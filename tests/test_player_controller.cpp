/* date = December 20th 2026 */

/* player_controller.h and controllable.h: possessing one Controllable actor, the actor or its component going, its action set and
 * view, the component in a level, adding components by type, the whole chain from a key to the possessed actor as the game does it,
 * and what the game leaves when it stops. Its own event, input, action and actor managers; the engine's EventManager and
 * PlayerController are these while a test lives (the component's callbacks find them there). */

TEST_SUITE_BEGIN("player_controller");

struct tests_player_controller_t
{
	event_manager_t *event_manager;
	input_manager_t input_manager;
	action_manager_t *action_manager;
	player_controller_t player_controller;
	arena_t actors_sandbox_before;
	actor_manager_t *actor_manager;
	engine_shared_data_t shared_data;
	tests_subsystem_scope_t event_manager_scope;
	tests_subsystem_scope_t player_controller_scope;

	tests_player_controller_t() :
		event_manager_scope(Subsystem_EventManager, StaticEventManager()),
		player_controller_scope(Subsystem_PlayerController, &player_controller)
	{
		event_manager = StaticEventManager();
		*event_manager = {};
		static action_manager_t static_action_manager;
		static actor_manager_t static_actors;
		action_manager = &static_action_manager;
		*action_manager = {};
		actor_manager = &static_actors;
		input_manager = {};
		player_controller = {};
		shared_data = {};
		shared_data.subsystems.subsystems[Subsystem_EventManager] = event_manager;
		shared_data.subsystems.subsystems[Subsystem_StringTable] = TestsLevelStrings();
		shared_data.subsystems.subsystems[Subsystem_InputManager] = &input_manager;
		shared_data.subsystems.subsystems[Subsystem_ActionManager] = action_manager;
		shared_data.subsystems.subsystems[Subsystem_PlayerController] = &player_controller;
		REQUIRE(InputManagerInit(&input_manager, 0, &shared_data));
		REQUIRE(ActionManagerInit(action_manager, 0, &shared_data));
		REQUIRE(PlayerControllerInit(&player_controller, 0, &shared_data));
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		REQUIRE(ActorManagerInit(actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data));
		InputReleaseAll();
		InputBeginFrame();
	}

	~tests_player_controller_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
		InputReleaseAll();
		InputBeginFrame();
	}

	static event_manager_t *StaticEventManager()
	{
		static event_manager_t static_event_manager;
		return &static_event_manager;
	}

	actor_handle_t Actor(b32 b_controllable)
	{
		transform_t transform = TransformIdentity();
		actor_handle_t actor = ActorManagerCreateActor(actor_manager, &transform);
		if(b_controllable)
		{
			REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Controllable, 0));
		}
		return actor;
	}

	b32 Possess(actor_handle_t actor)
	{
		return PlayerControllerPossess(&player_controller, actor_manager, actor);
	}

	actor_handle_t Possessed()
	{
		return PlayerControllerPossessed(&player_controller);
	}
};

TEST_CASE_FIXTURE(tests_player_controller_t, "only an actor with Controllable can be possessed")
{
	actor_handle_t plain = Actor(false);
	CHECK_FALSE(Possess(plain));
	CHECK_FALSE(Possess(ACTOR_HANDLE_NONE));
	CHECK(ActorHandleIsNone(Possessed()));
}

TEST_CASE_FIXTURE(tests_player_controller_t, "possessing another one leaves the first one; the same one again, nothing; unpossess, nobody")
{
	actor_handle_t a = Actor(true);
	actor_handle_t b = Actor(true);
	REQUIRE(Possess(a));
	CHECK_EQ(Possessed().value, a.value);
	REQUIRE(Possess(b));
	CHECK_EQ(Possessed().value, b.value);
	CHECK(Possess(b));
	CHECK_EQ(Possessed().value, b.value);
	PlayerControllerUnpossess(&player_controller);
	CHECK(ActorHandleIsNone(Possessed()));
	PlayerControllerUnpossess(&player_controller); // nobody: nothing
	CHECK(ActorHandleIsNone(Possessed()));
}

TEST_CASE_FIXTURE(tests_player_controller_t, "the actor destroyed, or its Controllable taken away: not possessed any more; another one going changes nothing")
{
	actor_handle_t a = Actor(true);
	REQUIRE(Possess(a));
	ActorManagerDestroyActor(actor_manager, a);
	CHECK(ActorHandleIsNone(Possessed()));

	actor_handle_t b = Actor(true);
	REQUIRE(Possess(b));
	REQUIRE(ActorManagerActorRemoveComponent(actor_manager, b, 0));
	CHECK(ActorHandleIsNone(Possessed()));

	actor_handle_t c = Actor(true);
	actor_handle_t d = Actor(true);
	REQUIRE(Possess(c));
	ActorManagerDestroyActor(actor_manager, d);
	CHECK_EQ(Possessed().value, c.value);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "its action set is the active one; its view is the screen on the ground")
{
	static const action_name_desc_t k_names[] = { { 1, "jump" } };
	static const action_set_desc_t k_set = { "walking", (action_name_desc_t*)k_names, 1,
	                                         { { 1, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space } } } } };
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_set);
	REQUIRE(set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);
	CHECK(player_controller.action_set == set);
	CHECK(action_manager->active == set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, 0);
	CHECK(action_manager->active == nullptr);

	camera_t camera = {};
	CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
	PlayerControllerSetView(&player_controller, &camera, 1280, 720, 640, 360);
	vec3_t right = {};
	vec3_t up = {};
	PlayerControllerScreenAxes(&player_controller, &right, &up);
	vec3_t camera_right = {};
	vec3_t camera_forward = {};
	CameraGroundAxes(&camera, &camera_right, &camera_forward);
	CHECK(right.x == doctest::Approx(camera_right.x));
	CHECK(right.z == doctest::Approx(camera_right.z));
	CHECK(up.x == doctest::Approx(camera_forward.x));
	CHECK(up.z == doctest::Approx(camera_forward.z));
	CHECK_EQ(up.y, 0.0f); // on the ground
	CHECK(F32Abs(right.x * up.x + right.z * up.z) < 0.0001f); // at right angles
}

TEST_CASE_FIXTURE(tests_player_controller_t, "the ground under the mouse: the centre of the screen is where the camera looks; out of the screen, nothing")
{
	vec3_t point = {};
	CHECK_FALSE(PlayerControllerCursorGround(&player_controller, &point)); // no view yet

	camera_t camera = {};
	CameraIsometricInit(&camera, vec3_t{ 3.0f, 0.0f, -2.0f });
	PlayerControllerSetView(&player_controller, &camera, 1280, 720, 640, 360);
	REQUIRE(PlayerControllerCursorGround(&player_controller, &point));
	// Half a pixel from the exact centre: a few centimetres on the ground.
	CHECK(F32Abs(point.x - 3.0f) < 0.1f);
	CHECK(F32Abs(point.z + 2.0f) < 0.1f);
	CHECK_EQ(point.y, 0.0f);

	// Another pixel: where the camera's own ray through it meets the ground.
	PlayerControllerSetView(&player_controller, &camera, 1280, 720, 100, 600);
	REQUIRE(PlayerControllerCursorGround(&player_controller, &point));
	ray_t ray = CameraScreenRay(&camera, 100, 600, 1280, 720);
	f32 t = -ray.origin.y / ray.direction.y;
	CHECK(point.x == doctest::Approx(ray.origin.x + ray.direction.x * t));
	CHECK(point.z == doctest::Approx(ray.origin.z + ray.direction.z * t));

	PlayerControllerSetView(&player_controller, &camera, 1280, 720, -1, 10);
	CHECK_FALSE(PlayerControllerCursorGround(&player_controller, &point));
	PlayerControllerSetView(&player_controller, &camera, 1280, 720, 1280, 10);
	CHECK_FALSE(PlayerControllerCursorGround(&player_controller, &point));
	CHECK_FALSE(PlayerControllerCursorGround(0, &point));
}

TEST_CASE_FIXTURE(tests_player_controller_t, "a component by its type: its defaults, or the struct given; a type that does not exist, no")
{
	actor_handle_t actor = Actor(false);
	REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Controllable, 0));
	CHECK(ACTOR_FIND_COMPONENT(ActorManagerFindActor(actor_manager, actor), Controllable) != nullptr);
	CHECK_FALSE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_None, 0));
	CHECK_FALSE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Num, 0));
	CHECK_FALSE(ActorManagerActorAddComponent(actor_manager, ACTOR_HANDLE_NONE, ComponentType_Controllable, 0));
}

/* The game's side, as game.cpp writes it: the callbacks write what the actions said into its state; its update moves the possessed
 * one with it. */
struct tests_game_state_t
{
	f32 move_x;
};

internal_f void
TestsGameOnMoveX(void *context, void *payload)
{
	((tests_game_state_t*)context)->move_x = ((action_value_t*)payload)->value;
}

TEST_CASE_FIXTURE(tests_player_controller_t, "the whole chain as the game does it: D down -> move_x +1 -> only the possessed actor moves; possess the other, it moves the other")
{
	static const action_name_desc_t k_names[] = { { 0, "none" }, { 1, "move_x" } };
	static const action_set_desc_t k_character = { "character", (action_name_desc_t*)k_names, 2,
	                                               { { 1, ActionType_Axis, ActionTrigger_Held, { { InputDevice_Keyboard, InputKey_D,  1.0f },
	                                                                                              { InputDevice_Keyboard, InputKey_A, -1.0f } } } } };
	static const action_callback_desc_t k_callbacks[] = { { 1, TestsGameOnMoveX } };
	tests_game_state_t state = {};
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_character);
	REQUIRE(set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);
	REQUIRE_EQ(ActionSetBindActions(set, event_manager, (action_callback_desc_t*)k_callbacks, 1, &state, EventOwner_Game), 1u);

	actor_handle_t a = Actor(true);
	actor_handle_t b = Actor(true);
	REQUIRE(Possess(a));
	SetKeyState(InputKey_D, true);
	for(u32 frame = 0;
		frame < 2;
		++frame)
	{
		InputManagerUpdate(&input_manager, event_manager, &g_input, false, false);
		ActionManagerUpdate(action_manager, event_manager);
		InputBeginFrame();
		CHECK_EQ(state.move_x, 1.0f);
		// The game's update: moves whoever is possessed.
		actor_t *possessed = ActorManagerFindActor(actor_manager, Possessed());
		REQUIRE(possessed);
		transform_t transform = possessed->transform;
		transform.position.x += state.move_x;
		ActorManagerActorSetTransform(actor_manager, Possessed(), &transform);
		if(frame == 0)
		{
			CHECK_EQ(ActorManagerFindActor(actor_manager, a)->transform.position.x, 1.0f);
			CHECK_EQ(ActorManagerFindActor(actor_manager, b)->transform.position.x, 0.0f); // not possessed: never moved
			REQUIRE(Possess(b));
		}
	}
	CHECK_EQ(ActorManagerFindActor(actor_manager, a)->transform.position.x, 1.0f);
	CHECK_EQ(ActorManagerFindActor(actor_manager, b)->transform.position.x, 1.0f);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "when the game stops: its listeners, its sets and the controller's set go; the engine's stay until then")
{
	static const action_name_desc_t k_names[] = { { 1, "jump" } };
	static const action_set_desc_t k_set = { "character", (action_name_desc_t*)k_names, 1,
	                                         { { 1, ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Space } } } } };
	static const action_callback_desc_t k_callbacks[] = { { 1, TestsGameOnMoveX } };
	tests_game_state_t state = {};
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);
	ActionSetBindActions(set, event_manager, (action_callback_desc_t*)k_callbacks, 1, &state, EventOwner_Game);
	u32 jump_event = ActionSetFindAction(set, 1)->on_action;
	u32 keyboard = InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard);
	REQUIRE_EQ(EventManagerListenerCount(event_manager, jump_event), 1u);
	REQUIRE_EQ(EventManagerListenerCount(event_manager, keyboard), 1u); // the action manager's (the engine's)

	GameModuleForgetInput(&shared_data);
	CHECK_EQ(EventManagerListenerCount(event_manager, jump_event), 0u);
	CHECK(ActionManagerFindSet(action_manager, (char*)"character") == nullptr);
	CHECK(player_controller.action_set == nullptr);
	CHECK_EQ(EventManagerListenerCount(event_manager, keyboard), 0u); // no set active: nothing listened to
}

TEST_CASE_FIXTURE(tests_player_controller_t, "its actor: from its asset or an empty one, only one, and another if it was destroyed")
{
	char *file = (char*)"engine_tests_player_controller.tmp";
	TestsWriteTextFile(file, (char*)"version 1 asset Actor { component Tags { tags { \"Player\" } } }");
	CHECK(ActorHandleIsNone(PlayerControllerActor(&player_controller)));
	PlayerControllerEnsureActor(&player_controller, actor_manager, NameFromText(TestsLevelStrings(), file));
	actor_handle_t first = PlayerControllerActor(&player_controller);
	actor_t *actor = ActorManagerFindActor(actor_manager, first);
	REQUIRE(actor);
	CHECK(ACTOR_FIND_COMPONENT(actor, Tags) != nullptr);
	CHECK(ACTOR_FIND_COMPONENT(actor, PlayerController) != nullptr); // its asset forgot it
	u32 flags = ActorManagerActorFlags(actor_manager, first);
	CHECK((flags & ActorFlag_Spawned) != 0);
	CHECK((flags & ActorFlag_Persistent) != 0);

	// The one there is, whatever it is asked with.
	PlayerControllerEnsureActor(&player_controller, actor_manager, NAME_NONE);
	CHECK(ActorHandleEqual(PlayerControllerActor(&player_controller), first));
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 1u);

	// Somebody destroyed it. No asset, or one that can not be read: an empty one.
	PlatformDeleteFile(file);
	name_t assets[] = { NAME_NONE, NameFromText(TestsLevelStrings(), file) };
	for(u32 idx = 0;
		idx < ArrayCount(assets);
		++idx)
	{
		ActorManagerDestroyActor(actor_manager, PlayerControllerActor(&player_controller));
		PlayerControllerEnsureActor(&player_controller, actor_manager, assets[idx]);
		actor_t *empty = ActorManagerFindActor(actor_manager, PlayerControllerActor(&player_controller));
		REQUIRE(empty);
		CHECK_EQ(empty->components_num, 1u);
		CHECK_EQ(ActorManagerLiveCount(actor_manager), 1u);
	}
}

TEST_CASE("the Controllable component is written in a level and read back")
{
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel((char*)"actor { component Controllable { } }", original));
	REQUIRE_EQ(original->actors[0].component_count, 1u);
	CHECK_EQ(original->actors[0].components[0].type, (u8)ComponentType_Controllable);
	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "component Controllable"));
	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	CHECK_EQ(read->actors[0].components[0].type, (u8)ComponentType_Controllable);
}

TEST_SUITE_END();
