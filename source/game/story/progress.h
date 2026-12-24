/* date = December 23rd 2026 */
#pragma once

/* What the player has done and has, kept from one level to another while the game runs (it lives in game_state_t; it is not written to
 * disk: a game starts from the beginning). The facts of the story are a bit each (enum_story, game_components.h). */

#define PROGRESS_START_CREDITS 60
#define PROGRESS_FLAGS_MAX     64

struct progress_t
{
	u32 facts;                // a bit per enum_story
	name_t flags[PROGRESS_FLAGS_MAX]; // what the blueprints remember, by a name of their own (FlagSet "found_key"): no code needed
	u32 flag_count;
	u32 credits;
	deck_t deck;
	u32 arrive_door;          // the Door (its id) the player comes in by in the next level, 0 = where its player start says
	name_t arrive_level;      // the level the player goes to by a door or after a fight, until it is there; none = it did not come from another
	u32 card_waiting;         // a card won with the deck full: it comes in when there is room (enum_card, 0 = none)
	soft_asset_t next_dialog; // said as soon as the player is walking again (after a fight), none = none
};

/** A new game. */
internal_f void
ProgressStart(progress_t *progress);

/** That happened. Story_None: always. */
internal_f b32
StoryHas(progress_t *progress, u32 story);

internal_f void
StorySet(progress_t *progress, u32 story);

/** The mark with this name is set. */
internal_f b32
ProgressHasFlag(progress_t *progress, name_t flag);

/** Sets it, if it is not. Without room for one more (PROGRESS_FLAGS_MAX), it is logged. */
internal_f void
ProgressSetFlag(progress_t *progress, name_t flag);

/** A card won: into the deck, or waiting for room in it. */
internal_f void
ProgressWinCard(progress_t *progress, u32 card);

/** The card that waited comes in if there is room now. */
internal_f void
ProgressTakeWaitingCard(progress_t *progress);

/** Destroys the actors of the level whose StoryGate says they are not there now. Once, when the level has just been loaded. Calls the
 * engine. */
internal_f void
StoryApplyGates(engine_shared_data_t *shared_data, arena_t *arena, progress_t *progress);
