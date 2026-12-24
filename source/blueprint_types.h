/* date = December 24th 2026 */
#pragma once

/* What the blueprints can call: functions of the code, marked MY_FUNCTION(). Only types: game.dll includes it too.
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
 *   - void is an action; b32 is a question, yes or no; MY_FUNCTION(Wait) and b32 is called every frame until it returns true;
 *   - any other reflected type is a value: a box that nothing comes to, whose result goes by a wire into a parameter of that same type. It only
 *     looks, it changes nothing: it is called each time somebody needs it. A yes or no for a parameter is a bool.
 *
 * An integer is an s32, in parameters and results: only the same type can be wired.
 *
 * MY_FUNCTION(Event) is the other way round: something that happens, that the code says and a blueprint begins with. Only its prototype is
 * written, and calling it is all there is to do (how many blueprints heard it, if somebody wants to know):
 *
 *     MY_FUNCTION(Event)
 *     internal_f u32
 *     OnQuestStep(blueprint_call_t *call, s32 step);
 *
 * What its box has filled in is a filter: "OnQuestStep step 2" begins only with that step. What it says can be wired too, into the boxes that
 * come after it. */

#define BLUEPRINT_PARAMETERS_MAX      8   // of one function: what a box keeps (blueprint.h)
#define BLUEPRINT_PARAMETERS_SIZE_MAX 128 // bytes of their struct: what is kept while a blueprint goes on

enum enum_blueprint_function_kind
{
	BlueprintFunction_None,
	BlueprintFunction_Event,    // where a blueprint begins: the code says it has happened
	BlueprintFunction_Action,   // does something, and what comes after it goes on
	BlueprintFunction_Question, // yes or no: what comes after each one
	BlueprintFunction_Wait,     // called every frame until it is over: then what comes after it
	BlueprintFunction_Value,    // gives what a parameter of another box needs

	BlueprintFunction_Num
};

/* What every function gets, whatever its parameters. Valid only during the call. */
struct blueprint_call_t
{
	engine_shared_data_t *shared_data;
	void *context;          // what whoever registered the function gave (BlueprintManagerRegister): the game's state; 0 for the engine's
	actor_handle_t actor;   // the one it is about; none = nobody
	soft_asset_t blueprint; // only to say an event: the blueprint that hears it; none = the ones of its actor
	f32 seconds;            // since its box was entered
	b32 b_first;            // it was entered now: a Wait begins what it waits for
};

/** Calls the function: component = its component of the actor (0 if it is of none), parameters = its struct (0 if it has none),
 * result = where a value goes (of the type of its row; 0 for the rest). What a question or a Wait returns; true for the rest. */
typedef b32 blueprint_bridge_t(blueprint_call_t *call, void *component, void *parameters, void *result);

/* A function, as the reflection tool writes it (k_blueprint_functions_reflected). */
struct blueprint_function_desc_t
{
	u32 kind;       // enum_blueprint_function_kind
	char *name;
	char *help;     // "" = it has no comment
	u32 component;  // the type it is of (enum_component_type), 0 = none
	u32 parameters; // the meta_type of their struct, MetaType_none = it has none
	u32 result;     // the meta_type of what a value gives; MetaType_none = it is not one
	blueprint_bridge_t *bridge; // 0: an event, or a function added by a module, whose code is registered apart (BlueprintManagerRegister)
};

/* The code of a module's function, by its name: what it registers while it runs (its rows are only data, copied when it is loaded). */
struct blueprint_function_code_t
{
	char *name;
	blueprint_bridge_t *bridge;
};
