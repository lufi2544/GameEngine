/* date = December 24th 2026 */
#pragma once

/* The engine's functions that the blueprints can call (blueprint_types.h): what any game needs. Each one only turns its parameters into a
 * call to the system that does it. */

/* The game begins, or the actor is born in it. Once for each actor. */
MY_FUNCTION(Event, Category=Actor, Title="When it begins")
global_f u32
OnBegin(engine_shared_data_t *shared_data, actor_t *actor);

/* The game mode begins: the level starts being played, or the mode changed. In the blueprint of a GameMode. */
MY_FUNCTION(Event, GameMode, Category=Level, Title="When the mode begins")
global_f u32
OnModeBegin(engine_shared_data_t *shared_data);

/* The game mode ends: another level, another mode, or the game stops. In the blueprint of a GameMode. It cannot wait: a box that waits is the last one. */
MY_FUNCTION(Event, GameMode, Category=Level, Title="When the mode ends")
global_f u32
OnModeEnd(engine_shared_data_t *shared_data);

/* Waits this long, and then goes on: a pause. */
MY_FUNCTION(Latent, Category=Flow, Title="Wait some seconds")
global_f b32
WaitSeconds(blueprint_call_t *call, f32 seconds);

/* Goes to another level, by its name ("city"): the map changes. The player controller's blueprint says how it is seen: a fade to black, a curtain. */
MY_FUNCTION(Category=Level, Title="Go to another level")
global_f void
LevelChange(engine_shared_data_t *shared_data, name_t level);

/* Another game mode from the next frame, in this level: explore, a fight. The one in use ends, and what its blueprint was doing with it. The same one: it
 * begins again. */
MY_FUNCTION(Category=Level, Title="Change the game mode")
global_f void
GameModeChange(engine_shared_data_t *shared_data, soft_asset_t mode);

/* The game is over: it closes. In the editor it is Stop. */
MY_FUNCTION(Category=Flow, Title="Quit the game")
global_f void
GameQuit(engine_shared_data_t *shared_data);

/* The actor goes from the level: it is removed, destroyed, deleted, hidden for good. Its own blueprint ends here: nothing after this box is done. */
MY_FUNCTION(Category=Actor, Title="Make it disappear")
global_f void
ActorDestroy(engine_shared_data_t *shared_data, actor_t *actor);

/* The actor itself, for the boxes that ask for one; or another one, picked in Actor. */
MY_FUNCTION(Category=Actor, Title="This actor")
global_f actor_handle_t
Self(actor_t *actor);

/* The actor's animation goes to the state with this name: set what it is doing, "walk", "idle". */
MY_FUNCTION(Category=Actor, Title="Play an animation")
global_f void
AnimationSetState(engine_shared_data_t *shared_data, actor_t *actor, animation_component_t *animation, name_t state);

/* The actor's sprites are drawn mirrored, left to right (turned round, flipped), or as they are in their file. */
MY_FUNCTION(Category=Actor, Title="Mirror the sprite")
global_f void
SpriteSetMirrored(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite, bool b_mirrored);

/* Whether the actor's sprite is drawn mirrored. */
MY_FUNCTION(Category=Actor, Title="If the sprite is mirrored")
global_f b32
SpriteIsMirrored(sprite_component_t *sprite);

/////////////////////////////
/// ITS PROPERTIES (blueprint_asset_t::properties): their value for whoever runs the blueprint. Which one, its name: the editor picks it, and
/// the BlueprintManager has seen that it is there and of that type before calling them (k_blueprint_property_types, blueprint.cpp)

struct blueprint_memory_t;

/* What this property is worth now: how many times, if it counts them. To do something the second or third time, again: If a is equal to b. */
MY_FUNCTION()
global_f s32
PropertyGetNumber(blueprint_memory_t *memory, name_t property);

/* This property is worth this, from now on. */
MY_FUNCTION()
global_f void
PropertySetNumber(blueprint_memory_t *memory, name_t property, s32 value);

/* This property is worth so much more, or less with a minus: to count how many times, 1 each time. */
MY_FUNCTION(Required=(amount))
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

/* Which widget this property is now: none until it is set, or when it is not there any more. */
MY_FUNCTION()
global_f widget_handle_t
PropertyGetWidget(blueprint_memory_t *memory, name_t property);

/* This property is this widget, from now on: made once, it can be shown whenever it is needed. */
MY_FUNCTION()
global_f void
PropertySetWidget(blueprint_memory_t *memory, name_t property, widget_handle_t value);

/* What is in a property that is a list. */
MY_STRUCT()
struct blueprint_numbers_t
{
	MY_PROPERTY()
	s32 numbers[BLUEPRINT_KEPT_MAX];

	MY_PROPERTY()
	u32 numbers_count; // a 0 is a number like any other
};

MY_STRUCT()
struct blueprint_actors_t
{
	MY_PROPERTY()
	actor_handle_t actors[BLUEPRINT_KEPT_MAX];
};

/* The numbers in this list now: to go through them, or to know how many there are. */
MY_FUNCTION()
global_f blueprint_numbers_t
PropertyGetNumbers(blueprint_memory_t *memory, name_t property);

/* Puts a number at the end of this list, to remember it. Up to 32. */
MY_FUNCTION(Required=(value))
global_f void
PropertyListAddNumber(blueprint_memory_t *memory, name_t property, s32 value);

/* Takes a number off this list: remove it, forget it. Every time that it is there. */
MY_FUNCTION(Required=(value))
global_f void
PropertyListTakeNumber(blueprint_memory_t *memory, name_t property, s32 value);

/* Whether a number is in this list: it has it, it contains it, already. */
MY_FUNCTION(Required=(value))
global_f b32
PropertyListHasNumber(blueprint_memory_t *memory, name_t property, s32 value);

/* Takes everything off this list: clear it, forget them all. */
MY_FUNCTION()
global_f void
PropertyListEmptyNumbers(blueprint_memory_t *memory, name_t property);

/* The actors in this list now: to go through them, or to know how many there are. */
MY_FUNCTION()
global_f blueprint_actors_t
PropertyGetActors(engine_shared_data_t *shared_data, blueprint_memory_t *memory, name_t property);

/* Puts an actor in this list, to remember who it was: only once, if it is there already nothing changes. Up to 32. */
MY_FUNCTION()
global_f void
PropertyListAddActor(engine_shared_data_t *shared_data, blueprint_memory_t *memory, name_t property, actor_handle_t value);

/* Takes an actor off this list: remove it, forget it. */
MY_FUNCTION()
global_f void
PropertyListTakeActor(blueprint_memory_t *memory, name_t property, actor_handle_t value);

/* Whether an actor is in this list: it has it, it contains it, already met. */
MY_FUNCTION()
global_f b32
PropertyListHasActor(blueprint_memory_t *memory, name_t property, actor_handle_t value);

/* Takes everyone off this list: clear it, forget them all. */
MY_FUNCTION()
global_f void
PropertyListEmptyActors(blueprint_memory_t *memory, name_t property);

/////////////////////////////
/// LISTS: whatever they are of (blueprint_list_t)

/* The actors that ActorsWith found. */
#define BLUEPRINT_ACTORS_MAX 128
MY_STRUCT()
struct actor_list_t
{
	MY_PROPERTY()
	actor_handle_t actors[BLUEPRINT_ACTORS_MAX];
};

/* The actors of the level that have this component: everyone, all of them, to go through them. This one too, if it has it. */
MY_FUNCTION(Category=Actor, Title="The actors with a component")
global_f actor_list_t
ActorsWith(engine_shared_data_t *shared_data, name_t component);

/* The first actor of the level that has this tag, or one under it: find it, get it, look for it by what it is for. Pull its wire to the actor
 * of another box. If there is none, that box does nothing. */
MY_FUNCTION(Category=Actor, Title="The actor with the tag")
global_f actor_handle_t
ActorWithTag(engine_shared_data_t *shared_data, name_t tag);

/* The actors of the level that have this tag, or one under it: everyone, all of them (every enemy, with Enemy), to go through them. */
MY_FUNCTION(Category=Actor, Title="The actors with the tag")
global_f actor_list_t
ActorsWithTag(engine_shared_data_t *shared_data, name_t tag);

/* Whether the actor has this tag, or one under it: it is an Enemy if it is an Enemy.Boss. */
MY_FUNCTION(Category=Actor, Title="If the actor has the tag")
global_f b32
ActorTagIs(actor_t *actor, name_t tag);

/* Puts a tag on the actor, from now on: mark it, label it. Up to 8. */
MY_FUNCTION(Category=Actor, Title="Add a tag to the actor")
global_f void
ActorTagAdd(engine_shared_data_t *shared_data, actor_t *actor, name_t tag);

/* Takes a tag off the actor, and the ones under it: remove it, unmark it. */
MY_FUNCTION(Category=Actor, Title="Take a tag off the actor")
global_f void
ActorTagTake(engine_shared_data_t *shared_data, actor_t *actor, name_t tag);

/* How many there are in a list: its size, its length, the count of them. */
MY_FUNCTION(Category=Values, Title="How many there are")
global_f s32
ListCount(blueprint_list_t list);

/* Whether there is nothing in a list: none, no one left. */
MY_FUNCTION(Category=Values, Title="If the list is empty")
global_f b32
ListIsEmpty(blueprint_list_t list);

/* Whether it is the first time that this box is done: once, only the first time, never again. "The first time" goes on once, and "After that" the
 * rest. Each actor has its own first time, and it begins again when the level does; for ever, that is Set a mark. */
MY_FUNCTION(Category=Flow, Title="Only once")
global_f b32
OnlyOnce(engine_shared_data_t *shared_data, blueprint_memory_t *memory);

/////////////////////////////
/// NUMBERS

/* a and b together: a sum. */
MY_FUNCTION(Category=Values, Title="a + b")
global_f s32
Add(s32 a, s32 b);

/* a without b: minus. */
MY_FUNCTION(Category=Values, Title="a - b")
global_f s32
Subtract(s32 a, s32 b);

/* a times b: a product. */
MY_FUNCTION(Category=Values, Title="a x b")
global_f s32
Multiply(s32 a, s32 b);

/* a between b, without decimals: half (by 2), a part, a percent (a x 30, by 100). By 0 it gives 0. */
MY_FUNCTION(Category=Values, Title="a / b", Required=(b))
global_f s32
Divide(engine_shared_data_t *shared_data, s32 a, s32 b);

/* a and b together, with decimals. */
MY_FUNCTION(Category=Values, Title="a + b, with decimals")
global_f f32
AddFloat(f32 a, f32 b);

/* a without b, with decimals: minus. */
MY_FUNCTION(Category=Values, Title="a - b, with decimals")
global_f f32
SubtractFloat(f32 a, f32 b);

/* a between b, with decimals: half, a part, a percent. By 0 it gives 0. */
MY_FUNCTION(Category=Values, Title="a / b, with decimals", Required=(b))
global_f f32
DivideFloat(engine_shared_data_t *shared_data, f32 a, f32 b);

/* a times b, with decimals: a part of it, half (0.5), a percent (30 % is 0.3). */
MY_FUNCTION(Category=Values, Title="a x b, with decimals")
global_f f32
MultiplyFloat(f32 a, f32 b);

/* A whole number, for a parameter with decimals. */
MY_FUNCTION(Category=Values, Title="To a decimal number")
global_f f32
ToFloat(s32 value);

/* A number at random between these two, both included: dice, chance. Another one for each box it goes to. */
MY_FUNCTION(Category=Values, Title="A random whole number")
global_f s32
RandomRange(engine_shared_data_t *shared_data, s32 from, s32 to);

/* A number at random between these two, with decimals. Another one for each box it goes to. */
MY_FUNCTION(Category=Values, Title="A random number")
global_f f32
RandomRangeFloat(engine_shared_data_t *shared_data, f32 from, f32 to);

/* Whether this is yes: turns a yes or no into a question, with a way for each one. */
MY_FUNCTION(Category=Values, Title="If it is yes")
global_f b32
IsTrue(bool b_value);

/* Whether a is more than b: compare two numbers. */
MY_FUNCTION(Category=Values, Title="If a is greater than b")
global_f b32
IsGreater(s32 a, s32 b);

/* Whether a is less than b: compare two numbers. */
MY_FUNCTION(Category=Values, Title="If a is less than b")
global_f b32
IsLess(s32 a, s32 b);

/* Whether a and b are the same number: compare them, the second or third time. */
MY_FUNCTION(Category=Values, Title="If a is equal to b")
global_f b32
IsEqual(s32 a, s32 b);

/* Whether a is more than b, with decimals: compare them. */
MY_FUNCTION(Category=Values, Title="If a is greater than b, with decimals")
global_f b32
IsGreaterFloat(f32 a, f32 b);

/* Whether a is less than b, with decimals: compare them. */
MY_FUNCTION(Category=Values, Title="If a is less than b, with decimals")
global_f b32
IsLessFloat(f32 a, f32 b);

/* Yes if a and b are yes, the two: and. Its wire goes to a yes or no, as the one of "If it is yes". */
MY_FUNCTION(Category=Values, Title="Both are yes")
global_f bool
BothYes(bool a, bool b);

/* Yes if a or b is yes, any of them: or. */
MY_FUNCTION(Category=Values, Title="One of them is yes")
global_f bool
AnyYes(bool a, bool b);

/* Yes if it is no, and no if it is yes: not, the other way round. */
MY_FUNCTION(Category=Values, Title="The opposite")
global_f bool
Opposite(bool b_value);
