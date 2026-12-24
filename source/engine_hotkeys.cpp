/* date = December 19th 2026 */

/* engine_hotkeys.h. */

global_f void
EngineHotkeys(engine_t *engine)
{
	// While something is being typed into, Esc cancels the typing and G is a letter: not the engine's. The flag is
	// from the last frame, which is enough: typing starts with a click, a frame before the first key. F2 and F12 are
	// not text and keep working.
	b32 b_keyboard_free = !engine->quit.b_keyboard_captured;

	// Esc quits. With unsaved changes, the first Esc only warns: a second one quits without saving.
	if(b_keyboard_free && IsKeyJustPressed(InputKey_Escape))
	{
		if(engine->quit.b_unsaved_changes && !engine->quit.b_armed)
		{
			engine->quit.b_armed = true;
			LOG(LogEngine, Warning, "Unsaved changes: Esc again quits WITHOUT saving (Ctrl+S saves)");
		}
		else
		{
			engine->is_running = false;
		}
	}
	if(!engine->quit.b_unsaved_changes)
	{
		engine->quit.b_armed = false;
	}

	if(IsKeyJustPressed(InputKey_F12))
	{
		EngineRequestScreenshotNextName(engine);
	}

	// The keys of who makes the game: not in the cooked one.
	if(!ContentIsCooked())
	{
		// F9: records telemetry, and again stops and saves it. Not text: also while typing.
		if(IsKeyJustPressed(InputKey_F9))
		{
			if(g_trace.recording)
			{
				EngineStopTrace(engine);
			}
			else
			{
				EngineStartTrace(engine, 0);
			}
		}

		// F3: the performance overlay (perf_overlay.h). Not text: also while typing.
		if(IsKeyJustPressed(InputKey_F3))
		{
			engine->perf.b_open = !engine->perf.b_open;
		}

		// F2: next render view (normal -> ids -> normal).
		if(IsKeyJustPressed(InputKey_F2))
		{
			engine->view.render_view = (engine->view.render_view + 1) % RenderView_Num;
		}
	}
	
	// G: debug grid overlay on / off.
	if(b_keyboard_free && IsKeyJustPressed(InputKey_G))
	{
		engine->view.b_debug_grid = !engine->view.b_debug_grid;
	}
}
