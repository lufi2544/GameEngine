/* The game's code, its only translation unit: a library of its own (build.bat dll new_project). The engine loads it (game_module.h) and calls what
 * is marked NEW_PROJECT_API. */

#include "game_includes.h"                      // what it sees of the engine
#include "game/generated/game_mark_generated.h" // the mark of what the engine calls, with the project's name

// The game's headers: a new one goes here, after what it uses.
#include "game/generated/game_sizes_generated.h" // the sizes of its arrays (data/game_sizes.config, MY_PROPERTY(ConfigSize))
#include "game/generated/game_types_generated.h" // its types by number and name (MY_STRUCT(Component=...))
#include "game/game_components.h"
#include "game/new_project.h"

// The game's reflection (generate_reflection.sh): after every type it describes. Its printers say printf: ours here, no CRT.
#define printf console_print
#include "game/generated/game_reflection_generated.h"
#undef printf

// The game's code: a new .cpp goes here.
#include "game/generated/game_callbacks_generated.cpp" // what the engine calls of its components: the prototypes and the tables
#include "game/game_components.cpp"
#include "game/generated/game_module_generated.cpp" // what every game says to the engine, and GameModuleRegister
#include "game/new_project.cpp"

#ifdef _WINDOWS
#include "win32_crt_memory.cpp" // release: the DLL does not link the C library either (on macOS libSystem is the OS)
#endif // _WINDOWS
