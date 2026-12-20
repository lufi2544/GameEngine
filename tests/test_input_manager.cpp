/* date = December 20th 2026 */

/* input_manager.h: the frame's input as one event per device. Its own event manager and input manager; the input is written
 * with the platform's calls (SetKeyState...) into g_input. */

TEST_SUITE_BEGIN("input_manager");

struct tests_input_manager_t
{
	event_manager_t *event_manager;
	input_manager_t input_manager;
	engine_shared_data_t shared_data;
	input_event_t received[64];
	u32 received_count;
	u32 received_device_event[64]; // which event each one came on

	static void OnKeyboard(void *context, void *payload)
	{
		((tests_input_manager_t*)context)->Receive(payload, 1);
	}

	static void OnMouse(void *context, void *payload)
	{
		((tests_input_manager_t*)context)->Receive(payload, 2);
	}

	void Receive(void *payload, u32 device_event)
	{
		if(received_count < ArrayCount(received))
		{
			received[received_count] = *(input_event_t*)payload;
			received_device_event[received_count] = device_event;
			++received_count;
		}
	}

	tests_input_manager_t()
	{
		static event_manager_t static_events;
		event_manager = &static_events;
		*event_manager = {};
		input_manager = {};
		shared_data = {};
		shared_data.subsystems.subsystems[Subsystem_EventManager] = event_manager;
		received_count = 0;
		REQUIRE(InputManagerInit(&input_manager, 0, &shared_data));
		REQUIRE(EventManagerBind(event_manager, InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard), OnKeyboard, this,
		                         EventOwner_Engine).value != 0);
		REQUIRE(EventManagerBind(event_manager, InputManagerDeviceEvent(&input_manager, InputDevice_Mouse), OnMouse, this,
		                         EventOwner_Engine).value != 0);
		InputReleaseAll();
		InputBeginFrame();
	}

	~tests_input_manager_t()
	{
		InputReleaseAll();
		InputBeginFrame();
	}

	// What the input manager makes of this frame; the next frame starts.
	void Frame(b32 b_keyboard_captured = false, b32 b_mouse_captured = false)
	{
		received_count = 0;
		InputManagerUpdate(&input_manager, event_manager, &g_input, b_keyboard_captured, b_mouse_captured);
		InputBeginFrame();
	}
};

TEST_CASE("without the event manager the input manager cannot start")
{
	input_manager_t input_manager = {};
	engine_shared_data_t shared_data = {};
	CHECK_FALSE(InputManagerInit(&input_manager, 0, &shared_data));
}

TEST_CASE_FIXTURE(tests_input_manager_t, "a key: pressed, then held every frame, then released, on the keyboard's event")
{
	CHECK(InputManagerDeviceEvent(&input_manager, InputDevice_Keyboard) != InputManagerDeviceEvent(&input_manager, InputDevice_Mouse));
	CHECK_EQ(InputManagerDeviceEvent(&input_manager, InputDevice_None), 0u);

	Frame(); // nothing down: nothing said
	CHECK_EQ(received_count, 0u);

	SetKeyState(InputKey_Space, true);
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received_device_event[0], 1u);
	CHECK_EQ(received[0].device, (u32)InputDevice_Keyboard);
	CHECK_EQ(received[0].code, (u32)InputKey_Space);
	CHECK_EQ(received[0].type, (u32)InputValue_Bool);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Pressed);
	CHECK(received[0].b_value);

	Frame();
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Held);

	SetKeyState(InputKey_Space, false);
	Frame();
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Released);
	CHECK_FALSE(received[0].b_value);
	Frame();
	CHECK_EQ(received_count, 0u);

	// Down and up within one frame: both said, in order.
	SetKeyState(InputKey_W, true);
	SetKeyState(InputKey_W, false);
	Frame();
	REQUIRE_EQ(received_count, 2u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Pressed);
	CHECK_EQ(received[1].phase, (u32)InputPhase_Released);
}

TEST_CASE_FIXTURE(tests_input_manager_t, "the mouse: its buttons and how much it moved and turned, on the mouse's event")
{
	SetMousePosition(100, 100);
	Frame(); // where it is: no movement to say yet
	CHECK_EQ(received_count, 0u);

	SetMousePosition(112, 95);
	SetMouseButtonState(MouseButton_Left, true);
	AddMouseWheel(-1.0f);
	Frame();
	REQUIRE_EQ(received_count, 4u);
	for(u32 idx = 0;
		idx < received_count;
		++idx)
	{
		CHECK_EQ(received_device_event[idx], 2u);
		CHECK_EQ(received[idx].device, (u32)InputDevice_Mouse);
	}
	CHECK_EQ(received[0].code, (u32)MouseInput_Left);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Pressed);
	CHECK_EQ(received[1].code, (u32)MouseInput_MoveX);
	CHECK_EQ(received[1].type, (u32)InputValue_Float);
	CHECK_EQ(received[1].phase, (u32)InputPhase_Axis);
	CHECK_EQ(received[1].f_value, 12.0f);
	CHECK_EQ(received[2].code, (u32)MouseInput_MoveY);
	CHECK_EQ(received[2].f_value, -5.0f);
	CHECK_EQ(received[3].code, (u32)MouseInput_Wheel);
	CHECK_EQ(received[3].f_value, -1.0f);

	Frame(); // still, with the button down
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Held);
}

TEST_CASE_FIXTURE(tests_input_manager_t, "while somebody types, the keyboard says nothing; the mouse goes on")
{
	SetMousePosition(10, 10);
	Frame();
	SetKeyState(InputKey_D, true);
	SetMouseButtonState(MouseButton_Right, true);
	Frame(true);
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].device, (u32)InputDevice_Mouse);
	CHECK_EQ(received[0].code, (u32)MouseInput_Right);
}

TEST_CASE_FIXTURE(tests_input_manager_t, "a press over a UI says nothing until it is released, nor the wheel; a press from before goes on")
{
	SetMousePosition(10, 10);
	Frame();
	SetMouseButtonState(MouseButton_Left, true);
	AddMouseWheel(1.0f);
	Frame(false, true); // over the UI
	CHECK_EQ(received_count, 0u);
	Frame(false, false); // still down, the mouse off the UI: it was the UI's press
	CHECK_EQ(received_count, 0u);
	SetMouseButtonState(MouseButton_Left, false);
	Frame(false, false); // its release neither
	CHECK_EQ(received_count, 0u);

	// Pressed on the world, then over the UI: it goes on until it is released.
	SetMouseButtonState(MouseButton_Left, true);
	Frame(false, false);
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Pressed);
	Frame(false, true);
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Held);
	SetMouseButtonState(MouseButton_Left, false);
	Frame(false, true);
	REQUIRE_EQ(received_count, 1u);
	CHECK_EQ(received[0].phase, (u32)InputPhase_Released);
}

TEST_SUITE_END();
