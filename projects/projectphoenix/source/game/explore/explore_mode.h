/* date = December 20th 2026 */
#pragma once

/* The Explore game mode: the possessed character walks "as the screen" (W up the screen), jumps and shoots. The game's default.
 *   explore_floor  where it can walk
 *   explore_near   whom it can talk to, which door it can go through and what it can use
 *   explore_hud    what is on the screen
 * Its interact action talks (and what the dialog leads to: a battle, the shop) goes through doors to other levels, and uses things
 * (OnInteract, in their blueprint); its deck one opens
 * the player's cards (deck/cards_screen.h). */

#include "game/explore/explore_floor.h"
#include "game/explore/explore_near.h"
#include "game/explore/explore_hud.h"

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
MY_STRUCT(GameMode=Explore, Default, Callbacks=(Begin, Update, End))
struct explore_state_t
{
	player_t player;
	explore_floor_t floor;
	explore_hud_t hud;
	cards_screen_t cards_screen;
	b32 b_talking;    // a dialog started here is being said: when it ends, what it leads to
	enum_story sets;
	u32 outcome;      // enum_dialog_outcome
};
