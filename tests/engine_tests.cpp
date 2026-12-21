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

// The engine the subsystems hang from in the tests (g_engine, SUBSYSTEM): nothing of it runs, only its collection. It has the
// string table every test shares; the rest, a test puts its own while it needs it (tests_subsystem_scope_t).
static engine_t *g_tests_engine;

/** The types of this game library in use (game_types.h), without loading it as the game: only its GameTypes, copied. False if
 * it is not there or its types are not valid (then none are in use). */
static b32
TestsUseGameTypes(char *library_path)
{
	GameTypesClear();
	platform_library_t *library = PlatformLibraryLoad(library_path);
	if(!library)
	{
		return false;
	}
	game_types_function_t *types_function = (game_types_function_t*)PlatformLibraryFunction(library, (char*)"GameTypes");
	game_types_t types = {};
	b32 b_ok = false;
	if(types_function)
	{
		types_function(&types);
		b_ok = GameTypesRead(&types, library_path);
	}
	GameTypesApplyPending(); // copied: the library can go
	PlatformLibraryUnload(library);
	return b_ok;
}

/** The real game's types (bin/game, build_tests builds it): what data/ names (its components). In use from the start; the tests
 * that use others put these back when they end. */
static b32
TestsUseRealGameTypes()
{
	return TestsUseGameTypes((char*)TESTS_LIBRARY("game"));
}

/** While it lives, the types of a test game are in use; the real game's come back at the end. */
struct tests_game_types_scope_t
{
	tests_game_types_scope_t(const char *library_path)
	{
		REQUIRE_MESSAGE(TestsUseGameTypes((char*)library_path), "bin/" << library_path << ": build it with build_tests");
	}

	~tests_game_types_scope_t()
	{
		TestsUseRealGameTypes();
	}
};

/* How many actors the tests' engine has: the configuration's default (ConfigEngineDefaults; a test checks they are the same). */
#define TESTS_MAX_ACTORS 128

static void
TestsInitEngineMemory()
{
	static bool b_initialized = false;
	if(!b_initialized)
	{
		// What the sandboxes add up to, plus room.
		u64 size = MemoryManagerSizeFor((memory_sandbox_desc_t*)k_memory_sandboxes, enum_memory_sandbox_num) + Megabyte(1);
		g_tests_engine_memory = push_arena(&g_memory.permanent, (u32)size);
		g_tests_engine_memory_original_size = g_tests_engine_memory.size;
		EngineMemoryInit(&g_tests_engine_memory, (memory_sandbox_desc_t*)k_memory_sandboxes);
		GameTypesInit(EngineRequestMemory(enum_memory_sandbox_game_types));

		g_tests_engine = push_struct_zeroed(&g_memory.permanent, engine_t); // big: not on the stack
		// Its configuration: the defaults, never the project's file (what somebody has in theirs does not change the tests).
		g_tests_engine->config = ConfigBoot(&g_memory.permanent, (char*)"none");
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_Config] = g_tests_engine->config;
		static string_table_t string_table;
		StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), &g_tests_engine->shared_data);
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_StringTable] = &string_table;
		g_engine = g_tests_engine;
		b_initialized = true;
		if(!TestsUseRealGameTypes())
		{
			MESSAGE("bin/" TESTS_LIBRARY("game") " is not there or not valid: the tests that read data/ do not know the game's components");
		}
	}
}

/** While it lives, the subsystem `type` of g_engine is this one; the one before comes back at the end. */
/** The idx-th live actor in creation order: the tests name "the fourth one made". Through ActorManagerAliveActors, like the
 * engine; 0 if there are not that many. */
static actor_t*
TestsAliveActor(actor_manager_t *actor_manager, u32 idx)
{
	static u8 memory[sizeof(actor_handle_t) * TESTS_MAX_ACTORS];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(&arena, actor_manager, &count);
	return (idx < count) ? ActorManagerFindActor(actor_manager, alive[idx]) : 0;
}

struct tests_subsystem_scope_t
{
	u32 type;
	void *previous;

	tests_subsystem_scope_t(u32 subsystem_type, void *subsystem)
	{
		TestsInitEngineMemory();
		type = subsystem_type;
		previous = g_engine->shared_data.subsystems.subsystems[type];
		g_engine->shared_data.subsystems.subsystems[type] = subsystem;
	}

	~tests_subsystem_scope_t()
	{
		g_engine->shared_data.subsystems.subsystems[type] = previous;
	}
};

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
/** A level_desc_t with room for every actor (TESTS_MAX_ACTORS): two, made once, filled with garbage each time (reading must set
 * everything it uses; its array and its room stay). */
static level_desc_t*
TestsLevel(u32 slot)
{
	static level_desc_t *levels[2];
	if(!levels[slot])
	{
		levels[slot] = LevelDescCreate(&g_memory.permanent, TESTS_MAX_ACTORS);
	}
	level_desc_t *level = levels[slot];
	level_actor_desc_t *actors = level->actors;
	bytes_set(level, 0xCD, sizeof(level_desc_t));
	bytes_set(actors, 0xCD, (u32)(sizeof(level_actor_desc_t) * TESTS_MAX_ACTORS));
	level->actors = actors;
	level->actor_capacity = TESTS_MAX_ACTORS;
	return level;
}

/** Another level_desc_t of its own for a test (static: one per place that asks), with room for every actor. */
static level_desc_t*
TestsNewLevel()
{
	return LevelDescCreate(&g_memory.permanent, TESTS_MAX_ACTORS);
}

#include "game/test_game.h" // the state and the components of the test games (game_module, game_types, editor)

#include "test_smoke.cpp"
#include "test_memory.cpp"
#include "test_subsystem.cpp"
#include "test_log.cpp"
#include "test_trace.cpp"
#include "test_perf_overlay.cpp"
#include "test_math.cpp"
#include "test_window.cpp"
#include "test_input.cpp"
#include "test_string_table.cpp"
#include "test_platform.cpp"
#include "test_paths.cpp"
#include "test_events.cpp"
#include "test_input_manager.cpp"
#include "test_actions.cpp"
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
#include "test_player_controller.cpp"
#include "test_player_start.cpp"
#include "test_level_change.cpp"
#include "test_game_module.cpp"
#include "test_game_types.cpp"
#include "test_game_assets.cpp"
#include "test_game_mode.cpp"
#include "test_widgets.cpp"
#include "test_widget_tool.cpp"
#include "test_game_asset_tool.cpp"
#include "test_battle.cpp"
#include "test_dialog.cpp"
#include "test_config.cpp" // after the game's headers (test_battle) and the game module's fixture
#include "test_perf_budget.cpp"
#include "test_functional.cpp"
#include "test_perf.cpp" // run_tests performance only
#include "test_render.cpp"

int main(int arg_num, char** args)
{
	mayorana_init();
	PathsInit(); // like the engine: bin/ is the working folder, whoever runs the tests and from wherever
	return doctest::Context(arg_num, args).run();
}
