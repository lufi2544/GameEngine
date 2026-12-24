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

	// test_game_modes.dll: what the engine did with its modes (TestGameMode_*).
	u32 modes_registered;             // what GameModeManagerRegister said
	u32 mode_begins[4];
	u32 mode_updates[4];
	u32 mode_ends[4];
	b32 b_mode_state_dirty_at_begin;  // a begin did not find its state zero
	b32 b_mode_frame_wrong;           // a callback got a frame that is not its own (type, size, input outside update)
	f32 mode_dt;                      // what its updates were given, added

	// test_game_components(_b).dll: the callbacks of Stats.
	u32 component_begins;
	u32 component_updates;
	u32 component_ends;
};

// test_game_modes.dll's modes (GameModuleData), default Walk. Unregistered is declared but nothing is registered for it.
enum enum_test_game_mode
{
	TestGameMode_None,
	TestGameMode_Walk,
	TestGameMode_Fight,
	TestGameMode_Unregistered,
};
#define TEST_GAME_WALK_STATE_SIZE  16
#define TEST_GAME_FIGHT_STATE_SIZE 32
#define TEST_GAME_MODE_BLOCK_SIZE  64

// test_game_overlay.dll: its only mode paints a board of TEST_GAME_BOARD_SIDE x TEST_GAME_BOARD_SIDE tiles, centred on the origin,
// on the world overlay every frame (2 triangles each).
#define TEST_GAME_BOARD_SIDE 5

#define TEST_GAME_ANIMATION_STATE 2

// test_game_travel.dll: every TEST_GAME_TRAVEL_UPDATES frames of it, to the other level of the two.
#define TEST_GAME_TRAVEL_UPDATES 120
#define TEST_GAME_TRAVEL_HOME    "test_alley"
#define TEST_GAME_TRAVEL_AWAY    "city"

// test_game_components.dll (TEST_GAME_COMPONENTS 1) and test_game_components_b.dll (2, the same component changed): a game
// component, Stats, with its reflection written by hand as the tool writes it.
#define TEST_GAME_STATS_TYPE 64 // GAME_TYPE_FIRST

enum enum_test_team
{
	TestTeam_Blue,
	TestTeam_Red,
};

struct test_stats_component_t   // components
{
	s32 lives;
	f32 speed;
	u32 team; // enum_test_team
	name_t label;
};

struct test_stats_component_b_t // components_b: speed is gone, shield is new
{
	s32 shield;
	s32 lives;
	u32 team;
	name_t label;
};

// Where test_game_move.dll puts the first actor.
#define TEST_GAME_MOVE_X 7.0f
#define TEST_GAME_MOVE_Y 2.0f
#define TEST_GAME_MOVE_Z -3.0f
