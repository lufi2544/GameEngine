/* date = December 18th 2026 */

/* The engine's log categories. Included by log.h, where LOG and the verbosities are explained.
 * A new one = its enum: its name comes from it (reflection). To see more of a system while debugging it, k_log_category_verbosities (log.cpp).
 *
 * The game's, when it has any: log_categories_game.h, the same with an enum that starts at LogCategory_EngineNum,
 * looked up in LogCategoryName. */

MY_ENUM()
enum enum_log_category_engine : u32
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
