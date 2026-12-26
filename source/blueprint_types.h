/* date = December 24th 2026 */
#pragma once

/* What the blueprints can call: functions of the code, marked MY_FUNCTION(). Only types: game.dll includes it too.
 *
 *     // The actor's sprites, drawn from left to right.
 *     MY_FUNCTION()
 *     global_f void
 *     SpriteSetMirrored(engine_shared_data_t *shared_data, actor_t *actor, sprite_component_t *sprite, bool b_mirrored);
 *
 * Its signature says everything (the reflection tool reads it):
 *   - its name is its box's, and its word in the files;
 *   - the comment above it is its help;
 *   - its pointers go first, only the ones it uses, and are not in its box: the BlueprintManager puts them. engine_shared_data_t; actor_t, the
 *     one the box is about; a component, that actor's (it makes it a function of that component); in a game, the state of a game mode
 *     (MY_STRUCT(GameMode=...)), if it is the one in use, and the game's (MY_STRUCT(GameState)). Without one of them, the blueprint ends there;
 *   - an actor_handle_t, by value, is another actor, that comes by a wire (OnHit gives who did it): it may be gone, ActorManagerFindActor says;
 *   - the other parameters, by value and of reflected types, are what is filled in its box: a reflected struct that the tool writes
 *     (function_SpriteSetMirrored_t), read, written and edited like any other;
 *   - a pointer to a Data Asset (quest_asset_t *quest) goes first too, and it is in its box: whoever makes the blueprint picks which one, and the
 *     function gets it read. If only its path is needed, a soft_asset_t; MY_FUNCTION(Assets=(dialog=Dialog)) says the only class it can be;
 *   - void is an action; b32 is a question, yes or no; MY_FUNCTION(Latent) and b32 is called every frame until it returns true,
 *     and it may ask for the blueprint_call_t too (since when it waits);
 *   - any other reflected type is a value: a box that nothing comes to, whose result goes by a wire into a parameter of that same type. It only
 *     looks, it changes nothing: it is called each time somebody needs it. A yes or no for a parameter is a bool.
 *   - several of something, a list, is a fixed array in the struct that a value gives (or an event says): it has a line of its own in its box. How
 *     many of them there are: up to the last one that is not zero or, if a zero is one more, what the member called <array>_count says. It goes into
 *     a parameter blueprint_list_t, whatever its elements are: of a ForEach, that goes through them one by one.
 *
 * An integer is an s32, in parameters and results: only the same type can be wired.
 *
 * MY_FUNCTION(Event) is the other way round: something that happens, that the code says and a blueprint begins with. Only its prototype is
 * written: there is nothing of it in a .cpp, its body is made by the reflection tool (generated/). Calling it is all there is to do (it returns
 * how many blueprints heard it, if somebody wants to know):
 *
 *     MY_FUNCTION(Event, Component=Unit, Implementation)
 *     internal_f u32
 *     OnHit(engine_shared_data_t *shared_data, actor_t *actor, s32 damage);
 *
 *   - who hears it, by the word its struct is declared with:
 *         Component=Unit    the actor's blueprint. An actor that has no Unit does not hear it, and nothing is done
 *         DataAsset=Quest   the member blueprint of that quest, whose pointer goes after the actor (that may be 0)
 *         GameMode=Battle   the blueprint of the GameMode asset in use, if its rules are these. No actor: the pointer to the state of the mode
 *         none of them      the actor's blueprint, whatever it has;
 *   - Implementation: the code goes first. Somebody writes OnHit_Implementation, with the same parameters and, after the pointers, the component;
 *     it is called there and then, and the blueprints begin after it, with the next BlueprintManagerUpdate. Without its body it does not link, if somebody says the event.
 *
 * What its box has filled in is a filter: "OnQuestStep step 2" begins only with that step. What it says can be wired too, into the boxes that
 * come after it. */

#define BLUEPRINT_PARAMETERS_MAX      8   // of one function: what a box keeps (blueprint.h)
#define BLUEPRINT_MADE_SIZE_MAX  16 // bytes of what a MY_FUNCTION(Action) gives: it is kept too
#define BLUEPRINT_PARAMETERS_SIZE_MAX 128 // bytes of their struct: what is kept while a blueprint goes on

enum enum_blueprint_function_kind
{
	BlueprintFunction_None,
	BlueprintFunction_Event,    // where a blueprint begins: the code says it has happened
	BlueprintFunction_Action,   // does something, and what comes after it goes on
	BlueprintFunction_Question, // yes or no: what comes after each one
	BlueprintFunction_Latent,   // called every frame until it is over: then what comes after it
	BlueprintFunction_Value,    // gives what a parameter of another box needs

	// Only the engine's, done by the BlueprintManager itself (k_blueprint_loop_functions, blueprint.cpp): a module cannot declare them.
	BlueprintFunction_Loop,     // what comes after its first way out is done once for each turn; then, its second one

	BlueprintFunction_Num
};

/* A list that comes by a wire, of any type: whoever takes it knows what its elements are by reflection. Only the parameter of a function that takes
 * any list (ListCount), and valid only during the call: a Latent cannot have one. Nothing of it is written in a file. */
MY_STRUCT()
struct blueprint_list_t
{
	MY_PROPERTY()
	u32 element_type; // meta_type

	MY_PROPERTY()
	u32 count;

	void *elements;   // one after the other, where they were given
};

/* A call: what every function has, whatever its parameters. Only a Latent sees it. Valid only during the call. */
struct blueprint_call_t
{
	engine_shared_data_t *shared_data;
	void *context;          // what whoever registered the function gave (BlueprintManagerRegister): the game's state; 0 for the engine's
	actor_handle_t actor;   // the one it is about; none = nobody
	f32 seconds;            // since its box was entered
	b32 b_first;            // it was entered now: a Latent begins what it waits for
};

/* What a function asks for by its pointers and is not the same for all: found before it is called, by what its row says. 0 = it does not ask. */
struct blueprint_given_t
{
	actor_t *actor;
	void *component;  // the actor's, of the type of its row
	void *mode_state; // of the game mode of its row
	void *widget;     // widget_t: the one whose blueprint runs. Only the engine's functions of AssetType_Widget
	void *memory;     // blueprint_memory_t (blueprint.h): what the blueprint keeps for whoever runs it. Only the functions of its properties
	void *assets[BLUEPRINT_PARAMETERS_MAX]; // read: the ones its first loaded_count parameters say. One with Inputs, an object made of it (object_manager.h)
};

/** Calls the function: given = its pointers, parameters = its struct (0 if it has none),
 * result = where a value goes (of the type of its row; 0 for the rest). What a question or a Latent returns; true for the rest. */
typedef b32 blueprint_bridge_t(blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result);

/* A function, as the reflection tool writes it (k_blueprint_functions_reflected). */
struct blueprint_function_desc_t
{
	u32 kind;       // enum_blueprint_function_kind
	char *name;
	char *help;     // "" = it has no comment
	u32 component;  // the type it is of (enum_component_type), 0 = none. An event: only an actor that has it hears it
	u32 asset_type; // an event of a Data Asset: its class, whose blueprint hears it (never an actor's). Of a game mode, AssetType_GameMode. 0 = none
	                // AssetType_Widget, also in the ones that are called: they are about the widget whose blueprint it is
	b32 b_actor;    // it asks for its actor
	u32 game_mode;  // it asks for the state of this one (the game's number), 0 = none. An event: of this mode, only its blueprint hears it
	u32 parameters; // the meta_type of their struct, MetaType_none = it has none
	u32 result;     // the meta_type of what a value gives, or of what an action does (MY_FUNCTION(Action)); MetaType_none = nothing
	u32 asset_types[BLUEPRINT_PARAMETERS_MAX]; // of each parameter that is an asset, in their order: the class it can only be; 0 = any
	u32 loaded_count; // its first parameters, that the function gets read (blueprint_given_t::assets): they have to be there. Of an event, the object it is about
	blueprint_bridge_t *bridge; // 0: an event, or a function added by a module, whose code is registered apart (BlueprintManagerRegister)
	char *title;    // how people read it, "If the player has credits" (MY_FUNCTION(Title=...)); 0 = its name in words
	char *category; // the group it is found in, "Player" (MY_FUNCTION(Category=...)); 0 = its class (BlueprintFunctionCategory)
};

/* The code of a module's function, by its name: what it registers while it runs (its rows are only data, copied when it is loaded). */
struct blueprint_function_code_t
{
	char *name;
	blueprint_bridge_t *bridge;
};
