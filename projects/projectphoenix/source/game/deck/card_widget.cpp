/* date = December 23rd 2026 */

static const widget_element_name_desc_t k_card_widget_names[] =
{
	{ CardWidgetId_Frame, "frame" },
	{ CardWidgetId_Art,   "art"   },
	{ CardWidgetId_Name,  "name"  },
	{ CardWidgetId_Stats, "stats" },
	{ CardWidgetId_Note,  "note"  },
};
static_assert((ArrayCount(k_card_widget_names)) == CardWidgetId_Num, "A name per element of the card, in enum order");

#define CARD_WIDGET_DIM 0.35f // the frame's light when it is not lit

/* By what it does: it hits, it heals, it is Echo, anything else. */
internal_f color_t
CardWidgetColor(card_desc_t *desc)
{
	color_t color = { 0.16f, 0.36f, 0.56f, 1.0f };
	if(desc->card == Card_Echo)
	{
		color = { 0.62f, 0.2f, 0.62f, 1.0f };
	}
	else if(desc->damage > 0)
	{
		color = { 0.58f, 0.2f, 0.2f, 1.0f };
	}
	else if(desc->heal > 0)
	{
		color = { 0.14f, 0.46f, 0.3f, 1.0f };
	}
	return color;
}

internal_f void
CardWidgetSetLit(engine_shared_data_t *shared_data, widget_handle_t widget, u32 card, b32 b_lit)
{
	card_desc_t *desc = BattleCardDesc(card);
	if(!desc)
	{
		return;
	}
	color_t color = CardWidgetColor(desc);
	if(!b_lit)
	{
		color.r *= CARD_WIDGET_DIM;
		color.g *= CARD_WIDGET_DIM;
		color.b *= CARD_WIDGET_DIM;
	}
	WidgetManagerSetColor(SUBSYSTEM(shared_data, WidgetManager), widget, CardWidgetId_Frame, color);
}

internal_f widget_handle_t
CardWidgetMake(engine_shared_data_t *shared_data, char *asset, u32 card)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	card_desc_t *desc = BattleCardDesc(card);
	widget_handle_t widget = WidgetManagerSpawn(widget_manager, SUBSYSTEM(shared_data, PlayerController), asset, WIDGET_HANDLE_NONE, 0,
	                                            (widget_element_name_desc_t*)k_card_widget_names, ArrayCount(k_card_widget_names));
	if(!desc)
	{
		return widget;
	}
	WidgetManagerSetText(widget_manager, widget, CardWidgetId_Name, desc->name);
	WidgetManagerSetImage(widget_manager, widget, CardWidgetId_Art, desc->art);
	WidgetManagerSetText(widget_manager, widget, CardWidgetId_Note, (char*)"");

	// The number that matters of it.
	char text[32];
	if(desc->damage > 0)
	{
		text_format(text, sizeof(text), (char*)"%d dmg r%u", desc->damage, desc->range);
	}
	else if(desc->heal > 0)
	{
		text_format(text, sizeof(text), (char*)"+%d hp r%u", desc->heal, desc->range);
	}
	else if(desc->boost > 0)
	{
		text_format(text, sizeof(text), (char*)"+%d dmg", desc->boost);
	}
	else if(desc->b_move_again)
	{
		text_format(text, sizeof(text), (char*)"+1 move");
	}
	else
	{
		text_format(text, sizeof(text), (char*)"again");
	}
	WidgetManagerSetText(widget_manager, widget, CardWidgetId_Stats, text);
	CardWidgetSetLit(shared_data, widget, card, true);
	return widget;
}
