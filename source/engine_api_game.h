/* date = December 19th 2026 */

/* game.dll only: the engine functions with their own names. g_engine_api is set by every function the DLL exports, when it is
 * called (GAME_ENTRY): after a reload the new DLL has it from its first call. It is not the game's state (it is set on every
 * call), so the rule "no state in globals of the DLL" holds.
 *
 *     actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
 *     ActorManagerActorSetTransform(actors, handle, &transform);
 *     LOG(LogGame, Log, "...");
 *     TRACE(UpdateEnemies);
 *
 * Included after every type the list uses (engine_api.h and the rest): from here on, those names are the engine's. */

global engine_api_t *g_engine_api;

#define GAME_ENTRY(api) g_engine_api = (api)

#include "generated/engine_api_names_generated.h" // #define ActorManagerFindActor g_engine_api->ActorManagerFindActor...

/* TRACE for the game, from there to the end of the scope. The DLL counts its TRACEs from the start again: its names go after
 * the engine's (TRACE_GAME_FIRST_NAME). */
struct game_trace_scope_t
{
	trace_scope_data_t data;

	game_trace_scope_t(u32 name, char *text, u64 value)
	{
		data.thread = 0;
		if(*g_engine_api->trace_recording)
		{
			TraceBegin(&data, name, text, value, TraceKind_Work);
		}
	}

	~game_trace_scope_t()
	{
		if(data.thread)
		{
			TraceEnd(&data);
		}
	}
};

#define TRACE_SCOPE(text, value) \
	game_trace_scope_t TRACE_JOIN(trace_scope_, __LINE__)(TRACE_GAME_FIRST_NAME + __COUNTER__, (char*)(text), (value))
#define TRACE(Name)                  TRACE_SCOPE(#Name, 0)
#define TRACE_BANDWIDTH(Name, Bytes) TRACE_SCOPE(#Name, (Bytes))
