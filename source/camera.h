/* date = January 31st 2026 6:49 pm */

/* Isometric game camera: fixed angles, orthographic projection.
 *
 * Orthographic = no perspective: things do not get smaller with distance, parallel lines stay parallel.
 * That is the classic isometric look, and it keeps every tile of the grid the same size on screen,
 * which makes a tactical map easy to read.
 *
 * The camera orbits a point on the ground (target) from a fixed direction (yaw, pitch). Moving the camera
 * means moving that target; zooming means changing how many world units fit in the screen (view_height). */

#define CAMERA_ISO_YAW_DEGREES      45.0f
#define CAMERA_ISO_PITCH_DEGREES    30.0f
#define CAMERA_ISO_DISTANCE         50.0f  // in ortho it only places the eye far enough to not clip the scene

struct engine_config_camera_t; // engine_config.h

/* The defaults of the camera's settings (engine_config_camera_t, Settings > Engine): the functions that move it take them. */
#define CAMERA_VIEW_HEIGHT_DEFAULT  30.0f  // world units visible from the bottom to the top of the screen
#define CAMERA_VIEW_HEIGHT_MIN      6.0f
#define CAMERA_VIEW_HEIGHT_MAX      60.0f
#define CAMERA_PAN_SPEED  0.6f // screen heights per second, so panning feels the same at every zoom
#define CAMERA_ZOOM_SPEED 1.5f // relative zoom change per second (compounded: about x4.5 per second when held)
#define CAMERA_WHEEL_ZOOM 0.1f // relative zoom change per notch of the mouse wheel
#define CAMERA_FOLLOW_SPEED    6.0f // of what is left to the edge of the dead zone, per second (CameraFollow)
#define CAMERA_FOLLOW_DEADZONE 0.2f // of the view height: how far from the centre the point followed may go before it moves

/* Level files save only target and view_height (MY_PROPERTY): the angles are the fixed isometric ones and the rest is
 * derived by CameraUpdate. */
MY_STRUCT()
struct camera_t
{
	// State, written by the engine thread only.
	MY_PROPERTY()
	vec3_t target;      // point on the ground at the centre of the screen
	f32 yaw;            // radians, rotation around the vertical axis
	f32 pitch;          // radians, elevation over the ground
	f32 distance;
	MY_PROPERTY()
	f32 view_height;    // zoom: world units from the bottom to the top of the screen
	f32 near_z;
	f32 far_z;

	// Derived from the state by CameraUpdate.
	vec3_t position;    // the eye
	vec3_t up;
};

/** Default isometric camera looking at target. */
global_f void
CameraIsometricInit(camera_t *camera, vec3_t target);

/** Recomputes the eye position from target + angles. Call after changing the state. */
global_f void
CameraUpdate(camera_t *camera);

/** Moves the camera over the ground, in world units, along the screen directions:
 * right > 0 moves the view to the right, forward > 0 moves the view "up" the screen. */
global_f void
CameraPan(camera_t *camera, f32 right, f32 forward);

/** The screen's right and up flattened on the ground (y = 0), unit: what panning moves along, and what "up the screen" is for
 * whoever walks on the ground. */
global_f void
CameraGroundAxes(camera_t *camera, vec3_t *out_right, vec3_t *out_forward);

/** The camera follows something that moves: while point is near the centre (follow_deadzone, on the ground) nothing
 * changes; further, the target goes smoothly (follow_speed) until point is at the edge of that zone again. Standing
 * still, the camera never moves. */
global_f void
CameraFollow(camera_t *camera, engine_config_camera_t *config, vec3_t point, f32 dt);

/** Unit vector the camera looks along (from the eye towards the target). In an orthographic camera every pixel looks
 * along this same direction. */
global_f vec3_t
CameraViewDirection(camera_t *camera);

/* A ray: the points origin + t * direction, t >= 0. direction is unit length. */
struct ray_t
{
	vec3_t origin;
	vec3_t direction;
};

/** The ray through the centre of pixel (x, y) of a width x height drawing area (origin top left, y down): what the
 * mouse points at. Orthographic: every ray goes along the view direction, only the start moves with the pixel (it
 * starts on the plane of the eye, so everything visible is in front of it). */
global_f ray_t
CameraScreenRay(camera_t *camera, s32 x, s32 y, u32 width, u32 height);

/** Where a point of the world is on a width x height drawing area, in pixels (origin top left, y down): the inverse of
 * CameraScreenRay. Orthographic: how far it is does not change where it is. */
global_f void
CameraWorldToScreen(camera_t *camera, vec3_t point, u32 width, u32 height, f32 *out_x, f32 *out_y);

/** World units covered by one pixel of a drawing area `height` pixels tall (to size things in pixels: gizmo lines). */
global_f f32
CameraWorldUnitsPerPixel(camera_t *camera, u32 height);

/** Multiplies the zoom (view_height) by factor: > 1 shows more of the world, < 1 gets closer. Clamped to the least and the most of
 * the settings. */
global_f void
CameraZoom(camera_t *camera, engine_config_camera_t *config, f32 factor);

/** The camera controls, the same in the game and the editor: WASD / arrows move over the map, Q / E and the mouse
 * wheel zoom out / in, from this frame's input. */
global_f void
CameraControlUpdate(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt);

/** Same keyboard controls as CameraControlUpdate, with mouse-wheel zoom optionally disabled when the UI owns the
 * pointer. */
global_f void
CameraControlUpdateWithMouse(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt, b32 b_allow_mouse);

/** Only the zoom of the controls (Q / E, and the wheel if b_allow_mouse): while the camera follows somebody, WASD is theirs. */
global_f void
CameraControlZoomUpdate(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt, b32 b_allow_mouse);

/** World -> clip space matrix (projection * view) for a screen with this aspect (width / height). */
global_f void
CameraComputeViewProjection(camera_t *camera, f32 aspect, mat4_t *out);

/* The mirror: the ground, the plane y = 0. What is seen in it at a pixel is the world upside down (y -> -y) at that same
 * pixel, so the reflection is the scene drawn once more with this matrix, and a puddle reads it at its own pixel. */
global_f void
CameraComputeReflectedViewProjection(camera_t *camera, f32 aspect, mat4_t *out);

/** The eye the mirror sees with: as far under the ground as the camera is over it. Where things look at the camera, or are
 * moved towards it, in the reflection it is this one. */
global_f camera_t
CameraReflected(camera_t *camera);

/* Billboard: the quad a 2D sprite is drawn on in the 3D world.
 * It stands vertical on the ground and only turns around the vertical axis to face the camera (yaw), it never
 * leans back with the camera pitch. Standing up keeps its depth honest: the feet are at the depth of the tile
 * they stand on and the head is at head height, so walls and crates hide it (and it hides them) correctly. */
enum enum_billboard_corner
{
	enum_billboard_corner_top_left,
	enum_billboard_corner_top_right,
	enum_billboard_corner_bottom_left,
	enum_billboard_corner_bottom_right,

	enum_billboard_corner_num
};

struct billboard_quad_t
{
	vec3_t corners[enum_billboard_corner_num]; // in this order they form a triangle strip
};

/** Width that makes the texels of a width x height texture look square on screen for a billboard of world height
 * `height`: seen from above, a vertical quad looks shorter (by cos(pitch)), so it is made narrower to match. */
global_f f32
CameraBillboardWidth(camera_t *camera, f32 height, u32 texture_width, u32 texture_height);

/** Corners of a billboard standing on `feet` (bottom centre of the sprite).
 * depth_bias: world units the quad is moved towards the camera. In an orthographic camera that does not move it
 * on screen, it only wins depth ties, so the feet do not flicker against the floor they stand on. */
global_f billboard_quad_t
CameraComputeBillboard(camera_t *camera, vec3_t feet, f32 width, f32 height, f32 depth_bias);
