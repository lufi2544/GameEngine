/* date = December 21st 2026 */
#pragma once

/* What the engine and the game both say about assets (assets.h has the engine's side). Only types: game.dll includes it, and its
 * reflection.
 *
 * A soft asset is a reference to an asset that loads nothing: only its path. It does not say what class of asset it is: the asset's
 * own file does (its first line, "asset Widget", which the registry reads when it scans). Whoever loads one says what it expects,
 * in its code: WidgetManagerSpawn a widget, AssetManagerGet the class it is given; AssetRegistryIsOfType checks the file is that.
 * In the files, a plain string, like a name_t.
 *
 * The game's classes of asset (a dialog...) are types it declares in GameModuleData (class_desc_t, kind ClassKind_DataAsset), with
 * fixed numbers from GAME_TYPE_FIRST (engine_limits.h), like its components. The numbers only live in memory and in code, never in a
 * file. */

MY_STRUCT()
struct soft_asset_t
{
	MY_PROPERTY()
	name_t path; // "../data/widgets/dialog_widget.asset"; NAME_NONE = none
};

#define SOFT_ASSET_NONE (soft_asset_t{ NAME_NONE })
static_assert(sizeof(soft_asset_t) == sizeof(name_t), "a soft asset is its path: written and copied as a name");

/* The engine's classes of asset (assets.h). The game's go after them, from GAME_TYPE_FIRST. */
enum enum_asset_type
{
	AssetType_None,
	AssetType_Actor,   // a kind of actor (its components and their values): placed in the level as a new actor
	AssetType_Mesh,
	AssetType_Texture, // textures of meshes and of sprites alike (sprite sheets will have data of their own)
	AssetType_AddonShape, // what was painted on an actor with the editor's brush (addon_shape.h)
	AssetType_Animation, // the states of a character and their drawings (animation.h)
	AssetType_Widget,    // a piece of the game's UI: a tree of elements (widget_asset.h)
	AssetType_Level,
	AssetType_Blueprint, // logic made of boxes (blueprint.h)
	AssetType_InputAction, // something the player does and what does it (input_asset.h)
	AssetType_ActionSet,   // the actions there are at a time (input_asset.h)
	AssetType_GameMode,    // what a level is played with (game_mode.h)
	AssetType_CameraEffect, // something the camera does (camera_function_library.h)
	AssetType_WidgetAnimation, // something a widget does (widget_function_library.h)

	AssetType_Num
};

/* An object: a copy of a Data Asset made while the game plays, with values of its own (object_manager.h). Only in memory, never in a file. */
MY_STRUCT()
struct object_handle_t
{
	MY_PROPERTY()
	u32 value; // 0 = none
};

/* What an asset says of an Input of its blueprint. A Data Asset that has a list of these (inputs[8]) can say them in its file. */
MY_STRUCT()
struct object_input_t
{
	MY_PROPERTY()
	name_t name; // the property's, NAME_NONE = empty

	MY_PROPERTY()
	name_t text; // as in a file: "3", "true"
};

/** An object made of this asset, of that class of the engine, with its type (camera_effect_t*): its members are changed, and it goes to whoever asks for
 * one. 0 (logged) if it cannot be. It goes by itself when no blueprint runs with it: nobody keeps the pointer. */
#define OBJECT_CREATE(shared_data, soft, name) \
	((asset_##name##_t*)ObjectManagerCreate(SUBSYSTEM((shared_data), ObjectManager), (soft), AssetType_##name))
