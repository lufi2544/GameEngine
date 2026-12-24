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

// A macro cannot write #defines: each name is here by hand. The check below goes through the list, so one missing does not
// compile (the name would not exist).
#define ActorManagerLiveCount          g_engine_api->ActorManagerLiveCount
#define ActorManagerAliveActors        g_engine_api->ActorManagerAliveActors
#define ActorManagerFindActor          g_engine_api->ActorManagerFindActor
#define ActorManagerCreateActor        g_engine_api->ActorManagerCreateActor
#define ActorManagerDestroyActor       g_engine_api->ActorManagerDestroyActor
#define ActorManagerActorSetTransform  g_engine_api->ActorManagerActorSetTransform
#define ActorManagerActorAddComponent  g_engine_api->ActorManagerActorAddComponent
#define ActorManagerSpawnActor         g_engine_api->ActorManagerSpawnActor
#define ActorFindComponent             g_engine_api->ActorFindComponent
#define EventManagerBind               g_engine_api->EventManagerBind
#define EventManagerUnbind             g_engine_api->EventManagerUnbind
#define EventManagerCreateEvent        g_engine_api->EventManagerCreateEvent
#define EventManagerBroadcast          g_engine_api->EventManagerBroadcast
#define ActionManagerRegisterSet       g_engine_api->ActionManagerRegisterSet
#define ActionManagerFindSet           g_engine_api->ActionManagerFindSet
#define ActionSetFindAction            g_engine_api->ActionSetFindAction
#define ActionSetBindActions           g_engine_api->ActionSetBindActions
#define PlayerControllerPossess        g_engine_api->PlayerControllerPossess
#define PlayerControllerUnpossess      g_engine_api->PlayerControllerUnpossess
#define PlayerControllerPossessed      g_engine_api->PlayerControllerPossessed
#define PlayerControllerSetActionSet   g_engine_api->PlayerControllerSetActionSet
#define PlayerControllerScreenAxes     g_engine_api->PlayerControllerScreenAxes
#define PlayerControllerCursorGround   g_engine_api->PlayerControllerCursorGround
#define DebugDrawTriangle              g_engine_api->DebugDrawTriangle
#define DebugDrawLine                  g_engine_api->DebugDrawLine
#define GameModeManagerRegister        g_engine_api->GameModeManagerRegister
#define GameModeManagerRequest         g_engine_api->GameModeManagerRequest
#define LevelRequestChange             g_engine_api->LevelRequestChange
#define GameModeManagerActive          g_engine_api->GameModeManagerActive
#define WidgetManagerSpawn             g_engine_api->WidgetManagerSpawn
#define WidgetManagerDestroy           g_engine_api->WidgetManagerDestroy
#define WidgetManagerIsAlive           g_engine_api->WidgetManagerIsAlive
#define WidgetManagerSetText           g_engine_api->WidgetManagerSetText
#define WidgetManagerSetImage          g_engine_api->WidgetManagerSetImage
#define WidgetManagerSetValue          g_engine_api->WidgetManagerSetValue
#define WidgetManagerSetColor          g_engine_api->WidgetManagerSetColor
#define WidgetManagerSetVisible        g_engine_api->WidgetManagerSetVisible
#define WidgetManagerSetWidgetVisible  g_engine_api->WidgetManagerSetWidgetVisible
#define WidgetManagerSetPosition       g_engine_api->WidgetManagerSetPosition
#define WidgetManagerFollowActor       g_engine_api->WidgetManagerFollowActor
#define WidgetManagerEvent             g_engine_api->WidgetManagerEvent
#define AssetManagerGet                g_engine_api->AssetManagerGet
#define AssetRegistryAssetsOfType      g_engine_api->AssetRegistryAssetsOfType
#define BlueprintManagerRegister       g_engine_api->BlueprintManagerRegister
#define BlueprintManagerSendEvent      g_engine_api->BlueprintManagerSendEvent

#define AnimationsManagerActorSetState g_engine_api->AnimationsManagerActorSetState
#define AnimationsManagerActorState    g_engine_api->AnimationsManagerActorState
#define SpriteActorSetMirrored         g_engine_api->SpriteActorSetMirrored
#define AddonAt                        g_engine_api->AddonAt
#define ConfigGet                      g_engine_api->ConfigGet
#define LogIsEnabled                   g_engine_api->LogIsEnabled
#define LogWrite                       g_engine_api->LogWrite
#define TraceBegin                     g_engine_api->TraceBegin
#define TraceEnd                       g_engine_api->TraceEnd

#define ENGINE_API(type, name, parameters) static_assert(sizeof(&name) > 0, "engine_api_game.h: give " #name " its name");
#include "engine_api_functions.h"
#undef ENGINE_API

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
