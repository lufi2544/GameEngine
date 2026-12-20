/* date = December 20th 2026 */

static const widget_element_name_desc_t k_card_widget_names[] =
{
	{ CardWidgetId_Frame, "frame" },
	{ CardWidgetId_Art,   "art"   },
	{ CardWidgetId_Name,  "name"  },
	{ CardWidgetId_Stats, "stats" },
	{ CardWidgetId_Owner, "owner" },
};
static_assert((ArrayCount(k_card_widget_names)) == CardWidgetId_Num, "A name per element of the card, in enum order");

/* The frame's colour by the hero who plays it (its number - 1, round). */
static const color_t k_card_hero_colors[] =
{
	{ 0.36f, 0.22f, 0.55f, 1.0f },
	{ 0.62f, 0.34f, 0.12f, 1.0f },
	{ 0.16f, 0.42f, 0.52f, 1.0f },
	{ 0.48f, 0.16f, 0.22f, 1.0f },
};

#define BATTLE_CARD_DIM 0.45f // the frame's light when it cannot be played

internal_f void
BattleHandWidgetsOnEvent(void *context, void *payload)
{
	battle_hand_widgets_t *hand_widgets = (battle_hand_widgets_t*)context;
	widget_event_t *event = (widget_event_t*)payload;
	for(u32 slot = 0;
		slot < hand_widgets->shown_count;
		++slot)
	{
		if(event->widget.value != hand_widgets->cards[slot].value)
		{
			continue;
		}
		if(event->type == WidgetEvent_HoverBegin)
		{
			hand_widgets->hovered = slot;
		}
		else if((event->type == WidgetEvent_HoverEnd) && (hand_widgets->hovered == slot))
		{
			hand_widgets->hovered = BATTLE_NO_CARD;
		}
		else if(event->type == WidgetEvent_Clicked)
		{
			hand_widgets->clicked = slot;
		}
	}
}

global_f void
BattleHandWidgetsBegin(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data)
{
	*hand_widgets = {};
	hand_widgets->hovered = BATTLE_NO_CARD;
	hand_widgets->clicked = BATTLE_NO_CARD;
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	hand_widgets->widget_event = EventManagerBind(SUBSYSTEM(shared_data, EventManager), WidgetManagerEvent(widget_manager),
	                                              BattleHandWidgetsOnEvent, hand_widgets, EventOwner_Game);
}

internal_f void
BattleHandWidgetsDestroyCards(battle_hand_widgets_t *hand_widgets, widget_manager_t *widget_manager)
{
	for(u32 slot = 0;
		slot < BATTLE_HAND_MAX;
		++slot)
	{
		WidgetManagerDestroy(widget_manager, hand_widgets->cards[slot]);
		hand_widgets->cards[slot] = WIDGET_HANDLE_NONE;
	}
	hand_widgets->shown_count = 0;
	hand_widgets->hovered = BATTLE_NO_CARD;
	hand_widgets->clicked = BATTLE_NO_CARD;
}

/* A widget per card of the hand, with what the card says. */
internal_f void
BattleHandWidgetsMake(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data, battle_hand_t *hand, battle_units_t *units)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	player_controller_t *player = SUBSYSTEM(shared_data, PlayerController);
	BattleHandWidgetsDestroyCards(hand_widgets, widget_manager);
	for(u32 slot = 0;
		slot < hand->count;
		++slot)
	{
		battle_card_t *card = &hand->cards[slot];
		card_desc_t *desc = BattleCardDesc(card->card);
		widget_handle_t widget = WidgetManagerSpawn(widget_manager, player, (char*)BATTLE_CARD_ASSET, WIDGET_HANDLE_NONE, 0,
		                                            (widget_element_name_desc_t*)k_card_widget_names, ArrayCount(k_card_widget_names));
		hand_widgets->cards[slot] = widget;
		hand_widgets->shown[slot] = *card;
		if(!desc)
		{
			continue;
		}
		char text[48];
		WidgetManagerSetText(widget_manager, widget, CardWidgetId_Name, desc->name);
		WidgetManagerSetImage(widget_manager, widget, CardWidgetId_Art, desc->art);
		if(desc->damage > 0)
		{
			text_format(text, sizeof(text), (char*)"%d dmg r%u", desc->damage, desc->range);
		}
		else if(desc->heal > 0)
		{
			text_format(text, sizeof(text), (char*)"+%d hp r%u", desc->heal, desc->range);
		}
		else
		{
			text_format(text, sizeof(text), (char*)"+1 move");
		}
		WidgetManagerSetText(widget_manager, widget, CardWidgetId_Stats, text);
		u32 hero = BattleUnitsHeroNumber(units, card->owner);
		text_format(text, sizeof(text), (char*)"Hero %u", hero);
		WidgetManagerSetText(widget_manager, widget, CardWidgetId_Owner, text);
	}
	hand_widgets->shown_count = hand->count;
}

internal_f b32
BattleHandWidgetsChanged(battle_hand_widgets_t *hand_widgets, battle_hand_t *hand)
{
	if(hand_widgets->shown_count != hand->count)
	{
		return true;
	}
	for(u32 slot = 0;
		slot < hand->count;
		++slot)
	{
		if((hand_widgets->shown[slot].card != hand->cards[slot].card) || (hand_widgets->shown[slot].owner != hand->cards[slot].owner))
		{
			return true;
		}
	}
	return false;
}

global_f void
BattleHandWidgetsUpdate(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data, battle_hand_t *hand, battle_units_t *units,
                        u32 picked_slot, b32 b_shown)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	if(BattleHandWidgetsChanged(hand_widgets, hand))
	{
		BattleHandWidgetsMake(hand_widgets, shared_data, hand, units);
	}
	f32 first_x = -0.5f * BATTLE_CARD_SPACING * (f32)(hand_widgets->shown_count - 1);
	for(u32 slot = 0;
		slot < hand_widgets->shown_count;
		++slot)
	{
		widget_handle_t widget = hand_widgets->cards[slot];
		WidgetManagerSetWidgetVisible(widget_manager, widget, b_shown);
		b32 b_lifted = (slot == picked_slot) || (slot == hand_widgets->hovered);
		WidgetManagerSetPosition(widget_manager, widget, first_x + BATTLE_CARD_SPACING * (f32)slot, b_lifted ? -BATTLE_CARD_LIFT : 0.0f);

		u32 hero = BattleUnitsHeroNumber(units, hand->cards[slot].owner);
		color_t color = k_card_hero_colors[(hero > 0) ? ((hero - 1) % (ArrayCount(k_card_hero_colors))) : 0];
		if(!BattleHandCanPlay(hand, units, slot))
		{
			color.r *= BATTLE_CARD_DIM;
			color.g *= BATTLE_CARD_DIM;
			color.b *= BATTLE_CARD_DIM;
		}
		WidgetManagerSetColor(widget_manager, widget, CardWidgetId_Frame, color);
	}
	if(!b_shown)
	{
		hand_widgets->hovered = BATTLE_NO_CARD;
		hand_widgets->clicked = BATTLE_NO_CARD;
	}
}

global_f u32
BattleHandWidgetsTakeClick(battle_hand_widgets_t *hand_widgets)
{
	u32 clicked = hand_widgets->clicked;
	hand_widgets->clicked = BATTLE_NO_CARD;
	return clicked;
}

global_f void
BattleHandWidgetsEnd(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data)
{
	EventManagerUnbind(SUBSYSTEM(shared_data, EventManager), hand_widgets->widget_event);
	BattleHandWidgetsDestroyCards(hand_widgets, SUBSYSTEM(shared_data, WidgetManager));
	*hand_widgets = {};
}
