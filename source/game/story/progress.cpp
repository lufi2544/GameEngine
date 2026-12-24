/* date = December 23rd 2026 */

internal_f void
ProgressStart(progress_t *progress)
{
	*progress = {};
	progress->credits = PROGRESS_START_CREDITS;
	DeckStart(&progress->deck);
}

internal_f b32
StoryHas(progress_t *progress, u32 story)
{
	return (story == Story_None) || ((progress->facts & (1u << story)) != 0);
}

internal_f void
StorySet(progress_t *progress, u32 story)
{
	if((story != Story_None) && (story < Story_Num))
	{
		progress->facts |= (1u << story);
	}
}

internal_f b32
ProgressHasFlag(progress_t *progress, name_t flag)
{
	for(u32 idx = 0;
		idx < progress->flag_count;
		++idx)
	{
		if(NameEquals(progress->flags[idx], flag))
		{
			return true;
		}
	}
	return false;
}

internal_f void
ProgressSetFlag(progress_t *progress, name_t flag)
{
	if(NameIsNone(flag) || ProgressHasFlag(progress, flag))
	{
		return;
	}
	if(progress->flag_count == ArrayCount(progress->flags))
	{
		LOG(LogGame, Error, "No room for the mark %s (PROGRESS_FLAGS_MAX is %u)", NameText(flag), PROGRESS_FLAGS_MAX);
		return;
	}
	progress->flags[progress->flag_count++] = flag;
}

internal_f void
ProgressWinCard(progress_t *progress, u32 card)
{
	if((card != Card_None) && !DeckAdd(&progress->deck, card))
	{
		progress->card_waiting = card;
	}
}

internal_f void
ProgressTakeWaitingCard(progress_t *progress)
{
	if((progress->card_waiting != Card_None) && DeckAdd(&progress->deck, progress->card_waiting))
	{
		progress->card_waiting = Card_None;
	}
}

internal_f void
StoryApplyGates(engine_shared_data_t *shared_data, arena_t *arena, progress_t *progress)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		story_gate_component_t *gate = actor ? GAME_ACTOR_FIND_COMPONENT(actor, StoryGate) : 0;
		if(gate && (StoryHas(progress, gate->story) != (gate->b_after != 0)))
		{
			ActorManagerDestroyActor(actor_manager, alive[idx]);
		}
	}
}
