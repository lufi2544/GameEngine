/* date = December 24th 2026 */

/* game_blueprint_functions.h. */

/** The game's state: what GameInit registered the functions with. */
internal_f game_state_t*
BlueprintCallGameState(blueprint_call_t *call)
{
	return (game_state_t*)call->context;
}

internal_f b32
DialogSay(blueprint_call_t *call, soft_asset_t dialog)
{
	dialog_player_t *dialog_player = &BlueprintCallGameState(call)->dialog_player;
	if(call->b_first)
	{
		DialogStart(call->shared_data, dialog_player, dialog); // one that cannot be said (it says why) is over already
	}
	return !DialogIsActive(dialog_player);
}

internal_f b32
StoryHasHappened(blueprint_call_t *call, enum_story story)
{
	return StoryHas(&BlueprintCallGameState(call)->progress, story);
}

internal_f void
StorySetHappened(blueprint_call_t *call, enum_story story)
{
	StorySet(&BlueprintCallGameState(call)->progress, story);
}

internal_f b32
FlagHas(blueprint_call_t *call, name_t flag)
{
	return ProgressHasFlag(&BlueprintCallGameState(call)->progress, flag);
}

internal_f void
FlagSet(blueprint_call_t *call, name_t flag)
{
	ProgressSetFlag(&BlueprintCallGameState(call)->progress, flag);
}

internal_f b32
QuestIsAt(blueprint_call_t *call, soft_asset_t quest, s32 step)
{
	quest_progress_t *progress = QuestManagerFind(&BlueprintCallGameState(call)->quest_manager, quest);
	return progress && !progress->b_finished && ((s32)progress->steps_done + 1 == step);
}

internal_f b32
QuestIsFinished(blueprint_call_t *call, soft_asset_t quest)
{
	quest_progress_t *progress = QuestManagerFind(&BlueprintCallGameState(call)->quest_manager, quest);
	return progress && progress->b_finished;
}

internal_f s32
QuestStep(blueprint_call_t *call, soft_asset_t quest)
{
	quest_progress_t *progress = QuestManagerFind(&BlueprintCallGameState(call)->quest_manager, quest);
	return (progress && !progress->b_finished) ? ((s32)progress->steps_done + 1) : 0;
}

internal_f b32
CreditsHas(blueprint_call_t *call, s32 amount)
{
	return (s64)BlueprintCallGameState(call)->progress.credits >= (s64)amount;
}

internal_f void
CreditsGive(blueprint_call_t *call, s32 amount)
{
	BlueprintCallGameState(call)->progress.credits += (amount > 0) ? (u32)amount : 0; // less than nothing gives nothing
}

internal_f void
CreditsTake(blueprint_call_t *call, s32 amount)
{
	progress_t *progress = &BlueprintCallGameState(call)->progress;
	u32 taken = (amount > 0) ? (u32)amount : 0;
	progress->credits -= (taken < progress->credits) ? taken : progress->credits;
}

internal_f s32
CreditsCount(blueprint_call_t *call)
{
	return (s32)BlueprintCallGameState(call)->progress.credits;
}

internal_f s32
DeckCount(blueprint_call_t *call)
{
	return (s32)BlueprintCallGameState(call)->progress.deck.count;
}

internal_f void
CardGive(blueprint_call_t *call, enum_card card)
{
	ProgressWinCard(&BlueprintCallGameState(call)->progress, card);
}

internal_f void
BattleStart(blueprint_call_t *call)
{
	GameModeManagerRequest(SUBSYSTEM(call->shared_data, GameModeManager), GameModeType_Battle); // the next frame, in this level
}

internal_f void
ShopOpen(blueprint_call_t *call)
{
	BlueprintCallGameState(call)->b_shop_asked = true;
}

internal_f b32
DoorIsOpen(blueprint_call_t *call, door_component_t *door)
{
	return StoryHas(&BlueprintCallGameState(call)->progress, door->needs);
}

internal_f void
DoorGoThrough(blueprint_call_t *call, door_component_t *door)
{
	ExploreGoThroughDoor(BlueprintCallGameState(call), call->shared_data, door);
}
