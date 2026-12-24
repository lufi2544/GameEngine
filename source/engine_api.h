/* date = December 18th 2026 */

/* What the engine lends the game (game.dll): its own functions (engine_api_functions.h, with their own names) and the flag of
 * the telemetry. The engine fills it (GameModuleInit) and passes it on every call (game_api.h), next to shared_data (the
 * subsystems: the data the game works on). The game reaches it through g_engine_api (engine_api_game.h).
 *
 * Whoever includes this has included mayorana.h, math_lib.h (transform_t, vec3_t), log_categories.h, trace_scope.h,
 * engine_config.h and actor_types.h before. */

struct actor_manager_t;
struct animations_manager_t;
struct addon_shapes_t;
struct camera_t;
struct debug_draw_list_t;
struct widget_manager_t;
struct blueprint_manager_t;
struct asset_registry_t;
typedef u32 debug_color_t; // debug_draw_types.h

struct engine_api_t
{
#define ENGINE_API(type, name, parameters) type (*name) parameters;
#include "engine_api_functions.h"
#undef ENGINE_API

	volatile u32 *trace_recording; // 0 while nobody records: then the trace functions are not even called
};
