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
ENGINE_API(u32, ActorManagerLiveCount, (actor_manager_t *actor_manager))
ENGINE_API(actor_handle_t*, ActorManagerAliveActors, (arena_t *arena, actor_manager_t *actor_manager, u32 *out_count))
ENGINE_API(actor_t*, ActorManagerFindActor, (actor_manager_t *actor_manager, actor_handle_t handle))
ENGINE_API(actor_handle_t, ActorManagerCreateActor, (actor_manager_t *actor_manager, transform_t *transform))
ENGINE_API(void, ActorManagerDestroyActor, (actor_manager_t *actor_manager, actor_handle_t handle))
ENGINE_API(b32, ActorManagerActorSetTransform, (actor_manager_t *actor_manager, actor_handle_t handle, transform_t *transform))
// A new actor from an actor asset ("../data/actors/kira.asset"), at a place: the game's, never saved (level_file.h).
// The first component of that type of an actor (actor.h), the engine's or the game's: 0 if it has none. The game casts it to its struct.
ENGINE_API(void*, ActorFindComponent, (actor_t *actor, u8 type))
ENGINE_API(actor_handle_t, ActorManagerSpawnActor, (actor_manager_t *actor_manager, char *asset, transform_t *transform))
// A component of a type (component_types.h) to an actor: its whole struct, or 0 for its defaults.
ENGINE_API(b32, ActorManagerActorAddComponent, (actor_manager_t *actor_manager, actor_handle_t handle, u32 type, void *data))

// Events (event_types.h): bind a function and its context to an event, unbind it; an event of the game's own, and saying it has happened.
// The engine takes all the game's away (EventOwner_Game), listeners and events, when the game stops.
ENGINE_API(u32, EventManagerCreateEvent, (event_manager_t *event_manager, char *name, u32 owner))
ENGINE_API(void, EventManagerBroadcast, (event_manager_t *event_manager, u32 event, void *payload))
ENGINE_API(event_handle_t, EventManagerBind, (event_manager_t *event_manager, u32 event, event_callback_t *callback, void *context, u32 owner))
ENGINE_API(b32, EventManagerUnbind, (event_manager_t *event_manager, event_handle_t handle))

// Actions (action_types.h): the game registers its sets when it starts (the engine clears them when it stops), finds an
// action by name and binds to its on_action.
ENGINE_API(action_set_t*, ActionManagerRegisterSet, (action_manager_t *action_manager, event_manager_t *event_manager, action_set_desc_t *desc))
ENGINE_API(action_set_t*, ActionManagerFindSet, (action_manager_t *action_manager, char *name))
ENGINE_API(action_t*, ActionSetFindAction, (action_set_t *set, u32 action))
ENGINE_API(u32, ActionSetBindActions, (action_set_t *set, event_manager_t *event_manager, action_callback_desc_t *callbacks, u32 count, void *context, u32 owner))

// The player (player_controller.h): who it possesses (an actor with Controllable: the game moves that one), its action set, its
// view.
ENGINE_API(b32, PlayerControllerPossess, (player_controller_t *player_controller, actor_manager_t *actor_manager, actor_handle_t actor))
ENGINE_API(void, PlayerControllerUnpossess, (player_controller_t *player_controller))
ENGINE_API(actor_handle_t, PlayerControllerPossessed, (player_controller_t *player_controller))
ENGINE_API(void, PlayerControllerSetActionSet, (player_controller_t *player_controller, action_manager_t *action_manager, event_manager_t *event_manager, input_manager_t *input_manager, action_set_t *set))
ENGINE_API(void, PlayerControllerScreenAxes, (player_controller_t *player_controller, vec3_t *out_right, vec3_t *out_up))
ENGINE_API(b32, PlayerControllerCursorGround, (player_controller_t *player_controller, vec3_t *out_point))

// Shapes in the world (debug_draw.h), into a list of the game mode's frame: world_overlay (behind what stands on it) or debug_draw (on
// top). Colours with DEBUG_COLOR (debug_draw_types.h). A triangle that does not fit: false (a line: nothing drawn).
ENGINE_API(b32, DebugDrawTriangle, (debug_draw_list_t *list, vec3_t a, vec3_t b, vec3_t c, debug_color_t color, u32 pick_id))
ENGINE_API(void, DebugDrawLine, (debug_draw_list_t *list, camera_t *camera, vec3_t a, vec3_t b, f32 thickness, debug_color_t color, u32 pick_id))

// The game modes (game_mode.h): what each one does (from GameInit), changing the one in use, which one it is.
ENGINE_API(u32, GameModeManagerRegister, (game_mode_manager_t *game_mode_manager, game_mode_callbacks_desc_t *callbacks, u32 count, void *state_memory, u32 state_size, arena_t *scratch, void *context))
ENGINE_API(b32, GameModeManagerRequest, (game_mode_manager_t *game_mode_manager, u32 type))
ENGINE_API(u32, GameModeManagerActive, (game_mode_manager_t *game_mode_manager))

// The level (level.h): another one in place of the one on screen, by its name ("city"). It comes some frames later: GameLevelLoaded.
ENGINE_API(b32, LevelRequestChange, (engine_shared_data_t *shared_data, char *name))

// The game's widgets (widget_manager.h): made from a widget asset, for a player, in the screen or in an element of another one; what
// the game sets on the elements it named (its ids); where they are; their event (clicks and the mouse over buttons).
ENGINE_API(widget_handle_t, WidgetManagerSpawn, (widget_manager_t *widget_manager, player_controller_t *owner, char *asset, widget_handle_t parent, u32 parent_id, widget_element_name_desc_t *names, u32 count))
ENGINE_API(void, WidgetManagerDestroy, (widget_manager_t *widget_manager, widget_handle_t widget))
ENGINE_API(b32, WidgetManagerIsAlive, (widget_manager_t *widget_manager, widget_handle_t widget))
ENGINE_API(b32, WidgetManagerSetText, (widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *text))
ENGINE_API(b32, WidgetManagerSetImage, (widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *texture))
ENGINE_API(b32, WidgetManagerSetValue, (widget_manager_t *widget_manager, widget_handle_t widget, u32 id, f32 value))
ENGINE_API(b32, WidgetManagerSetColor, (widget_manager_t *widget_manager, widget_handle_t widget, u32 id, color_t color))
ENGINE_API(b32, WidgetManagerSetVisible, (widget_manager_t *widget_manager, widget_handle_t widget, u32 id, b32 b_visible))
ENGINE_API(b32, WidgetManagerSetWidgetVisible, (widget_manager_t *widget_manager, widget_handle_t widget, b32 b_visible))
ENGINE_API(b32, WidgetManagerSetPosition, (widget_manager_t *widget_manager, widget_handle_t widget, f32 x, f32 y))
ENGINE_API(b32, WidgetManagerFollowActor, (widget_manager_t *widget_manager, widget_handle_t widget, actor_handle_t actor, vec3_t offset))
ENGINE_API(u32, WidgetManagerEvent, (widget_manager_t *widget_manager))

// The assets of its own classes (asset_manager.h): the one a soft asset names, of the class it expects, read and kept while the game
// runs. 0 if it is not one. The game casts it to its struct (ASSET_GET).
ENGINE_API(void*, AssetManagerGet, (asset_manager_t *asset_manager, soft_asset_t soft, u32 asset_type))

// The paths of every asset of a class (asset_registry.h), sorted: name_t[*out_count], in arena.
ENGINE_API(name_t*, AssetRegistryAssetsOfType, (arena_t *arena, asset_registry_t *asset_registry, u32 asset_type, u32 *out_count))

// The blueprints (blueprint.h): the code of the functions the game declared, and what they get as context; and what an event of the game
// does (its body is generated: MY_FUNCTION(Event)).
ENGINE_API(void, BlueprintManagerRegister, (blueprint_manager_t *blueprint_manager, blueprint_function_code_t *rows, u32 count, void *context))
ENGINE_API(u32, BlueprintManagerSendEvent, (blueprint_manager_t *blueprint_manager, blueprint_call_t *call, char *event, void *parameters))

// The actor's animation (animation.h): its states are the numbers its asset says.
ENGINE_API(b32, AnimationsManagerActorSetState, (animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 state))
ENGINE_API(b32, AnimationsManagerActorState, (animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 *out_state, b32 *out_finished))

// The actor's sprites (sprite.h): drawn mirrored, left to right, or as they are in their file.
ENGINE_API(b32, SpriteActorSetMirrored, (actor_manager_t *actor_manager, actor_handle_t handle, b32 b_mirrored))

// What is painted on the level (addon.h): how much of an effect there is where something stands, 0 .. 1.
ENGINE_API(f32, AddonAt, (addon_shapes_t *addon_shapes, actor_manager_t *actor_manager, vec3_t position, u32 effect))

// The configuration (config.h): the values in use of a category (CONFIG(shared_data, Engine), config_types.h).
ENGINE_API(void*, ConfigGet, (config_t *config, u32 category))
// log.h: what LOG calls.
ENGINE_API(b32, LogIsEnabled, (u32 category, u32 verbosity))
ENGINE_API(void, LogWrite, (u32 category, u32 verbosity, char *format, ...))

// trace.h: what the game's TRACE calls (only while somebody records, engine_api_t::trace_recording).
ENGINE_API(void, TraceBegin, (trace_scope_data_t *scope, u32 name, char *text, u64 value, u32 kind))
ENGINE_API(void, TraceEnd, (trace_scope_data_t *scope))
