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
// A new actor from an actor asset ("../data/actors/kira.asset"), at a place: the game's, never saved (level_file.h).
ENGINE_API(actor_handle_t, ActorManagerSpawnActor, (actor_manager_t *actors, string_table_t *strings, char *asset, transform_t *transform))
// A component of a type (component_types.h) to an actor: its whole struct, or 0 for its defaults.
ENGINE_API(b32, ActorManagerActorAddComponent, (actor_manager_t *manager, actor_handle_t handle, u32 type, void *data))

// Events (event_types.h): bind a function and its context to an event, unbind it. The engine unbinds all the game's
// (EventOwner_Game) when the game stops.
ENGINE_API(event_handle_t, EventManagerBind, (event_manager_t *event_manager, u32 event, event_callback_t *callback, void *context, u32 owner))
ENGINE_API(b32, EventManagerUnbind, (event_manager_t *event_manager, event_handle_t handle))

// Actions (action_types.h): the game registers its sets when it starts (the engine clears them when it stops), finds an
// action by name and binds to its on_action.
ENGINE_API(action_set_t*, ActionManagerRegisterSet, (action_manager_t *action_manager, event_manager_t *event_manager, action_set_desc_t *desc))
ENGINE_API(action_set_t*, ActionManagerFindSet, (action_manager_t *action_manager, char *name))
ENGINE_API(action_t*, ActionSetFindAction, (action_set_t *set, char *name))

// The player (player_controller.h): who it possesses (an actor with Controllable), its action set, its view; and the events an
// actor's Controllable tells its possession with (controllable.h).
ENGINE_API(b32, PlayerControllerPossess, (player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors, actor_handle_t actor))
ENGINE_API(void, PlayerControllerUnpossess, (player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors))
ENGINE_API(actor_handle_t, PlayerControllerPossessed, (player_controller_t *player_controller))
ENGINE_API(void, PlayerControllerSetActionSet, (player_controller_t *player_controller, action_manager_t *action_manager, event_manager_t *event_manager, input_manager_t *input_manager, action_set_t *set))
ENGINE_API(void, PlayerControllerScreenAxes, (player_controller_t *player_controller, vec3_t *out_right, vec3_t *out_up))
ENGINE_API(b32, ActorManagerActorPossessionEvents, (actor_manager_t *actors, actor_handle_t handle, u32 *out_on_possessed, u32 *out_on_unpossessed))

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
