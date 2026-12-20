/* date = December 20th 2026 */

/* The Explore game mode: the possessed character walks "as the screen" (W up the screen), jumps and shoots. The game's default. */

#define PLAYER_SPEED       3.0f  // world units per second
#define PLAYER_JUMP_TIME   0.4f  // seconds in the air
#define PLAYER_JUMP_HEIGHT 0.5f  // world units at the top

/* The character the engine possesses, as Explore moves it: which one is the engine's business. */
struct player_t
{
	actor_handle_t actor; // the possessed one this is about; another one possessed starts it again
	f32 jump_time;        // in the air for this long; 0 = on the ground
	f32 ground_y;         // where it jumped from
};

/* Its state (the game mode block, zero at its begin). */
struct explore_state_t
{
	player_t player;
};
