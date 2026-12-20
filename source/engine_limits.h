/* date = December 19th 2026 */

/* The engine's fixed limits: what the code is built with. Only defines: game.dll includes it (globals.h, which also says the
 * engine's globals, does not go into the DLL). What can change without building again is in the configuration (engine_config.h,
 * data/engine.config). */

// COMPONENTS
#define MAX_COMPONENTS_PER_ACTOR 15
#define MAX_COMPONENT_SIZE 128
