/* date = December 18th 2026 */

/* The game's state: at the start of game_memory_t::permanent, all zero every time the game starts. */
struct game_state_t
{
	f32 seconds_played; // since the game started (in the editor, since Play)
};
