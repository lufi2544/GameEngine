/* date = December 20th 2026 */
#pragma once

/* What the engine and game.dll agree on about the configuration (config.h): only types, game.dll includes it too.
 *
 * A category is a file of settings and the struct it is read into: Engine (engine_config_t, data/engine.config) and Game (the
 * game's own struct, data/game.config). Anyone with the subsystems reads one with CONFIG(shared_data, Engine): the values in use,
 * on the engine thread. */

enum enum_config_category
{
	ConfigCategory_Engine,
	ConfigCategory_Game,

	ConfigCategory_Num
};

enum enum_config_apply
{
	ConfigApply_Live,    // used at once
	ConfigApply_Restart, // from the next start (memory, GPU resources, the window...)
};

/* A field of a category: only what the reflection does not know, its range and when a change is used. Where it is in the struct
 * and its type come from the reflection, by its path. */
struct config_field_desc_t
{
	char *path;     // "frame.target_fps": its section and its name, as in the struct and in the file
	u32 apply;      // enum_config_apply
	f32 min;        // its range (numbers only)
	f32 max;
};

/* What the game says of its configuration (GameConfig, game_api.h): which of its reflected structs it is, its default values and its
 * fields. The DLL's memory: the engine copies it. */
struct game_config_desc_t
{
	char *type_name;             // its struct's name in the game's reflection ("game_config_t")
	u32 size;                    // sizeof it
	void *defaults;
	config_field_desc_t *fields;
	u32 field_count;
};

/* Each category's struct by its name, for CONFIG (as subsystem_X_t for SUBSYSTEM). The game's is the game's own typedef. */
struct engine_config_t;
typedef engine_config_t config_Engine_t;

/** The values in use of a category, with its type (config_Engine_t*...): 0 if there are none (no subsystems, the game declares none). */
#define CONFIG(shared_data, name) ((config_##name##_t*)ConfigGet(SUBSYSTEM((shared_data), Config), ConfigCategory_##name))
