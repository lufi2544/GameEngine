/* date = December 23rd 2026 */

enum enum_explore_hud_id
{
	ExploreHudId_Text,
	ExploreHudId_QuestBack, // only in the corner's widget: the box of the quest's step...
	ExploreHudId_Quest,     // ... and what it says

	ExploreHudId_Num
};

// The prompt has only the text.
static const widget_element_name_desc_t k_explore_hud_names[] =
{
	{ ExploreHudId_Text,      "text"       },
	{ ExploreHudId_QuestBack, "quest_back" },
	{ ExploreHudId_Quest,     "quest"      },
};
static_assert((ArrayCount(k_explore_hud_names)) == ExploreHudId_Num, "A name per element, in enum order");

#define EXPLORE_PROMPT_PERSON_HEIGHT 2.2f // over their head
#define EXPLORE_PROMPT_DOOR_HEIGHT   1.6f

internal_f widget_handle_t
ExploreHudSpawn(engine_shared_data_t *shared_data, char *asset, u32 name_count)
{
	return WidgetManagerSpawn(SUBSYSTEM(shared_data, WidgetManager), SUBSYSTEM(shared_data, PlayerController), asset, WIDGET_HANDLE_NONE, 0,
	                          (widget_element_name_desc_t*)k_explore_hud_names, name_count);
}

/* Over another one: made again, so it does not jump from one to the other with the old text. */
internal_f void
ExploreHudMakePrompt(explore_hud_t *hud, engine_shared_data_t *shared_data, explore_near_t *near)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	WidgetManagerDestroy(widget_manager, hud->prompt);
	hud->prompt = WIDGET_HANDLE_NONE;
	hud->prompt_actor = near->actor;
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), near->actor);
	if(!actor)
	{
		return;
	}
	unit_component_t *unit = GAME_ACTOR_FIND_COMPONENT(actor, Unit);
	vec3_t over = { 0.0f, near->trigger ? EXPLORE_PROMPT_PERSON_HEIGHT : EXPLORE_PROMPT_DOOR_HEIGHT, 0.0f };
	if(unit && (unit->bar_height > 0.0f))
	{
		over.y = unit->bar_height; // someone big
	}
	char text[WIDGET_TEXT_MAX];
	name_t name = near->door ? near->door->label : actor->name;
	if(near->interactable && !NameIsNone(near->interactable->label))
	{
		name = near->interactable->label;
	}
	text_format(text, sizeof(text), (char*)"[E] %s", !NameIsNone(name) ? NameText(name) : (near->interactable ? "Use" : "Talk"));
	hud->prompt = ExploreHudSpawn(shared_data, (char*)EXPLORE_PROMPT_ASSET, ExploreHudId_Text + 1);
	WidgetManagerSetText(widget_manager, hud->prompt, ExploreHudId_Text, text);
	WidgetManagerFollowActor(widget_manager, hud->prompt, near->actor, over);
}

internal_f void
ExploreHudUpdate(explore_hud_t *hud, engine_shared_data_t *shared_data, progress_t *progress, quest_manager_t *quest_manager, explore_near_t *near,
                 b32 b_free)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	if(hud->corner.value == 0)
	{
		hud->corner = ExploreHudSpawn(shared_data, (char*)EXPLORE_HUD_ASSET, ExploreHudId_Num);
		hud->prompt_actor = ACTOR_HANDLE_NONE;
	}
	char text[WIDGET_TEXT_MAX];
	text_format(text, sizeof(text), (char*)"%u credits   [Tab] deck %u/%u", progress->credits, DeckActiveCount(&progress->deck),
	            progress->deck.count);
	WidgetManagerSetText(widget_manager, hud->corner, ExploreHudId_Text, text);
	b32 b_quest = QuestManagerWriteStep(quest_manager, shared_data, text, sizeof(text));
	WidgetManagerSetVisible(widget_manager, hud->corner, ExploreHudId_QuestBack, b_quest);
	if(b_quest)
	{
		WidgetManagerSetText(widget_manager, hud->corner, ExploreHudId_Quest, text);
	}
	WidgetManagerSetWidgetVisible(widget_manager, hud->corner, b_free);
	if(near->actor.value != hud->prompt_actor.value)
	{
		ExploreHudMakePrompt(hud, shared_data, near);
	}
	WidgetManagerSetWidgetVisible(widget_manager, hud->prompt, b_free);
}

internal_f void
ExploreHudEnd(explore_hud_t *hud, engine_shared_data_t *shared_data)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	WidgetManagerDestroy(widget_manager, hud->corner);
	WidgetManagerDestroy(widget_manager, hud->prompt);
	*hud = {};
}
