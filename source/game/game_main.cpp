/* date = December 18th 2026 */

/* game.dll: the game's code, its only translation unit (build.bat dll). The engine loads it (game_module.h) and calls
 * what game.cpp exports. It includes the pieces of the engine that are only types and inline functions on data, never
 * the engine itself (game_api.h says why). */

#include "mayorana.h"
#include "array.h" // ARRAY_AT: a fixed array indexed with its size checked

// The reflection's types (member_definition: game_api.h measures it). Its printers say printf: ours here, no CRT.
#define printf console_print
#include "reflection_includes.h"
#undef printf

#include "math_lib.h"       // vec3_t, transform_t
#include "name.h"           // name_t: the texts it keeps (in the engine's string table)
#include "class_desc.h"  // class_desc_t: a component or an asset by its name, the engine's and the game's
#include "asset_types.h"    // soft_asset_t, and its own classes of asset
#include "input_keys.h"     // InputKey, input_t and its readers (not input.h: g_input is the engine's)
#include "log_categories.h" // LogGame, LogVerbosity_*
#include "trace_scope.h"    // TRACE (engine_api_game.h)
#include "addon_effects.h"
#include "engine_limits.h"      // MAX_ACTORS...: what actor_t is made of
#include "actor_types.h"        // handles, actor_t (read during a call)
#include "engine_shared_data.h" // the subsystems: SUBSYSTEM(shared_data, ActorManager)
#include "event_types.h"        // a listener and its handle (EventManagerBind)
#include "input_types.h"        // devices and their codes: the bindings of its actions
#include "action_types.h"       // its action sets, and the registered ones it reads
#include "game_mode_types.h"    // its game modes: declared in GameModuleData, what each one does registered in GameInit
#include "perf_budget_types.h"  // its performance budgets (GamePerfBudgets)
#include "config_types.h"       // the configuration: CONFIG(shared_data, Engine) (and its own, phase 4 of plans/engine_config.md)
#include "debug_draw_types.h"   // what it paints on the world (DEBUG_COLOR, the lists of a game mode's frame)
#include "widget_types.h"       // its widgets: handles, the names of their elements, their events
#include "component_types.h"    // component types by number (ActorManagerActorAddComponent)
#include "engine_api.h"
#include "game_api.h"
#include "engine_api_game.h"    // the engine's functions by their own names, LOG and TRACE

#include "game/generated/game_sizes_generated.h" // the sizes of its arrays (data/game_sizes.config, MY_PROPERTY(ConfigSize))
#include "game/generated/game_types_generated.h" // its types by number and name (MY_STRUCT(Component=...), MY_STRUCT(DataAsset=...))
#include "game/game_components.h"
#include "game/game_assets.h"
#include "game/dialog/dialog_types.h"
#include "game/dialog/dialog_player.h"
#include "game/dialog/dialog_trigger.h"
#include "game/game_perf_budgets.h"
#include "game/game_config.h"
#include "game/game.h"
#include "game/explore/explore_mode.h"
#include "game/battle/battle_mode.h"

// The game's reflection (generate_reflection.sh): after every type it describes. Its printers say printf: ours here, no CRT.
#define printf console_print
#include "game/generated/game_reflection_generated.h"
#undef printf

#include "game/dialog/dialog_player.cpp"
#include "game/dialog/dialog_trigger.cpp"
#include "game/explore/explore_mode.cpp"
#include "game/battle/battle_mode.cpp"
#include "game/game.cpp"

#ifdef _WINDOWS
#include "win32_crt_memory.cpp" // release: the DLL does not link the C library either (on macOS libSystem is the OS)
#endif // _WINDOWS
