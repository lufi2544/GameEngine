/* date = December 24th 2026 */
#pragma once

/* What the engine and the game both say about a class: something a file makes by its name (component Health { }, asset Dialog { }). Only
 * types: game.dll includes it.
 *
 * Not to be mixed with type_definition (reflection_includes.h): that one is any reflected type of the code (u32, vec3_t, an enum...), its
 * members and where they are. A class names its struct's one in meta_type. */

/* Where the data of a class lives, and who knows what to do with it. */
enum enum_class_kind
{
	ClassKind_None,
	ClassKind_Component, // in an actor: component Health { ... } in a level or an asset Actor
	ClassKind_Asset,     // in its own file, with code of its own in the engine (Texture, Mesh, Actor): only the engine has these
	ClassKind_DataAsset, // in its own file, only data (like Unreal's Data Assets): asset Dialog { ... }

	ClassKind_Num
};

/* A class, only data, like a UClass. The game declares its own ones (GameModuleData, game_api.h) and the engine puts each one in its table
 * by its kind (a component type, a class of asset): it reads, writes and edits it with its reflection, and no game code runs for it. Its
 * size is its struct's, which the reflection knows. No default values: a new one is all zero (what is not set in the editor, the game's
 * code sets when it makes one). */
struct class_desc_t
{
	u32 kind;       // enum_class_kind
	u32 id;         // its number: the game's from GAME_TYPE_FIRST (engine_limits.h), one enum for all its classes
	char *name;     // its word in the files: component Health { }, asset Dialog { }
	u32 meta_type;  // its struct in the reflection of who declares it (game_module_data_t::reflection), in its numbers

	// A Data Asset that can be made from a text a person writes, MY_STRUCT(DataAsset=Dialog, Import=(txt, dialogs)): 0 = from none. Its
	// struct has then a `name_t source`: the text each one comes from.
	char *text_extension; // ".txt"
	char *text_folder;    // "dialogs": the folders of data/, at any depth, where the texts are; what they make goes next to them
};
