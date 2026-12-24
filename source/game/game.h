/* date = December 18th 2026 */

/* The states of a character's animation: the numbers (id) its Animation asset gives them. */
enum enum_character_state
{
	CharacterState_Idle = 1,
	CharacterState_Walk,
	CharacterState_Shoot, // its attack, whatever it is with
	CharacterState_Hurt,  // somebody hit it; it goes back to idle by itself
};

/* The game's modes (game_mode_types.h): the rules of each part of the game. A level says which one it is played with
 * (game_mode "Battle"); what each one does is in its own folder (explore/, battle/) and its row in k_game_mode_callbacks. */
enum enum_game_mode_type
{
	GameModeType_None,
	GameModeType_Explore, // walking around with the possessed character: the default
	GameModeType_Battle,  // the fight by turns

	GameModeType_Num
};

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
struct game_state_t
{
	f32 seconds_played; // since the game started (in the editor, since Play)
	game_controls_t controls;
	progress_t progress;           // what the player has done and has (story/progress.h)
	quest_manager_t quest_manager; // the quests, and what happens that they wait for (story/quest_manager.h)
	b32 b_shop_asked;              // a blueprint wants the card shop open (ShopOpen): Explore opens it
	dialog_player_t dialog_player; // the dialog being said, whatever the mode (dialog/dialog_player.h)
};

/** A mode's state, with its type: the block the manager gave it (game_mode_frame_t::state). 0 (logged) if the size is not the one the
 * mode registered: the wrong type for this mode. */
internal_f void*
GameModeState(game_mode_frame_t *frame, u32 size)
{
	if(!frame->state || (frame->state_size != size))
	{
		LOG(LogGame, Error, "The state of game mode %u is %u bytes, not %u: asked with another type", frame->type, frame->state_size, size);
		return 0;
	}
	return frame->state;
}

#define GAME_MODE_STATE(frame, type) ((type*)GameModeState((frame), sizeof(type)))
