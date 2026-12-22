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

/* Reflected structs with lists (MY_PROPERTY(count=...)), their reflection written here as the tool writes it, read as a game's types
 * (GameModuleDataRead): what the serializer and the game types' tests use. A line, a group that has a list of its own, and the struct with
 * a list of each (of structs, of a primitive, of elements that have lists). */
struct tests_line_t
{
	name_t speaker;
	f32 delay;
};

struct tests_group_t
{
	name_t name;
	u32 *ids;
	u32 id_count;
};

struct tests_group_holder_t // a list inside a struct it has (by value): a component cannot be this either
{
	u32 value;
	tests_group_t group;
};

struct tests_lists_t
{
	name_t title;
	tests_line_t *lines;
	u32 line_count;
	f32 *weights;
	u32 weight_count;
	tests_group_t *groups;
	u32 group_count;
};

enum enum_tests_lists_meta_type
{
	TestsListsMeta_none,
	TestsListsMeta_u32,
	TestsListsMeta_f32,
	TestsListsMeta_name_t,
	TestsListsMeta_line,
	TestsListsMeta_group,
	TestsListsMeta_lists,
	TestsListsMeta_holder,

	TestsListsMeta_num
};

struct tests_lists_types_t
{
	member_definition line_members[2];
	member_definition group_members[3];
	member_definition lists_members[7];
	member_definition holder_members[2];
	type_definition types[TestsListsMeta_num];
	type_definition *table[TestsListsMeta_num];
	game_module_data_t types_of_game;

	tests_lists_types_t()
	{
		line_members[0] = { (char*)"speaker", TestsListsMeta_name_t, OFFSET_OF(tests_line_t, speaker), 0, 0 };
		line_members[1] = { (char*)"delay",   TestsListsMeta_f32,    OFFSET_OF(tests_line_t, delay),   0, 0 };

		group_members[0] = { (char*)"name",     TestsListsMeta_name_t, OFFSET_OF(tests_group_t, name), 0, 0 };
		group_members[1] = { (char*)"ids",      TestsListsMeta_u32,    OFFSET_OF(tests_group_t, ids), MemberFlag_IsPointer | MemberFlag_HasCount,
		                     OFFSET_OF(tests_group_t, id_count) };
		group_members[2] = { (char*)"id_count", TestsListsMeta_u32,    OFFSET_OF(tests_group_t, id_count), MemberFlag_IsCount, 0 };

		lists_members[0] = { (char*)"title",        TestsListsMeta_name_t, OFFSET_OF(tests_lists_t, title), 0, 0 };
		lists_members[1] = { (char*)"lines",        TestsListsMeta_line,   OFFSET_OF(tests_lists_t, lines),
		                     MemberFlag_IsPointer | MemberFlag_HasCount, OFFSET_OF(tests_lists_t, line_count) };
		lists_members[2] = { (char*)"line_count",   TestsListsMeta_u32,    OFFSET_OF(tests_lists_t, line_count), MemberFlag_IsCount, 0 };
		lists_members[3] = { (char*)"weights",      TestsListsMeta_f32,    OFFSET_OF(tests_lists_t, weights),
		                     MemberFlag_IsPointer | MemberFlag_HasCount, OFFSET_OF(tests_lists_t, weight_count) };
		lists_members[4] = { (char*)"weight_count", TestsListsMeta_u32,    OFFSET_OF(tests_lists_t, weight_count), MemberFlag_IsCount, 0 };
		lists_members[5] = { (char*)"groups",       TestsListsMeta_group,  OFFSET_OF(tests_lists_t, groups),
		                     MemberFlag_IsPointer | MemberFlag_HasCount, OFFSET_OF(tests_lists_t, group_count) };
		lists_members[6] = { (char*)"group_count",  TestsListsMeta_u32,    OFFSET_OF(tests_lists_t, group_count), MemberFlag_IsCount, 0 };

		holder_members[0] = { (char*)"value", TestsListsMeta_u32,   OFFSET_OF(tests_group_holder_t, value), 0, 0 };
		holder_members[1] = { (char*)"group", TestsListsMeta_group, OFFSET_OF(tests_group_holder_t, group), 0, 0 };

		// The primitives and name_t are the engine's (found by name); the three structs are new.
		types[TestsListsMeta_none]   = {};
		types[TestsListsMeta_u32]    = { (char*)"u32",    sizeof(u32),    0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsListsMeta_f32]    = { (char*)"f32",    sizeof(f32),    0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsListsMeta_name_t] = { (char*)"name_t", sizeof(name_t), 0, 0, TypeFlag_IsStruct,    0 };
		types[TestsListsMeta_line]   = { (char*)"tests_line_t",  sizeof(tests_line_t),  line_members,  ArrayCount(line_members),  TypeFlag_IsStruct, 0 };
		types[TestsListsMeta_group]  = { (char*)"tests_group_t", sizeof(tests_group_t), group_members, ArrayCount(group_members), TypeFlag_IsStruct, 0 };
		types[TestsListsMeta_lists]  = { (char*)"tests_lists_t", sizeof(tests_lists_t), lists_members, ArrayCount(lists_members), TypeFlag_IsStruct, 0 };
		types[TestsListsMeta_holder] = { (char*)"tests_group_holder_t", sizeof(tests_group_holder_t), holder_members, ArrayCount(holder_members),
		                                 TypeFlag_IsStruct, 0 };
		for(u32 idx = 0;
			idx < TestsListsMeta_num;
			++idx)
		{
			table[idx] = (idx == TestsListsMeta_none) ? 0 : &types[idx];
		}

		types_of_game = {};
		types_of_game.reflection = table;
		types_of_game.reflection_count = TestsListsMeta_num;
	}

	b32 Read()
	{
		return GameModuleDataRead(TestsModuleData(), &types_of_game, (char*)"tests lists");
	}
};

/** While it lives, the types of tests_lists_types_t are in use (the game's numbers of tests_lists_t...: TestsListsMetaType); the real
 * game's come back at the end. */
struct tests_lists_types_scope_t
{
	tests_lists_types_t lists_types;

	tests_lists_types_scope_t()
	{
		GameModuleDataClear(TestsModuleData(), TestsSharedData());
		REQUIRE(lists_types.Read());
		GameModuleDataApplyPending(TestsModuleData(), TestsSharedData());
	}

	~tests_lists_types_scope_t()
	{
		TestsUseRealGameModuleData();
	}
};

/** The engine's number of one of tests_lists_types_t's structs, by its name ("tests_lists_t"), once they are in use. */
static u32
TestsListsMetaType(char *name)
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
#include "test_game_module_data.cpp"
#include "test_game_assets.cpp"
#include "test_game_mode.cpp"
#include "test_widgets.cpp"
#include "test_widget_tool.cpp"
#include "test_data_asset_inspector.cpp"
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
	ComponentTypesInit(); // like the engine, before anything looks a component type up
	PathsInit(); // like the engine: bin/ is the working folder, whoever runs the tests and from wherever
	return doctest::Context(arg_num, args).run();
}
