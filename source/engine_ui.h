/* date = December 19th 2026 */

/* The engine's UI base, in both builds: the only UI atlas the renderer has (ui_draw.h) and the engine's own fonts in it. The
 * engine makes it at start; the editor and the tools add their fonts to the same atlas (EditorInitUI) before the engine uploads
 * it, once (it is frozen after). The performance overlay (perf_overlay.h) draws with the engine's monospaced font. */

enum enum_engine_font
{
	EngineFont_Mono, // numbers: JetBrains Mono (SIL OFL, its license next to it in data/engine/fonts/)

	EngineFont_Num
};

struct engine_font_desc_t
{
	u32 font;          // enum_engine_font
	char *path;        // in EngineContentDir()
	char *family_name;
	u32 pixel_size;
};

struct engine_ui_t
{
	ui_atlas_t atlas;              // the fonts of the engine, of the editor or of a tool; the white block for the rects
	font_t fonts[EngineFont_Num];
	b32 b_ready;                   // made: there is memory for it (its fonts fall back to the built in one if a file fails)

	// The game's UI (both builds): its frame opens at the start of a frame of the game and is built and closed in
	// EngineProcessGameUI, after the game's logic; it is drawn under the editor's panels and the engine's overlay
	// (frame_data_t::game_ui_draw). Its font: the engine's (the atlas is uploaded before the game's DLL is loaded).
	ui_state_t game;
	b32 b_game_ready;
	f32 game_top;                  // pixels at the top of the window that are not the game's: the editor's tabs (written by it in Play). 0 in the game
	b32 b_game_mouse_blocked;      // the editor's UI has the mouse this frame (Play, written by the editor): the game's UI does not
};

/** Engine thread, at start: the atlas (from the ui sandbox) and the engine's fonts in it. Not uploaded yet: whoever adds its own
 * fonts does it before EngineUIUpload. False (logged) if there is no memory for it. */
global_f b32
EngineUIInit(engine_ui_t *ui);

/** Engine thread, with the mailbox, once, after everybody added its fonts: the atlas goes to the renderer. */
global_f void
EngineUIUpload(engine_ui_t *ui);
