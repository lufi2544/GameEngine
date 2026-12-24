/* date = December 24th 2026 */
#pragma once

/* The engine's functions that the blueprints can call (blueprint_types.h): what any game needs. Each one only turns its parameters into a
 * call to the system that does it. */

/* The game begins, or the actor is born in it. Once for each actor. */
MY_FUNCTION(Event)
global_f u32
OnBegin(blueprint_call_t *call);

/* Waits this long. */
MY_FUNCTION(Wait)
global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds);

/* Goes to another level, by its name ("city"). */
MY_FUNCTION()
global_f void
LevelChange(blueprint_call_t *call, name_t level);

/* The actor goes from the level. Its own blueprint ends here: nothing after this box is done. */
MY_FUNCTION()
global_f void
ActorDestroy(blueprint_call_t *call);

/* The actor's animation goes to the state with this name. */
MY_FUNCTION()
global_f void
AnimationSetState(blueprint_call_t *call, animation_component_t *animation, name_t state);

/* The actor's sprites are drawn mirrored, left to right, or as they are in their file. */
MY_FUNCTION()
global_f void
SpriteSetMirrored(blueprint_call_t *call, sprite_component_t *sprite, bool b_mirrored);

/* Whether the actor's sprite is drawn mirrored. */
MY_FUNCTION()
global_f b32
SpriteIsMirrored(blueprint_call_t *call, sprite_component_t *sprite);
