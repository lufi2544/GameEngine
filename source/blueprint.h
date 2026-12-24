/* date = December 24th 2026 */
#pragma once

/* Blueprints: logic made of boxes and wires, without code. A box (node) is a function marked MY_FUNCTION() (blueprint_types.h); a wire says
 * which box comes next. It is a Data Asset:
 *
 *     asset Blueprint
 *     {
 *         nodes
 *         {
 *             { id 1 function "OnBegin" next { 2 } }
 *             { id 2 function "WaitSeconds" next { 3 } values { { name "seconds" text "1.5" } } }
 *             { id 3 function "ActorDestroy" }
 *         }
 *     }
 *
 * An actor has one with the component Blueprint: with its other components it is an "actor blueprint" (what it can do is what its
 * components' functions do). Anything else that has one (a quest of the game) says its events to it by its path (blueprint_call_t::blueprint).
 *
 * The BlueprintManager (a subsystem) runs them, only while the game plays: an event starts a run at each of its boxes that hears it, and
 * each run goes from box to box until one waits or there is none after it. It reads the asset each time it needs it (AssetManagerGet), so
 * a blueprint saved while it plays goes on with the new boxes. The values are texts, as in the file, and are read when their box is called:
 * an enum in another order or a parameter that goes breaks no file, it is said in the log.
 *
 * It does not know whose the functions are: the engine's (k_blueprint_functions_reflected) and the ones a module adds. */

#define BLUEPRINT_NODES_MAX      128
#define BLUEPRINT_RUNS_MAX       32   // going on at the same time
#define BLUEPRINT_BOXES_PER_FRAME 64  // of one run: more is a wire that goes back without anything that waits
#define BLUEPRINT_VISITS_MAX     64   // the last boxes that were done
#define BLUEPRINT_VALUE_TEXT_MAX 256
#define BLUEPRINT_ADDED_FUNCTIONS_MAX 128 // what a module may declare

/* A parameter of a box, by name. One that is not there is zero (in an event: any). */
MY_STRUCT()
struct blueprint_value_t
{
	MY_PROPERTY()
	name_t name;

	MY_PROPERTY()
	name_t text; // as it is written in a file: "1.5", "Fire", "../data/dialogs/jax.asset"
};

MY_STRUCT()
struct blueprint_node_t
{
	MY_PROPERTY()
	u32 id;          // from 1: what the wires say

	MY_PROPERTY()
	name_t function;

	MY_PROPERTY()
	name_t target;   // the name of the actor it is about; none = the one the blueprint is running for

	MY_PROPERTY()
	f32 x;           // where it is drawn in the editor

	MY_PROPERTY()
	f32 y;

	MY_PROPERTY()
	u32 next[2];     // ids, 0 = nothing. Of a question: [0] yes, [1] no; of the rest, only [0]

	MY_PROPERTY()
	blueprint_value_t values[BLUEPRINT_PARAMETERS_MAX];
};

MY_STRUCT()
struct blueprint_asset_t
{
	MY_PROPERTY()
	blueprint_node_t nodes[BLUEPRINT_NODES_MAX]; // id 0 = empty
};

/* The actor runs this blueprint. */
MY_STRUCT(Component=Blueprint)
struct blueprint_component_t
{
	MY_PROPERTY()
	name_t blueprint; // a Blueprint asset
};

global_f void
BlueprintComponentInit(void *component);

global_f void
blueprint_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

global_f void
blueprint_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

/////////////////////////////
/// ITS FUNCTIONS

/** Every function there is, the engine's and then the added ones: idx < BlueprintFunctionCount(). */
global_f u32
BlueprintFunctionCount();

global_f blueprint_function_desc_t*
BlueprintFunctionAt(u32 idx);

/** 0 if there is none with this name. */
global_f blueprint_function_desc_t*
BlueprintFunctionFind(char *name);

/** These functions are the added ones from now on (what a module declares, its component and parameters by the engine's numbers). Not
 * copied: whoever adds them keeps them while they are added. */
global_f void
BlueprintFunctionsAdd(blueprint_function_desc_t *rows, u32 count);

global_f void
BlueprintFunctionsRemoveAdded();

/////////////////////////////
/// THE ASSET

/** 0 if there is none with this id (or id is 0). */
global_f blueprint_node_t*
BlueprintFindNode(blueprint_asset_t *blueprint, u32 id);

/** The text of a parameter of this box; NAME_NONE if it has none. */
global_f name_t
BlueprintNodeValue(blueprint_node_t *node, char *name);

/** The box's values into the struct of its function's parameters (zeroed first; 0 if it has none). False, with error (SERIALIZER_ERROR_MAX
 * chars), if one is not a parameter of it or cannot be read: the rest are read all the same. */
global_f b32
BlueprintNodeReadValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters, char *error);

/** The other way: the box's values are the members of the struct that are not zero. */
global_f void
BlueprintNodeWriteValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters);

/** What is wrong with this box, by itself: there is no such function, a value that cannot be read, a wire to no box or to an event, nobody
 * comes to it. False if nothing is; problem: SERIALIZER_ERROR_MAX chars. What depends on the actor (it has no such component) is only seen
 * when it runs. */
global_f b32
BlueprintNodeProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, string_table_t *string_table, char *problem);

/////////////////////////////
/// RUNNING THEM

/* A blueprint that is going on. */
struct blueprint_run_t
{
	name_t blueprint;     // NAME_NONE = it is over
	actor_handle_t actor; // who it is running for
	b32 b_of_actor;       // the blueprint is that actor's: it ends with it
	u32 event_node;       // the box it began in
	u32 node;             // the one it is in
	f32 seconds;          // in it
	b32 b_entered;        // it was called already: it waits
};

/* A box that was done. */
struct blueprint_visit_t
{
	name_t blueprint;
	u32 node;
	u32 output;  // the way out it took: index of blueprint_node_t::next
	f32 seconds; // when, in blueprint_manager_t::seconds
};

struct blueprint_manager_t
{
	engine_shared_data_t *shared_data;
	blueprint_run_t runs[BLUEPRINT_RUNS_MAX]; // in the order they began
	u32 run_count;
	u32 begun[1 << ACTOR_HANDLE_SLOT_BITS];   // by slot, the handle of the actor that already had its OnBegin

	blueprint_visit_t visits[BLUEPRINT_VISITS_MAX]; // a ring: the last one is visit_count - 1
	u32 visit_count;
	f32 seconds;                                    // playing

	// The code of the added functions: the rows of whoever has it, only while it can be called.
	blueprint_function_code_t *registered;
	u32 registered_count;
	void *context;
};

/** A subsystem (subsystem.h): everything is in its struct. */
global_f b32
BlueprintManagerInit(blueprint_manager_t *blueprint_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** The code of the added functions, by name, and what they get as context: until BlueprintManagerClear. */
global_f void
BlueprintManagerRegister(blueprint_manager_t *blueprint_manager, blueprint_function_code_t *rows, u32 count, void *context);

/** This event has happened: what the body of a MY_FUNCTION(Event) calls. Every box of it whose values are the same starts a run, unless the
 * last one it started for that actor is still going on. They begin with the next BlueprintManagerUpdate, never here. parameters: its
 * struct, 0 if it has none. How many started. */
global_f u32
BlueprintManagerSendEvent(blueprint_manager_t *blueprint_manager, blueprint_call_t *call, char *event, void *parameters);

/** A frame of the game: OnBegin for whoever is new, and every run until it waits or ends. What an event starts meanwhile waits for the
 * next one. Engine thread, while it owns the mailbox. */
global_f void
BlueprintManagerUpdate(blueprint_manager_t *blueprint_manager, f32 dt);

/** The game stops: nothing goes on, nobody has begun, and the registered code is forgotten. */
global_f void
BlueprintManagerClear(blueprint_manager_t *blueprint_manager);
