/* date = December 20th 2026 */

/* player_controller.h and controllable.h: possessing one Controllable actor, told through the events of its own Controllable,
 * the actor or its component going, possessing at start, its action set and view, the component in a level, adding components,
 * the whole chain from a key to the possessed actor's listener, and what the game leaves when it stops. Its own event, input,
 * action and actor managers; the engine's EventManager and PlayerController are these while a test lives (the component's
 * callbacks find them there). */

TEST_SUITE_BEGIN("player_controller");

/* Who heard what: one entry per event, in order. */
struct tests_possession_heard_t
{
	u32 what[16];   // 1 = possessed, 2 = unpossessed
	u32 actor[16];  // whose Controllable it came from
	void *payload[16];
	u32 count;
};

/* The context of one actor's listeners: the actor and where to write. */
struct tests_possession_listener_t
{
	tests_possession_heard_t *heard;
	actor_handle_t actor;
};

internal_f void
TestsHearPossession(void *context, void *payload, u32 what)
{
	tests_possession_listener_t *listener = (tests_possession_listener_t*)context;
	tests_possession_heard_t *heard = listener->heard;
	if(heard->count < ArrayCount(heard->what))
	{
		heard->what[heard->count] = what;
		heard->actor[heard->count] = listener->actor.value;
		heard->payload[heard->count] = payload;
		++heard->count;
	}
}

internal_f void
TestsOnPossessed(void *context, void *payload)
{
	TestsHearPossession(context, payload, 1);
}

internal_f void
TestsOnUnpossessed(void *context, void *payload)
{
	TestsHearPossession(context, payload, 2);
}

struct tests_player_controller_t
{
	event_manager_t *event_manager;
	input_manager_t input_manager;
	action_manager_t *action_manager;
	player_controller_t player_controller;
	arena_t actors_sandbox_before;
	actor_manager_t *actors;
	tests_possession_heard_t heard;
	tests_possession_listener_t listeners[8];
	u32 listener_count;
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
		actors = &static_actors;
		input_manager = {};
		player_controller = {};
		heard = {};
		listener_count = 0;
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
		REQUIRE(ActorManagerInit(actors, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data));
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

	/* An actor; with Controllable, its two events are listened to (whoever drives it). */
	actor_handle_t Actor(b32 b_controllable, b32 b_possess_at_start = false)
	{
		transform_t transform = TransformIdentity();
		actor_handle_t actor = ActorManagerCreateActor(actors, &transform);
		if(b_controllable)
		{
			controllable_component_t controllable;
			ControllableComponentInit(&controllable);
			controllable.b_possess_at_start = b_possess_at_start;
			REQUIRE(ActorManagerActorAddComponent(actors, actor, ComponentType_Controllable, &controllable));
			u32 on_possessed = 0;
			u32 on_unpossessed = 0;
			REQUIRE(ActorManagerActorPossessionEvents(actors, actor, &on_possessed, &on_unpossessed));
			REQUIRE(listener_count < ArrayCount(listeners));
			tests_possession_listener_t *listener = &listeners[listener_count++];
			listener->heard = &heard;
			listener->actor = actor;
			REQUIRE(EventManagerBind(event_manager, on_possessed, TestsOnPossessed, listener, EventOwner_Game).value != 0);
			REQUIRE(EventManagerBind(event_manager, on_unpossessed, TestsOnUnpossessed, listener, EventOwner_Game).value != 0);
		}
		return actor;
	}

	b32 Possess(actor_handle_t actor)
	{
		return PlayerControllerPossess(&player_controller, event_manager, actors, actor);
	}
};

TEST_CASE_FIXTURE(tests_player_controller_t, "only an actor with Controllable can be possessed; its events are its own")
{
	actor_handle_t plain = Actor(false);
	CHECK_FALSE(Possess(plain));
	CHECK_FALSE(Possess(ACTOR_HANDLE_NONE));
	CHECK(ActorHandleIsNone(PlayerControllerPossessed(&player_controller)));
	u32 on_possessed = 99;
	u32 on_unpossessed = 99;
	CHECK_FALSE(ActorManagerActorPossessionEvents(actors, plain, &on_possessed, &on_unpossessed));
	CHECK_EQ(on_possessed, 0u);

	actor_handle_t a = Actor(true);
	actor_handle_t b = Actor(true);
	u32 a_events[2] = {};
	u32 b_events[2] = {};
	ActorManagerActorPossessionEvents(actors, a, &a_events[0], &a_events[1]);
	ActorManagerActorPossessionEvents(actors, b, &b_events[0], &b_events[1]);
	CHECK(a_events[0] != 0);
	CHECK(a_events[0] != a_events[1]);
	CHECK(a_events[0] != b_events[0]); // each actor, its own
	CHECK_EQ(heard.count, 0u);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "possessing another one: the first actor hears it is unpossessed, then the new one that it is possessed; nobody else hears anything")
{
	actor_handle_t a = Actor(true);
	actor_handle_t b = Actor(true);
	Actor(true); // a third one, never possessed: it must hear nothing
	REQUIRE(Possess(a));
	CHECK_EQ(PlayerControllerPossessed(&player_controller).value, a.value);
	REQUIRE_EQ(heard.count, 1u);
	CHECK_EQ(heard.what[0], 1u);
	CHECK_EQ(heard.actor[0], a.value);
	CHECK(heard.payload[0] == &player_controller); // who possesses it

	REQUIRE(Possess(b));
	REQUIRE_EQ(heard.count, 3u);
	CHECK_EQ(heard.what[1], 2u);
	CHECK_EQ(heard.actor[1], a.value);
	CHECK_EQ(heard.what[2], 1u);
	CHECK_EQ(heard.actor[2], b.value);

	CHECK(Possess(b)); // the same one again: nothing
	CHECK_EQ(heard.count, 3u);

	PlayerControllerUnpossess(&player_controller, event_manager, actors);
	CHECK(ActorHandleIsNone(PlayerControllerPossessed(&player_controller)));
	REQUIRE_EQ(heard.count, 4u);
	CHECK_EQ(heard.what[3], 2u);
	CHECK_EQ(heard.actor[3], b.value);
	PlayerControllerUnpossess(&player_controller, event_manager, actors); // nobody: nothing
	CHECK_EQ(heard.count, 4u);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "the actor destroyed, or its Controllable taken away: it hears it is not possessed any more, and its events go")
{
	actor_handle_t a = Actor(true);
	u32 a_possessed = 0;
	u32 a_unpossessed = 0;
	ActorManagerActorPossessionEvents(actors, a, &a_possessed, &a_unpossessed);
	REQUIRE(Possess(a));
	ActorManagerDestroyActor(actors, a);
	CHECK(ActorHandleIsNone(PlayerControllerPossessed(&player_controller)));
	REQUIRE_EQ(heard.count, 2u);
	CHECK_EQ(heard.what[1], 2u);
	CHECK_EQ(heard.actor[1], a.value);
	CHECK_EQ(EventManagerListenerCount(event_manager, a_possessed), 0u); // gone with their listeners
	CHECK_EQ(EventManagerListenerCount(event_manager, a_unpossessed), 0u);

	actor_handle_t b = Actor(true);
	REQUIRE(Possess(b));
	REQUIRE(ActorManagerActorRemoveComponent(actors, b, 0));
	CHECK(ActorHandleIsNone(PlayerControllerPossessed(&player_controller)));
	CHECK_EQ(heard.what[heard.count - 1], 2u);
	CHECK_EQ(heard.actor[heard.count - 1], b.value);

	// Another one that is not possessed going changes nothing.
	actor_handle_t c = Actor(true);
	actor_handle_t d = Actor(true);
	REQUIRE(Possess(c));
	u32 before = heard.count;
	ActorManagerDestroyActor(actors, d);
	CHECK_EQ(PlayerControllerPossessed(&player_controller).value, c.value);
	CHECK_EQ(heard.count, before);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "at start: the first live actor whose Controllable says so")
{
	CHECK_FALSE(PlayerControllerPossessAtStart(&player_controller, event_manager, actors)); // nobody
	Actor(false);
	Actor(true, false);
	actor_handle_t first = Actor(true, true);
	Actor(true, true);
	REQUIRE(PlayerControllerPossessAtStart(&player_controller, event_manager, actors));
	CHECK_EQ(PlayerControllerPossessed(&player_controller).value, first.value);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "its action set is the active one; its view is the screen on the ground")
{
	static const action_set_desc_t k_set = { "walking", { { "jump", ActionType_Button, ActionTrigger_Pressed,
	                                                         { { InputDevice_Keyboard, InputKey_Space } } } } };
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_set);
	REQUIRE(set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);
	CHECK(player_controller.action_set == set);
	CHECK(action_manager->active == set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, 0);
	CHECK(action_manager->active == nullptr);

	camera_t camera = {};
	CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
	PlayerControllerSetView(&player_controller, &camera);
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

TEST_CASE_FIXTURE(tests_player_controller_t, "a component by its type: its defaults, or the struct given; a type that does not exist, no")
{
	actor_handle_t actor = Actor(false);
	REQUIRE(ActorManagerActorAddComponent(actors, actor, ComponentType_Controllable, 0));
	actor_t *found = ActorManagerFindActor(actors, actor);
	controllable_component_t *controllable = ACTOR_FIND_COMPONENT(found, Controllable);
	REQUIRE(controllable);
	CHECK_FALSE(controllable->b_possess_at_start);
	CHECK(controllable->on_possessed != 0); // its on_attached ran
	CHECK_FALSE(ActorManagerActorAddComponent(actors, actor, ComponentType_None, 0));
	CHECK_FALSE(ActorManagerActorAddComponent(actors, actor, ComponentType_Num, 0));
	CHECK_FALSE(ActorManagerActorAddComponent(actors, ACTOR_HANDLE_NONE, ComponentType_Controllable, 0));
}

/* The game's side of the chain, as the game writes it: its player binds to its actor's possession, and binds to move_x when it
 * is possessed. */
struct tests_player_t
{
	tests_player_controller_t *test;
	action_t *move_x;
	event_handle_t move_x_handle;
	f32 move_x_value;
	u32 move_x_count;
};

internal_f void
TestsPlayerOnMoveX(void *context, void *payload)
{
	tests_player_t *player = (tests_player_t*)context;
	player->move_x_value = ((action_value_t*)payload)->value;
	++player->move_x_count;
}

internal_f void
TestsPlayerOnPossessed(void *context, void *payload)
{
	tests_player_t *player = (tests_player_t*)context;
	player->move_x_handle = EventManagerBind(player->test->event_manager, player->move_x->on_action, TestsPlayerOnMoveX, player,
	                                         EventOwner_Game);
}

internal_f void
TestsPlayerOnUnpossessed(void *context, void *payload)
{
	tests_player_t *player = (tests_player_t*)context;
	EventManagerUnbind(player->test->event_manager, player->move_x_handle);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "the whole chain: D down -> move_x +1 to the possessed actor's player only; the other player hears nothing")
{
	static const action_set_desc_t k_character = { "character", { { "move_x", ActionType_Axis, ActionTrigger_Held,
	                                                                 { { InputDevice_Keyboard, InputKey_D,  1.0f },
	                                                                   { InputDevice_Keyboard, InputKey_A, -1.0f } } } } };
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_character);
	REQUIRE(set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);

	tests_player_t players[2] = {};
	actor_handle_t actors_of[2];
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		actors_of[idx] = Actor(true);
		players[idx].test = this;
		players[idx].move_x = ActionSetFindAction(set, (char*)"move_x");
		u32 on_possessed = 0;
		u32 on_unpossessed = 0;
		ActorManagerActorPossessionEvents(actors, actors_of[idx], &on_possessed, &on_unpossessed);
		EventManagerBind(event_manager, on_possessed, TestsPlayerOnPossessed, &players[idx], EventOwner_Game);
		EventManagerBind(event_manager, on_unpossessed, TestsPlayerOnUnpossessed, &players[idx], EventOwner_Game);
	}
	REQUIRE(Possess(actors_of[0]));

	SetKeyState(InputKey_D, true);
	InputManagerUpdate(&input_manager, event_manager, &g_input, false);
	ActionManagerUpdate(action_manager, event_manager);
	InputBeginFrame();
	CHECK_EQ(players[0].move_x_count, 1u);
	CHECK_EQ(players[0].move_x_value, 1.0f);
	CHECK_EQ(players[1].move_x_count, 0u);

	REQUIRE(Possess(actors_of[1])); // now the other one: the first one unbinds, the second one binds
	InputManagerUpdate(&input_manager, event_manager, &g_input, false);
	ActionManagerUpdate(action_manager, event_manager);
	InputBeginFrame();
	CHECK_EQ(players[0].move_x_count, 1u);
	CHECK_EQ(players[1].move_x_count, 1u);
	CHECK_EQ(players[1].move_x_value, 1.0f);
}

TEST_CASE_FIXTURE(tests_player_controller_t, "when the game stops: its listeners, its sets and the controller's set go; the engine's stay")
{
	static const action_set_desc_t k_set = { "character", { { "jump", ActionType_Button, ActionTrigger_Pressed,
	                                                         { { InputDevice_Keyboard, InputKey_Space } } } } };
	action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_set);
	PlayerControllerSetActionSet(&player_controller, action_manager, event_manager, &input_manager, set);
	actor_handle_t actor = Actor(true); // binds two listeners of the game
	u32 on_possessed = 0;
	u32 on_unpossessed = 0;
	ActorManagerActorPossessionEvents(actors, actor, &on_possessed, &on_unpossessed);
	u32 keyboard = InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard);
	REQUIRE_EQ(EventManagerListenerCount(event_manager, keyboard), 1u); // the action manager's (the engine's)

	GameModuleForgetInput(&shared_data);
	CHECK_EQ(EventManagerListenerCount(event_manager, on_possessed), 0u);
	CHECK_EQ(EventManagerListenerCount(event_manager, on_unpossessed), 0u);
	CHECK(ActionManagerFindSet(action_manager, (char*)"character") == nullptr);
	CHECK(player_controller.action_set == nullptr);
	CHECK_EQ(EventManagerListenerCount(event_manager, keyboard), 0u); // no set active: nothing listened to
	CHECK(on_possessed != 0); // the actor's events are its own: they stay, empty, for the next time
	CHECK(ActorManagerActorPossessionEvents(actors, actor, &on_possessed, &on_unpossessed));
}

TEST_CASE("the Controllable component is written in a level and read back the same; its events are not written")
{
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel((char*)"actor { component Controllable { b_possess_at_start true } }", original));
	REQUIRE_EQ(original->actors[0].component_count, 1u);
	CHECK_EQ(original->actors[0].components[0].type, (u8)ComponentType_Controllable);
	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "component Controllable"));
	CHECK(TestsContains(text.to_cstr(), "b_possess_at_start true"));
	CHECK_FALSE(TestsContains(text.to_cstr(), "on_possessed"));

	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	controllable_component_t *controllable = (controllable_component_t*)read->actors[0].components[0].data;
	CHECK(controllable->b_possess_at_start);
}

TEST_SUITE_END();
