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
 * components' functions do). Anything else that has one (a quest of the game) says its events to it by its path (BlueprintManagerSendEvent).
 *
 * A value may come by a wire instead: "from" is the box that gives it, a function that returns something, or the event it began with, whose
 * parameter "output" is. The text stays, for when the wire goes:
 *
 *     { id 3 function "CreditsGive" values { { name "amount" from 4 } } }
 *     { id 4 function "Multiply" values { { name "a" from 1 output "step" } { name "b" text "10" } } }
 *
 * One that gives a struct is broken into its members, and "output" is one of them; of a struct that an event says, both ("hit.damage"). Only
 * one level: a struct inside another goes whole. Without "output", what the box gives, whole:
 *
 *     { id 3 function "IsGreater" values { { name "a" from 5 output "health" } } }
 *
 * Whom a box is about may come by a wire too, like one more parameter, called "(actor)" (BLUEPRINT_TARGET): "the one that hit me". Its
 * target, if it has one, does not count then:
 *
 *     { id 2 function "ActorDestroy" values { { name "(actor)" from 1 output "attacker" } } }
 *
 * A blueprint has properties too, to keep things: "times", a number that begins at 0. The asset says which there are and how they begin; what
 * they are worth while the game plays is of each actor that runs it (blueprint_memory_t), and nothing of it is saved: the logic is shared,
 * what it keeps is not. Its boxes are functions like the rest, that say which one (blueprint_functions.h):
 *
 *     properties { { name "times" type BlueprintProperty_Number text "0" } }
 *     nodes { { id 2 function "PropertyAddNumber" values { { name "property" text "times" } { name "amount" text "1" } } } }
 *
 * A function that asks for a Data Asset with Inputs (MY_PROPERTY(Input): a camera effect) gets an object made of the one its box says
 * (object_manager.h), with the Inputs of its class and the ones of its blueprint, the properties that say so. The box says the ones it changes
 * by the parameter and the Input, and with "(wait)" it does not go on until what began with that object is over:
 *
 *     { id 2 function "CameraEffectApply" values { { name "effect" text "../data/effects/shake.asset" } { name "effect.strength" text "3" } { name "(wait)" text "true" } } }
 *
 * What nobody says is as its asset says and, of a property, as its blueprint does. An event about an object gives it whole ("effect"), for another box that asks for one: that
 * one is passed as it is; and its members ("effect.strength").
 *
 * A box that gives a value has no turn of its own: it is called when somebody needs it, each time (once for all
 * the wires that go from it to the same box), after the ones it needs itself. A Latent
 * takes its values when it is entered, and keeps them while it waits.
 *
 * The BlueprintManager (a subsystem) runs them, only while the game plays: an event starts a run at each of its boxes that hears it, and
 * each run goes from box to box until one waits or there is none after it. It reads the asset each time it needs it (AssetManagerGet), so
 * a blueprint saved while it plays goes on with the new boxes. The values are texts, as in the file, and are read when their box is called:
 * an enum in another order or a parameter that goes breaks no file, it is said in the log.
 *
 * It does not know whose the functions are: the engine's (k_blueprint_functions_reflected) and the ones a module adds. */

#define BLUEPRINT_NODES_MAX      128
#define BLUEPRINT_RUNS_MAX       128  // going on at the same time: as many as actors in a level (limits.max_actors)
#define BLUEPRINT_ERRORS_MAX 32 // different ones that are kept
#define BLUEPRINT_ONCE_MAX   16 // boxes of OnlyOnce in a blueprint
#define BLUEPRINT_ONLY_ONCE  "OnlyOnce" // its function: it is answered by its box, not by what it is given
#define BLUEPRINT_BOXES_PER_FRAME 64  // of one run, in one turn of a loop if it is in one: more is a wire that goes back without anything that waits
#define BLUEPRINT_LOOPS_MAX      4    // of one run, one inside another
#define BLUEPRINT_LOOP_SIZE_MAX  1024 // bytes of the elements that one goes through: its own copy
#define BLUEPRINT_LOOP_BOXES_PER_FRAME 1024 // of one run, with the turns of its loops: the rest of them, the next frame
#define BLUEPRINT_VISITS_MAX     64   // the last boxes that were done
#define BLUEPRINT_VALUES_PER_BOX 64   // called to fill one box: more is a wire that goes round
#define BLUEPRINT_VALUE_TEXT_MAX 256
#define BLUEPRINT_NAME_MAX       128  // how a box is called where people read it
#define BLUEPRINT_ADDED_FUNCTIONS_MAX 128 // what a module may declare
#define BLUEPRINT_TARGET_WIDGET  "(widget)" // the same, of a box about a widget: without a wire, the one that runs it
#define BLUEPRINT_RESULT         "result"   // the output of an action that gives something, for the wires
#define BLUEPRINT_MADE_MAX       8          // boxes like that in one run, whose values are kept
#define BLUEPRINT_TARGET         "(actor)" // the value of a box that is whom it is about: no parameter can be called that
#define BLUEPRINT_WAIT           "(wait)"  // ... and this one, of a box that makes an object: it goes on when what began with it is over
#define BLUEPRINT_INPUTS_MAX     16   // of what a box asks for, that there can be
#define BLUEPRINT_NODE_VALUES_MAX 9 // of a box: its parameters (BLUEPRINT_PARAMETERS_MAX) and whom it is about
#define BLUEPRINT_NEEDS_MAX      16   // components that one needs

#define BLUEPRINT_COMMENTS_MAX   16
#define BLUEPRINT_REROUTES_MAX   64
#define BLUEPRINT_PROPERTIES_MAX 16   // of one blueprint
#define BLUEPRINT_FORMER_MAX     4    // names that a property had
#define BLUEPRINT_KEPT_MAX       32   // in a property that is a list
#define BLUEPRINT_MEMORIES_MAX   128  // actors (and blueprints of assets) with properties in use at once
#define BLUEPRINT_PROPERTY       "property" // the parameter that says which one, in the functions of the properties

MY_ENUM()
enum enum_blueprint_property_type : u32
{
	BlueprintProperty_Number,
	BlueprintProperty_Decimal,
	BlueprintProperty_YesNo,
	BlueprintProperty_Actor,   // nobody until it is set
	BlueprintProperty_Numbers, // a list: empty until something is put in it
	BlueprintProperty_Actors,  // the same: each one only once, and it goes from it when it goes from the level
	BlueprintProperty_Widget,  // none until it is set: made once, shown when it is needed

	BlueprintProperty_Num
};

/* Something that the blueprint keeps for whoever runs it. */
MY_STRUCT()
struct blueprint_property_t
{
	MY_PROPERTY()
	name_t name; // none = empty

	MY_PROPERTY()
	enum_blueprint_property_type type;

	MY_PROPERTY()
	name_t text; // how it begins, as in a file: "3", "true". None = zero, no, nobody. Of a list, nothing: it begins empty

	MY_PROPERTY()
	bool b_input; // whoever makes an object of an asset with this blueprint can say how it begins. Not a list

	MY_PROPERTY()
	name_t former[BLUEPRINT_FORMER_MAX]; // what it was called while it was an Input: who says it by one of these, in another file, still says it
};

/* What each type is, and its functions: the boxes that use it. */
enum enum_blueprint_property_function
{
	BlueprintPropertyFunction_Get,
	BlueprintPropertyFunction_Set,
	BlueprintPropertyFunction_Add,
	BlueprintPropertyFunction_Take,
	BlueprintPropertyFunction_Has,
	BlueprintPropertyFunction_Empty,

	BlueprintPropertyFunction_Num
};

struct blueprint_property_type_desc_t
{
	u32 type;      // enum_blueprint_property_type
	u32 meta_type; // of its value; of a list, of each one in it
	char *list;    // what a list is called, 0 = it is not one
	char *functions[BlueprintPropertyFunction_Num]; // 0 = it has none
};

/* A parameter of a box, by name. One that is not there is zero (in an event: any). */
MY_STRUCT()
struct blueprint_value_t
{
	MY_PROPERTY()
	name_t name;

	MY_PROPERTY()
	name_t text; // as it is written in a file: "1.5", "Fire", "../data/dialogs/jax.asset"

	MY_PROPERTY()
	u32 from;    // the box that gives it: the text does not count. 0 = nobody, the text does

	MY_PROPERTY()
	u32 through; // the last reroute that its wire goes through, 0 = none. Next to from: there it takes no room

	MY_PROPERTY()
	name_t output; // which of what it gives: a parameter of an event, a member of a struct ("health"), or both ("hit.damage"). None = the whole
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
	u32 next_through[2]; // the last reroute that each of those wires goes through, 0 = none

	MY_PROPERTY()
	bool b_next_stops[2]; // that wire goes into the "Stop" of a loop, from one of its turns: it ends there, and what comes after it goes on

	MY_PROPERTY()
	blueprint_value_t values[BLUEPRINT_NODE_VALUES_MAX];
};

/* A note for whoever reads the blueprint: a rectangle behind the boxes. It does nothing. */
MY_STRUCT()
struct blueprint_comment_t
{
	MY_PROPERTY()
	name_t text;

	MY_PROPERTY()
	f32 x; // like the ones of a box

	MY_PROPERTY()
	f32 y;

	MY_PROPERTY()
	f32 width; // 0 = empty

	MY_PROPERTY()
	f32 height;
};

/* A place that a wire goes through in the editor, to put a big blueprint in order. It is only drawn: the wires still say the box they go to, and
 * nothing that runs a blueprint looks at these. Each wire says its last one, and each one the one before it, back to the box the wire comes out of:
 * the wires of one way out can share the first ones. One that is not there, or that goes round: the wire is drawn as if it had none. */
MY_STRUCT()
struct blueprint_reroute_t
{
	MY_PROPERTY()
	u32 id;      // from 1, not the ones of the boxes; 0 = empty

	MY_PROPERTY()
	f32 x;       // its middle, where the boxes are

	MY_PROPERTY()
	f32 y;

	MY_PROPERTY()
	u32 through; // the one before it, 0 = the box
};

MY_STRUCT()
struct blueprint_asset_t
{
	MY_PROPERTY()
	blueprint_property_t properties[BLUEPRINT_PROPERTIES_MAX]; // one after the other

	MY_PROPERTY()
	blueprint_node_t nodes[BLUEPRINT_NODES_MAX]; // id 0 = empty

	MY_PROPERTY()
	blueprint_comment_t comments[BLUEPRINT_COMMENTS_MAX]; // one after the other

	MY_PROPERTY()
	blueprint_reroute_t reroutes[BLUEPRINT_REROUTES_MAX]; // one after the other
};

static_assert(BLUEPRINT_NODE_VALUES_MAX == BLUEPRINT_PARAMETERS_MAX + 1, "A box keeps its parameters and whom it is about");

/* The actor runs this blueprint. */
MY_STRUCT(Component=Blueprint, Callbacks=(Changed))
struct blueprint_component_t
{
	MY_PROPERTY()
	name_t blueprint; // a Blueprint asset
};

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

/** The value of a parameter of this box, 0 if it has none. */
global_f blueprint_value_t*
BlueprintFindValue(blueprint_node_t *node, char *name);

/** What a type of property is (enum_blueprint_property_type). */
global_f blueprint_property_type_desc_t*
BlueprintPropertyType(u32 type);

/** The type of property that this function uses, 0 if it is not one of the functions of the properties. */
global_f blueprint_property_type_desc_t*
BlueprintPropertyTypeOfFunction(blueprint_function_desc_t *function);

/** How a function is called where people read it: its title (its name, if it has none); of a property, what it does with which one ("Set times"). */
global_f char*
BlueprintFunctionWriteName(blueprint_function_desc_t *function, name_t property, char *text, u32 text_size);

/** The group it is found in, in the editor's menu: the one it says (Category=); else its class (BlueprintFunctionOwnerName); else "General". */
global_f char*
BlueprintFunctionCategory(engine_shared_data_t *shared_data, blueprint_function_desc_t *function);

/** The property with this name, 0 if there is none. */
global_f blueprint_property_t*
BlueprintFindProperty(blueprint_asset_t *blueprint, name_t name);

/** How a property begins, into value (cleared before): false if its text cannot be read. */
global_f b32
BlueprintPropertyReadStart(blueprint_property_t *property, u64 *value);

/** If a function is about an actor, so its box says which one (itself, by its name or by a wire): it asks for it, or for one of its components. */
global_f b32
BlueprintFunctionIsAboutActor(blueprint_function_desc_t *function);

/** Of a box that is the event of one button of the widget, its button; none if it is of any of them, or another box. */
global_f name_t
BlueprintNodeButton(blueprint_node_t *node);

/** If a function is about the widget whose blueprint it is in (widget_function_library.h). */
global_f b32
BlueprintFunctionIsAboutWidget(blueprint_function_desc_t *function);

/** If whom this box is about comes by a wire. */
global_f b32
BlueprintNodeTargetIsWired(blueprint_node_t *node);

/** The same, of a box about a widget (BLUEPRINT_TARGET_WIDGET). */
global_f b32
BlueprintNodeWidgetIsWired(blueprint_node_t *node);

/** The struct that this type is broken into, member by member; 0 if it is one value (also a name, an asset and an actor). */
global_f type_definition*
BlueprintBrokenType(u32 meta_type);

/** What type a wire from this box gives (a meta_type): what its function returns or its member `output`; of an event, its parameter `output`
 * or a member of it ("hit.damage"); of a loop, its element, that is of the type of its list, or its index. MetaType_none if it gives nothing like that. */
global_f u32
BlueprintNodeOutputType(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output);

/** Of a list (BlueprintNodeOutputType says MetaType_blueprint_list_t), the type of its elements; of the rest, the same. */
global_f u32
BlueprintNodeOutputElementType(blueprint_asset_t *blueprint, blueprint_node_t *node, name_t output);

/* What a loop gives, only to what is done in its turns: the element of this one ("element.health", if it is a struct), if it goes through a list, and
 * which one it is, from 0. */
#define BLUEPRINT_TAG          "tag"       // ... and with this one a gameplay tag (gameplay_tags.h): picked from the ones of the project
#define BLUEPRINT_ANIMATION_ELEMENT "animation.element" // ... and the one a widget animation is played on, an Input
#define BLUEPRINT_ELEMENT      "element"   // ... of a function about a widget, one of its elements: picked from the ones it has
#define BLUEPRINT_BUTTON       "button"    // ... one that is a button
#define BLUEPRINT_TIMELINE     "timeline"  // ... one of its timelines
#define BLUEPRINT_BUTTON_EVENT "OnWidgetButton" // the event of a button (widget_function_library.h)
#define BLUEPRINT_COMPONENT    "component" // a text parameter with this name is a type of component: picked from a list, and one there is
#define BLUEPRINT_LOOP_ELEMENT "element"
#define BLUEPRINT_LOOP_INDEX   "index"

/* An Input that a box can say: of the object it makes for one of its parameters. */
struct blueprint_input_t
{
	char name[BLUEPRINT_NAME_MAX]; // what its value is called in the box, "effect.strength"
	member_definition member;      // its own name and its type. Of its class, where it is in the struct; of its blueprint, offset 0
	u32 parameter;                 // which one of the function
	b32 b_of_blueprint;            // a property of its blueprint
	blueprint_property_t *property; // that one, 0 = of its class. In its asset: only for this frame
};

struct blueprint_inputs_t
{
	blueprint_input_t inputs[BLUEPRINT_INPUTS_MAX];
	u32 count;
	b32 b_all; // false: some asset or its blueprint is not known, there may be more
};

/** The Inputs of this box, by the assets that are written in it: first the ones of their class, then the ones of their blueprint. asset_manager = 0:
 * only the first ones. None if its function asks for no Data Asset with Inputs, or if an object comes by a wire. */
global_f void
BlueprintNodeInputs(blueprint_asset_t *blueprint, asset_manager_t *asset_manager, blueprint_node_t *node, blueprint_function_desc_t *function, blueprint_inputs_t *inputs);

/** The one that this value of a box says, by its name or by one it had; 0 if it is not there. */
global_f blueprint_input_t*
BlueprintFindInput(blueprint_inputs_t *inputs, char *name);

/** What a box says of this Input, under its name or one it had; 0 if nothing. */
global_f blueprint_value_t*
BlueprintFindInputValue(blueprint_node_t *node, blueprint_input_t *input);

/** If this is what the property is called, or was. */
global_f b32
BlueprintPropertyIsCalled(blueprint_property_t *property, char *name);

/** Another name for a property. An Input remembers the one it had; and nobody else in the blueprint was called as the new one any more. */
global_f void
BlueprintPropertyRename(blueprint_asset_t *blueprint, blueprint_property_t *property, name_t name);

/** What an Input is worth if the box does not say it: what the asset says or, of a property, how it begins. As in a file; "" if it cannot be known. */
global_f void
BlueprintInputWriteDefault(asset_manager_t *asset_manager, blueprint_node_t *node, blueprint_function_desc_t *function, blueprint_input_t *input, char *text, u32 text_size);

/** The Inputs of the box that its asset has not any more, or that are of another type there, are taken off: another asset was picked. */
global_f void
BlueprintNodeDropInputs(blueprint_asset_t *blueprint, asset_manager_t *asset_manager, string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function);

/** The blueprint of an asset by its data (its member "blueprint"), 0 if it says none or it cannot be read. */
global_f blueprint_asset_t*
BlueprintOfAssetData(asset_manager_t *asset_manager, void *data, u32 asset_type);

/** If the box of this function can wait for what it begins (BLUEPRINT_WAIT): it makes an object, and does not wait by itself. */
global_f b32
BlueprintFunctionMayWait(blueprint_function_desc_t *function);

/** What a box says of this parameter or Input, written: none takes it off, if no wire comes to it. False if it has no room for more. */
global_f b32
BlueprintNodeSayValue(blueprint_node_t *node, name_t name, name_t text);

/** If what this output of a box gives can go to this parameter of a function: it is of its type, or an object of its class. */
global_f b32
BlueprintWireFits(blueprint_asset_t *blueprint, blueprint_node_t *source, name_t output, blueprint_function_desc_t *function, member_definition *parameter);

/** The functions of the engine, its loops too; the rest up to BlueprintFunctionCount are the added ones. */
global_f u32
BlueprintFunctionEngineCount();

/** The array `member` of a struct, as a list: how many there are is what its <name>_count says or, without one, up to the last one that is not zero.
 * It points into the struct: nothing is copied. */
global_f blueprint_list_t
BlueprintListOfArray(type_definition *type, member_definition *member, void *struct_data);

/** The parameter `name` of this box comes from another one from now on (from = 0: from nobody, its text counts again). It does not look whether
 * it makes sense (BlueprintNodeProblem). False if it has no room for it. */
global_f b32
BlueprintNodeWireValue(blueprint_node_t *node, name_t name, u32 from, name_t output);

/** Whether this box needs the other one, by its wires of values: also itself, if they go round. */
global_f b32
BlueprintNodeNeeds(blueprint_asset_t *blueprint, blueprint_node_t *node, u32 id);

/** A text or an asset: left empty it is nothing, not a zero, and the box cannot be done without it. The few texts that empty say something, no. */
global_f b32
BlueprintValueMustBeWritten(blueprint_function_desc_t *function, member_definition *member);

/** A member as the text of a value, "1.5", in one line. */
global_f void
BlueprintWriteValueText(member_definition *member, void *parameters, char *text, u32 text_size);

/** The box's texts into the struct of its function's parameters (zeroed first; 0 if it has none). False, with error (SERIALIZER_ERROR_MAX
 * chars), if one is not a parameter of it or cannot be read: the rest are read all the same. One with a wire has its text too, if it can be read. */
global_f b32
BlueprintNodeReadValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters, char *error);

/** The other way: the box's texts are the members of the struct that are not zero. The wires stay. */
global_f void
BlueprintNodeWriteValues(string_table_t *string_table, blueprint_node_t *node, blueprint_function_desc_t *function, void *parameters);

/** What is wrong with this box, by itself: there is no such function, a value that cannot be read, a wire to no box or to an event, nobody
 * comes to it, a wire that brings a value of another type or goes round. False if nothing is; problem: SERIALIZER_ERROR_MAX chars. What depends on the actor (it has no such component)
 * is not here: BlueprintNeeds. asset_manager: to know the Inputs of the blueprints of its assets; without it they are not looked at. */
global_f b32
BlueprintNodeProblem(blueprint_asset_t *blueprint, blueprint_node_t *node, string_table_t *string_table, char *problem, asset_manager_t *asset_manager = 0);

/** The first box that is wrong (BlueprintNodeProblem): which one, in node, and "Box 3: ..." in problem (SERIALIZER_ERROR_MAX chars). False if none is. */
global_f b32
BlueprintFindProblem(blueprint_asset_t *blueprint, string_table_t *string_table, u32 *node, char *problem, asset_manager_t *asset_manager = 0);

/* What a blueprint needs of whoever has it: the components of its boxes that are about itself. Not written anywhere: it is what its boxes say. */
struct blueprint_needs_t
{
	u32 components[BLUEPRINT_NEEDS_MAX]; // each one once, in the order of the boxes
	u32 component_count;
	char *asset_event;                   // an event it begins with that is of a Data Asset (an actor never hears it), 0 = none
	u32 asset_type;                      // ... and its class
};

/** A box about another actor needs nothing of this one. */
global_f void
BlueprintNeeds(blueprint_asset_t *blueprint, blueprint_needs_t *needs);

/** Whether who runs a blueprint that needs this is a widget: its own blueprint, or the one of an animation. */
global_f b32
BlueprintNeedsAreOfWidget(blueprint_needs_t *needs);

/** An event of this blueprint that a game mode with these rules never says (an actor's, a quest's, another mode's): its name, 0 = none. */
global_f char*
BlueprintFindEventNotOfMode(blueprint_asset_t *blueprint, u32 game_mode);

/** Whose a function is, as people read it: its component, the mode of an event ("Battle") or its Data Asset. "" = nobody's. */
global_f char*
BlueprintFunctionOwnerName(engine_shared_data_t *shared_data, blueprint_function_desc_t *function);

/** The names of the ones this actor has not, "Unit, Sprite" (actor = 0: of all of them). How many. */
global_f u32
BlueprintNeedsWriteMissing(blueprint_needs_t *needs, actor_t *actor, char *text, u32 text_size);

/////////////////////////////
/// RUNNING THEM

/* What the boxes of the loops are given (BlueprintFunction_Loop). */
MY_STRUCT()
struct blueprint_for_each_t
{
	MY_PROPERTY()
	blueprint_list_t list;
};

MY_STRUCT()
struct blueprint_repeat_t
{
	MY_PROPERTY(Required)
	s32 times;
};

/* A loop that a run is in. Its elements are a copy, of when it began: what its turns do does not move the ones that are left. */
struct blueprint_loop_t
{
	u32 node;
	u32 element_type; // meta_type, MetaType_none = it only counts
	u32 count;
	s32 index;        // the turn, from 0
	u32 boxes;        // blueprint_run_t::boxes when it began
	u64 elements[BLUEPRINT_LOOP_SIZE_MAX / sizeof(u64)];
};

/* What the box a run is in was given, apart from its parameters. */
struct blueprint_extra_input_t
{
	name_t name;        // the Input's own
	u32 parameter;
	b32 b_of_blueprint;
	u32 offset;         // in the struct of its class
	u32 meta_type;
	u64 value[4];
};

struct blueprint_extra_t
{
	actor_handle_t target; // whom it is about, if it came by a wire
	widget_handle_t widget; // ... of a box about a widget
	bool b_wait;           // BLUEPRINT_WAIT
	bool b_no_object;      // the one it asks for could not be made: the box is not done, and what comes after is
	object_handle_t objects[BLUEPRINT_PARAMETERS_MAX]; // of each parameter: the one that came by a wire, or the one made when it was called
	blueprint_extra_input_t inputs[OBJECT_INPUTS_MAX]; // what the ones that are made get
	u32 input_count;
};

/* What an action gave: the boxes after it may take it, as long as that run goes on. */
struct blueprint_made_t
{
	u32 node; // whose
	u32 meta_type; // MetaType_none = not yet
	u64 value[BLUEPRINT_MADE_SIZE_MAX / sizeof(u64)];
};

/* A blueprint that is going on. */
struct blueprint_run_t
{
	name_t blueprint;     // NAME_NONE = it is over
	actor_handle_t actor; // who it is running for
	b32 b_of_actor;       // the blueprint is that actor's: it ends with it
	object_handle_t object; // the one its event is about: its properties are of that one. None = of the actor, or of the asset
	widget_handle_t widget; // the blueprint is that widget's: it ends with it, and its properties are its own. None = of no widget
	u32 event_node;       // the box it began in
	name_t event;   // its name
	u32 node;             // the one it is in
	f32 seconds;          // in it
	b32 b_entered;        // it was called already: it waits

	// What the event said, and what the box it is in was given: structs, with the type they are of (the file may change meanwhile).
	u32 event_type;
	u32 parameters_type;
	u64 event_parameters[BLUEPRINT_PARAMETERS_SIZE_MAX / sizeof(u64)];
	blueprint_extra_t extra;
	u64 parameters[BLUEPRINT_PARAMETERS_SIZE_MAX / sizeof(u64)];

	blueprint_loop_t loops[BLUEPRINT_LOOPS_MAX]; // the ones it is in, the last one inside the others
	u32 loop_count;
	blueprint_made_t made[BLUEPRINT_MADE_MAX]; // each box once: done again, over what it gave
	u32 made_count;
	b32 b_stop; // it goes into the "Stop" of the loop of its box
	u32 boxes; // done without waiting, the turns of a loop that are over apart (BLUEPRINT_BOXES_PER_FRAME)
};

/* A box that was done. */
struct blueprint_visit_t
{
	name_t blueprint;
	u32 node;
	u32 output;  // the way out it took: index of blueprint_node_t::next
	f32 seconds; // when, in blueprint_manager_t::seconds
	u32 parameters_type; // what it was given, a struct of this type; MetaType_none = nothing
	u64 parameters[BLUEPRINT_PARAMETERS_SIZE_MAX / sizeof(u64)];
	u32 turn; // of a loop: which one it began, from 0
};

/* What a blueprint keeps for whoever runs it: the properties of its asset, with what they are worth now. */
struct blueprint_memory_value_t
{
	name_t name;
	u32 type;  // enum_blueprint_property_type
	u64 value; // of that type, from its first byte; of a list, how many there are

	// The ones of a list, one after the other: s32 or actor_handle_t. The rest of the properties do not use them.
	u32 elements[BLUEPRINT_KEPT_MAX];
};

struct blueprint_memory_t
{
	name_t blueprint;
	actor_handle_t actor; // none = the blueprint is of an asset (a quest), that has only one
	object_handle_t object; // ... or of an object, that has its own
	widget_handle_t widget; // ... or of a widget
	blueprint_memory_value_t values[BLUEPRINT_PROPERTIES_MAX];
	u32 value_count;
	u32 done_once[BLUEPRINT_ONCE_MAX]; // the boxes of OnlyOnce that were done already, by their id; 0 = no more
};

/* A box of a blueprint that is being done, and for whom. */
struct blueprint_place_t
{
	name_t blueprint; // none = nobody is
	u32 node;
	actor_handle_t actor;
};

/* Something that went wrong while the game played, and in which box. */
struct blueprint_error_t
{
	name_t blueprint;
	u32 node;
	actor_handle_t actor;
	char who[BLUEPRINT_NAME_MAX]; // that actor, as people call it: it may not be there any more. "" = it was nobody's
	char text[SERIALIZER_ERROR_MAX];
	u32 count; // the same thing again adds here
	u32 first; // when it went wrong the first time, from 1: what goes wrong because of another thing comes after it
	u32 order; // ... and the last one: the highest one is the newest
};

struct blueprint_manager_t
{
	engine_shared_data_t *shared_data;
	blueprint_run_t runs[BLUEPRINT_RUNS_MAX]; // in the order they began
	u32 run_count;
	u32 begun[1 << ACTOR_HANDLE_SLOT_BITS];   // by slot, the handle of the actor that already had its OnBegin

	blueprint_visit_t visits[BLUEPRINT_VISITS_MAX]; // a ring: the last one is visit_count - 1
	u32 visit_count;

	blueprint_memory_t memories[BLUEPRINT_MEMORIES_MAX]; // from the first time that a box uses one of its properties until its actor goes
	u32 memory_count;
	f32 seconds;                                    // playing
	u32 random;                                     // the state of BlueprintManagerRandom, never 0

	// The code of the added functions: the rows of whoever has it, only while it can be called.
	blueprint_function_code_t *registered;
	u32 registered_count;
	void *context;

	blueprint_place_t at; // the box that is being done: what a function reports is of it

	// What went wrong. After the rest: BlueprintManagerClear leaves it, to be looked at when the game stops (BlueprintManagerForgetErrors).
	blueprint_error_t errors[BLUEPRINT_ERRORS_MAX]; // when there is no room, over the oldest one
	u32 error_count;
	u32 report_count;
};

/** A subsystem (subsystem.h): everything is in its struct. */
global_f b32
BlueprintManagerInit(blueprint_manager_t *blueprint_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** The code of the added functions, by name, and what they get as context: until BlueprintManagerClear. */
MY_GAME_API()
global_f void
BlueprintManagerRegister(blueprint_manager_t *blueprint_manager, blueprint_function_code_t *rows, u32 count, void *context);

/** A number at random, 32 bits (xorshift). Another start each time the program runs: a test sets blueprint_manager_t::random. */
global_f u32
BlueprintManagerRandom(blueprint_manager_t *blueprint_manager);

/** What came out of the box of a visit: " = Yes", of a loop which turn it began (" = 0") or " = Done"; "" if there is only one way. */
global_f void
BlueprintVisitWriteAnswer(blueprint_function_desc_t *function, blueprint_visit_t *visit, char *text, u32 text_size);

/** What this box was given by its wires, "(amount = 20)": what the log says after its name. "" if it has none. */
global_f void
BlueprintVisitWriteValues(blueprint_node_t *node, blueprint_visit_t *visit, char *text, u32 text_size);

/** What this blueprint keeps for that actor (none = it is of an asset), 0 if it has not used any of its properties yet. */
global_f blueprint_memory_t*
BlueprintManagerFindMemory(blueprint_manager_t *blueprint_manager, name_t blueprint, actor_handle_t actor, object_handle_t object = {}, widget_handle_t widget = {});

/** Where the value of a property is. It has to be there: whoever calls the functions of the properties has seen it. */
global_f u64*
BlueprintMemoryValue(blueprint_memory_t *memory, name_t property);

/** The property itself, where a list has its elements. The same: it has to be there. */
global_f blueprint_memory_value_t*
BlueprintMemoryFind(blueprint_memory_t *memory, name_t property);

/** If what this event of the actor began is still going on, in its blueprint. */
MY_GAME_API()
global_f b32
BlueprintManagerIsDoing(blueprint_manager_t *blueprint_manager, actor_handle_t actor, char *event);

/** This event has happened: what the body of a MY_FUNCTION(Event) calls. Every box of it whose values are the same starts a run, unless the
 * last one it started for that actor is still going on. They begin with the next BlueprintManagerUpdate, never here. parameters: its
 * struct, 0 if it has none. blueprint: who hears it; SOFT_ASSET_NONE = the ones of the actor. How many started. */
MY_GAME_API()
global_f u32
BlueprintManagerSendEvent(blueprint_manager_t *blueprint_manager, actor_handle_t actor, soft_asset_t blueprint, char *event, void *parameters);

/** The same, to the blueprint of a widget: what it starts is of that widget. */
global_f u32
BlueprintManagerSendWidgetEvent(blueprint_manager_t *blueprint_manager, widget_handle_t widget, char *event, void *parameters);

/** This blueprint is of an asset that is not in use any more (a game mode): what it had just been told is done up to the first box that waits,
 * what it was doing is cut there, and its properties are forgotten. The actors that have it go on with theirs. Not from a box. */
global_f void
BlueprintManagerEnd(blueprint_manager_t *blueprint_manager, soft_asset_t blueprint);

/** A frame of the game: OnBegin for whoever is new, and every run until it waits or ends. What an event starts meanwhile waits for the
 * next one. Engine thread, while it owns the mailbox. */
global_f void
BlueprintManagerUpdate(blueprint_manager_t *blueprint_manager, f32 dt);

/** The game stops: nothing goes on, nobody has begun, and the registered code is forgotten. */
global_f void
BlueprintManagerClear(blueprint_manager_t *blueprint_manager);

/** Something went wrong (enum_log_verbosity: Warning or Error) in the box that is being done: to the log, and kept for the editor to say it there. Said
 * for people: the box is known already. Of nobody's box, only to the log. */
global_f void
BlueprintManagerReport(blueprint_manager_t *blueprint_manager, u32 verbosity, char *format, ...);

/** The newest thing that went wrong in a box (node = 0: in any of the blueprint; blueprint = NAME_NONE: in any). 0 if nothing did. */
global_f blueprint_error_t*
BlueprintManagerLastError(blueprint_manager_t *blueprint_manager, name_t blueprint, u32 node);

/** The first thing that went wrong after this one (blueprint_error_t::first; 0 = from the beginning), and how many more there are after it. 0 if there is
 * none. */
global_f blueprint_error_t*
BlueprintManagerErrorAfter(blueprint_manager_t *blueprint_manager, u32 first, u32 *more);

/** What went wrong in a blueprint is over (it was changed); NAME_NONE: in all (the game begins). */
global_f void
BlueprintManagerForgetErrors(blueprint_manager_t *blueprint_manager, name_t blueprint);
