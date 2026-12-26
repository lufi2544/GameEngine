/* date = December 26th 2026 */
#pragma once

/* A camera effect (asset CameraEffect): something the camera does, a shake, a zoom, a fade. What it does is said by its blueprint, that hears OnCameraEffect
 * (camera_function_library.h); the asset, how much. The game sees it: from C++ it makes one with OBJECT_CREATE, changes its members and applies it. */

#define CAMERA_EFFECT_INPUTS_MAX 8

MY_STRUCT(DataAsset=CameraEffect)
struct camera_effect_t
{
	MY_PROPERTY()
	soft_asset_t blueprint;

	MY_PROPERTY(Input)
	f32 strength;

	MY_PROPERTY(Input)
	f32 seconds;

	MY_PROPERTY()
	object_input_t inputs[CAMERA_EFFECT_INPUTS_MAX]; // what this one says of the Inputs of its blueprint
};
