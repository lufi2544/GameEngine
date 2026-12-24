/* date = December 24th 2026 */
#pragma once

/* The engine's functions that the blueprints can call (blueprint_types.h): what any game needs. Each one only turns its parameters into a
 * call to the system that does it. */

/* Waits this long. */
MY_FUNCTION(Wait)
global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds);

/* Goes to another level, by its name ("city"). */
MY_FUNCTION()
global_f void
LevelChange(blueprint_call_t *call, name_t level);

/* The actor goes from the level. */
MY_FUNCTION()
global_f void
ActorDestroy(blueprint_call_t *call);

/* The actor's sprites are drawn mirrored, left to right, or as they are in their file. */
MY_FUNCTION()
global_f void
SpriteSetMirrored(blueprint_call_t *call, sprite_component_t *sprite, bool b_mirrored);

/* Whether the actor's sprite is drawn mirrored. */
MY_FUNCTION()
global_f b32
SpriteIsMirrored(blueprint_call_t *call, sprite_component_t *sprite);
