/* date = December 18th 2026 */

/* The game's state: at the start of game_memory_t::permanent, the same bytes before and after a reload. Plain data
 * only: no pointers into the DLL (functions, string literals). */
struct game_state_t
{
	f32 seconds_played; // while the game runs (in the editor, only in Play)
};
