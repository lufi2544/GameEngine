/* date = December 17th 2026 */

/** Unit vector from the target towards the eye, from the camera angles. */
internal_f vec3_t
CameraDirectionToEye(camera_t *camera)
{
	vec3_t result;
	result.x = F32Cos(camera->pitch) * F32Cos(camera->yaw);
	result.y = F32Sin(camera->pitch);
	result.z = F32Cos(camera->pitch) * F32Sin(camera->yaw);
	return result;
}

global_f vec3_t
CameraViewDirection(camera_t *camera)
{
	vec3_t result = CameraDirectionToEye(camera);
	Vec3MultiplyF32(&result, -1.0f);
	return result;
}

global_f ray_t
CameraScreenRay(camera_t *camera, s32 x, s32 y, u32 width, u32 height)
{
	// The same camera axes Mat4LookAtLH builds: forward, screen right, screen up.
	vec3_t forward = CameraViewDirection(camera);
	vec3_t right = Vec3Normalize(Vec3Cross(camera->up, forward));
	vec3_t up = Vec3Cross(forward, right);

	// Pixel centre -> -1..1 on both axes (y flipped: pixels go down, the screen up axis goes up).
	f32 ndc_x = (((f32)x + 0.5f) / (f32)width) * 2.0f - 1.0f;
	f32 ndc_y = 1.0f - (((f32)y + 0.5f) / (f32)height) * 2.0f;

	// Half of the visible area in world units: view_height tall, as wide as the window shape says.
	f32 half_height = camera->view_height * 0.5f;
	f32 half_width = half_height * (f32)width / (f32)height;

	Vec3MultiplyF32(&right, ndc_x * half_width);
	Vec3MultiplyF32(&up, ndc_y * half_height);

	ray_t result;
	result.origin = camera->position;
	Vec3Add(result.origin, right, &result.origin);
	Vec3Add(result.origin, up, &result.origin);
	result.direction = forward;
	return result;
}

global_f f32
CameraWorldUnitsPerPixel(camera_t *camera, u32 height)
{
	return camera->view_height / (f32)height;
}

global_f void
CameraUpdate(camera_t *camera)
{
	vec3_t offset = CameraDirectionToEye(camera);
	Vec3MultiplyF32(&offset, camera->distance);
	Vec3Add(camera->target, offset, &camera->position);

	camera->up = { 0.0f, 1.0f, 0.0f };
}

global_f void
CameraIsometricInit(camera_t *camera, vec3_t target)
{
	camera->target = target;
	camera->yaw = CAMERA_ISO_YAW_DEGREES * PI / 180.0f;
	camera->pitch = CAMERA_ISO_PITCH_DEGREES * PI / 180.0f;
	camera->distance = CAMERA_ISO_DISTANCE;
	camera->view_height = CAMERA_VIEW_HEIGHT_DEFAULT;
	camera->near_z = 0.1f;
	camera->far_z = 100.0f;

	CameraUpdate(camera);
}

global_f void
CameraGroundAxes(camera_t *camera, vec3_t *out_right, vec3_t *out_forward)
{
	/* The screen directions flattened on the ground (y = 0), so panning never changes the height:
	 * forward = from the eye towards the target, without the vertical part.
	 * right   = perpendicular to forward on the ground, same convention Mat4LookAtLH uses for the screen x axis. */
	vec3_t to_eye = CameraDirectionToEye(camera);
	*out_forward = Vec3Normalize({ -to_eye.x, 0.0f, -to_eye.z });
	vec3_t world_up = { 0.0f, 1.0f, 0.0f };
	*out_right = Vec3Normalize(Vec3Cross(world_up, *out_forward));
}

global_f void
CameraFollow(camera_t *camera, engine_config_camera_t *config, vec3_t point, f32 dt)
{
	// On the ground: a jump does not move the camera.
	f32 dx = point.x - camera->target.x;
	f32 dz = point.z - camera->target.z;
	f32 distance = F32Sqrt(dx * dx + dz * dz);
	f32 deadzone = config->follow_deadzone * camera->view_height;
	if(distance <= deadzone)
	{
		return;
	}
	// Where the target should be for point to be at the edge, and a part of the way there each frame: fast when far, it slows
	// down as it arrives, and never goes past.
	f32 outside = (distance - deadzone) / distance;
	f32 amount = config->follow_speed * dt;
	amount = (amount < 1.0f) ? amount : 1.0f;
	camera->target.x += dx * outside * amount;
	camera->target.z += dz * outside * amount;
	CameraUpdate(camera);
}

global_f void
CameraPan(camera_t *camera, f32 right, f32 forward)
{
	vec3_t ground_right;
	vec3_t ground_forward;
	CameraGroundAxes(camera, &ground_right, &ground_forward);

	Vec3MultiplyF32(&ground_forward, forward);
	Vec3MultiplyF32(&ground_right, right);

	Vec3Add(camera->target, ground_forward, &camera->target);
	Vec3Add(camera->target, ground_right, &camera->target);

	CameraUpdate(camera);
}

global_f void
CameraZoom(camera_t *camera, engine_config_camera_t *config, f32 factor)
{
	f32 view_height = camera->view_height * factor;
	if(view_height < config->view_height_min)
	{
		view_height = config->view_height_min;
	}
	if(view_height > config->view_height_max)
	{
		view_height = config->view_height_max;
	}

	camera->view_height = view_height;
}

global_f f32
CameraBillboardWidth(camera_t *camera, f32 height, u32 texture_width, u32 texture_height)
{
	f32 on_screen_height = height * F32Cos(camera->pitch);
	return on_screen_height * (f32)texture_width / (f32)texture_height;
}

global_f billboard_quad_t
CameraComputeBillboard(camera_t *camera, vec3_t feet, f32 width, f32 height, f32 depth_bias)
{
	// Same screen right as CameraPan: horizontal and perpendicular to the view, so the quad faces the camera.
	vec3_t to_eye = CameraDirectionToEye(camera);
	vec3_t ground_forward = Vec3Normalize({ -to_eye.x, 0.0f, -to_eye.z });
	vec3_t world_up = { 0.0f, 1.0f, 0.0f };
	vec3_t right = Vec3Normalize(Vec3Cross(world_up, ground_forward));

	vec3_t bias = to_eye;
	Vec3MultiplyF32(&bias, depth_bias);
	vec3_t base = feet;
	Vec3Add(base, bias, &base);

	vec3_t half_right = right;
	Vec3MultiplyF32(&half_right, width * 0.5f);
	vec3_t up = world_up;
	Vec3MultiplyF32(&up, height);

	vec3_t bottom_left = Vec3Sub(base, half_right);
	vec3_t bottom_right;
	Vec3Add(base, half_right, &bottom_right);

	billboard_quad_t result;
	result.corners[enum_billboard_corner_bottom_left] = bottom_left;
	result.corners[enum_billboard_corner_bottom_right] = bottom_right;
	Vec3Add(bottom_left, up, &result.corners[enum_billboard_corner_top_left]);
	Vec3Add(bottom_right, up, &result.corners[enum_billboard_corner_top_right]);
	return result;
}

global_f void
CameraWorldToScreen(camera_t *camera, vec3_t point, u32 width, u32 height, f32 *out_x, f32 *out_y)
{
	// The same axes as CameraScreenRay, the other way round.
	vec3_t forward = CameraViewDirection(camera);
	vec3_t right = Vec3Normalize(Vec3Cross(camera->up, forward));
	vec3_t up = Vec3Cross(forward, right);
	vec3_t from_eye = { point.x - camera->position.x, point.y - camera->position.y, point.z - camera->position.z };
	f32 half_height = camera->view_height * 0.5f;
	f32 half_width = half_height * (f32)width / (f32)height;
	f32 ndc_x = (from_eye.x * right.x + from_eye.y * right.y + from_eye.z * right.z) / half_width;
	f32 ndc_y = (from_eye.x * up.x + from_eye.y * up.y + from_eye.z * up.z) / half_height;
	*out_x = (ndc_x + 1.0f) * 0.5f * (f32)width;
	*out_y = (1.0f - ndc_y) * 0.5f * (f32)height;
}

global_f void
CameraComputeViewProjection(camera_t *camera, f32 aspect, mat4_t *out)
{
	mat4_t view;
	Mat4LookAtLH(&view, camera->position, camera->target, camera->up);

	// The visible area keeps the zoom height and follows the window shape in width, so nothing gets stretched.
	mat4_t projection;
	Mat4OrthographicLH(&projection, camera->view_height * aspect, camera->view_height, camera->near_z, camera->far_z);

	// Column major: projection * view (the view is applied first).
	Mat4Mul(out, &projection, &view);
}

global_f void
CameraComputeReflectedViewProjection(camera_t *camera, f32 aspect, mat4_t *out)
{
	mat4_t view_projection;
	CameraComputeViewProjection(camera, aspect, &view_projection);

	mat4_t mirror; // the identity
	mirror.d[5] = -1.0f; // y -> -y
	Mat4Mul(out, &view_projection, &mirror);
}

global_f camera_t
CameraReflected(camera_t *camera)
{
	camera_t result = *camera;
	result.target.y = -camera->target.y;
	result.pitch = -camera->pitch;
	CameraUpdate(&result);
	return result;
}

global_f void
CameraControlUpdate(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt)
{
	CameraControlUpdateWithMouse(camera, config, input, dt, true);
}

global_f void
CameraControlUpdateWithMouse(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt, b32 b_allow_mouse)
{
	f32 right = 0.0f;
	f32 forward = 0.0f;
	
	if(InputIsKeyPressed(input, InputKey_D) || InputIsKeyPressed(input, InputKey_Right))
	{
		right += 1.0f;
	}
	if(InputIsKeyPressed(input, InputKey_A) || InputIsKeyPressed(input, InputKey_Left))
	{
		right -= 1.0f;
	}
	if(InputIsKeyPressed(input, InputKey_W) || InputIsKeyPressed(input, InputKey_Up))
	{
		forward += 1.0f;
	}
	if(InputIsKeyPressed(input, InputKey_S) || InputIsKeyPressed(input, InputKey_Down))
	{
		forward -= 1.0f;
	}
	
	f32 pan = config->pan_speed * camera->view_height * dt;
	CameraPan(camera, right * pan, forward * pan);
	CameraControlZoomUpdate(camera, config, input, dt, b_allow_mouse);
}

global_f void
CameraControlZoomUpdate(camera_t *camera, engine_config_camera_t *config, input_t *input, f32 dt, b32 b_allow_mouse)
{
	if(InputIsKeyPressed(input, InputKey_Q))
	{
		CameraZoom(camera, config, 1.0f + config->zoom_speed * dt);
	}
	if(InputIsKeyPressed(input, InputKey_E))
	{
		CameraZoom(camera, config, 1.0f / (1.0f + config->zoom_speed * dt));
	}

	if(b_allow_mouse)
	{
		f32 wheel = input->mouse.wheel;
		if(wheel != 0.0f)
		{
			// Wheel away from the user = closer. Clamped so a fast flick does not flip or jump the zoom.
			f32 factor = 1.0f - config->wheel_zoom * wheel;
			if(factor < 0.5f)
			{
				factor = 0.5f;
			}
			if(factor > 1.5f)
			{
				factor = 1.5f;
			}
			CameraZoom(camera, config, factor);
		}
	}
}
