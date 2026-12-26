/* date = December 23rd 2026 */

static const widget_element_name_desc_t k_battle_result_names[] =
{
	{ BattleResultId_Title,    "title"    },
	{ BattleResultId_Line,     "line"     },
	{ BattleResultId_Text,     "text"     },
	{ BattleResultId_Continue, "continue" },
};
static_assert((ArrayCount(k_battle_result_names)) == BattleResultId_Num, "A name per element of the result, in enum order");

#define BATTLE_RESULT_CARD_Y 52.0f // the card won, design pixels over its usual place at the bottom

internal_f void
BattleResultOnWidgetEvent(void *context, void *payload)
{
	battle_result_t *result = (battle_result_t*)context;
	widget_event_t *event = (widget_event_t*)payload;
	if((result->widget.value != 0) && (event->widget.value == result->widget.value) && (event->id == BattleResultId_Continue) &&
	   (event->type == WidgetEvent_Clicked))
	{
		result->b_continue = true;
	}
}

internal_f void
BattleResultBegin(battle_result_t *result, engine_shared_data_t *shared_data, arena_t *arena)
{
	*result = {};
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		(idx < count) && !result->b_reward;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		battle_reward_component_t *reward = actor ? GAME_ACTOR_FIND_COMPONENT(actor, BattleReward) : 0;
		if(reward)
		{
			result->reward = *reward; // a copy: its actor may be one that falls
			result->b_reward = true;
		}
	}
	result->widget_event = EventManagerBind(SUBSYSTEM(shared_data, EventManager), WidgetManagerEvent(SUBSYSTEM(shared_data, WidgetManager)),
	                                        BattleResultOnWidgetEvent, result, EventOwner_Game);
}

/* The screen: what was won, or that it can be tried again. */
internal_f void
BattleResultShow(battle_result_t *result, engine_shared_data_t *shared_data, b32 b_victory)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	result->widget = WidgetManagerSpawn(widget_manager, SUBSYSTEM(shared_data, PlayerController), (char*)BATTLE_RESULT_ASSET,
	                                    WIDGET_HANDLE_NONE, 0, (widget_element_name_desc_t*)k_battle_result_names,
	                                    ArrayCount(k_battle_result_names));
	card_desc_t *card = b_victory ? BattleCardDesc(result->reward.card) : 0;
	char line[WIDGET_TEXT_MAX];
	if(b_victory)
	{
		text_format(line, sizeof(line), (char*)"+%u credits", result->reward.credits);
	}
	else
	{
		text_format(line, sizeof(line), (char*)"The ghosts fade out. Tune your deck, try again.");
	}
	WidgetManagerSetText(widget_manager, result->widget, BattleResultId_Title, b_victory ? (char*)"VICTORY" : (char*)"FLATLINED");
	WidgetManagerSetText(widget_manager, result->widget, BattleResultId_Line, line);
	WidgetManagerSetText(widget_manager, result->widget, BattleResultId_Text, card ? card->text : (char*)"");
	if(card)
	{
		result->card = CardWidgetMake(shared_data, (char*)CARD_WIDGET_ASSET, result->reward.card);
		WidgetManagerSetPosition(widget_manager, result->card, 0.0f, -BATTLE_RESULT_CARD_Y - 78.0f);
	}
}

internal_f void
BattleResultUpdate(battle_result_t *result, engine_shared_data_t *shared_data, progress_t *progress, b32 b_victory, b32 b_accept)
{
	if(!result->b_reward || result->b_done)
	{
		return;
	}
	if(result->widget.value == 0)
	{
		BattleResultShow(result, shared_data, b_victory);
		return; // the press that ended the battle does not close it
	}
	if(!result->b_continue && !b_accept)
	{
		return;
	}
	result->b_done = true;
	if(b_victory)
	{
		StorySet(progress, result->reward.story);
		progress->credits += result->reward.credits;
		ProgressWinCard(progress, result->reward.card);
		progress->next_dialog = result->reward.dialog;
	}
	if(!NameIsNone(result->reward.level))
	{
		progress->arrive_door = 0;
		progress->arrive_level = result->reward.level;
		PlayerControllerGoToLevel(shared_data, NameText(result->reward.level));
	}
}

internal_f void
BattleResultEnd(battle_result_t *result, engine_shared_data_t *shared_data)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	EventManagerUnbind(SUBSYSTEM(shared_data, EventManager), result->widget_event);
	WidgetManagerDestroy(widget_manager, result->widget);
	WidgetManagerDestroy(widget_manager, result->card);
	*result = {};
}
