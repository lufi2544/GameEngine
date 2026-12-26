/* date = December 26th 2026 */

/* "Camera" (in the levels: component Camera): a camera of the world. Its actor says where it looks; it, how much is seen and whether it stays there
 * or goes after the player. Nobody sees it in the game: the editor draws a mark.
 *
 * The player controller sees with ONE of them (player_controller.h) and only that one is updated. What moves it for a while (an effect, a box of a
 * blueprint, the game) is in camera_live_t, which is not saved: it is the camera's, so another camera does not have it. */

MY_ENUM()
enum enum_camera_mode : u32
{
	CameraMode_Fixed,        // it looks at its actor's place
	CameraMode_FollowPlayer, // it goes after whoever the player controller possesses; nobody: the keys move it
};

/* What is being done to it. Times in seconds. */
struct camera_live_t
{
	b32 b_begun;
	vec3_t target;          // what it looks at now, without the shake
	f32 view_height;

	// On its way to where it should be: whoever it looks at, or its own place.
	b32 b_moving;
	vec3_t move_from;
	f32 move_time;
	f32 move_seconds;
	actor_handle_t look_at; // none = nobody asked
	b32 b_home;             // it went to look at somebody from home: where it goes back to, if there is no player to follow
	vec3_t home;

	b32 b_zooming;
	f32 zoom_from;
	f32 zoom_to;            // 0 = its own
	f32 zoom_time;
	f32 zoom_seconds;
	b32 b_zoom_held;        // the zoom is somebody's: Q, E and the wheel do not change it

	f32 shake_strength;
	f32 shake_time;
	f32 shake_seconds;
};

MY_STRUCT(Component=Camera, Callbacks=(Changed))
struct camera_component_t
{
	MY_PROPERTY()
	f32 view_height;     // world units from the bottom to the top of the screen; 0 = the level's

	MY_PROPERTY()
	vec3_t offset;       // it looks this far from its place, or from whom it follows

	MY_PROPERTY()
	enum_camera_mode mode;

	MY_PROPERTY()
	f32 follow_speed;    // 0 = the one of Settings > Engine

	MY_PROPERTY()
	f32 follow_deadzone; // the same

	camera_live_t live;
};

/* What a camera needs to go on a frame. */
struct camera_frame_t
{
	actor_manager_t *actor_manager;
	actor_t *player;                // the possessed one; 0 = nobody
	f32 view_height;                // the level's
	engine_config_camera_t *config;
	input_t *input;                 // 0 = the keys and the mouse are somebody else's
	b32 b_allow_mouse;
	camera_t *seen;                 // its angles are the ones of every camera
	f32 dt;
};

/** From the start: as its component says, with nothing done to it. */
global_f void
CameraComponentBegin(camera_component_t *camera, actor_t *actor, camera_frame_t *frame);

global_f void
CameraComponentUpdate(camera_component_t *camera, actor_t *actor, camera_frame_t *frame);

/** Where the shake has it now, from its target, in world units. */
global_f vec3_t
CameraComponentShakeOffset(camera_component_t *camera, camera_t *seen);

/** 0 to 1 with a slow start and a slow end. */
global_f f32
CameraEase(f32 time, f32 seconds);

/** It trembles, and calms down in that time. 1 = a hit. Over the one there was. */
global_f void
CameraComponentShake(camera_component_t *camera, f32 strength, f32 seconds);

/** To this zoom, and it stays there. view_height 0 = its own, and the keys are the player's again. */
global_f void
CameraComponentZoomTo(camera_component_t *camera, f32 view_height, f32 seconds);

/** To this actor, and then with it, until it goes or CameraComponentReset. */
global_f void
CameraComponentLookAt(camera_component_t *camera, actor_handle_t actor, f32 seconds);

/** Back to what its component says. */
global_f void
CameraComponentReset(camera_component_t *camera, f32 seconds);
