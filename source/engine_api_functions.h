/* date = December 19th 2026 */

/* The engine functions game.dll may call: one line each, ENGINE_API(return type, name, (parameters)). Each is the engine's
 * own function, with its own name: the game writes the same code as the engine. From this list come the member of
 * engine_api_t, its filling in GameModuleInit (api->X = X: if the signature here is not the function's, it does not
 * compile) and, in the game, the macro that gives each its name (engine_api_game.h).
 *
 * A new one = a line here (and GAME_API_VERSION + 1, game_api.h). Only what the game can call with what it has: the subsystems
 * from its shared_data, handles, and data. The inline functions on data (ActorHandleOf...) are not here: the DLL compiles
 * them itself (actor_types.h). Nothing that pushes into an engine sandbox. */

// The actors (actor_manager.h). An actor_t* is good during the call only: between frames, its handle.
ENGINE_API(u32, ActorManagerLiveCount, (actor_manager_t *manager))
ENGINE_API(actor_t*, ActorManagerLiveActor, (actor_manager_t *manager, u32 idx))
ENGINE_API(actor_t*, ActorManagerFindActor, (actor_manager_t *manager, actor_handle_t handle))
ENGINE_API(actor_handle_t, ActorManagerCreateActor, (actor_manager_t *manager, transform_t *transform))
ENGINE_API(void, ActorManagerDestroyActor, (actor_manager_t *manager, actor_handle_t handle))
ENGINE_API(b32, ActorManagerActorSetTransform, (actor_manager_t *manager, actor_handle_t handle, transform_t *transform))

// The actor's animation (animation.h): its states are the numbers its asset says.
ENGINE_API(b32, AnimationsManagerActorSetState, (animations_manager_t *animations, actor_manager_t *actors, actor_handle_t handle, u32 state))
ENGINE_API(b32, AnimationsManagerActorState, (animations_manager_t *animations, actor_manager_t *actors, actor_handle_t handle, u32 *out_state, b32 *out_finished))

// What is painted on the level (addon.h): how much of an effect there is where something stands, 0 .. 1.
ENGINE_API(f32, AddonAt, (addon_shapes_t *shapes, actor_manager_t *actors, vec3_t position, u32 effect))

// log.h: what LOG calls.
ENGINE_API(b32, LogIsEnabled, (u32 category, u32 verbosity))
ENGINE_API(void, LogWrite, (u32 category, u32 verbosity, char *format, ...))

// trace.h: what the game's TRACE calls (only while somebody records, engine_api_t::trace_recording).
ENGINE_API(void, TraceBegin, (trace_scope_data_t *scope, u32 name, char *text, u64 value, u32 kind))
ENGINE_API(void, TraceEnd, (trace_scope_data_t *scope))
