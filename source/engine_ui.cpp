/* date = December 19th 2026 */

/* engine_ui.h. */

static const engine_font_desc_t k_engine_fonts[] =
{
	{ EngineFont_Mono, "fonts/JetBrainsMono-Regular.ttf", "JetBrains Mono", 14 }, // in EngineContentDir()
};
static_assert((ArrayCount(k_engine_fonts)) == EngineFont_Num, "Every engine font needs an entry in k_engine_fonts");

global_f b32
EngineUIInit(engine_ui_t *ui)
{
	*ui = {};
	arena_t *ui_memory = EngineRequestMemory(enum_memory_sandbox_ui);
	if(!ui_memory || !UIAtlasInit(&ui->atlas, ui_memory))
	{
		LOG(LogEngine, Error, "No memory for the UI atlas: no UI is drawn");
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_engine_fonts);
		++idx)
	{
		engine_font_desc_t *desc = (engine_font_desc_t*)&k_engine_fonts[idx]; // k_ tables are the only const
		char path[PLATFORM_MAX_PATH];
		PathsJoin(path, sizeof(path), EngineContentDir(), desc->path);
		FontLoad(&ui->fonts[desc->font], &ui->atlas, ui_memory, path, desc->family_name, desc->pixel_size);
	}
	ui->b_ready = true;

	arena_t *game_memory = EngineRequestMemory(enum_memory_sandbox_game_ui);
	ui->b_game_ready = game_memory && UIInit(&ui->game, game_memory);
	if(!ui->b_game_ready)
	{
		LOG(LogEngine, Error, "No memory for the game's UI: it is not built");
	}
	return true;
}

global_f void
EngineUIUpload(engine_ui_t *ui)
{
	if(ui->b_ready)
	{
		UIAtlasUpload(&ui->atlas);
	}
}
