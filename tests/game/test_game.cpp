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
#include "engine_api.h"
#include "game_api.h"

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

GAME_EXPORT GAME_INIT(GameInit)
{
	test_game_state_t *state = push_struct(&memory->permanent, test_game_state_t);
	// What it finds, before writing: the engine promises zero.
	state->b_dirty_start = (state->code != 0) || (state->updates != 0) || (state->b_stopped != 0);
	state->code = TEST_GAME_CODE;

#ifdef TEST_GAME_MOVE
	u32 actor = 0;
	transform_t transform;
	if(api->ActorAt(0, &actor) && api->ActorTransform(actor, &transform))
	{
		transform.position = { TEST_GAME_MOVE_X, TEST_GAME_MOVE_Y, TEST_GAME_MOVE_Z };
		api->ActorSetTransform(actor, &transform);
	}
#endif
#ifdef TEST_GAME_ANIMATE
	state->b_animation_set = api->ActorSetAnimationState(0, TEST_GAME_ANIMATION_STATE);
	state->b_animation_missing = !api->ActorSetAnimationState(0, 99);
#endif
}

#ifndef TEST_GAME_INCOMPLETE
GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_TRACE(api, TestGameUpdate);
	++TestGameState(memory)->updates;
#ifdef TEST_GAME_ANIMATE
	api->ActorAnimationState(0, &TestGameState(memory)->animation_state, &TestGameState(memory)->b_animation_finished);
#endif
}
#endif

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	++TestGameState(memory)->levels_loaded;
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	test_game_state_t *state = TestGameState(memory);
	state->b_stopped = true;
	state->stopped_by = TEST_GAME_CODE;
	// The engine must refuse: the actors are not the game's any more.
	transform_t transform = {};
	state->b_moved_while_stopping = api->ActorSetTransform(0, &transform);
	state->actors_while_stopping = api->ActorCount();
#ifdef TEST_GAME_ANIMATE
	state->b_animated_while_stopping = api->ActorSetAnimationState(0, TEST_GAME_ANIMATION_STATE);
#endif
}

#include "win32_crt_memory.cpp"
