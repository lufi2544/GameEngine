/* date = December 18th 2026 */

/* The states of a character's animation: the numbers (id) its Animation asset gives them. */
enum enum_character_state
{
	CharacterState_Idle = 1,
	CharacterState_Walk,
	CharacterState_Shoot,
};

/* What the player's actions are bound with: one slot each. */
enum enum_player_action
{
	PlayerAction_MoveX,
	PlayerAction_MoveY,
	PlayerAction_Jump,
	PlayerAction_Shoot,

	PlayerAction_Num
};

#define GAME_MAX_PLAYERS   4     // one per Controllable actor of the level; only the possessed one moves
#define PLAYER_SPEED       3.0f  // world units per second
#define PLAYER_JUMP_TIME   0.4f  // seconds in the air
#define PLAYER_JUMP_HEIGHT 0.5f  // world units at the top

struct game_state_t;

/* The game's side of a Controllable actor. It listens to its actor's possession: when possessed it binds to the actions, when
 * not any more it unbinds. The other players hear nothing. */
struct player_t
{
	game_state_t *game;
	actor_handle_t actor;
	b32 b_possessed;
	event_handle_t action_binds[PlayerAction_Num];
	f32 move_x;          // what the axes said last (-1 .. 1)
	f32 move_y;
	b32 b_shoot;         // asked this frame
	f32 jump_time;       // in the air for this long; 0 = on the ground
	f32 ground_y;        // where it jumped from
};

/* The game's state: at the start of game_memory_t::permanent, all zero every time the game starts. */
struct game_state_t
{
	f32 seconds_played;           // since the game started (in the editor, since Play)
	engine_shared_data_t *shared_data; // the one of the call in progress: the listeners are called outside GameUpdate
	action_set_t *character;      // registered when it starts
	player_t players[GAME_MAX_PLAYERS];
	u32 player_count;
};
