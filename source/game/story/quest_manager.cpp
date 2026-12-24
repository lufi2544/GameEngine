/* date = December 24th 2026 */

/* quest_manager.h. */

/** What a step asks for, at least once. */
internal_f u32
QuestStepTimes(quest_step_t *step)
{
	return (step->count > 0) ? step->count : 1;
}

/** Whether it is looked at: not finished, and the one it needs is. */
internal_f b32
QuestManagerIsWaiting(quest_manager_t *quest_manager, quest_progress_t *progress, quest_asset_t *quest)
{
	if(progress->b_finished)
	{
		return false;
	}
	if(NameIsNone(quest->needs.path))
	{
		return true;
	}
	quest_progress_t *needed = QuestManagerFind(quest_manager, quest->needs);
	return needed && needed->b_finished;
}

/** One step more: its blueprint is told, and that it is over after the last one. */
internal_f void
QuestManagerAdvance(quest_manager_t *quest_manager, u32 quest_idx, quest_asset_t *quest, happened_t *happened)
{
	quest_progress_t *progress = &quest_manager->quests[quest_idx];
	++progress->steps_done;
	progress->count = 0;
	progress->b_finished = (progress->steps_done >= QuestStepCount(quest));
	quest_manager->last_begun = quest_idx + 1;
	LOG(LogGame, Log, "Quest %s: step %u done%s", NameText(progress->quest.path), progress->steps_done, progress->b_finished ? ", finished" : "");
	if(NameIsNone(quest->blueprint.path))
	{
		return;
	}
	blueprint_call_t call = {};
	call.shared_data = happened->shared_data;
	call.actor = happened->actor;
	call.blueprint = quest->blueprint;
	u32 heard = OnQuestStep(&call, (s32)progress->steps_done);
	if(progress->b_finished)
	{
		heard += OnQuestFinished(&call);
	}
	happened->b_heard = happened->b_heard || (heard > 0);
}

/* The broadcast: which quests waited for this. */
internal_f void
QuestManagerOnHappened(void *context, void *payload)
{
	quest_manager_t *quest_manager = (quest_manager_t*)context;
	happened_t *happened = (happened_t*)payload;

	// Which ones wait for it now: one that starts to wait because of this does not count it.
	b32 b_waited[QUESTS_MAX] = {};
	for(u32 idx = 0;
		idx < quest_manager->quest_count;
		++idx)
	{
		quest_progress_t *progress = &quest_manager->quests[idx];
		quest_asset_t *quest = ASSET_GET(happened->shared_data, progress->quest, Quest);
		if(!quest || (progress->steps_done >= QuestStepCount(quest)) || !QuestManagerIsWaiting(quest_manager, progress, quest))
		{
			continue;
		}
		quest_step_t *step = &quest->steps[progress->steps_done];
		b_waited[idx] = (step->when == happened->what) && NameEquals(step->who, happened->who);
	}

	// Each of those counts it.
	for(u32 idx = 0;
		idx < quest_manager->quest_count;
		++idx)
	{
		if(!b_waited[idx])
		{
			continue;
		}
		quest_progress_t *progress = &quest_manager->quests[idx];
		quest_asset_t *quest = ASSET_GET(happened->shared_data, progress->quest, Quest);
		++progress->count;
		if(progress->count >= QuestStepTimes(&quest->steps[progress->steps_done]))
		{
			QuestManagerAdvance(quest_manager, idx, quest, happened);
		}
	}
}

internal_f void
QuestManagerInit(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, arena_t *arena)
{
	*quest_manager = {};
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	quest_manager->happened_event = EventManagerCreateEvent(event_manager, (char*)"happened", EventOwner_Game);
	EventManagerBind(event_manager, quest_manager->happened_event, QuestManagerOnHappened, quest_manager, EventOwner_Game);

	SCRATCH_ARENA(arena);
	u32 count = 0;
	name_t *paths = AssetRegistryAssetsOfType(temp_arena, SUBSYSTEM(shared_data, AssetRegistry), GameType_Quest, &count);
	if(count > QUESTS_MAX)
	{
		LOG(LogGame, Error, "There are %u quests and only %u fit (QUESTS_MAX)", count, QUESTS_MAX);
		count = QUESTS_MAX;
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		quest_manager->quests[idx].quest.path = paths[idx];
	}
	quest_manager->quest_count = count;
}

internal_f b32
QuestManagerHappened(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, u32 what, name_t who, actor_handle_t actor)
{
	if(NameIsNone(who))
	{
		return false;
	}
	happened_t happened = {};
	happened.shared_data = shared_data;
	happened.what = what;
	happened.who = who;
	happened.actor = actor;
	EventManagerBroadcast(SUBSYSTEM(shared_data, EventManager), quest_manager->happened_event, &happened);
	return happened.b_heard;
}

internal_f quest_progress_t*
QuestManagerFind(quest_manager_t *quest_manager, soft_asset_t quest)
{
	for(u32 idx = 0;
		idx < quest_manager->quest_count;
		++idx)
	{
		if(NameEquals(quest_manager->quests[idx].quest.path, quest.path))
		{
			return &quest_manager->quests[idx];
		}
	}
	return 0;
}

internal_f b32
QuestManagerWriteStep(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, char *text, u32 size)
{
	// The last one that went on, or if it is finished, another one that is not.
	quest_progress_t *shown = quest_manager->last_begun ? &quest_manager->quests[quest_manager->last_begun - 1] : 0;
	for(u32 idx = 0;
		shown && shown->b_finished && (idx < quest_manager->quest_count);
		++idx)
	{
		quest_progress_t *progress = &quest_manager->quests[idx];
		if((progress->steps_done > 0) && !progress->b_finished)
		{
			shown = progress;
		}
	}
	if(!shown || shown->b_finished)
	{
		return false;
	}
	quest_asset_t *quest = ASSET_GET(shared_data, shown->quest, Quest);
	if(!quest || (shown->steps_done >= QuestStepCount(quest)))
	{
		return false;
	}
	quest_step_t *step = &quest->steps[shown->steps_done];
	char *title = NameIsNone(quest->title) ? (char*)"" : NameText(quest->title);
	char *what = NameIsNone(step->text) ? (char*)"" : NameText(step->text);
	if(QuestStepTimes(step) > 1)
	{
		text_format(text, size, (char*)"%s: %s (%u/%u)", title, what, shown->count, QuestStepTimes(step));
	}
	else
	{
		text_format(text, size, (char*)"%s: %s", title, what);
	}
	return true;
}
