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

/* What a game declares, as the tests keep it (the engine's GameModule keeps its own): read here, added to the engine's tables. */
static game_module_data_registry_t g_tests_module_data;

static void TestsInitEngineMemory();
static engine_shared_data_t* TestsSharedData();

/** Memory for the copy of what a game declares of a game module made by a test (GameModuleInit cuts it from it: give it a copy). */
static arena_t
TestsGameModuleMemory()
{
	static arena_t memory = {};
	if(!memory.data)
	{
		memory = push_arena(&g_memory.permanent, GameModuleDataMemoryFor() + Kilobyte(4));
	}
	return memory;
}

/** The tests' copy of what a game declares (GameModuleDataRead, GameModuleDataApplyPending...). */
static game_module_data_registry_t*
TestsModuleData()
{
	TestsInitEngineMemory();
	return &g_tests_module_data;
}

/** The types of this game library in use (game_module_data.h), without loading it as the game: only its GameModuleData, copied. False if
 * it is not there or its types are not valid (then none are in use). */
static b32
TestsUseGameModuleData(char *library_path)
{
	GameModuleDataClear(TestsModuleData(), TestsSharedData());
	platform_library_t *library = PlatformLibraryLoad(library_path);
	if(!library)
	{
		return false;
	}
	game_module_data_function_t *types_function = (game_module_data_function_t*)PlatformLibraryFunction(library, (char*)"GameModuleData");
	game_module_data_t types = {};
	b32 b_ok = false;
	if(types_function)
	{
		types_function(&types);
		b_ok = GameModuleDataRead(TestsModuleData(), &types, library_path);
	}
	GameModuleDataApplyPending(TestsModuleData(), TestsSharedData()); // copied: the library can go
	PlatformLibraryUnload(library);
	return b_ok;
}

/** The real game's types (bin/game, build_tests builds it): what data/ names (its components). In use from the start; the tests
 * that use others put these back when they end. */
static b32
TestsUseRealGameModuleData()
{
	return TestsUseGameModuleData((char*)TESTS_LIBRARY("game"));
}

/** While it lives, the types of a test game are in use; the real game's come back at the end. */
struct tests_game_module_data_scope_t
{
	tests_game_module_data_scope_t(const char *library_path)
	{
		REQUIRE_MESSAGE(TestsUseGameModuleData((char*)library_path), "bin/" << library_path << ": build it with build_tests");
	}

	~tests_game_module_data_scope_t()
	{
		TestsUseRealGameModuleData();
	}
};

/* A reflected struct with fixed arrays (MemberFlag_IsArray), its reflection written here as the tool writes it, read as a game's types
 * (GameModuleDataRead): what the serializer and the game types' tests use. A line, and the struct with an array of a primitive, of lines
 * and of names. */
struct tests_line_t
{
	name_t speaker;
	f32 delay;
};

struct tests_arrays_t
{
	name_t title;
	f32 weights[4];
	tests_line_t lines[3];
	name_t names[2];
	u32 after;
};

enum enum_tests_arrays_meta_type
{
	TestsArraysMeta_none,
	TestsArraysMeta_u32,
	TestsArraysMeta_f32,
	TestsArraysMeta_name_t,
	TestsArraysMeta_line,
	TestsArraysMeta_arrays,

	TestsArraysMeta_num
};

struct tests_arrays_types_t
{
	member_definition line_members[2];
	member_definition arrays_members[5];
	type_definition types[TestsArraysMeta_num];
	type_definition *table[TestsArraysMeta_num];
	game_module_data_t types_of_game;

	tests_arrays_types_t()
	{
		line_members[0] = { (char*)"speaker", TestsArraysMeta_name_t, OFFSET_OF(tests_line_t, speaker), 0, 0 };
		line_members[1] = { (char*)"delay",   TestsArraysMeta_f32,    OFFSET_OF(tests_line_t, delay),   0, 0 };

		arrays_members[0] = { (char*)"title",   TestsArraysMeta_name_t, OFFSET_OF(tests_arrays_t, title),   0, 0 };
		arrays_members[1] = { (char*)"weights", TestsArraysMeta_f32,    OFFSET_OF(tests_arrays_t, weights), MemberFlag_IsArray, 4 };
		arrays_members[2] = { (char*)"lines",   TestsArraysMeta_line,   OFFSET_OF(tests_arrays_t, lines),   MemberFlag_IsArray, 3 };
		arrays_members[3] = { (char*)"names",   TestsArraysMeta_name_t, OFFSET_OF(tests_arrays_t, names),   MemberFlag_IsArray, 2 };
		arrays_members[4] = { (char*)"after",   TestsArraysMeta_u32,    OFFSET_OF(tests_arrays_t, after),   0, 0 };

		// The primitives and name_t are the engine's (found by name); the structs are new.
		types[TestsArraysMeta_none]   = {};
		types[TestsArraysMeta_u32]    = { (char*)"u32",    sizeof(u32),    0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsArraysMeta_f32]    = { (char*)"f32",    sizeof(f32),    0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsArraysMeta_name_t] = { (char*)"name_t", sizeof(name_t), 0, 0, TypeFlag_IsStruct,    0 };
		types[TestsArraysMeta_line]   = { (char*)"tests_line_t",   sizeof(tests_line_t),   line_members,   ArrayCount(line_members),   TypeFlag_IsStruct, 0 };
		types[TestsArraysMeta_arrays] = { (char*)"tests_arrays_t", sizeof(tests_arrays_t), arrays_members, ArrayCount(arrays_members), TypeFlag_IsStruct, 0 };
		for(u32 idx = 0;
			idx < TestsArraysMeta_num;
			++idx)
		{
			table[idx] = (idx == TestsArraysMeta_none) ? 0 : &types[idx];
		}

		types_of_game = {};
		types_of_game.reflection = table;
		types_of_game.reflection_count = TestsArraysMeta_num;
	}

	b32 Read()
	{
		return GameModuleDataRead(TestsModuleData(), &types_of_game, (char*)"tests arrays");
	}
};

/** While it lives, the types of tests_arrays_types_t are in use (the game's numbers of tests_arrays_t...: TestsArraysMetaType); the real
 * game's come back at the end. */
struct tests_arrays_types_scope_t
{
	tests_arrays_types_t arrays_types;

	tests_arrays_types_scope_t()
	{
		GameModuleDataClear(TestsModuleData(), TestsSharedData());
		REQUIRE(arrays_types.Read());
		GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	}

	~tests_arrays_types_scope_t()
	{
		TestsUseRealGameModuleData();
	}
};

/** The engine's number of one of tests_arrays_types_t's structs, by its name ("tests_arrays_t"), once they are in use. */
static u32
TestsArraysMetaType(char *name)
{
	u32 meta_type = ReflectionFindTypeByName(name);
	REQUIRE(meta_type != MetaType_none);
	return meta_type;
}

/** The tests engine's subsystems (its string table is TestsLevelStrings's): what a function that reads files is given. */
static engine_shared_data_t*
TestsSharedData()
{
	TestsInitEngineMemory();
	return &g_tests_engine->shared_data;
}

/** Memory for the reflected assets' slots of an asset manager made by a test (AssetManagerInit cuts them from it: give it a copy). */
static arena_t
TestsReflectedAssetMemory()
{
	static arena_t memory = {};
	if(!memory.data)
	{
		u64 size = (u64)REFLECTED_ASSETS_MAX * REFLECTED_ASSET_SIZE_MAX;
		memory.data = (u8*)push_size(&g_memory.permanent, size);
		memory.size = size;
	}
	return memory;
}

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

		// The tests' copy of what a game declares: memory of its own (the game module's sandbox is the fixtures').
		static arena_t module_data_memory = push_arena(&g_memory.permanent, GameModuleDataMemoryFor() + Kilobyte(4));
		GameModuleDataInit(&g_tests_module_data, &module_data_memory);

		g_tests_engine = push_struct_zeroed(&g_memory.permanent, engine_t); // big: not on the stack
		// Its configuration: the defaults, never the project's file (what somebody has in theirs does not change the tests).
		g_tests_engine->config = ConfigBoot(&g_memory.permanent, (char*)"none");
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_Config] = g_tests_engine->config;
		static string_table_t string_table;
		StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), &g_tests_engine->shared_data);
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_StringTable] = &string_table;
		// The game modes there are go to a game mode manager: one for the tests (a fixture puts its own over it).
		static game_mode_manager_t game_mode_manager;
		GameModeManagerInit(&game_mode_manager, 0, &g_tests_engine->shared_data);
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_GameModeManager] = &game_mode_manager;
		// Who calls the game's components: nobody has registered any.
		static component_manager_t component_manager;
		ComponentManagerInit(&component_manager, 0, &g_tests_engine->shared_data);
		g_tests_engine->shared_data.subsystems.subsystems[Subsystem_ComponentManager] = &component_manager;
		g_engine = g_tests_engine;
		b_initialized = true;
		if(!TestsUseRealGameModuleData())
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

#include "game/test_game.h" // the state and the components of the test games (game_module, game_module_data, editor)

/** The strings every test shares. */
static string_table_t*
TestsLevelStrings()
{
	TestsInitEngineMemory();
	return SUBSYSTEM(&g_tests_engine->shared_data, StringTable); // the tests engine's: what the subsystems use too
}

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
#include "test_blueprint.cpp"
#include "test_camera_component.cpp"
#include "test_editor.cpp"
#include "test_editor_browser.cpp"
#include "test_asset_references.cpp"
#include "test_asset_files.cpp"
#include "test_telemetry.cpp"
#include "test_animation_tool.cpp"
#include "test_reflection.cpp"
#include "test_text.cpp"
#include "test_command_line.cpp"
#include "test_serializer.cpp"
#include "test_level_file.cpp"
#include "test_actor_difference.cpp"
#include "test_project.cpp" // after the readers of files (test_level_file)
#include "test_project_selector.cpp" // after the projects of the tests (test_project) and the UI of the editor's
#include "test_player_controller.cpp"
#include "test_player_start.cpp"
#include "test_gameplay_tags.cpp"
#include "test_level_change.cpp"
#include "test_game_module.cpp"
#include "test_game_module_data.cpp"
#include "test_game_assets.cpp"
#include "test_game_mode.cpp"
#include "test_component_manager.cpp"
#include "test_widgets.cpp"
#include "test_widget_tool.cpp"
#include "test_data_asset_inspector.cpp"
#include "test_blueprint_editor.cpp"
#include "test_editor_menu.cpp"
#include "test_editor_tab.cpp" // after the Data Asset of the tests (test_data_asset_inspector)
#include "test_battle.cpp"
#include "test_dialog.cpp"
#include "test_editor_text_import.cpp" // after the game's code (test_battle)
#include "test_block24.cpp" // after the fixtures of the battle and of the dialogs
#include "test_quest.cpp" // after the fixture of Block 24
#include "test_config.cpp" // after the game's headers (test_battle) and the game module's fixture
#include "test_perf_budget.cpp"
#include "test_functional.cpp"
#include "test_render.cpp"
#include "test_cook.cpp" // after the functions that launch the engine and read images
#include "test_editor_script.cpp" // after the functions that launch the editor (test_functional) and compare images (test_render)
#include "test_perf.cpp" // run_tests performance only

int main(int arg_num, char** args)
{
	mayorana_init();
	ComponentTypesInit(); // like the engine, before anything looks a component type up
	PathsInit(); // like the engine, whoever runs the tests and from wherever
	PathsSetProject((char*)TESTS_PROJECT); // the working folder is the project's: "../data/" is its content
	return doctest::Context(arg_num, args).run();
}
