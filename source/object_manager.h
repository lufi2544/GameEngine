/* date = December 26th 2026 */
#pragma once

/* Objects (subsystem ObjectManager): a Data Asset made while the game plays, with values of its own. An asset is one for all, as its file says;
 * an object is a copy of it for one use (this shake, stronger), like NewObject and an UObject in Unreal.
 *
 * - From C++: camera_effect_t *effect = OBJECT_CREATE(shared_data, soft, CameraEffect); its members are changed and it goes to whoever asks for one.
 * - From a blueprint: the box of a function that asks for a Data Asset with Inputs (MY_PROPERTY(Input), or an object_input_t list) creates it with
 *   what the box says (BlueprintManagerCallFunction). The function gets the pointer and knows nothing of this.
 * - Nobody deletes one: it goes when no blueprint runs with it. One that nobody used goes at the end of that frame's blueprints, so whoever wants it
 *   for longer keeps the asset, not the pointer.
 *
 * Its Inputs are the ones of its struct, that are its members, and the ones of its blueprint (blueprint_property_t::b_input), that are kept apart:
 * whoever runs the blueprint begins its properties with them. */

#define OBJECTS_MAX       32
#define OBJECT_SIZE_MAX   Kilobyte(4) // of its struct
#define OBJECT_INPUTS_MAX BLUEPRINT_PARAMETERS_MAX

/* What an Input of its blueprint is worth, said by whoever created it. */
struct object_value_t
{
	name_t name;
	u32 meta_type;
	u64 value; // of that type, from its first byte
};

struct object_t
{
	object_handle_t handle; // 0 = free
	soft_asset_t asset;     // the one it is a copy of
	u32 asset_type;
	object_value_t values[OBJECT_INPUTS_MAX];
	u32 value_count;
	widget_handle_t widget; // the one it is played on: its blueprint is about that one, and ends with it. None = of no widget
	b32 b_used;             // somebody has said so since the last ObjectManagerRemoveUnused
	u64 data[OBJECT_SIZE_MAX / sizeof(u64)]; // its struct
};

struct object_manager_t
{
	engine_shared_data_t *shared_data;
	object_t objects[OBJECTS_MAX];
	u32 created; // so far: no two handles are the same
};

/** A subsystem (subsystem.h): everything is in its struct. */
global_f b32
ObjectManagerInit(object_manager_t *object_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** A copy of this asset, of the class asset_type: its struct, to be changed. 0 (logged) if there is no such asset, it is of another class or there is
 * no room. */
MY_GAME_API()
global_f void*
ObjectManagerCreate(object_manager_t *object_manager, soft_asset_t soft, u32 asset_type);

/** The object whose struct this is; none if it is not one (the asset itself, that AssetManagerGet gives). */
MY_GAME_API()
global_f object_handle_t
ObjectManagerHandleOf(object_manager_t *object_manager, void *data);

/** 0 if it is not there any more. */
global_f object_t*
ObjectManagerFind(object_manager_t *object_manager, object_handle_t handle);

/** Somebody needs it: it stays in the next ObjectManagerRemoveUnused. */
global_f void
ObjectManagerMarkUsed(object_manager_t *object_manager, object_handle_t handle);

/** The ones nobody has marked since the last time go. */
global_f void
ObjectManagerRemoveUnused(object_manager_t *object_manager);

/** All of them go: the game stopped. */
global_f void
ObjectManagerClear(object_manager_t *object_manager);

/** Whether the assets of this class are made into objects when a box asks for one: it has Inputs. */
global_f b32
AssetTypeHasInputs(u32 asset_type);

/** What the asset says of an Input of its blueprint, in its object_input_t list; NAME_NONE if nothing. data: its struct. */
global_f name_t
AssetInputText(u32 asset_type, void *data, name_t name);
