/* date = December 25th 2026 */

/* The pieces of the engine a game's code sees: only types and inline functions on data, never the engine itself (game_api.h says why). The first
 * thing its translation unit includes (its game_main.cpp). */

#include "mayorana.h"
#include "windows_names.h" // near and far: windows.h takes them as macros
#include "array.h" // ARRAY_AT: a fixed array indexed with its size checked

// The reflection's types (member_definition: game_api.h measures it). Its printers say printf: ours here, no CRT.
#define printf console_print
#include "reflection_includes.h"
#undef printf

#include "math_lib.h"       // vec3_t, transform_t
#include "name.h"           // name_t: the texts it keeps (in the engine's string table)
#include "class_desc.h"  // class_desc_t: a component or an asset by its name, the engine's and the game's
#include "asset_types.h"    // soft_asset_t, and its own classes of asset
#include "camera_effect.h"  // a camera effect: it makes one with OBJECT_CREATE
#include "widget_animation.h" // an animation of a widget, too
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
#include "engine_context.h"     // what the engine calls of its components: engine_context_t
#include "perf_budget_types.h"  // its performance budgets (GamePerfBudgets)
#include "config_types.h"       // the configuration: CONFIG(shared_data, Engine) (and its own, game_config.h)
#include "debug_draw_types.h"   // what it paints on the world (DEBUG_COLOR, the lists of a game mode's frame)
#include "widget_types.h"       // its widgets: handles, the names of their elements, their events
#include "component_types.h"    // component types by number (ActorManagerActorAddComponent)
#include "blueprint_types.h"    // its blueprint functions: MY_FUNCTION()
#include "engine_api.h"
#include "game_api.h"
#include "engine_api_game.h"    // the engine's functions by their own names, LOG and TRACE
