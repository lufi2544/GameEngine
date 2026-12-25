/* date = December 18th 2026 */

/* The states of a character's animation: the numbers (id) its Animation asset gives them. */
enum enum_character_state
{
	CharacterState_Idle = 1,
	CharacterState_Walk,
	CharacterState_Shoot, // its attack, whatever it is with
	CharacterState_Hurt,  // somebody hit it; it goes back to idle by itself
};

/* The game's modes are the rules of each part of the game: Explore (walking around with the possessed character, the default) and Battle (the
 * fight by turns). Each one is its state, marked MY_STRUCT(GameMode=...) in its own folder: enum_game_mode_type and their tables are generated.
 * A level says which one it is played with (game_mode "Battle"). */

/* The block the modes' states share, one mode at a time (the game mode manager zeroes what a mode takes at its begin): from the
 * permanent memory, once, when the game starts. */
#define GAME_MODE_STATE_MAX_SIZE Megabyte(1)

/* What the actions said (their callbacks write it): the player's controls, whatever the mode. The one-shot ones (jump, shoot, select...)
 * are of this frame: the mode in use reads them and lets them go at the end of its frame (GameControlsEndFrame). */
struct game_controls_t
{
	f32 move_x; // what the axes said last (-1 .. 1)
	f32 move_y;
	b32 b_jump; // asked this frame
	b32 b_shoot;
	b32 b_select;
	b32 b_cancel;
	b32 b_end_turn;
	b32 b_advance; // a dialog's next letters or line
	b32 b_interact; // talk to whoever is near, or go through a door
	b32 b_deck; // the player's cards
};

/** The one-shot controls go at the end of a mode's frame, used or not: one that this mode does not use is not the next one's. */
internal_f void
GameControlsEndFrame(game_controls_t *controls)
{
	controls->b_jump = false;
	controls->b_shoot = false;
	controls->b_select = false;
	controls->b_cancel = false;
	controls->b_end_turn = false;
	controls->b_advance = false;
	controls->b_interact = false;
	controls->b_deck = false;
}

/* The game's state: at the start of game_memory_t::permanent, all zero every time the game starts. Only what every mode shares:
 * what is only of a mode is in that mode's state. */
MY_STRUCT(GameState)
struct game_state_t
{
	f32 seconds_played; // since the game started (in the editor, since Play)
	game_controls_t controls;
	progress_t progress;           // what the player has done and has (story/progress.h)
	quest_manager_t quest_manager; // the quests, and what happens that they wait for (story/quest_manager.h)
	b32 b_shop_asked;              // a blueprint wants the card shop open (ShopOpen): Explore opens it
	dialog_player_t dialog_player; // the dialog being said, whatever the mode (dialog/dialog_player.h)
};

/** The state is always at the start of the permanent memory: GameInit puts it there. */
internal_f game_state_t*
GameState(game_memory_t *memory)
{
	return (game_state_t*)memory->permanent.data;
}
