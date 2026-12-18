/* date = December 18th 2026 */

/* What the engine lends the game (game.dll): the engine functions it may call. The engine fills it (GameLoaderInit)
 * and passes it on every call (game_api.h). Only what needs the engine's own state is a function (the log); what is
 * plain data goes as data (the input, in GameUpdate). The game decides actions; the engine shows them (camera,
 * rendering).
 *
 * A new member = filled in GameLoaderInit, and GAME_API_VERSION + 1 (game_api.h): a DLL built against another version
 * is refused.
 *
 * Whoever includes this has included mayorana.h and log_categories.h (GAME_LOG) before. */

typedef b32 engine_log_is_enabled_t(u32 category, u32 verbosity);
typedef void engine_log_write_t(u32 category, u32 verbosity, char *format, ...);

struct engine_api_t
{
	u32 version; // GAME_API_VERSION the engine was built with

	// log.h, the engine functions of the same name. Through GAME_LOG, which writes in LogGame.
	engine_log_is_enabled_t *LogIsEnabled;
	engine_log_write_t *LogWrite;
};

/* LOG for the game: GAME_LOG(api, Warning, "%u enemies", count). In the category LogGame. */
#define GAME_LOG(api, verbosity, format, ...)                                                   \
	do                                                                                          \
	{                                                                                           \
		if((api)->LogIsEnabled(LogGame, LogVerbosity_##verbosity))                              \
		{                                                                                       \
			(api)->LogWrite(LogGame, LogVerbosity_##verbosity, (char*)format, ##__VA_ARGS__);   \
		}                                                                                       \
	} while(0)
