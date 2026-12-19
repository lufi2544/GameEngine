/* date = December 18th 2026 */

/* game.dll: the game's code, its only translation unit (build.bat dll). The engine loads it (game_module.h) and calls
 * what game.cpp exports. It includes the pieces of the engine that are only types and inline functions on data, never
 * the engine itself (game_api.h says why). */

#include "mayorana.h"

#include "math_lib.h"       // vec3_t, transform_t
#include "input_keys.h"     // InputKey, input_t and its readers (not input.h: g_input is the engine's)
#include "log_categories.h" // LogGame, LogVerbosity_*
#include "trace_scope.h"    // GAME_TRACE
#include "addon_effects.h"
#include "engine_api.h"
#include "game_api.h"

#include "game/game.h"
#include "game/game.cpp"

#ifdef _WINDOWS
#include "win32_crt_memory.cpp" // release: the DLL does not link the C library either (on macOS libSystem is the OS)
#endif // _WINDOWS
