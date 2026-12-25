/* date = December 24th 2026 */
#pragma once

/* The engine's functions that the blueprints can call (blueprint_types.h): what any game needs. Each one only turns its parameters into a
 * call to the system that does it. */

/* The game begins, or the actor is born in it. Once for each actor. */
MY_FUNCTION(Event)
global_f u32
OnBegin(engine_shared_data_t *shared_data, actor_t *actor);

/* Waits this long. */
MY_FUNCTION(Wait)
global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds);

/* Goes to another level, by its name ("city"). */
MY_FUNCTION()
global_f void
LevelChange(engine_shared_data_t *shared_data, name_t level);

/* The actor goes from the level. Its own blueprint ends here: nothing after this box is done. */
MY_FUNCTION()
global_f void
ActorDestroy(engine_shared_data_t *shared_data, actor_t *actor);

/* The actor itself, for the boxes that ask for one; or another one, picked in Actor. */
MY_FUNCTION()
global_f actor_handle_t
Self(actor_t *actor);

/* The actor's animation goes to the state with this name. */
MY_FUNCTION()
global_f void
AnimationSetState(engine_shared_data_t *shared_data, actor_t *actor, animation_component_t *animation, name_t state);

/* The actor's sprites are drawn mirrored, left to right, or as they are in their file. */
MY_FUNCTION()
global_f void
SpriteSetMirrored(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite, bool b_mirrored);

/* Whether the actor's sprite is drawn mirrored. */
MY_FUNCTION()
global_f b32
SpriteIsMirrored(sprite_component_t *sprite);

/////////////////////////////
/// ITS PROPERTIES (blueprint_asset_t::properties): their value for whoever runs the blueprint. Which one, its name: the editor picks it, and
/// the BlueprintManager has seen that it is there and of that type before calling them (k_blueprint_property_types, blueprint.cpp)

struct blueprint_memory_t;

/* What this property is worth now. */
MY_FUNCTION()
global_f s32
PropertyGetNumber(blueprint_memory_t *memory, name_t property);

/* This property is worth this, from now on. */
MY_FUNCTION()
global_f void
PropertySetNumber(blueprint_memory_t *memory, name_t property, s32 value);

/* This property is worth so much more, or less with a minus. */
MY_FUNCTION()
global_f void
PropertyAddNumber(blueprint_memory_t *memory, name_t property, s32 amount);

/* What this property is worth now. */
MY_FUNCTION()
global_f f32
PropertyGetDecimal(blueprint_memory_t *memory, name_t property);

/* This property is worth this, from now on. */
MY_FUNCTION()
global_f void
PropertySetDecimal(blueprint_memory_t *memory, name_t property, f32 value);

/* Whether this property is yes now. For a question, Is True. */
MY_FUNCTION()
global_f bool
PropertyGetYesNo(blueprint_memory_t *memory, name_t property);

/* This property is yes or no, from now on. */
MY_FUNCTION()
global_f void
PropertySetYesNo(blueprint_memory_t *memory, name_t property, bool b_value);

/* Who this property is now: nobody until it is set. */
MY_FUNCTION()
global_f actor_handle_t
PropertyGetActor(blueprint_memory_t *memory, name_t property);

/* This property is this actor, from now on. */
MY_FUNCTION()
global_f void
PropertySetActor(blueprint_memory_t *memory, name_t property, actor_handle_t value);

/////////////////////////////
/// NUMBERS

/* a and b together. */
MY_FUNCTION()
global_f s32
Add(s32 a, s32 b);

/* a without b. */
MY_FUNCTION()
global_f s32
Subtract(s32 a, s32 b);

/* a times b. */
MY_FUNCTION()
global_f s32
Multiply(s32 a, s32 b);

/* a and b together, with decimals. */
MY_FUNCTION()
global_f f32
AddFloat(f32 a, f32 b);

/* a times b, with decimals. */
MY_FUNCTION()
global_f f32
MultiplyFloat(f32 a, f32 b);

/* A whole number, for a parameter with decimals. */
MY_FUNCTION()
global_f f32
ToFloat(s32 value);

/* A number at random between these two, both included. Another one for each box it goes to. */
MY_FUNCTION()
global_f s32
RandomRange(engine_shared_data_t *shared_data, s32 from, s32 to);

/* A number at random between these two, with decimals. Another one for each box it goes to. */
MY_FUNCTION()
global_f f32
RandomRangeFloat(engine_shared_data_t *shared_data, f32 from, f32 to);

/* Whether this is yes. */
MY_FUNCTION()
global_f b32
IsTrue(bool b_value);

/* Whether a is more than b. */
MY_FUNCTION()
global_f b32
IsGreater(s32 a, s32 b);

/* Whether a and b are the same number. */
MY_FUNCTION()
global_f b32
IsEqual(s32 a, s32 b);
