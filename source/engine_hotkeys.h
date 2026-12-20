/* date = December 19th 2026 */

/* The keys that belong to the engine, the same in the game and the editor: Esc quits (twice with unsaved changes), F12
 * screenshot, F9 telemetry, F2 render view, F3 performance overlay, G debug grid. */

struct engine_quit_t
{
	b32 b_unsaved_changes;   // written by whoever edits (the editor): Esc asks twice before quitting
	b32 b_armed;             // the first Esc with unsaved changes was pressed
	b32 b_keyboard_captured; // written by whoever types (the editor's UI) at the end of its frame: the next frame the
	                         // engine keys that are text or editing (Esc, G) are not the engine's
	f64 seconds_since_ms;    // --seconds: when the first frame ended (0 = not yet)
};

struct engine_t;

/** Engine thread, every frame before the update. */
global_f void
EngineHotkeys(engine_t *engine);
