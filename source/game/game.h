/* date = December 18th 2026 */

/* The states of a character's animation: the numbers (id) its Animation asset gives them. */
enum enum_character_state
{
	CharacterState_Idle = 1,
	CharacterState_Walk,
	CharacterState_Shoot,
};

#define PLAYER_SPEED       3.0f  // world units per second
#define PLAYER_JUMP_TIME   0.4f  // seconds in the air
#define PLAYER_JUMP_HEIGHT 0.5f  // world units at the top

/* What the game keeps of its player: what the actions said (their callbacks write it) and what its actor is doing. It moves the
 * actor the engine possesses (GameUpdate): which one is the engine's business. */
struct player_t
{
	actor_handle_t actor; // the possessed one this is about; another one possessed starts it again
	f32 move_x;           // what the axes said last (-1 .. 1)
	f32 move_y;
	b32 b_jump;           // asked this frame
	b32 b_shoot;
	f32 jump_time;        // in the air for this long; 0 = on the ground
	f32 ground_y;         // where it jumped from
};

/* The game's state: at the start of game_memory_t::permanent, all zero every time the game starts. */
struct game_state_t
{
	f32 seconds_played; // since the game started (in the editor, since Play)
	player_t player;
};
