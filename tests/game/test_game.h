/* date = December 18th 2026 */

/* The state of the test games (test_game.cpp), at the start of game_memory_t::permanent: the tests read it there. */
struct test_game_state_t
{
	u32 code;          // TEST_GAME_CODE of the DLL that started
	u32 updates;
	u32 levels_loaded;
	b32 b_dirty_start; // GameInit did not find its memory at zero
	b32 b_stopped;
	u32 stopped_by;    // TEST_GAME_CODE of the DLL whose GameShutdown ran
	b32 b_moved_while_stopping;
	u32 actors_while_stopping;

	// test_game_animate.dll, of the first actor:
	b32 b_animation_set;     // to TEST_GAME_ANIMATION_STATE, when it starts
	b32 b_animation_missing; // a state that it does not have was refused
	u32 animation_state;     // what it is in, every frame
	b32 b_animation_finished;
	b32 b_animated_while_stopping;
};

#define TEST_GAME_ANIMATION_STATE 2

// Where test_game_move.dll puts the first actor.
#define TEST_GAME_MOVE_X 7.0f
#define TEST_GAME_MOVE_Y 2.0f
#define TEST_GAME_MOVE_Z -3.0f
