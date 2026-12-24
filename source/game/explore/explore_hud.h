/* date = December 23rd 2026 */
#pragma once

/* What Explore shows on the screen: the credits and the deck in a corner, under them what the last quest
 * that began asks for, and over whoever (or whatever door) is near, the key that
 * interacts with it. Calls the engine. */

#define EXPLORE_HUD_ASSET    "../data/widgets/explore_hud.asset"
#define EXPLORE_PROMPT_ASSET "../data/widgets/prompt.asset"

struct explore_hud_t
{
	widget_handle_t corner;
	widget_handle_t prompt;
	actor_handle_t prompt_actor; // over whom it is
};

/** As things are now (made the first time). b_free: the player is walking; talking or with a screen open, nothing is shown. */
internal_f void
ExploreHudUpdate(explore_hud_t *hud, engine_shared_data_t *shared_data, progress_t *progress, quest_manager_t *quest_manager, explore_near_t *near, b32 b_free);

internal_f void
ExploreHudEnd(explore_hud_t *hud, engine_shared_data_t *shared_data);
