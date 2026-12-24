/* date = December 20th 2026 */

/* The player (subsystem PlayerController): which actor it possesses, only one with a Controllable component (controllable.h),
 * its action set (the active one of the action manager) and its view (how the screen lies on the ground). One player today.
 *
 * Possessing is the engine's: the player start's actor when the game starts (player_start.h), or whom the game asks. The game
 * moves whoever is possessed (PlayerControllerPossessed, in GameUpdate) with what its actions said: the other Controllable
 * actors are never moved, and the game checks nothing.
 *
 * Keeps a handle: an actor destroyed, or its Controllable taken away, is not possessed any more. While
 * somebody is possessed, the camera follows it (EngineGameUpdate; provisional until the camera refactor, ROADMAP). Engine thread
 * only. */

struct player_controller_t
{
	actor_handle_t possessed;   // ACTOR_HANDLE_NONE = nobody
	action_set_t *action_set;   // its set, the active one of the action manager; 0 = none
	vec3_t view_right;          // the screen's right and up flattened on the ground (y = 0), unit: written every frame from
	vec3_t view_up;             // the camera (PlayerControllerSetView), read by the game to move "as the screen"
	// What the player sees and points at, this frame (PlayerControllerSetView): for the point of the ground under the mouse.
	b32 b_has_view;
	camera_t view;
	u32 view_width;             // the drawing area, in pixels
	u32 view_height;
	s32 mouse_x;                // the mouse in it (origin top left)
	s32 mouse_y;
};

global_f b32
PlayerControllerInit(player_controller_t *player_controller, arena_t *memory, engine_shared_data_t *shared_data);

/** Possesses the actor: only one with Controllable (false, logged, if not). The one it had is not any more. */
MY_GAME_API()
global_f b32
PlayerControllerPossess(player_controller_t *player_controller, actor_manager_t *actor_manager, actor_handle_t actor);

/** Nobody possessed. */
MY_GAME_API()
global_f void
PlayerControllerUnpossess(player_controller_t *player_controller);

/** Who it possesses, ACTOR_HANDLE_NONE if nobody. */
MY_GAME_API()
global_f actor_handle_t
PlayerControllerPossessed(player_controller_t *player_controller);

/** Its action set from now on, the active one of the action manager (0 = none). */
MY_GAME_API()
global_f void
PlayerControllerSetActionSet(player_controller_t *player_controller, action_manager_t *action_manager, event_manager_t *event_manager,
                             input_manager_t *input_manager, action_set_t *set);

/** What the player sees this frame, before the game: the camera (the screen's right and up on the ground), the drawing area and
 * the mouse in it. */
global_f void
PlayerControllerSetView(player_controller_t *player_controller, camera_t *camera, u32 view_width, u32 view_height, s32 mouse_x,
                        s32 mouse_y);

/** The point of the ground (y = 0) under the mouse, this frame. False if the mouse is out of the drawing area or there is no view
 * yet (or the camera does not look down at the ground). */
MY_GAME_API()
global_f b32
PlayerControllerCursorGround(player_controller_t *player_controller, vec3_t *out_point);

/** The screen's right and up on the ground (unit, y = 0): W moves "up the screen", a diagonal of the isometric world. */
MY_GAME_API()
global_f void
PlayerControllerScreenAxes(player_controller_t *player_controller, vec3_t *out_right, vec3_t *out_up);

/** The actor or its Controllable is going (ControllableOnDestroy): if it was possessed, it is not any more. */
global_f void
PlayerControllerActorGone(player_controller_t *player_controller, actor_handle_t actor);
