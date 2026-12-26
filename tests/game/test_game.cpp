/* date = December 18th 2026 */

/* The test games: small DLLs that the tests load in place of game.dll (--game). One source, several DLLs, each with its
 * own defines (build_tests.bat):
 *   test_game_a.dll, test_game_b.dll      TEST_GAME_CODE 1 / 2: count what they are asked, and say which code they are
 *   test_game_move.dll                    TEST_GAME_MOVE: moves the level's first actor when it starts
 *   test_game_animate.dll                 TEST_GAME_ANIMATE: puts the level's first actor in an animation state when it starts
 *   test_game_old.dll                     TEST_GAME_VERSION: says it was built for another GAME_API_VERSION
 *   test_game_other_structs.dll           TEST_GAME_OTHER_STRUCTS: the version is right, the size of input_t is not
 *   test_game_incomplete.dll              TEST_GAME_INCOMPLETE: does not export GameUpdate
 *   test_game_components.dll              TEST_GAME_COMPONENTS 1: a game component, Stats (GameModuleData)
 *   test_game_components_b.dll            TEST_GAME_COMPONENTS 2: the same component, with other members
 *   test_game_modes.dll                   TEST_GAME_MODES: game modes Walk and Fight that count what the engine does with them
 *   test_game_overlay.dll                 TEST_GAME_OVERLAY: a mode that paints a board of tiles on the world overlay
 *   test_game_widgets.dll                 TEST_GAME_WIDGETS: makes widgets when it starts (a HUD, a child in it, a bar over an actor)
 *   test_game_travel.dll                  TEST_GAME_TRAVEL: goes from one level to the other every TEST_GAME_TRAVEL_UPDATES frames
 *   test_game_mirror.dll                  TEST_GAME_MIRROR: every second actor of the level, mirrored */

#include "mayorana.h"

// The reflection's types (member_definition: game_api.h measures it). Its printers say printf: ours here, no CRT.
#define printf console_print
#include "reflection_includes.h"
#undef printf

#include "math_lib.h"
#include "name.h"
#include "class_desc.h"
#include "asset_types.h"
#include "input_keys.h"
#include "log_categories.h"
#include "trace_scope.h"
#include "addon_effects.h"
#include "engine_limits.h"      // MAX_ACTORS...: what actor_t is made of
#include "actor_types.h"        // handles, actor_t (read during a call)
#include "engine_shared_data.h" // the subsystems: SUBSYSTEM(shared_data, ActorManager)
#include "event_types.h"
#include "input_types.h"
#include "action_types.h"
#include "game_mode_types.h"
#include "engine_context.h"
#include "perf_budget_types.h"
#include "config_types.h"
#include "debug_draw_types.h"
#include "widget_types.h"
#include "component_types.h"
#include "blueprint_types.h"
#include "engine_api.h"
#include "game_api.h"
#include "engine_api_game.h"    // the engine's functions by their own names, LOG and TRACE

#include "game/test_game.h"

#ifndef TEST_GAME_CODE
#define TEST_GAME_CODE 0
#endif

internal_f test_game_state_t*
TestGameState(game_memory_t *memory)
{
	return (test_game_state_t*)memory->permanent.data;
}

GAME_EXPORT GAME_API_INFO(GameApiInfo)
{
	*info = GameApiInfoOfThisBuild();
#ifdef TEST_GAME_VERSION
	info->version = TEST_GAME_VERSION;
#endif
#ifdef TEST_GAME_OTHER_STRUCTS
	info->input_size += 4;
#endif
}

/////////////
/// Its types: none, or Stats with its reflection written by hand (what generate_reflection.sh would write)

#ifdef TEST_GAME_COMPONENTS

enum enum_test_game_meta_type
{
	TestGameMeta_none,
	TestGameMeta_s32,
	TestGameMeta_f32,
	TestGameMeta_u32,
	TestGameMeta_name_t,
	TestGameMeta_enum_test_team,
	TestGameMeta_stats,

	TestGameMeta_num
};

static member_definition g_test_game_team_members[] =
{
	{ "TestTeam_Blue", TestGameMeta_u32, TestTeam_Blue, MemberFlag_IsEnumField },
	{ "TestTeam_Red",  TestGameMeta_u32, TestTeam_Red,  MemberFlag_IsEnumField },
};

#if TEST_GAME_COMPONENTS == 1
typedef test_stats_component_t test_game_stats_t;
static member_definition g_test_game_stats_members[] =
{
	{ "lives", TestGameMeta_s32,            OFFSET_OF(test_stats_component_t, lives), 0                    },
	{ "speed", TestGameMeta_f32,            OFFSET_OF(test_stats_component_t, speed), 0                    },
	{ "team",  TestGameMeta_enum_test_team, OFFSET_OF(test_stats_component_t, team),  0                    },
	{ "label", TestGameMeta_name_t,         OFFSET_OF(test_stats_component_t, label), 0                    },
};
#else
typedef test_stats_component_b_t test_game_stats_t;
static member_definition g_test_game_stats_members[] =
{
	{ "shield", TestGameMeta_s32,            OFFSET_OF(test_stats_component_b_t, shield), 0                    },
	{ "lives",  TestGameMeta_s32,            OFFSET_OF(test_stats_component_b_t, lives),  0                    },
	{ "team",   TestGameMeta_enum_test_team, OFFSET_OF(test_stats_component_b_t, team),   0                    },
	{ "label",  TestGameMeta_name_t,         OFFSET_OF(test_stats_component_b_t, label),  0                    },
};
#endif

static type_definition g_test_game_module_data[] =
{
	{ 0 },
	{ "s32",            sizeof(s32),               0,                         0, TypeFlag_IsPrimitive, 0 },
	{ "f32",            sizeof(f32),               0,                         0, TypeFlag_IsPrimitive, 0 },
	{ "u32",            sizeof(u32),               0,                         0, TypeFlag_IsPrimitive, 0 },
	{ "name_t",         sizeof(name_t),            0,                         0, TypeFlag_IsStruct,    0 }, // the engine's, found by name
	{ "enum_test_team", sizeof(u32),               g_test_game_team_members,  ArrayCount(g_test_game_team_members), TypeFlag_IsEnum, 0 },
	{ "test_stats_component_t", sizeof(test_game_stats_t), g_test_game_stats_members, ArrayCount(g_test_game_stats_members), TypeFlag_IsStruct, 0 },
};
static_assert(ArrayCount(g_test_game_module_data) == TestGameMeta_num, "One type per number");

static type_definition *g_test_game_type_table[] =
{
	0, &g_test_game_module_data[1], &g_test_game_module_data[2], &g_test_game_module_data[3], &g_test_game_module_data[4], &g_test_game_module_data[5],
	&g_test_game_module_data[6],
};

static class_desc_t g_test_game_types_declared[] =
{
	{ ClassKind_Component, TEST_GAME_STATS_TYPE, "Stats", TestGameMeta_stats },
};

// What the engine calls of Stats: counted. (A real game's are generated from its Callbacks=(...).)
internal_f void
TestGameStatsOnBegin(engine_context_t *context, void *component)
{
	++TestGameState(context->memory)->component_begins;
}

internal_f void
TestGameStatsOnUpdate(engine_context_t *context, void *component)
{
	++TestGameState(context->memory)->component_updates;
}

internal_f void
TestGameStatsOnEnd(engine_context_t *context, void *component)
{
	++TestGameState(context->memory)->component_ends;
}

static component_play_callbacks_t g_test_game_component_callbacks[] =
{
	{ TEST_GAME_STATS_TYPE, TestGameStatsOnBegin, TestGameStatsOnUpdate, TestGameStatsOnEnd },
};
#endif // TEST_GAME_COMPONENTS

#ifdef TEST_GAME_MODES
static game_mode_type_desc_t g_test_game_modes[] =
{
	{ TestGameMode_Walk,         "Walk"         },
	{ TestGameMode_Fight,        "Fight"        },
	{ TestGameMode_Unregistered, "Unregistered" },
};

internal_f u32
TestGameModeStateSize(u32 type)
{
	return (type == TestGameMode_Walk) ? TEST_GAME_WALK_STATE_SIZE : TEST_GAME_FIGHT_STATE_SIZE;
}

/* Every callback: counts, and checks the frame is its own. Its update dirties its state: the next begin must find it zero. */
internal_f void
TestGameModeCheckFrame(test_game_state_t *state, game_mode_frame_t *frame, void *mode_state, b32 b_update)
{
	if(!mode_state || (b_update != (frame->input != 0)) || !frame->shared_data)
	{
		state->b_mode_frame_wrong = true;
	}
}

internal_f void
TestGameModeBegin(game_mode_frame_t *frame, void *mode_state)
{
	test_game_state_t *state = TestGameState(frame->memory);
	TestGameModeCheckFrame(state, frame, mode_state, false);
	u8 *bytes = (u8*)mode_state;
	for(u32 idx = 0;
		idx < TestGameModeStateSize(frame->type);
		++idx)
	{
		if(bytes[idx] != 0)
		{
			state->b_mode_state_dirty_at_begin = true;
		}
	}
	++state->mode_begins[frame->type];
}

internal_f void
TestGameModeUpdate(game_mode_frame_t *frame, void *mode_state)
{
	test_game_state_t *state = TestGameState(frame->memory);
	TestGameModeCheckFrame(state, frame, mode_state, true);
	bytes_set(mode_state, 0xAB, TestGameModeStateSize(frame->type));
	++state->mode_updates[frame->type];
	state->mode_dt += frame->dt;
}

internal_f void
TestGameModeEnd(game_mode_frame_t *frame, void *mode_state)
{
	test_game_state_t *state = TestGameState(frame->memory);
	TestGameModeCheckFrame(state, frame, mode_state, false);
	++state->mode_ends[frame->type];
}

static game_mode_callbacks_desc_t g_test_game_mode_callbacks[] =
{
	{ TestGameMode_Walk,  TEST_GAME_WALK_STATE_SIZE,  TestGameModeBegin, TestGameModeUpdate, TestGameModeEnd },
	{ TestGameMode_Fight, TEST_GAME_FIGHT_STATE_SIZE, TestGameModeBegin, TestGameModeUpdate, TestGameModeEnd },
	{ 9,                  4,                          TestGameModeBegin, TestGameModeUpdate, TestGameModeEnd }, // not declared
	{ TestGameMode_Unregistered, TEST_GAME_MODE_BLOCK_SIZE + 1, TestGameModeBegin, 0, 0 },                     // does not fit
};
#endif // TEST_GAME_MODES

#ifdef TEST_GAME_OVERLAY
static game_mode_type_desc_t g_test_game_overlay_modes[] =
{
	{ 1, "Board" },
};

/* The tiles of a board, 1 unit each (the editor's grid), a little gap between them, just above the floor. The one at (1, 0) is under
 * a crate in the render test, the one at (-1, 1) under a character: the overlay is drawn behind both. */
internal_f void
TestGameBoardUpdate(game_mode_frame_t *frame, void *mode_state)
{
	if(!frame->world_overlay)
	{
		return;
	}
	s32 half = TEST_GAME_BOARD_SIDE / 2;
	for(s32 z = -half;
		z <= half;
		++z)
	{
		for(s32 x = -half;
			x <= half;
			++x)
		{
			debug_color_t color = (((x + z) & 1) != 0) ? DEBUG_COLOR(0, 200, 255, 110) : DEBUG_COLOR(0, 120, 255, 90);
			if((x == 1) && (z == 0))
			{
				color = DEBUG_COLOR(255, 40, 40, 200);
			}
			if((x == -1) && (z == 1))
			{
				color = DEBUG_COLOR(255, 220, 0, 200);
			}
			f32 x0 = (f32)x - 0.46f;
			f32 x1 = (f32)x + 0.46f;
			f32 z0 = (f32)z - 0.46f;
			f32 z1 = (f32)z + 0.46f;
			vec3_t a = { x0, 0.02f, z0 };
			vec3_t b = { x1, 0.02f, z0 };
			vec3_t c = { x1, 0.02f, z1 };
			vec3_t d = { x0, 0.02f, z1 };
			DebugDrawTriangle(frame->world_overlay, a, b, c, color, 0);
			DebugDrawTriangle(frame->world_overlay, a, c, d, color, 0);
		}
	}
}

static game_mode_callbacks_desc_t g_test_game_overlay_callbacks[] =
{
	{ 1, 4, 0, TestGameBoardUpdate, 0 },
};
#endif // TEST_GAME_OVERLAY

#ifdef TEST_GAME_WIDGETS
// Its widgets' elements: the game's ids -> the names in their assets (tests/data/widgets/).
static widget_element_name_desc_t g_test_game_hud_names[] =
{
	{ 0, "title"  },
	{ 1, "bar"    },
	{ 2, "slot"   },
};

static widget_element_name_desc_t g_test_game_badge_names[] =
{
	{ 0, "count" },
};

static widget_element_name_desc_t g_test_game_bar_names[] =
{
	{ 0, "health" },
};
#endif // TEST_GAME_WIDGETS

GAME_EXPORT GAME_MODULE_DATA(GameModuleData)
{
#ifdef TEST_GAME_COMPONENTS
	types->types = g_test_game_types_declared;
	types->type_count = ArrayCount(g_test_game_types_declared);
	types->reflection = g_test_game_type_table;
	types->reflection_count = ArrayCount(g_test_game_type_table);
#endif
#ifdef TEST_GAME_MODES
	types->game_modes = g_test_game_modes;
	types->game_mode_count = ArrayCount(g_test_game_modes);
	types->game_mode_default = TestGameMode_Walk;
#endif
#ifdef TEST_GAME_OVERLAY
	types->game_modes = g_test_game_overlay_modes;
	types->game_mode_count = ArrayCount(g_test_game_overlay_modes);
	types->game_mode_default = 1;
#endif
}

/** The level's first actor, ACTOR_HANDLE_NONE if there is none (or no actors: while stopping). The handles go in the transient
 * memory, given back at once. */
internal_f actor_handle_t
TestGameFirstActor(game_memory_t *memory, engine_shared_data_t *shared_data)
{
	u64 used_before = memory->transient.used;
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(&memory->transient, SUBSYSTEM(shared_data, ActorManager), &count);
	actor_handle_t first = (count > 0) ? alive[0] : ACTOR_HANDLE_NONE;
	memory->transient.used = used_before;
	return first;
}

GAME_EXPORT GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	test_game_state_t *state = push_struct(&memory->permanent, test_game_state_t);
	// What it finds, before writing: the engine promises zero.
	state->b_dirty_start = (state->code != 0) || (state->updates != 0) || (state->b_stopped != 0);
	state->code = TEST_GAME_CODE;
#ifdef TEST_GAME_COMPONENTS
	ComponentManagerRegister(SUBSYSTEM(shared_data, ComponentManager), g_test_game_component_callbacks,
	                         ArrayCount(g_test_game_component_callbacks), memory);
#endif
#ifdef TEST_GAME_WIDGETS
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	player_controller_t *player = SUBSYSTEM(shared_data, PlayerController);
	widget_handle_t hud = WidgetManagerSpawn(widget_manager, player, (char*)"../../../tests/data/widgets/test_hud.asset", WIDGET_HANDLE_NONE, 0,
	                                         g_test_game_hud_names, ArrayCount(g_test_game_hud_names));
	WidgetManagerSetText(widget_manager, hud, 0, (char*)"Turn 1");
	WidgetManagerSetValue(widget_manager, hud, 1, 0.75f);
	widget_handle_t badge = WidgetManagerSpawn(widget_manager, player, (char*)"../../../tests/data/widgets/test_badge.asset", hud, 2,
	                                           g_test_game_badge_names, ArrayCount(g_test_game_badge_names));
	WidgetManagerSetText(widget_manager, badge, 0, (char*)"5");
	widget_handle_t bar = WidgetManagerSpawn(widget_manager, player, (char*)"../../../tests/data/widgets/test_bar.asset", WIDGET_HANDLE_NONE, 0,
	                                         g_test_game_bar_names, ArrayCount(g_test_game_bar_names));
	WidgetManagerSetValue(widget_manager, bar, 0, 0.6f);
	vec3_t over_head = { 0.0f, 2.0f, 0.0f };
	WidgetManagerFollowActor(widget_manager, bar, TestGameFirstActor(memory, shared_data), over_head);
#endif
#ifdef TEST_GAME_OVERLAY
	void *board_memory = push_size(&memory->permanent, 16);
	GameModeManagerRegister(SUBSYSTEM(shared_data, GameModeManager), g_test_game_overlay_callbacks,
	                        ArrayCount(g_test_game_overlay_callbacks), board_memory, 16, memory);
#endif
#ifdef TEST_GAME_MODES
	// Its modes' block: after its state, as the real game does.
	void *mode_memory = push_size(&memory->permanent, TEST_GAME_MODE_BLOCK_SIZE);
	state->modes_registered = GameModeManagerRegister(SUBSYSTEM(shared_data, GameModeManager), g_test_game_mode_callbacks,
	                                                  ArrayCount(g_test_game_mode_callbacks), mode_memory, TEST_GAME_MODE_BLOCK_SIZE,
	                                                  memory);
#endif

#ifdef TEST_GAME_MOVE
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	actor_t *first = ActorManagerFindActor(actor_manager, TestGameFirstActor(memory, shared_data)); // good during this call only
	if(first)
	{
		transform_t transform = first->transform;
		transform.position = { TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z };
		ActorManagerActorSetTransform(actor_manager, first->handle, &transform);
	}
#endif
#ifdef TEST_GAME_ANIMATE
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	animations_manager_t *animations_manager = SUBSYSTEM(shared_data, AnimationsManager);
	actor_handle_t first = TestGameFirstActor(memory, shared_data);
	state->b_animation_set = AnimationsManagerActorSetState(animations_manager, actor_manager, first, TEST_GAME_ANIMATION_STATE);
	state->b_animation_missing = !AnimationsManagerActorSetState(animations_manager, actor_manager, first, 99);
#endif
}

#ifndef TEST_GAME_INCOMPLETE
GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	TRACE(TestGameUpdate);
	++TestGameState(memory)->updates;
#ifdef TEST_GAME_TRAVEL
	if((TestGameState(memory)->updates % TEST_GAME_TRAVEL_UPDATES) == 0)
	{
		b32 b_away = (TestGameState(memory)->levels_loaded % 2) == 0;
		LevelRequestChange(shared_data, b_away ? (char*)TEST_GAME_TRAVEL_AWAY : (char*)TEST_GAME_TRAVEL_HOME);
	}
#endif
#ifdef TEST_GAME_ANIMATE
	AnimationsManagerActorState(SUBSYSTEM(shared_data, AnimationsManager), SUBSYSTEM(shared_data, ActorManager),
	                            TestGameFirstActor(memory, shared_data), &TestGameState(memory)->animation_state,
	                            &TestGameState(memory)->b_animation_finished);
#endif
#ifdef TEST_GAME_MIRROR
	// Asked every frame, as a game that says where everybody looks does. The handles go in the transient memory, given back.
	u64 used_before = memory->transient.used;
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(&memory->transient, SUBSYSTEM(shared_data, ActorManager), &count);
	for(u32 idx = 1;
		idx < count;
		idx += 2)
	{
		SpriteActorSetMirrored(SUBSYSTEM(shared_data, ActorManager), alive[idx], true);
	}
	memory->transient.used = used_before;
#endif
}
#endif

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	++TestGameState(memory)->levels_loaded;
#ifdef TEST_GAME_TRAVEL
	// What it counted before the change is still in its memory.
	LOG(LogGame, Log, "Travelled: level %u after %u updates", TestGameState(memory)->levels_loaded, TestGameState(memory)->updates);
	// The player controller's actor, and what its blueprint has done to it by now.
	actor_t *player_controller = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), PlayerControllerActor(SUBSYSTEM(shared_data, PlayerController)));
	LOG(LogGame, Log, "Player controller: %08x, %u components", player_controller ? ActorHandleOf(player_controller).value : 0u,
	    player_controller ? player_controller->components_num : 0u);
#endif
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	test_game_state_t *state = TestGameState(memory);
	state->b_stopped = true;
	state->stopped_by = TEST_GAME_CODE;
	// shared_data is 0: the actors are not the game's any more, it reaches none.
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	transform_t transform = {};
	state->b_moved_while_stopping = ActorManagerActorSetTransform(actor_manager, TestGameFirstActor(memory, shared_data), &transform);
	state->actors_while_stopping = ActorManagerLiveCount(actor_manager);
#ifdef TEST_GAME_ANIMATE
	state->b_animated_while_stopping = AnimationsManagerActorSetState(SUBSYSTEM(shared_data, AnimationsManager), actor_manager,
	                                                                  TestGameFirstActor(memory, shared_data), TEST_GAME_ANIMATION_STATE);
#endif
}

#include "win32_crt_memory.cpp"
