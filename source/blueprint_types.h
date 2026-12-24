/* date = December 24th 2026 */
#pragma once

/* What the blueprints can call: functions of the code, marked MY_FUNCTION(). Only types: game.dll will include it too.
 *
 *     // The actor's sprites, drawn from left to right.
 *     MY_FUNCTION()
 *     global_f void
 *     SpriteSetMirrored(blueprint_call_t *call, sprite_component_t *sprite, bool b_mirrored);
 *
 * Its signature says everything (the reflection tool reads it):
 *   - its name is its box's, and its word in the files;
 *   - the comment above it is its help;
 *   - a pointer to a component, right after the call, makes it a function of that component: only for actors that have it;
 *   - the other parameters, by value and of reflected types, are what is filled in its box: a reflected struct that the tool writes
 *     (function_SpriteSetMirrored_t), read, written and edited like any other;
 *   - void is an action; b32 is a question, yes or no; MY_FUNCTION(Wait) and b32 is called every frame until it returns true. */

enum enum_blueprint_function_kind
{
	BlueprintFunction_None,
	BlueprintFunction_Action,   // does something, and what comes after it goes on
	BlueprintFunction_Question, // yes or no: what comes after each one
	BlueprintFunction_Wait,     // called every frame until it is over: then what comes after it

	BlueprintFunction_Num
};

/* What every function gets, whatever its parameters. Valid only during the call. */
struct blueprint_call_t
{
	engine_shared_data_t *shared_data;
	actor_handle_t actor; // the one it is about; none = nobody
	f32 seconds;          // since its box was entered: 0 the first time (a Wait is called more than once)
};

/** Calls the function: component = its component of the actor (0 if it is of none), parameters = its struct (0 if it has none). What it
 * returns; true if it returns nothing. */
typedef b32 blueprint_bridge_t(blueprint_call_t *call, void *component, void *parameters);

/* A function, as the reflection tool writes it (k_blueprint_functions_reflected). */
struct blueprint_function_desc_t
{
	u32 kind;       // enum_blueprint_function_kind
	char *name;
	char *help;     // "" = it has no comment
	u32 component;  // the type it is of (enum_component_type), 0 = none
	u32 parameters; // the meta_type of their struct, MetaType_none = it has none
	blueprint_bridge_t *bridge;
};
