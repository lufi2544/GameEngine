/* date = December 18th 2026 */

/* The engine's log categories. Included by log.h, where LOG and the verbosities are explained.
 * A new one = its enum + its row. To see more of a system while debugging it, raise its maximum to Verbose.
 *
 * The game's, when it has any: log_categories_game.h, the same with an enum that starts at LogCategory_EngineNum and a
 * table of its own, looked up in LogCategoryDesc. */

enum enum_log_category_engine
{
	LogEngine,
	LogCommandLine,
	LogPlatform,
	LogCook,
	LogWindow,
	LogInput,
	LogMemory,
	LogStringTable,
	LogSerializer,
	LogRenderer,
	LogRenderCommands,
	LogUI,
	LogAssetRegistry,
	LogAssetFile,
	LogAssetManager,
	LogAddon, // what is painted on the level (addon_shape.h, addon.h)
	LogAnimation,
	LogMesh,
	LogActor,
	LogLevel,
	LogEditor,
	LogGameModule,
	LogGame, // what game.dll writes (GAME_LOG)
	LogTrace, // telemetry (trace.h)
	LogBuild, // the output of building game.dll from the editor (EngineBuildGame)
	LogEvent, // events and their listeners (event_manager.h). At the end: game.dll knows the numbers above
	LogWidget, // the game's widgets (widget_manager.h)
	LogConfig, // the configuration (config.h)
	LogBlueprint, // the boxes the blueprints do (blueprint.h)

	LogCategory_EngineNum
};

static const log_category_desc_t k_log_categories_engine[] =
{
	{ LogEngine,         "LogEngine",         LogVerbosity_Log },
	{ LogCommandLine,    "LogCommandLine",    LogVerbosity_Log },
	{ LogPlatform,       "LogPlatform",       LogVerbosity_Log },
	{ LogCook,           "LogCook",           LogVerbosity_Log },
	{ LogWindow,         "LogWindow",         LogVerbosity_Log },
	{ LogInput,          "LogInput",          LogVerbosity_Log }, // Verbose: every key
	{ LogMemory,         "LogMemory",         LogVerbosity_Log },
	{ LogStringTable,    "LogStringTable",    LogVerbosity_Log }, // Verbose: every new string
	{ LogSerializer,     "LogSerializer",     LogVerbosity_Log },
	{ LogRenderer,       "LogRenderer",       LogVerbosity_Log },
	{ LogRenderCommands, "LogRenderCommands", LogVerbosity_Log },
	{ LogUI,             "LogUI",             LogVerbosity_Log },
	{ LogAssetRegistry,  "LogAssetRegistry",  LogVerbosity_Log },
	{ LogAssetFile,      "LogAssetFile",      LogVerbosity_Log },
	{ LogAssetManager,   "LogAssetManager",   LogVerbosity_Log },
	{ LogAddon,          "LogAddon",          LogVerbosity_Log },
	{ LogAnimation,      "LogAnimation",      LogVerbosity_Log },
	{ LogMesh,           "LogMesh",           LogVerbosity_Log }, // Verbose: what each .obj has
	{ LogActor,          "LogActor",          LogVerbosity_Log },
	{ LogLevel,          "LogLevel",          LogVerbosity_Log },
	{ LogEditor,         "LogEditor",         LogVerbosity_Log },
	{ LogGameModule,     "LogGameModule",     LogVerbosity_Log },
	{ LogGame,           "LogGame",           LogVerbosity_Log },
	{ LogTrace,          "LogTrace",          LogVerbosity_Log },
	{ LogBuild,          "LogBuild",          LogVerbosity_Log },
	{ LogEvent,          "LogEvent",          LogVerbosity_Log },
	{ LogWidget,         "LogWidget",         LogVerbosity_Log },
	{ LogConfig,         "LogConfig",         LogVerbosity_Log },
	{ LogBlueprint,      "LogBlueprint",      LogVerbosity_Log },
};
static_assert((ArrayCount(k_log_categories_engine)) == LogCategory_EngineNum, "Every log category has its row");
