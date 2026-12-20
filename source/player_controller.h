/* date = December 20th 2026 */

/* The player (subsystem PlayerController): which actor it possesses, only one with a Controllable component (controllable.h),
 * its action set (the active one of the action manager) and its view (how the screen lies on the ground). One player today.
 *
 * Possessing is the controller's; whoever is possessed is told through the events of its own Controllable: on_unpossessed of
 * the one it had, then on_possessed of the new one. Whoever drives each actor listens only to its actor's: the other
 * Controllable actors hear nothing.
 *
 * Keeps a handle: an actor destroyed, or its Controllable taken away, is not possessed any more (its on_unpossessed too). While
 * somebody is possessed, the camera follows it (EngineGameUpdate; provisional until the camera refactor, ROADMAP). Engine thread
 * only. */

struct player_controller_t
{
	actor_handle_t possessed;   // ACTOR_HANDLE_NONE = nobody
	action_set_t *action_set;   // its set, the active one of the action manager; 0 = none
	vec3_t view_right;          // the screen's right and up flattened on the ground (y = 0), unit: written every frame from
	vec3_t view_up;             // the camera (PlayerControllerSetView), read by the game to move "as the screen"
};

global_f b32
PlayerControllerInit(player_controller_t *player_controller, arena_t *memory, engine_shared_data_t *shared_data);

/** Possesses the actor: only one with Controllable (false, logged, if not). The one it had: on_unpossessed first; then the new
 * one's on_possessed. The same one again: nothing. */
global_f b32
PlayerControllerPossess(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors, actor_handle_t actor);

/** Nobody possessed (its on_unpossessed, if there was somebody). */
global_f void
PlayerControllerUnpossess(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors);

/** Who it possesses, ACTOR_HANDLE_NONE if nobody. */
global_f actor_handle_t
PlayerControllerPossessed(player_controller_t *player_controller);

/** PROVISIONAL (until the player start): possesses the first live actor whose Controllable has b_possess_at_start. False if
 * there is none. */
global_f b32
PlayerControllerPossessAtStart(player_controller_t *player_controller, event_manager_t *event_manager, actor_manager_t *actors);

/** Its action set from now on, the active one of the action manager (0 = none). */
global_f void
PlayerControllerSetActionSet(player_controller_t *player_controller, action_manager_t *action_manager, event_manager_t *event_manager,
                             input_manager_t *input_manager, action_set_t *set);

/** The screen's right and up on the ground, from the camera: every frame, before the game. */
global_f void
PlayerControllerSetView(player_controller_t *player_controller, camera_t *camera);

/** The screen's right and up on the ground (unit, y = 0): W moves "up the screen", a diagonal of the isometric world. */
global_f void
PlayerControllerScreenAxes(player_controller_t *player_controller, vec3_t *out_right, vec3_t *out_up);

/** The actor or its Controllable is going (controllable_component_t_OnDestroy): if it was possessed, it is not any more, and
 * controllable's on_unpossessed says so. */
global_f void
PlayerControllerActorGone(player_controller_t *player_controller, event_manager_t *event_manager, actor_handle_t actor,
                          controllable_component_t *controllable);
