/* date = December 20th 2026 */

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
BattleHandWidgetsMake(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data, battle_hand_t *hand)
{
	BattleHandWidgetsDestroyCards(hand_widgets, SUBSYSTEM(shared_data, WidgetManager));
	for(u32 slot = 0;
		slot < hand->count;
		++slot)
	{
		hand_widgets->cards[slot] = CardWidgetMake(shared_data, (char*)CARD_WIDGET_ASSET, hand->cards[slot]);
		hand_widgets->shown[slot] = hand->cards[slot];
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
		if(hand_widgets->shown[slot] != hand->cards[slot])
		{
			return true;
		}
	}
	return false;
}

global_f void
BattleHandWidgetsUpdate(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data, battle_hand_t *hand,
                        u32 picked_slot, b32 b_shown)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	if(BattleHandWidgetsChanged(hand_widgets, hand))
	{
		BattleHandWidgetsMake(hand_widgets, shared_data, hand);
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

		// Echo says what it would repeat now.
		card_desc_t *repeated = (hand->cards[slot] == Card_Echo) ? BattleCardDesc(hand->last_card) : 0;
		WidgetManagerSetText(widget_manager, widget, CardWidgetId_Note, repeated ? repeated->name : (char*)"");
		CardWidgetSetLit(shared_data, widget, hand->cards[slot], BattleHandCanPlay(hand, slot));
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
