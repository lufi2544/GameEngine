/* date = December 18th 2026 */

/* The game's code, its only translation unit: a library of its own (build.bat dll projectphoenix). The engine loads it (game_module.h) and calls what is
 * marked PROJECTPHOENIX_API. */

#include "game_includes.h"                      // what it sees of the engine
#include "game/generated/game_mark_generated.h" // the mark of what the engine calls, with the project's name
#include "game/game_headers.h"

// The game's reflection (generate_reflection.sh): after every type it describes. Its printers say printf: ours here, no CRT.
#define printf console_print
#include "game/generated/game_reflection_generated.h"
#undef printf

#include "game/game_code.cpp"
#include "game/generated/game_module_generated.cpp" // what every game says to the engine, and GameModuleRegister
#include "game/game.cpp"

#ifdef _WINDOWS
#include "win32_crt_memory.cpp" // release: the DLL does not link the C library either (on macOS libSystem is the OS)
#endif // _WINDOWS
