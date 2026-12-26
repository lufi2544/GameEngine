/* date = December 26th 2026 */
#pragma once

/* The camera, for the blueprints: from any of them, and there is nobody to pick, because the player has one camera (player_controller.h). The ones
 * that ask for a Camera are about that actor: in the blueprint of an effect it is the camera itself.
 *
 * An effect is an asset CameraEffect (camera_effect.h) whose blueprint hears OnCameraEffect: it runs on the camera in use. What it leaves (a zoom, who it looks at) stays until another one changes
 * it, CameraReset, or another camera. */

/* The player sees with this camera from now on: change it, switch to another view. It goes there in these seconds, 0 at once. If there is none, the one
 * in use stays. */
MY_FUNCTION(Latent, Category=Camera, Title="Set the camera")
global_f b32
CameraSet(blueprint_call_t *call, actor_handle_t camera, f32 seconds);

/* The camera the player sees with now: for the boxes that ask for one. */
MY_FUNCTION(Category=Camera, Title="The player's camera")
global_f actor_handle_t
CameraOfPlayer(engine_shared_data_t *shared_data);

/* The effect begins, in the camera that the player sees with. The effect has what whoever applied it said: its strength, its seconds. */
MY_FUNCTION(Event, DataAsset=CameraEffect, Category=Camera, Title="When the effect starts")
global_f u32
OnCameraEffect(engine_shared_data_t *shared_data, actor_t *actor, camera_effect_t *effect);

/* Runs a camera effect: shake, zoom, look at somebody, fade. What is left empty is as the effect says. */
MY_FUNCTION(Category=Camera, Title="Apply a camera effect")
global_f void
CameraEffectApply(engine_shared_data_t *shared_data, camera_effect_t *effect);

// The game calls it too.
MY_GAME_API()
global_f void
CameraEffectApply(engine_shared_data_t *shared_data, camera_effect_t *effect);

/* The camera goes back to how it was: without what the effects left. */
MY_FUNCTION(Latent, Category=Camera, Title="Reset the camera")
global_f b32
CameraReset(blueprint_call_t *call, f32 seconds);

/* The camera trembles and calms down: a hit, an explosion, an earthquake. It does not wait. */
MY_FUNCTION(Category=Camera, Title="Shake the camera", Required=(strength, seconds))
global_f void
CameraShake(camera_component_t *camera, f32 strength, f32 seconds);

/* The camera gets closer or further, and stays there: how much is seen from the bottom to the top of the screen. Less is closer. */
MY_FUNCTION(Latent, Category=Camera, Title="Zoom the camera", Required=(view_height))
global_f b32
CameraZoomTo(blueprint_call_t *call, camera_component_t *camera, f32 view_height, f32 seconds);

/* The camera goes to an actor and stays with it: focus, point at somebody. */
MY_FUNCTION(Latent, Category=Camera, Title="Look at an actor")
global_f b32
CameraLookAt(blueprint_call_t *call, camera_component_t *camera, actor_handle_t look_at, f32 seconds);

/* The screen goes to a colour, black if none is picked: fade out, close a scene. What the game writes on screen is still seen. */
MY_FUNCTION(Latent, Category=Camera, Title="Fade to a colour")
global_f b32
CameraFadeOut(blueprint_call_t *call, light_color_t color, f32 seconds);

/* The world is seen again after a fade: fade in, open a scene. */
MY_FUNCTION(Latent, Category=Camera, Title="Fade back")
global_f b32
CameraFadeIn(blueprint_call_t *call, f32 seconds);
