/* Engine tests: the ONLY translation unit of bin/engine_tests.exe.
 *
 * The game never includes anything from tests/. Only doctest uses std::, inside: the tests use the
 * engine's own (tests_text.h). The engine is included exactly as the game does, through includes.h,
 * and tests only use its public API.
 */

// 1. The system's headers first (the compiler's macros say which: mayorana.h has not said it yet).
//    Windows: the full windows.h: doctest defines WIN32_LEAN_AND_MEAN before including it, which would leave out APIs the
//    engine uses (timeBeginPeriod...). With windows.h already included, doctest's include is a no-op. NOMINMAX: windows.h
//    min/max macros break std::numeric_limits<>::max() inside doctest. The engine does not use them.
//    macOS: Cocoa, Metal... before mayorana.h, which defines words they use (macos_main.mm does the same).
#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif // _WIN32
#ifdef __APPLE__
#include "macos_includes.h"
#endif // __APPLE__

// 2. doctest BEFORE the engine: mayorana.h defines macros like `global`/`local` that break doctest's code.
#define DOCTEST_CONFIG_IMPLEMENT
#include "doctest.h"

// 3. The whole engine, same as win32_main.cpp.
#include "includes.h"

// 4. Shared test helpers (test code only, the engine knows nothing about them).
#include "tests_text.h"
#include "tests_platform.h"
#include "tests_platform.cpp"

// The engine memory sandboxes, initialised once for every test that needs them (string table...).
// They are carved from their own arena so tests can check the result.
static arena_t g_tests_engine_memory;
static u64 g_tests_engine_memory_original_size;

static void
TestsInitEngineMemory()
{
	static bool b_initialized = false;
	if(!b_initialized)
	{
		// What the sandboxes add up to, plus room: push_arena never gives the last byte of its parent.
		u64 size = Megabyte(1);
		for(u32 idx = 0;
			idx < ArrayCount(k_memory_sandboxes);
			++idx)
		{
			size += k_memory_sandboxes[idx].size;
		}
		g_tests_engine_memory = push_arena(&g_memory.permanent, (u32)size);
		g_tests_engine_memory_original_size = g_tests_engine_memory.size;
		EngineMemoryInit(&g_tests_engine_memory);
		b_initialized = true;
	}
}

// Platform layer (timer, high resolution wait), initialised once like EngineInitCore does.
static void
TestsInitPlatform()
{
	static bool b_initialized = false;
	if(!b_initialized)
	{
		PlatformInit();
		b_initialized = true;
	}
}

// 5. Tests.
#include "test_smoke.cpp"
#include "test_memory.cpp"
#include "test_log.cpp"
#include "test_trace.cpp"
#include "test_math.cpp"
#include "test_window.cpp"
#include "test_input.cpp"
#include "test_string_table.cpp"
#include "test_platform.cpp"
#include "test_asset_file.cpp"
#include "test_assets.cpp"
#include "test_mailbox.cpp"
#include "test_actors.cpp"
#include "test_light.cpp"
#include "test_image_writer.cpp"
#include "test_image_reader.cpp"
#include "test_camera.cpp"
#include "test_debug_draw.cpp"
#include "test_ui.cpp"
#include "test_picking.cpp"
#include "test_addon.cpp"
#include "test_animation.cpp"
#include "test_editor.cpp"
#include "test_telemetry.cpp"
#include "test_animation_tool.cpp"
#include "test_reflection.cpp"
#include "test_text.cpp"
#include "test_command_line.cpp"
#include "test_serializer.cpp"
#include "test_level_file.cpp"
#include "test_level_change.cpp"
#include "test_game_loader.cpp"
#include "test_functional.cpp"
#include "test_render.cpp"

int main(int arg_num, char** args)
{
	mayorana_init();
	return doctest::Context(arg_num, args).run();
}
