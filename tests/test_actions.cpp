/* date = December 20th 2026 */

/* action_manager.h: sets of actions, registered, found by name and activated; each action's on_action from the input. Its own
 * event, input and action managers; the strings every test shares. */

TEST_SUITE_BEGIN("actions");

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

static const action_set_desc_t k_tests_character_set =
{
	"character",
	{
		{ "jump",   ActionType_Button, ActionTrigger_Pressed,  { { InputDevice_Keyboard, InputKey_Space },
		                                                         { InputDevice_Mouse,    MouseInput_Right } } },
		{ "move_x", ActionType_Axis,   ActionTrigger_Held,     { { InputDevice_Keyboard, InputKey_D,  1.0f },
		                                                         { InputDevice_Keyboard, InputKey_A, -1.0f } } },
		{ "charge", ActionType_Button, ActionTrigger_Held,     { { InputDevice_Keyboard, InputKey_C } } },
		{ "drop",   ActionType_Button, ActionTrigger_Released, { { InputDevice_Keyboard, InputKey_Q } } },
	},
};

static const action_set_desc_t k_tests_menu_set =
{
	"menu",
	{
		{ "accept", ActionType_Button, ActionTrigger_Pressed, { { InputDevice_Keyboard, InputKey_Enter } } },
	},
};

/* What one action's listener heard. */
struct tests_action_heard_t
{
	u32 count;
	action_value_t last;
};

internal_f void
TestsOnAction(void *context, void *payload)
{
	tests_action_heard_t *heard = (tests_action_heard_t*)context;
	++heard->count;
	heard->last = *(action_value_t*)payload;
}

struct tests_actions_t
{
	event_manager_t *event_manager;
	input_manager_t input_manager;
	action_manager_t *action_manager;
	engine_shared_data_t shared_data;

	tests_actions_t()
	{
		static event_manager_t static_events;
		static action_manager_t static_actions;
		event_manager = &static_events;
		action_manager = &static_actions;
		*event_manager = {};
		*action_manager = {};
		input_manager = {};
		shared_data = {};
		shared_data.subsystems.subsystems[Subsystem_EventManager] = event_manager;
		shared_data.subsystems.subsystems[Subsystem_StringTable] = TestsLevelStrings();
		REQUIRE(InputManagerInit(&input_manager, 0, &shared_data));
		REQUIRE(ActionManagerInit(action_manager, 0, &shared_data));
		InputReleaseAll();
		InputBeginFrame();
	}

	~tests_actions_t()
	{
		InputReleaseAll();
		InputBeginFrame();
	}

	action_set_t *Register(const action_set_desc_t *desc)
	{
		return ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)desc); // k_ tables are the only const
	}

	// Listens to an action of a set; what it hears goes to heard.
	void Listen(action_set_t *set, char *name, tests_action_heard_t *heard)
	{
		action_t *action = ActionSetFindAction(set, name);
		REQUIRE_MESSAGE(action, name);
		*heard = {};
		REQUIRE(EventManagerBind(event_manager, action->on_action, TestsOnAction, heard, EventOwner_Game).value != 0);
	}

	// The frame's input, as the engine does it: devices, then actions.
	void Frame()
	{
		InputManagerUpdate(&input_manager, event_manager, &g_input, false);
		ActionManagerUpdate(action_manager, event_manager);
		InputBeginFrame();
	}
};

TEST_CASE_FIXTURE(tests_actions_t, "sets are registered and found by name, and so are their actions, each with its own event")
{
	action_set_t *character = Register(&k_tests_character_set);
	REQUIRE(character);
	CHECK_EQ(character->count, 4u);
	CHECK(ActionManagerFindSet(action_manager, (char*)"character") == character);
	CHECK(ActionManagerFindSet(action_manager, (char*)"nope") == nullptr);
	action_t *jump = ActionSetFindAction(character, (char*)"jump");
	action_t *move_x = ActionSetFindAction(character, (char*)"move_x");
	REQUIRE(jump);
	REQUIRE(move_x);
	CHECK_EQ(jump->binding_count, 2u);
	CHECK(jump->on_action != 0);
	CHECK(jump->on_action != move_x->on_action);
	CHECK_EQ(jump->bindings[0].scale, 1.0f); // 0 in the desc: 1
	CHECK_EQ(move_x->bindings[1].scale, -1.0f);
	CHECK(ActionSetFindAction(character, (char*)"fly") == nullptr);
	CHECK(ActionSetFindAction(0, (char*)"jump") == nullptr);

	CHECK(Register(&k_tests_character_set) == nullptr); // the name is taken
	CHECK(Register(&k_tests_menu_set) != nullptr);

	// Full.
	static char names[ACTION_MANAGER_MAX_SETS][16];
	static action_set_desc_t fillers[ACTION_MANAGER_MAX_SETS];
	for(u32 idx = action_manager->set_count;
		idx < ACTION_MANAGER_MAX_SETS;
		++idx)
	{
		text_format(names[idx], sizeof(names[idx]), "filler %u", idx);
		fillers[idx] = {};
		fillers[idx].name = names[idx];
		REQUIRE(Register(&fillers[idx]) != nullptr);
	}
	action_set_desc_t one_more = {};
	one_more.name = (char*)"one more";
	CHECK(Register(&one_more) == nullptr);
}

TEST_CASE_FIXTURE(tests_actions_t, "a button: jump when Space goes down, not when it goes up, never with W; two bindings at once, once")
{
	action_set_t *character = Register(&k_tests_character_set);
	tests_action_heard_t jump;
	Listen(character, (char*)"jump", &jump);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);

	SetKeyState(InputKey_W, true);
	Frame();
	CHECK_EQ(jump.count, 0u);

	SetKeyState(InputKey_Space, true);
	Frame();
	CHECK_EQ(jump.count, 1u);
	CHECK(jump.last.b_pressed);
	CHECK_EQ(jump.last.value, 1.0f);
	Frame(); // held: a Pressed trigger does not repeat
	SetKeyState(InputKey_Space, false);
	Frame();
	CHECK_EQ(jump.count, 1u);

	SetKeyState(InputKey_Space, true);
	SetMouseButtonState(MouseButton_Right, true);
	Frame();
	CHECK_EQ(jump.count, 2u); // both bindings this frame: one jump
}

TEST_CASE_FIXTURE(tests_actions_t, "held every frame, released with b_pressed false")
{
	action_set_t *character = Register(&k_tests_character_set);
	tests_action_heard_t charge;
	tests_action_heard_t drop;
	Listen(character, (char*)"charge", &charge);
	Listen(character, (char*)"drop", &drop);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);

	SetKeyState(InputKey_C, true);
	Frame();
	Frame();
	Frame();
	CHECK_EQ(charge.count, 3u); // the frame it went down too
	SetKeyState(InputKey_C, false);
	Frame();
	CHECK_EQ(charge.count, 3u);

	SetKeyState(InputKey_Q, true);
	Frame();
	CHECK_EQ(drop.count, 0u);
	SetKeyState(InputKey_Q, false);
	Frame();
	CHECK_EQ(drop.count, 1u);
	CHECK_FALSE(drop.last.b_pressed);
}

TEST_CASE_FIXTURE(tests_actions_t, "an axis: D +1 and A -1 every frame, both 0; it says 0 once when it goes back to it")
{
	action_set_t *character = Register(&k_tests_character_set);
	tests_action_heard_t move_x;
	Listen(character, (char*)"move_x", &move_x);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);

	Frame();
	CHECK_EQ(move_x.count, 0u); // 0 and it was 0: nothing

	SetKeyState(InputKey_D, true);
	Frame();
	Frame();
	CHECK_EQ(move_x.count, 2u);
	CHECK_EQ(move_x.last.value, 1.0f);
	CHECK(move_x.last.b_pressed);

	SetKeyState(InputKey_A, true);
	Frame();
	CHECK_EQ(move_x.count, 3u);
	CHECK_EQ(move_x.last.value, 0.0f); // both: back to 0, said once
	CHECK_FALSE(move_x.last.b_pressed);
	Frame();
	CHECK_EQ(move_x.count, 3u);

	SetKeyState(InputKey_D, false);
	Frame();
	CHECK_EQ(move_x.count, 4u);
	CHECK_EQ(move_x.last.value, -1.0f);
}

TEST_CASE_FIXTURE(tests_actions_t, "only the active set: another one's actions do not happen, and the listeners of both stay bound")
{
	action_set_t *character = Register(&k_tests_character_set);
	action_set_t *menu = Register(&k_tests_menu_set);
	tests_action_heard_t jump;
	tests_action_heard_t accept;
	Listen(character, (char*)"jump", &jump);
	Listen(menu, (char*)"accept", &accept);

	SetKeyState(InputKey_Space, true);
	Frame();
	CHECK_EQ(jump.count, 0u); // no set active: nothing
	SetKeyState(InputKey_Space, false);
	Frame();

	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);
	SetKeyState(InputKey_Enter, true);
	Frame();
	CHECK_EQ(accept.count, 0u); // menu is registered, not active
	SetKeyState(InputKey_Enter, false);
	Frame();

	ActionManagerActivateSet(action_manager, event_manager, &input_manager, menu);
	SetKeyState(InputKey_Enter, true);
	SetKeyState(InputKey_Space, true);
	Frame();
	CHECK_EQ(accept.count, 1u);
	CHECK_EQ(jump.count, 0u);
	SetKeyState(InputKey_Space, false);
	Frame();

	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);
	SetKeyState(InputKey_Space, true);
	Frame();
	CHECK_EQ(jump.count, 1u); // still bound
}

TEST_CASE_FIXTURE(tests_actions_t, "the active set listens only to the devices its bindings use")
{
	action_set_t *character = Register(&k_tests_character_set); // keyboard and mouse
	action_set_t *menu = Register(&k_tests_menu_set);           // keyboard
	u32 keyboard = InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard);
	u32 mouse = InputManagerDeviceEvent(&input_manager, InputDevice_Mouse);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);
	CHECK_EQ(EventManagerListenerCount(event_manager, keyboard), 1u);
	CHECK_EQ(EventManagerListenerCount(event_manager, mouse), 1u);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, menu);
	CHECK_EQ(EventManagerListenerCount(event_manager, keyboard), 1u);
	CHECK_EQ(EventManagerListenerCount(event_manager, mouse), 0u);
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, 0);
	CHECK_EQ(EventManagerListenerCount(event_manager, keyboard), 0u);
}

TEST_CASE_FIXTURE(tests_actions_t, "clear: no sets, their events gone with their listeners, nothing listened to")
{
	action_set_t *character = Register(&k_tests_character_set);
	tests_action_heard_t jump;
	Listen(character, (char*)"jump", &jump);
	u32 jump_event = ActionSetFindAction(character, (char*)"jump")->on_action;
	ActionManagerActivateSet(action_manager, event_manager, &input_manager, character);

	ActionManagerClear(action_manager, event_manager);
	CHECK(ActionManagerFindSet(action_manager, (char*)"character") == nullptr);
	CHECK(action_manager->active == nullptr);
	CHECK_EQ(EventManagerListenerCount(event_manager, jump_event), 0u);
	CHECK_EQ(EventManagerListenerCount(event_manager, InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard)), 0u);
	SetKeyState(InputKey_Space, true);
	Frame();
	CHECK_EQ(jump.count, 0u);
	CHECK(Register(&k_tests_character_set) != nullptr); // again, as the next time the game starts
}

TEST_SUITE_END();
