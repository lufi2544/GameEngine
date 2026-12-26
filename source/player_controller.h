/* date = December 20th 2026 */

/* The player (subsystem PlayerController): which actor it possesses, only one with a Controllable component (controllable.h),
 * its action set (the active one of the action manager) and its view (how the screen lies on the ground). One player today.
 *
 * Possessing is the engine's: the player start's actor when the game starts (player_start.h), or whom the game asks. The game
 * moves whoever is possessed (PlayerControllerPossessed, in GameUpdate) with what its actions said: the other Controllable
 * actors are never moved, and the game checks nothing.
 *
 * Keeps a handle: an actor destroyed, or its Controllable taken away, is not possessed any more. Engine thread only.
 *
 * Its camera: an actor with a Camera (camera_component.h), only one, the one the player sees with. There is always one while the game runs: the
 * default one is born from what the level says (its `camera`), follows whoever is possessed and is never saved. PlayerControllerSetCamera changes it;
 * if the one in use goes, it is the default one again. The fade is the player's too, over whatever camera: it goes on from one to another.
 *
 * Its actor: its place in the world, for its components and its blueprint. Born when the game starts from an actor asset (player.controller of
 * the configuration, one for the whole game), and it is not of any level: another one does not destroy it (ActorFlag_Persistent), so its blueprint goes
 * on where it was. What is above is here and not in it: whoever plays has it without looking for the actor. */

/* "PlayerController" (component): this actor is the player's. Only a mark: what it says is in the subsystem. */
MY_STRUCT(Component=PlayerController, Callbacks=(Changed))
struct player_controller_component_t
{
	u32 unused; // a mark: nothing to keep (a struct needs a member)
};

/* From what was seen to the camera in use. */
struct player_camera_blend_t
{
	b32 b_active;
	vec3_t from_target;
	f32 from_view_height;
	f32 time;
	f32 seconds;
};

/* A colour over the world, under what the game writes. */
struct player_fade_t
{
	vec3_t color; // r, g, b, 0 to 1
	f32 amount;  // now: 0 = nothing, 1 = only the colour
	f32 from;
	f32 to;
	f32 time;
	f32 seconds;
};

/* Going to another level (PlayerControllerGoToLevel), one at a time. It only says what happens (OnLevelAsked, OnLevelReady): who hears it and what it does with
 * the screen is not known here. */
enum enum_player_travel_phase
{
	PlayerTravel_None,
	PlayerTravel_Asked,   // it was said: whoever covers the screen is at it, and the level is still the one of before
	PlayerTravel_Loading, // the level was told to change
	PlayerTravel_There,   // it is the new one (or the one there was, if it could not be read), not drawn yet
};

#define PLAYER_TRAVEL_SECONDS 5.0f // asked for this long and not loaded: it is said, once
#define PLAYER_TRAVEL_FRAMES  3    // of the new level, before it is said that it is ready: the first ones are the slow ones

struct player_travel_t
{
	u32 phase;
	name_t level;  // which one, by its name
	f32 seconds;   // in this phase
	u32 frames;
	b32 b_said;    // that it takes too long
};

struct player_controller_t
{
	actor_handle_t actor;       // its own (PlayerController); not of any level. ACTOR_HANDLE_NONE while no game runs
	actor_handle_t possessed;   // ACTOR_HANDLE_NONE = nobody
	actor_handle_t camera;         // the one in use
	actor_handle_t camera_default; // the one of the level
	f32 camera_view_height;        // the level's: of a camera that does not say its own
	player_camera_blend_t camera_blend;
	vec3_t camera_target;          // what was seen last, without the shake
	f32 camera_height;
	player_fade_t fade;
	player_travel_t travel;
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

/** Its actor, if there is none: from this actor asset, or an empty one if there is no asset (NAME_NONE, or it can not be read: logged). When the game
 * starts and when a level has loaded (somebody may have destroyed it). */
global_f void
PlayerControllerEnsureActor(player_controller_t *player_controller, actor_manager_t *actor_manager, name_t asset);

/** Its actor, the one with its blueprint: the same one in every level. ACTOR_HANDLE_NONE while no game runs. */
MY_GAME_API()
global_f actor_handle_t
PlayerControllerActor(player_controller_t *player_controller);

/** The player goes to another level, by its name ("city"): it is said (OnLevelAsked), and whoever hears it says when to load it (LevelLoad), so the screen may be
 * covered before. If nobody hears it, the level changes at once. False (logged) if there is no such level. Another one asked for in the middle goes in its
 * place. */
MY_GAME_API()
global_f b32
PlayerControllerGoToLevel(engine_shared_data_t *shared_data, char *level);

/** The level that was asked for is loaded now. False if none was. */
global_f b32
PlayerControllerLoadAskedLevel(engine_shared_data_t *shared_data);

/** A change of level is over: it is another one, or it could not be read and it is the one there was. */
global_f void
PlayerControllerLevelChanged(player_controller_t *player_controller);

/** Each frame of the game: it says that the level is ready once it has been drawn (OnLevelReady). */
global_f void
PlayerControllerUpdateTravel(engine_shared_data_t *shared_data, f32 dt);

/** The player is leaving the level: the keys and the mouse are nobody's until the other one is there. */
global_f b32
PlayerControllerIsLeaving(player_controller_t *player_controller);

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

/** The player sees with this camera from now on, from its start; it goes there in these seconds, 0 = at once. False (logged) if it is not an actor with
 * a Camera: the one in use stays. */
MY_GAME_API()
global_f b32
PlayerControllerSetCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, actor_handle_t camera, f32 seconds);

/** The actor of the camera in use. Never none while the game runs. */
MY_GAME_API()
global_f actor_handle_t
PlayerControllerCamera(player_controller_t *player_controller);

/** The world under this colour: amount 1 = only the colour, 0 = the world. */
MY_GAME_API()
global_f void
PlayerControllerFade(player_controller_t *player_controller, vec3_t color, f32 amount, f32 seconds);

/** At the start of a frame of the game: if there is no camera (it starts, another level, somebody destroyed it), the default one, made from what is
 * seen. */
global_f void
PlayerControllerEnsureCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, camera_t *seen);

/** At its end: the camera in use goes on, and seen is what it sees. input 0 = the keys are somebody else's. */
global_f void
PlayerControllerUpdateCamera(player_controller_t *player_controller, actor_manager_t *actor_manager, engine_config_camera_t *config, input_t *input,
                             b32 b_allow_mouse, f32 dt, camera_t *seen);

/** The game stops: no camera, no fade. The default one goes with what was born for the game. */
global_f void
PlayerControllerForgetCamera(player_controller_t *player_controller);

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
