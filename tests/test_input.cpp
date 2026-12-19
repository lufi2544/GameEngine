/* input.h: key and mouse state, the per frame "just pressed / released" events. Written through the same calls the
 * platform layer uses (SetKeyState, SetMouseButtonState...), one InputBeginFrame per simulated frame. */

TEST_SUITE_BEGIN("input");

// Every test starts from nothing held and no events.
static void
TestsInputReset()
{
	InputReleaseAll();
	InputBeginFrame();
	SetMousePosition(0, 0);
}

TEST_CASE("key: press, hold, release")
{
	TestsInputReset();

	// Frame 1: goes down.
	InputBeginFrame();
	SetKeyState(InputKey_P, true);
	CHECK(IsKeyPressed(InputKey_P));
	CHECK(IsKeyJustPressed(InputKey_P));
	CHECK_FALSE(IsKeyJustReleased(InputKey_P));

	// Frame 2: held, and Windows repeats the key down: still no new press.
	InputBeginFrame();
	SetKeyState(InputKey_P, true);
	CHECK(IsKeyPressed(InputKey_P));
	CHECK_FALSE(IsKeyJustPressed(InputKey_P));

	// Frame 3: goes up.
	InputBeginFrame();
	SetKeyState(InputKey_P, false);
	CHECK_FALSE(IsKeyPressed(InputKey_P));
	CHECK_FALSE(IsKeyJustPressed(InputKey_P));
	CHECK(IsKeyJustReleased(InputKey_P));

	// Frame 4: nothing.
	InputBeginFrame();
	CHECK_FALSE(IsKeyJustReleased(InputKey_P));

	// Other keys never moved.
	CHECK_FALSE(IsKeyPressed(InputKey_Q));
	CHECK_FALSE(IsKeyJustPressed(InputKey_Q));
}

TEST_CASE("key: pressed and released inside one frame still counts as a press")
{
	TestsInputReset();

	InputBeginFrame();
	SetKeyState(InputKey_F2, true);
	SetKeyState(InputKey_F2, false);
	CHECK_FALSE(IsKeyPressed(InputKey_F2));
	CHECK(IsKeyJustPressed(InputKey_F2));
	CHECK(IsKeyJustReleased(InputKey_F2));
}

TEST_CASE("mouse: click, drag, release")
{
	TestsInputReset();

	InputBeginFrame();
	SetMousePosition(100, 50);
	SetMouseButtonState(MouseButton_Left, true);
	CHECK(IsMouseButtonPressed(MouseButton_Left));
	CHECK(IsMouseButtonJustPressed(MouseButton_Left));
	CHECK_FALSE(IsMouseButtonPressed(MouseButton_Right));

	// Dragging outside the window: negative coordinates are kept.
	InputBeginFrame();
	SetMousePosition(-20, 300);
	CHECK(IsMouseButtonPressed(MouseButton_Left));
	CHECK_FALSE(IsMouseButtonJustPressed(MouseButton_Left));
	s32 x = 0;
	s32 y = 0;
	InputMousePosition(&x, &y);
	CHECK_EQ(x, -20);
	CHECK_EQ(y, 300);

	InputBeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	CHECK_FALSE(IsMouseButtonPressed(MouseButton_Left));
	CHECK(IsMouseButtonJustReleased(MouseButton_Left));
}

TEST_CASE("mouse: a click shorter than a frame is not lost")
{
	TestsInputReset();

	InputBeginFrame();
	SetMouseButtonState(MouseButton_Middle, true);
	SetMouseButtonState(MouseButton_Middle, false);
	CHECK_FALSE(IsMouseButtonPressed(MouseButton_Middle));
	CHECK(IsMouseButtonJustPressed(MouseButton_Middle));
	CHECK(IsMouseButtonJustReleased(MouseButton_Middle));

	InputBeginFrame();
	CHECK_FALSE(IsMouseButtonJustPressed(MouseButton_Middle));
	CHECK_FALSE(IsMouseButtonJustReleased(MouseButton_Middle));
}

TEST_CASE("mouse: wheel adds up during a frame and resets every frame")
{
	TestsInputReset();

	InputBeginFrame();
	AddMouseWheel(1.0f);
	AddMouseWheel(0.5f);
	CHECK_EQ(InputMouseWheel(), 1.5f);

	InputBeginFrame();
	CHECK_EQ(InputMouseWheel(), 0.0f);
	AddMouseWheel(-1.0f);
	CHECK_EQ(InputMouseWheel(), -1.0f);
}

TEST_CASE("text: typed characters in order, backspace included, reset every frame")
{
	TestsInputReset();

	InputBeginFrame();
	InputAddTextChar('a');
	InputAddTextChar('B');
	InputAddTextChar(INPUT_TEXT_BACKSPACE);
	InputAddTextChar('1');
	u32 count = 0;
	u8 *text = InputText(&count);
	REQUIRE_EQ(count, 4u);
	CHECK_EQ(text[0], 'a');
	CHECK_EQ(text[1], 'B');
	CHECK_EQ(text[2], INPUT_TEXT_BACKSPACE);
	CHECK_EQ(text[3], '1');

	InputBeginFrame();
	InputText(&count);
	CHECK_EQ(count, 0u);
}

TEST_CASE("text: control characters, Enter, Esc, Tab and non ASCII are not text; a full frame drops the rest")
{
	TestsInputReset();

	InputBeginFrame();
	InputAddTextChar(19);   // Ctrl+S
	InputAddTextChar('\r');
	InputAddTextChar(27);   // Esc
	InputAddTextChar('\t');
	InputAddTextChar(0xE9); // e acute: the fonts are ASCII only
	InputAddTextChar(127);
	u32 count = 0;
	InputText(&count);
	CHECK_EQ(count, 0u);

	for(u32 idx = 0;
		idx < INPUT_TEXT_MAX + 5;
		++idx)
	{
		InputAddTextChar('x');
	}
	InputText(&count);
	CHECK_EQ(count, (u32)INPUT_TEXT_MAX);
}

TEST_CASE("release all: everything held goes up, as a release event")
{
	TestsInputReset();

	InputBeginFrame();
	SetKeyState(InputKey_W, true);
	SetKeyState(InputKey_Ctrl, true);
	SetMouseButtonState(MouseButton_Right, true);

	InputBeginFrame();
	InputReleaseAll();
	CHECK_FALSE(IsKeyPressed(InputKey_W));
	CHECK_FALSE(IsKeyPressed(InputKey_Ctrl));
	CHECK_FALSE(IsMouseButtonPressed(MouseButton_Right));
	CHECK(IsKeyJustReleased(InputKey_W));
	CHECK(IsMouseButtonJustReleased(MouseButton_Right));

	// Keys that were not held do not get a release.
	CHECK_FALSE(IsKeyJustReleased(InputKey_S));
}

/////////////
/// Engine hotkeys (EngineHotkeys)

static void
TestsPressEscape(engine_t *engine)
{
	InputBeginFrame();
	SetKeyState(InputKey_Escape, true);
	EngineHotkeys(engine);
	InputBeginFrame();
	SetKeyState(InputKey_Escape, false);
	EngineHotkeys(engine);
}

TEST_CASE("Esc quits; with unsaved changes it asks twice, and saving disarms it")
{
	InputReleaseAll();
	static engine_t engine; // big: not on the stack
	engine.is_running = true;
	engine.quit.b_unsaved_changes = false;
	engine.quit.b_armed = false;
	TestsPressEscape(&engine);
	CHECK_FALSE(engine.is_running);

	engine.is_running = true;
	engine.quit.b_unsaved_changes = true;
	TestsPressEscape(&engine);
	CHECK(engine.is_running);
	CHECK(engine.quit.b_armed);
	TestsPressEscape(&engine);
	CHECK_FALSE(engine.is_running);

	// Armed, then saved (no unsaved changes), then changed again: the warning comes back.
	engine.is_running = true;
	engine.quit.b_armed = false;
	TestsPressEscape(&engine);
	REQUIRE(engine.quit.b_armed);
	engine.quit.b_unsaved_changes = false;
	InputBeginFrame();
	EngineHotkeys(&engine);
	CHECK_FALSE(engine.quit.b_armed);
	engine.quit.b_unsaved_changes = true;
	TestsPressEscape(&engine);
	CHECK(engine.is_running);
	InputReleaseAll();
	InputBeginFrame();
}

TEST_CASE("while the keyboard is captured (typing into the UI), Esc and G are not the engine's; F2 still is")
{
	InputReleaseAll();
	static engine_t engine; // big: not on the stack
	engine.is_running = true;
	engine.quit.b_unsaved_changes = false;
	engine.quit.b_armed = false;
	engine.view.b_debug_grid = false;
	engine.view.render_view = 0;
	engine.quit.b_keyboard_captured = true;

	TestsPressEscape(&engine);
	CHECK(engine.is_running);

	InputBeginFrame();
	SetKeyState(InputKey_G, true);
	SetKeyState(InputKey_F2, true);
	EngineHotkeys(&engine);
	CHECK_FALSE(engine.view.b_debug_grid);
	CHECK_EQ(engine.view.render_view, 1u);
	InputBeginFrame();
	SetKeyState(InputKey_G, false);
	SetKeyState(InputKey_F2, false);
	EngineHotkeys(&engine);

	// Free again: G and Esc work.
	engine.quit.b_keyboard_captured = false;
	InputBeginFrame();
	SetKeyState(InputKey_G, true);
	EngineHotkeys(&engine);
	CHECK(engine.view.b_debug_grid);
	TestsPressEscape(&engine);
	CHECK_FALSE(engine.is_running);
	InputReleaseAll();
	InputBeginFrame();
}

TEST_SUITE_END();
