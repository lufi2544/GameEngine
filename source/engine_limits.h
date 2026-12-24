/* date = December 19th 2026 */

/* The engine's fixed limits: what the code is built with. Only defines: game.dll includes it (globals.h, which also says the
 * engine's globals, does not go into the DLL). What can change without building again is in the configuration (engine_config.h,
 * data/engine.config). */

// THE SIZES OF THE ENGINE'S ARRAYS
/* Generated from data/engine_sizes.config (generate_reflection): the arrays marked MY_PROPERTY(ConfigSize) take them between their
 * brackets. Before anything: every struct may use one. */
#include "generated/engine_sizes_generated.h"

// THE GAME'S TYPES
/* What game.dll declares (GameModuleData, game_api.h: its components, its classes of asset) take their numbers from here, all of them
 * from one range: the engine's components and classes of asset stay below, whatever they grow to, and the game numbers its own in one
 * enum without asking the engine. A component's number is a u8 in an actor. */
#define GAME_TYPE_FIRST 64
#define GAME_TYPES_MAX  64
static_assert(GAME_TYPE_FIRST + GAME_TYPES_MAX <= 256, "A component's number is a u8");

// COMPONENTS
#define MAX_COMPONENTS_PER_ACTOR 15
#define MAX_COMPONENT_SIZE 128
