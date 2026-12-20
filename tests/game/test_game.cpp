/* date = December 18th 2026 */

/* The test games: small DLLs that the tests load in place of game.dll (--game). One source, several DLLs, each with its
 * own defines (build_tests.bat):
 *   test_game_a.dll, test_game_b.dll      TEST_GAME_CODE 1 / 2: count what they are asked, and say which code they are
 *   test_game_move.dll                    TEST_GAME_MOVE: moves the level's first actor when it starts
 *   test_game_animate.dll                 TEST_GAME_ANIMATE: puts the level's first actor in an animation state when it starts
 *   test_game_old.dll                     TEST_GAME_VERSION: says it was built for another GAME_API_VERSION
 *   test_game_other_structs.dll           TEST_GAME_OTHER_STRUCTS: the version is right, the size of input_t is not
 *   test_game_incomplete.dll              TEST_GAME_INCOMPLETE: does not export GameUpdate */

#include "mayorana.h"

#include "math_lib.h"
#include "input_keys.h"
#include "log_categories.h"
#include "trace_scope.h"
#include "addon_effects.h"
#include "engine_config.h"      // MAX_ACTORS...: what actor_t is made of
#include "actor_types.h"        // handles, actor_t (read during a call)
#include "engine_shared_data.h" // the subsystems: SUBSYSTEM(shared_data, ActorManager)
#include "event_types.h"
#include "input_types.h"
#include "action_types.h"
#include "component_types.h"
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

#ifdef TEST_GAME_MOVE
	actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
	actor_t *first = ActorManagerFindActor(actors, TestGameFirstActor(memory, shared_data)); // good during this call only
	if(first)
	{
		transform_t transform = first->transform;
		transform.position = { TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z };
		ActorManagerActorSetTransform(actors, first->handle, &transform);
	}
#endif
#ifdef TEST_GAME_ANIMATE
	actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
	animations_manager_t *animations = SUBSYSTEM(shared_data, AnimationsManager);
	actor_handle_t first = TestGameFirstActor(memory, shared_data);
	state->b_animation_set = AnimationsManagerActorSetState(animations, actors, first, TEST_GAME_ANIMATION_STATE);
	state->b_animation_missing = !AnimationsManagerActorSetState(animations, actors, first, 99);
#endif
}

#ifndef TEST_GAME_INCOMPLETE
GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	TRACE(TestGameUpdate);
	++TestGameState(memory)->updates;
#ifdef TEST_GAME_ANIMATE
	AnimationsManagerActorState(SUBSYSTEM(shared_data, AnimationsManager), SUBSYSTEM(shared_data, ActorManager),
	                            TestGameFirstActor(memory, shared_data), &TestGameState(memory)->animation_state,
	                            &TestGameState(memory)->b_animation_finished);
#endif
}
#endif

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	++TestGameState(memory)->levels_loaded;
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	test_game_state_t *state = TestGameState(memory);
	state->b_stopped = true;
	state->stopped_by = TEST_GAME_CODE;
	// shared_data is 0: the actors are not the game's any more, it reaches none.
	actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
	transform_t transform = {};
	state->b_moved_while_stopping = ActorManagerActorSetTransform(actors, TestGameFirstActor(memory, shared_data), &transform);
	state->actors_while_stopping = ActorManagerLiveCount(actors);
#ifdef TEST_GAME_ANIMATE
	state->b_animated_while_stopping = AnimationsManagerActorSetState(SUBSYSTEM(shared_data, AnimationsManager), actors,
	                                                                  TestGameFirstActor(memory, shared_data), TEST_GAME_ANIMATION_STATE);
#endif
}

#include "win32_crt_memory.cpp"
