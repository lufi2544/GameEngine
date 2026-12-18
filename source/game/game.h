/* date = December 18th 2026 */

/* The states of a character's animation: the numbers (id) its Animation asset gives them. */
enum enum_character_state
{
	CharacterState_Idle = 1,
	CharacterState_Walk,
	CharacterState_Shoot,
};

/* The game's state: at the start of game_memory_t::permanent, all zero every time the game starts. */
struct game_state_t
{
	f32 seconds_played; // since the game started (in the editor, since Play)
};
