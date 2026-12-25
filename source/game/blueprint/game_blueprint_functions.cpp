/* date = December 24th 2026 */

/* game_blueprint_functions.h. */

internal_f b32
DialogSay(blueprint_call_t *call, game_state_t *state, soft_asset_t dialog)
{
	dialog_player_t *dialog_player = &state->dialog_player;
	if(call->b_first)
	{
		DialogStart(call->shared_data, dialog_player, dialog); // one that cannot be said (it says why) is over already
	}
	return !DialogIsActive(dialog_player);
}

internal_f b32
StoryHasHappened(game_state_t *state, enum_story story)
{
	return StoryHas(&state->progress, story);
}

internal_f void
StorySetHappened(game_state_t *state, enum_story story)
{
	StorySet(&state->progress, story);
}

internal_f b32
FlagHas(game_state_t *state, name_t flag)
{
	return ProgressHasFlag(&state->progress, flag);
}

internal_f void
FlagSet(game_state_t *state, name_t flag)
{
	ProgressSetFlag(&state->progress, flag);
}

internal_f b32
QuestIsAt(game_state_t *state, soft_asset_t quest, s32 step)
{
	quest_progress_t *progress = QuestManagerFind(&state->quest_manager, quest);
	return progress && !progress->b_finished && ((s32)progress->steps_done + 1 == step);
}

internal_f b32
QuestIsFinished(game_state_t *state, soft_asset_t quest)
{
	quest_progress_t *progress = QuestManagerFind(&state->quest_manager, quest);
	return progress && progress->b_finished;
}

internal_f s32
QuestStep(game_state_t *state, soft_asset_t quest)
{
	quest_progress_t *progress = QuestManagerFind(&state->quest_manager, quest);
	return (progress && !progress->b_finished) ? ((s32)progress->steps_done + 1) : 0;
}

internal_f b32
CreditsHas(game_state_t *state, s32 amount)
{
	return (s64)state->progress.credits >= (s64)amount;
}

internal_f void
CreditsGive(game_state_t *state, s32 amount)
{
	state->progress.credits += (amount > 0) ? (u32)amount : 0; // less than nothing gives nothing
}

internal_f void
CreditsTake(game_state_t *state, s32 amount)
{
	progress_t *progress = &state->progress;
	u32 taken = (amount > 0) ? (u32)amount : 0;
	progress->credits -= (taken < progress->credits) ? taken : progress->credits;
}

internal_f s32
CreditsCount(game_state_t *state)
{
	return (s32)state->progress.credits;
}

internal_f s32
DeckCount(game_state_t *state)
{
	return (s32)state->progress.deck.count;
}

internal_f card_list_t
DeckCards(game_state_t *state)
{
	card_list_t list = {};
	for(u32 idx = 0;
		idx < state->progress.deck.count;
		++idx)
	{
		list.cards[idx] = (enum_card)state->progress.deck.cards[idx].card;
	}
	return list;
}

internal_f b32
CardIs(enum_card card, enum_card is)
{
	return card == is;
}

internal_f void
CardGive(game_state_t *state, enum_card card)
{
	ProgressWinCard(&state->progress, card);
}

internal_f void
BattleStart(engine_shared_data_t *shared_data)
{
	GameModeManagerRequest(SUBSYSTEM(shared_data, GameModeManager), GameModeType_Battle); // the next frame, in this level
}

internal_f void
ShopOpen(game_state_t *state)
{
	state->b_shop_asked = true;
}

internal_f b32
DoorIsOpen(game_state_t *state, door_component_t *door)
{
	return StoryHas(&state->progress, door->needs);
}

internal_f void
DoorGoThrough(engine_shared_data_t *shared_data, game_state_t *state, door_component_t *door)
{
	ExploreGoThroughDoor(state, shared_data, door);
}
