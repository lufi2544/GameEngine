/* camera.h: isometric orthographic camera. Points are projected with the camera matrix and checked in
 * clip space: x and y from -1 (left / bottom of the screen) to 1 (right / top), z from 0 (near) to 1 (far). */

TEST_SUITE_BEGIN("camera");

/* The settings of the camera with their defaults. */
static engine_config_camera_t*
TestsCameraConfig()
{
	static engine_config_camera_t config;
	config = {};
	config.view_height_default = CAMERA_VIEW_HEIGHT_DEFAULT;
	config.view_height_min = CAMERA_VIEW_HEIGHT_MIN;
	config.view_height_max = CAMERA_VIEW_HEIGHT_MAX;
	config.pan_speed = CAMERA_PAN_SPEED;
	config.zoom_speed = CAMERA_ZOOM_SPEED;
	config.wheel_zoom = CAMERA_WHEEL_ZOOM;
	config.follow_speed = CAMERA_FOLLOW_SPEED;
	config.follow_deadzone = CAMERA_FOLLOW_DEADZONE;
	return &config;
}

static vec3_t
TestsCameraProject(camera_t *camera, f32 aspect, vec3_t point)
{
	mat4_t view_projection;
	CameraComputeViewProjection(camera, aspect, &view_projection);
	return TestsTransformPoint(&view_projection, point);
}

TEST_CASE("the target is at the centre of the screen and inside the depth range")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 3.0f, 0.0f, -2.0f });

	vec3_t p = TestsCameraProject(&camera, 16.0f / 9.0f, camera.target);
	CHECK(p.x == doctest::Approx(0.0f).epsilon(1e-4));
	CHECK(p.y == doctest::Approx(0.0f).epsilon(1e-4));
	CHECK(p.z > 0.0f);
	CHECK(p.z < 1.0f);
}

TEST_CASE("isometric: the two ground axes look symmetric on screen")
{
	// With yaw 45 the world X and Z axes go to opposite sides of the screen at the same height,
	// so a square tile is drawn as a symmetric diamond.
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	vec3_t x_axis = TestsCameraProject(&camera, 1.0f, { 1.0f, 0.0f, 0.0f });
	vec3_t z_axis = TestsCameraProject(&camera, 1.0f, { 0.0f, 0.0f, 1.0f });

	CHECK(x_axis.x == doctest::Approx(-z_axis.x).epsilon(1e-4));
	CHECK(x_axis.y == doctest::Approx(z_axis.y).epsilon(1e-4));
	CHECK(x_axis.x != doctest::Approx(0.0f));
}

TEST_CASE("up in the world is up on the screen")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	vec3_t ground = TestsCameraProject(&camera, 1.0f, { 0.0f, 0.0f, 0.0f });
	vec3_t above = TestsCameraProject(&camera, 1.0f, { 0.0f, 1.0f, 0.0f });

	CHECK(above.y > ground.y);
	CHECK(above.x == doctest::Approx(ground.x).epsilon(1e-4));
}

TEST_CASE("orthographic: size on screen does not depend on the distance to the camera")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	// The same 1 unit tall segment, near the target and 10 units further away along the view direction.
	vec3_t to_eye = Vec3Normalize(Vec3Sub(camera.position, camera.target));
	vec3_t far_offset = to_eye;
	Vec3MultiplyF32(&far_offset, -10.0f);

	vec3_t near_bottom = TestsCameraProject(&camera, 1.0f, { 0.0f, 0.0f, 0.0f });
	vec3_t near_top = TestsCameraProject(&camera, 1.0f, { 0.0f, 1.0f, 0.0f });
	vec3_t far_bottom = TestsCameraProject(&camera, 1.0f, far_offset);
	vec3_t far_top = TestsCameraProject(&camera, 1.0f, { far_offset.x, far_offset.y + 1.0f, far_offset.z });

	CHECK((near_top.y - near_bottom.y) == doctest::Approx(far_top.y - far_bottom.y).epsilon(1e-4));
}

TEST_CASE("view_height: half the height shows everything twice as big")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	vec3_t before = TestsCameraProject(&camera, 1.0f, { 0.0f, 1.0f, 0.0f });

	CameraZoom(&camera, TestsCameraConfig(), 0.5f);
	vec3_t after = TestsCameraProject(&camera, 1.0f, { 0.0f, 1.0f, 0.0f });

	CHECK(after.y == doctest::Approx(before.y * 2.0f).epsilon(1e-4));
}

TEST_CASE("zoom is clamped to its limits")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	CameraZoom(&camera, TestsCameraConfig(), 1000.0f);
	CHECK_EQ(camera.view_height, doctest::Approx(CAMERA_VIEW_HEIGHT_MAX));

	CameraZoom(&camera, TestsCameraConfig(), 0.0001f);
	CHECK_EQ(camera.view_height, doctest::Approx(CAMERA_VIEW_HEIGHT_MIN));
}

TEST_CASE("panning right moves the old centre to the left of the screen, at the same height")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	vec3_t old_centre = camera.target;

	CameraPan(&camera, 2.0f, 0.0f);
	vec3_t p = TestsCameraProject(&camera, 1.0f, old_centre);

	CHECK(p.x < 0.0f);
	CHECK(p.y == doctest::Approx(0.0f).epsilon(1e-4));
}

TEST_CASE("panning forward moves the old centre down the screen, straight down")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	vec3_t old_centre = camera.target;

	CameraPan(&camera, 0.0f, 2.0f);
	vec3_t p = TestsCameraProject(&camera, 1.0f, old_centre);

	CHECK(p.y < 0.0f);
	CHECK(p.x == doctest::Approx(0.0f).epsilon(1e-4));
}

TEST_CASE("panning stays on the ground and keeps the camera angles")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	vec3_t to_eye_before = Vec3Sub(camera.position, camera.target);

	for(u32 step = 0;
		step < 50;
		++step)
	{
		CameraPan(&camera, 0.37f, -0.81f);
	}

	vec3_t to_eye_after = Vec3Sub(camera.position, camera.target);
	CHECK_EQ(camera.target.y, doctest::Approx(0.0f));
	CHECK_VEC3(to_eye_after, to_eye_before.x, to_eye_before.y, to_eye_before.z);
}

TEST_CASE("the frame data keeps its own copy of the camera")
{
	camera_t engine_camera = {};
	CameraIsometricInit(&engine_camera, { 0.0f, 0.0f, 0.0f });

	static frame_data_t frame = {};
	frame.camera = engine_camera;

	// The engine keeps moving its camera for the next frame; the copy being drawn must not change.
	CameraPan(&engine_camera, 5.0f, 5.0f);
	CameraZoom(&engine_camera, TestsCameraConfig(), 0.5f);

	CHECK_VEC3(frame.camera.target, 0.0f, 0.0f, 0.0f);
	CHECK_EQ(frame.camera.view_height, doctest::Approx(CAMERA_VIEW_HEIGHT_DEFAULT));
}

/* Billboards. Checked on screen (clip space) because that is what matters for a sprite: upright, facing the
 * camera, not mirrored, feet on their tile and square texels. Aspect 1 so clip x and y use the same scale. */

struct tests_billboard_screen_t
{
	vec3_t corners[enum_billboard_corner_num];
};

static tests_billboard_screen_t
TestsBillboardOnScreen(camera_t *camera, vec3_t feet, f32 width, f32 height, f32 depth_bias)
{
	billboard_quad_t quad = CameraComputeBillboard(camera, feet, width, height, depth_bias);

	tests_billboard_screen_t result;
	for(u32 corner = 0;
		corner < enum_billboard_corner_num;
		++corner)
	{
		result.corners[corner] = TestsCameraProject(camera, 1.0f, quad.corners[corner]);
	}
	return result;
}

TEST_CASE("billboard: stands vertical on its feet in the world")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	vec3_t feet = { 2.5f, 0.0f, -1.5f };
	billboard_quad_t quad = CameraComputeBillboard(&camera, feet, 0.8f, 1.8f, 0.0f);

	vec3_t bottom_left = quad.corners[enum_billboard_corner_bottom_left];
	vec3_t bottom_right = quad.corners[enum_billboard_corner_bottom_right];
	vec3_t top_left = quad.corners[enum_billboard_corner_top_left];
	vec3_t top_right = quad.corners[enum_billboard_corner_top_right];

	// Bottom edge on the ground, centred on the feet.
	CHECK_EQ(bottom_left.y, doctest::Approx(0.0f));
	CHECK_EQ(bottom_right.y, doctest::Approx(0.0f));
	CHECK_VEC3(Vec3Sub(bottom_left, Vec3Sub(feet, Vec3Sub(bottom_right, feet))), 0.0f, 0.0f, 0.0f);

	// Each top corner straight above its bottom corner, at the full height.
	CHECK_VEC3(Vec3Sub(top_left, bottom_left), 0.0f, 1.8f, 0.0f);
	CHECK_VEC3(Vec3Sub(top_right, bottom_right), 0.0f, 1.8f, 0.0f);

	// Width in the world.
	vec3_t bottom_edge = Vec3Sub(bottom_right, bottom_left);
	CHECK_EQ(F32Sqrt(Vec3Dot(bottom_edge, bottom_edge)), doctest::Approx(0.8f));
}

TEST_CASE("billboard: faces the camera, upright and not mirrored on screen")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	tests_billboard_screen_t screen = TestsBillboardOnScreen(&camera, { 1.5f, 0.0f, 0.5f }, 0.8f, 1.8f, 0.0f);
	vec3_t top_left = screen.corners[enum_billboard_corner_top_left];
	vec3_t top_right = screen.corners[enum_billboard_corner_top_right];
	vec3_t bottom_left = screen.corners[enum_billboard_corner_bottom_left];
	vec3_t bottom_right = screen.corners[enum_billboard_corner_bottom_right];

	// Edges aligned with the screen: a rectangle, not a parallelogram (it is turned fully towards the camera).
	CHECK_EQ(bottom_left.y, doctest::Approx(bottom_right.y).epsilon(1e-4));
	CHECK_EQ(top_left.y, doctest::Approx(top_right.y).epsilon(1e-4));
	CHECK_EQ(top_left.x, doctest::Approx(bottom_left.x).epsilon(1e-4));
	CHECK_EQ(top_right.x, doctest::Approx(bottom_right.x).epsilon(1e-4));

	// Left on the left and top on top, so the texture is not mirrored or upside down.
	CHECK(bottom_left.x < bottom_right.x);
	CHECK(top_left.y > bottom_left.y);

	// Facing the camera: both bottom corners at the same depth (seen edge on it would be a line in depth).
	CHECK_EQ(bottom_left.z, doctest::Approx(bottom_right.z).epsilon(1e-4));
}

TEST_CASE("billboard: still faces the camera with another yaw")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	camera.yaw = 0.3f;
	CameraUpdate(&camera);

	tests_billboard_screen_t screen = TestsBillboardOnScreen(&camera, { -2.0f, 0.0f, 3.0f }, 0.8f, 1.8f, 0.0f);
	vec3_t top_left = screen.corners[enum_billboard_corner_top_left];
	vec3_t bottom_left = screen.corners[enum_billboard_corner_bottom_left];
	vec3_t bottom_right = screen.corners[enum_billboard_corner_bottom_right];

	CHECK_EQ(bottom_left.y, doctest::Approx(bottom_right.y).epsilon(1e-4));
	CHECK_EQ(top_left.x, doctest::Approx(bottom_left.x).epsilon(1e-4));
	CHECK(bottom_left.x < bottom_right.x);
}

TEST_CASE("billboard: the feet are drawn where their tile is")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	vec3_t feet = { 0.5f, 0.0f, 3.5f };
	tests_billboard_screen_t screen = TestsBillboardOnScreen(&camera, feet, 0.8f, 1.8f, 0.0f);
	vec3_t tile_centre = TestsCameraProject(&camera, 1.0f, feet);

	vec3_t bottom_left = screen.corners[enum_billboard_corner_bottom_left];
	vec3_t bottom_right = screen.corners[enum_billboard_corner_bottom_right];
	CHECK_EQ((bottom_left.x + bottom_right.x) * 0.5f, doctest::Approx(tile_centre.x).epsilon(1e-4));
	CHECK_EQ(bottom_left.y, doctest::Approx(tile_centre.y).epsilon(1e-4));
}

TEST_CASE("billboard: the depth bias brings it closer without moving it on screen")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	vec3_t feet = { 0.5f, 0.0f, -1.5f };
	tests_billboard_screen_t no_bias = TestsBillboardOnScreen(&camera, feet, 0.8f, 1.8f, 0.0f);
	tests_billboard_screen_t bias = TestsBillboardOnScreen(&camera, feet, 0.8f, 1.8f, 0.05f);

	for(u32 corner = 0;
		corner < enum_billboard_corner_num;
		++corner)
	{
		CHECK_EQ(bias.corners[corner].x, doctest::Approx(no_bias.corners[corner].x).epsilon(1e-4));
		CHECK_EQ(bias.corners[corner].y, doctest::Approx(no_bias.corners[corner].y).epsilon(1e-4));
		CHECK(bias.corners[corner].z < no_bias.corners[corner].z); // smaller depth = closer to the camera
	}
}

TEST_CASE("billboard: the width keeps the texels square on screen")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });

	// A 32 x 64 sprite must look twice as tall as wide on screen, whatever the camera pitch does to its height.
	f32 height = 1.8f;
	f32 width = CameraBillboardWidth(&camera, height, 32, 64);
	tests_billboard_screen_t screen = TestsBillboardOnScreen(&camera, { 0.0f, 0.0f, 0.0f }, width, height, 0.0f);

	vec3_t top_left = screen.corners[enum_billboard_corner_top_left];
	vec3_t bottom_left = screen.corners[enum_billboard_corner_bottom_left];
	vec3_t bottom_right = screen.corners[enum_billboard_corner_bottom_right];
	f32 screen_width = bottom_right.x - bottom_left.x;
	f32 screen_height = top_left.y - bottom_left.y;
	CHECK_EQ(screen_height / screen_width, doctest::Approx(2.0f).epsilon(1e-4));

	// And it is narrower than the plain texture aspect, because seen from above the quad looks shorter.
	CHECK(width < height * 0.5f);
}

/////////////
/// Controls (CameraControlUpdate: keys and wheel, the same in the game and the editor)

TEST_CASE("controls: W pans forward, D right, at CAMERA_PAN_SPEED screen heights per second")
{
	InputReleaseAll();
	InputBeginFrame();
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	camera_t expected = camera;

	SetKeyState(InputKey_W, true);
	SetKeyState(InputKey_D, true);
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.5f);
	f32 pan = CAMERA_PAN_SPEED * expected.view_height * 0.5f;
	CameraPan(&expected, pan, pan);
	CHECK_VEC3(camera.target, expected.target.x, expected.target.y, expected.target.z);
	CHECK_EQ(camera.view_height, expected.view_height);

	// Nothing pressed: nothing moves.
	InputReleaseAll();
	InputBeginFrame();
	vec3_t before = camera.target;
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.5f);
	CHECK_VEC3(camera.target, before.x, before.y, before.z);
}

TEST_CASE("controls: Q zooms out, E in, the wheel away from the user zooms in")
{
	InputReleaseAll();
	InputBeginFrame();
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	f32 start = camera.view_height;

	SetKeyState(InputKey_Q, true);
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.1f);
	CHECK(camera.view_height > start);
	SetKeyState(InputKey_Q, false);

	f32 zoomed_out = camera.view_height;
	SetKeyState(InputKey_E, true);
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.1f);
	CHECK(camera.view_height < zoomed_out);
	SetKeyState(InputKey_E, false);

	InputBeginFrame();
	f32 before_wheel = camera.view_height;
	AddMouseWheel(1.0f);
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.1f);
	CHECK(camera.view_height == doctest::Approx(before_wheel * (1.0f - CAMERA_WHEEL_ZOOM)));

	// The wheel is per frame: the next frame does not zoom again.
	InputBeginFrame();
	f32 after_wheel = camera.view_height;
	CameraControlUpdate(&camera, TestsCameraConfig(), &g_input, 0.1f);
	CHECK_EQ(camera.view_height, after_wheel);
	InputReleaseAll();
	InputBeginFrame();
}

TEST_CASE("controls: the speeds and the least and the most zoom are the ones of the settings")
{
	InputReleaseAll();
	InputBeginFrame();
	engine_config_camera_t *config = TestsCameraConfig();
	config->pan_speed = 2.0f;
	config->view_height_min = 20.0f;
	config->view_height_max = 40.0f;
	camera_t camera = {};
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	camera_t expected = camera;

	SetKeyState(InputKey_W, true);
	CameraControlUpdate(&camera, config, &g_input, 0.5f);
	CameraPan(&expected, 0.0f, 2.0f * expected.view_height * 0.5f);
	CHECK_VEC3(camera.target, expected.target.x, expected.target.y, expected.target.z);

	CameraZoom(&camera, config, 0.01f);
	CHECK_EQ(camera.view_height, 20.0f);
	CameraZoom(&camera, config, 100.0f);
	CHECK_EQ(camera.view_height, 40.0f);
	InputReleaseAll();
	InputBeginFrame();
}

TEST_CASE("reflection: what is in the mirror is the world upside down, at the same pixel")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 2.0f, 0.0f, -3.0f });
	f32 aspect = 16.0f / 9.0f;
	mat4_t reflected;
	CameraComputeReflectedViewProjection(&camera, aspect, &reflected);

	// The ground is where it was: a puddle reads the reflection at its own pixel.
	vec3_t on_ground = { 4.0f, 0.0f, 1.5f };
	vec3_t expected = TestsCameraProject(&camera, aspect, on_ground);
	CHECK_VEC3(TestsTransformPoint(&reflected, on_ground), expected.x, expected.y, expected.z);

	// A lamp is seen as far under the ground as it is over it.
	vec3_t lamp = { 4.0f, 2.0f, 1.5f };
	vec3_t under = { 4.0f, -2.0f, 1.5f };
	expected = TestsCameraProject(&camera, aspect, under);
	CHECK_VEC3(TestsTransformPoint(&reflected, lamp), expected.x, expected.y, expected.z);

	// Of two things on the same line of sight of the mirror, the nearest to the water hides the other.
	camera_t mirror = CameraReflected(&camera);
	vec3_t away = CameraViewDirection(&mirror);
	vec3_t near_water;
	vec3_t further;
	Vec3Add(on_ground, away, &near_water);
	Vec3Add(near_water, away, &further);
	CHECK(near_water.y > 0.0f);
	vec3_t near_seen = TestsTransformPoint(&reflected, near_water);
	vec3_t further_seen = TestsTransformPoint(&reflected, further);
	CHECK(near_seen.x == doctest::Approx(further_seen.x).epsilon(1e-3));
	CHECK(near_seen.y == doctest::Approx(further_seen.y).epsilon(1e-3));
	CHECK(near_seen.z < further_seen.z);
}

TEST_CASE("reflection: the eye of the mirror is under the ground, as far as the camera is over it")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, { 2.0f, 1.0f, -3.0f });
	camera_t mirror = CameraReflected(&camera);

	CHECK_VEC3(mirror.position, camera.position.x, -camera.position.y, camera.position.z);
	vec3_t forward = CameraViewDirection(&camera);
	vec3_t mirror_forward = CameraViewDirection(&mirror);
	CHECK_VEC3(mirror_forward, forward.x, -forward.y, forward.z);
}

TEST_CASE("following: near the centre the camera does not move; further, it goes until the point is at the edge again")
{
	camera_t camera = {};
	CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
	camera.view_height = 30.0f; // the dead zone: 6 units around the target
	CameraFollow(&camera, TestsCameraConfig(), vec3_t{ 3.0f, 1.0f, -4.0f }, 0.05f); // 5 away: inside
	CHECK_EQ(camera.target.x, 0.0f);
	CHECK_EQ(camera.target.z, 0.0f);

	CameraFollow(&camera, TestsCameraConfig(), vec3_t{ 16.0f, 0.0f, 0.0f }, 0.05f); // 10 outside: 6 per second of it, 0.3 this frame
	CHECK(camera.target.x == doctest::Approx(3.0f));
	CHECK_EQ(camera.target.y, 0.0f); // on the ground
	CameraFollow(&camera, TestsCameraConfig(), vec3_t{ 16.0f, 0.0f, 0.0f }, 1.0f);  // a long frame: never past the edge
	CHECK(camera.target.x == doctest::Approx(10.0f));
	CameraFollow(&camera, TestsCameraConfig(), vec3_t{ 16.0f, 0.0f, 0.0f }, 1.0f);  // at the edge: still
	CHECK(camera.target.x == doctest::Approx(10.0f));
}

TEST_SUITE_END();
