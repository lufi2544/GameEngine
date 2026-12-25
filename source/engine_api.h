/* date = December 18th 2026 */

/* What the engine lends the game (game.dll): its own functions, with their own names, and the flag of
 * the telemetry. The engine fills it (GameModuleInit) and passes it on every call (game_api.h), next to shared_data (the
 * subsystems: the data the game works on). The game reaches it through g_engine_api (engine_api_game.h).
 *
 * The functions are those marked MY_GAME_API() in the engine's headers: a new one is only that mark. The list, their names in the game and a
 * number of all of them (ENGINE_API_FINGERPRINT: a DLL built with another list is refused) are generated. Only what the game can call
 * with what it has: the subsystems from its shared_data, handles, and data; nothing that pushes into an engine sandbox. The inline functions
 * on data (ActorHandleOf...) are not marked: the DLL compiles them itself.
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
struct string_table_t;
struct component_play_callbacks_t; // engine_context.h
typedef u32 debug_color_t; // debug_draw_types.h

struct engine_api_t
{
#define ENGINE_API(type, name, parameters) type (*name) parameters;
#include "generated/engine_api_functions_generated.h"
#undef ENGINE_API

	volatile u32 *trace_recording; // 0 while nobody records: then the trace functions are not even called
};
