/* date = December 23rd 2026 */

static const widget_element_name_desc_t k_cards_screen_names[] =
{
	{ CardsScreenId_Title,  "title"  },
	{ CardsScreenId_Counts, "counts" },
	{ CardsScreenId_Hint,   "hint"   },
	{ CardsScreenId_Other,  "other"  },
	{ CardsScreenId_Close,  "close"  },
};
static_assert((ArrayCount(k_cards_screen_names)) == CardsScreenId_Num, "A name per element of the screen, in enum order");

struct cards_page_desc_t
{
	u32 page;    // enum_cards_page
	char *title;
	char *hint;  // with the mouse over no card
	u32 other;   // the page its button goes to, CardsPage_None = it has no button
	char *other_text;
};

static const cards_page_desc_t k_cards_pages[] =
{
	{ CardsPage_None, "",                      "",                                                   CardsPage_None, ""     },
	{ CardsPage_Deck, "YOUR DECK",             "Click a card to use it in fights, or to leave it out", CardsPage_None, ""     },
	{ CardsPage_Buy,  "SECOND HAND - buying",  "Click a card to buy it",                             CardsPage_Sell, "Sell" },
	{ CardsPage_Sell, "SECOND HAND - selling", "Click one of yours to sell it, for half its price",  CardsPage_Buy,  "Buy"  },
};
static_assert((ArrayCount(k_cards_pages)) == CardsPage_Num, "A row per page, in enum order");

// The grid, in design pixels from the middle of the screen.
#define CARDS_SCREEN_COLUMNS   9
#define CARDS_SCREEN_SPACING_X 68.0f
#define CARDS_SCREEN_SPACING_Y 76.0f
#define CARDS_SCREEN_TOP_Y     -78.0f

internal_f b32
CardsScreenIsOpen(cards_screen_t *screen)
{
	return screen->page != CardsPage_None;
}

internal_f void
CardsScreenOnWidgetEvent(void *context, void *payload)
{
	cards_screen_t *screen = (cards_screen_t*)context;
	widget_event_t *event = (widget_event_t*)payload;
	if(event->widget.value == screen->widget.value)
	{
		if(event->type == WidgetEvent_Clicked)
		{
			screen->b_other_clicked = screen->b_other_clicked || (event->id == CardsScreenId_Other);
			screen->b_close_clicked = screen->b_close_clicked || (event->id == CardsScreenId_Close);
		}
		return;
	}
	for(u32 idx = 0;
		idx < screen->shown_count;
		++idx)
	{
		if(event->widget.value != screen->cards[idx].value)
		{
			continue;
		}
		if(event->type == WidgetEvent_Clicked)
		{
			screen->clicked = idx;
		}
		else if(event->type == WidgetEvent_HoverBegin)
		{
			screen->hovered = idx;
			screen->notice = 0;
		}
		else if(screen->hovered == idx)
		{
			screen->hovered = DECK_CARDS_MAX;
		}
	}
}

internal_f void
CardsScreenDestroyCards(cards_screen_t *screen, engine_shared_data_t *shared_data)
{
	for(u32 idx = 0;
		idx < screen->shown_count;
		++idx)
	{
		WidgetManagerDestroy(SUBSYSTEM(shared_data, WidgetManager), screen->cards[idx]);
		screen->cards[idx] = WIDGET_HANDLE_NONE;
	}
	screen->shown_count = 0;
	screen->hovered = DECK_CARDS_MAX;
	screen->clicked = DECK_CARDS_MAX;
}

internal_f void
CardsScreenOpen(cards_screen_t *screen, engine_shared_data_t *shared_data, u32 page)
{
	CardsScreenClose(screen, shared_data);
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	screen->page = page;
	screen->hovered = DECK_CARDS_MAX;
	screen->clicked = DECK_CARDS_MAX;
	screen->widget = WidgetManagerSpawn(widget_manager, SUBSYSTEM(shared_data, PlayerController), (char*)CARDS_SCREEN_ASSET,
	                                    WIDGET_HANDLE_NONE, 0, (widget_element_name_desc_t*)k_cards_screen_names,
	                                    ArrayCount(k_cards_screen_names));
	screen->widget_event = EventManagerBind(SUBSYSTEM(shared_data, EventManager), WidgetManagerEvent(widget_manager),
	                                        CardsScreenOnWidgetEvent, screen, EventOwner_Game);
}

internal_f void
CardsScreenClose(cards_screen_t *screen, engine_shared_data_t *shared_data)
{
	if(!CardsScreenIsOpen(screen))
	{
		return;
	}
	CardsScreenDestroyCards(screen, shared_data);
	EventManagerUnbind(SUBSYSTEM(shared_data, EventManager), screen->widget_event);
	WidgetManagerDestroy(SUBSYSTEM(shared_data, WidgetManager), screen->widget);
	*screen = {};
}

/* The cards of the page: the shop's, or the deck's. */
internal_f u32
CardsScreenCount(cards_screen_t *screen, progress_t *progress)
{
	return (screen->page == CardsPage_Buy) ? ShopCardCount() : progress->deck.count;
}

internal_f u32
CardsScreenCardAt(cards_screen_t *screen, progress_t *progress, u32 idx)
{
	return (screen->page == CardsPage_Buy) ? ShopCardAt(idx) : progress->deck.cards[idx].card;
}

/* A click on a card: what the page is for. If it cannot be, why. */
internal_f void
CardsScreenClickCard(cards_screen_t *screen, progress_t *progress, u32 idx)
{
	deck_t *deck = &progress->deck;
	screen->notice = 0;
	if(screen->page == CardsPage_Buy)
	{
		if(!ShopBuy(progress, ShopCardAt(idx)))
		{
			screen->notice = (deck->count >= DECK_CARDS_MAX) ? (char*)"Your deck is full: sell one first" : (char*)"Not enough credits";
		}
		return;
	}
	if(screen->page == CardsPage_Sell)
	{
		b32 b_wanted = ShopSellPrice(deck->cards[idx].card) > 0;
		if(!ShopSell(progress, idx))
		{
			screen->notice = b_wanted ? (char*)"You need at least 5 cards in use" : (char*)"\"That one? Not for all the credits in the block.\"";
		}
		return;
	}
	if(progress->card_waiting != Card_None)
	{
		// One more was won: the one clicked leaves its place to it. Echo itself never goes.
		if((deck->cards[idx].card == Card_Echo) || !DeckRemove(deck, idx))
		{
			screen->notice = (char*)"Not that one";
		}
		ProgressTakeWaitingCard(progress);
		return;
	}
	if(!DeckToggle(deck, idx))
	{
		screen->notice = deck->cards[idx].b_active ? (char*)"A fight needs at least 5 cards" : (char*)"15 cards in use at most: leave one out first";
	}
}

/* The widgets of its cards, made again if they are not the ones of the page now. */
internal_f void
CardsScreenMakeCards(cards_screen_t *screen, engine_shared_data_t *shared_data, progress_t *progress)
{
	u32 count = CardsScreenCount(screen, progress);
	b32 b_same = (count == screen->shown_count);
	for(u32 idx = 0;
		b_same && (idx < count);
		++idx)
	{
		b_same = (screen->shown[idx] == CardsScreenCardAt(screen, progress, idx));
	}
	if(b_same)
	{
		return;
	}
	CardsScreenDestroyCards(screen, shared_data);
	for(u32 idx = 0;
		(idx < count) && (idx < DECK_CARDS_MAX);
		++idx)
	{
		u32 row = idx / CARDS_SCREEN_COLUMNS;
		u32 column = idx % CARDS_SCREEN_COLUMNS;
		screen->shown[idx] = CardsScreenCardAt(screen, progress, idx);
		screen->cards[idx] = CardWidgetMake(shared_data, (char*)CARD_WIDGET_SMALL_ASSET, screen->shown[idx]);
		WidgetManagerSetPosition(SUBSYSTEM(shared_data, WidgetManager), screen->cards[idx],
		                         ((f32)column - 0.5f * (f32)(CARDS_SCREEN_COLUMNS - 1)) * CARDS_SCREEN_SPACING_X,
		                         CARDS_SCREEN_TOP_Y + (f32)row * CARDS_SCREEN_SPACING_Y);
		++screen->shown_count;
	}
}

/* What each card says of itself in this page: lit if a click does something, and its price or if it is in use. */
internal_f void
CardsScreenShowCards(cards_screen_t *screen, engine_shared_data_t *shared_data, progress_t *progress)
{
	for(u32 idx = 0;
		idx < screen->shown_count;
		++idx)
	{
		u32 card = screen->shown[idx];
		char note[16];
		b32 b_lit = true;
		if(screen->page == CardsPage_Deck)
		{
			b_lit = progress->deck.cards[idx].b_active;
			text_format(note, sizeof(note), (char*)"%s", b_lit ? "in use" : "");
		}
		else
		{
			u32 price = (screen->page == CardsPage_Buy) ? BattleCardDesc(card)->price : ShopSellPrice(card);
			b_lit = (screen->page == CardsPage_Buy) ? (price <= progress->credits) : (price > 0);
			if(price > 0)
			{
				text_format(note, sizeof(note), (char*)"%u cr", price);
			}
			else
			{
				text_format(note, sizeof(note), (char*)"-");
			}
		}
		WidgetManagerSetText(SUBSYSTEM(shared_data, WidgetManager), screen->cards[idx], CardWidgetId_Note, note);
		CardWidgetSetLit(shared_data, screen->cards[idx], card, b_lit);
	}
}

internal_f void
CardsScreenUpdate(cards_screen_t *screen, engine_shared_data_t *shared_data, progress_t *progress, b32 b_close)
{
	if(!CardsScreenIsOpen(screen))
	{
		return;
	}
	if(b_close || screen->b_close_clicked)
	{
		CardsScreenClose(screen, shared_data);
		return;
	}

	// What was clicked.
	if(screen->b_other_clicked && (k_cards_pages[screen->page].other != CardsPage_None))
	{
		screen->page = k_cards_pages[screen->page].other;
		screen->notice = 0;
	}
	else if(screen->clicked < CardsScreenCount(screen, progress))
	{
		CardsScreenClickCard(screen, progress, screen->clicked);
	}
	screen->b_other_clicked = false;
	screen->clicked = DECK_CARDS_MAX;

	CardsScreenMakeCards(screen, shared_data, progress);
	CardsScreenShowCards(screen, shared_data, progress);

	// The texts around them.
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	cards_page_desc_t *page = (cards_page_desc_t*)&k_cards_pages[screen->page]; // the k_ table's const: cast here
	card_desc_t *waiting = (screen->page == CardsPage_Deck) ? BattleCardDesc(progress->card_waiting) : 0;
	card_desc_t *hovered = (screen->hovered < screen->shown_count) ? BattleCardDesc(screen->shown[screen->hovered]) : 0;
	char text[WIDGET_TEXT_MAX];
	if(waiting)
	{
		text_format(text, sizeof(text), (char*)"DECK FULL: click the card to drop for %s", waiting->name);
	}
	else
	{
		text_format(text, sizeof(text), (char*)"%s", page->title);
	}
	WidgetManagerSetText(widget_manager, screen->widget, CardsScreenId_Title, text);
	text_format(text, sizeof(text), (char*)"%u/%u cards   %u/%u in use   %u credits", progress->deck.count, DECK_CARDS_MAX,
	            DeckActiveCount(&progress->deck), DECK_ACTIVE_MAX, progress->credits);
	WidgetManagerSetText(widget_manager, screen->widget, CardsScreenId_Counts, text);
	char *hint = screen->notice ? screen->notice : (hovered ? hovered->text : page->hint);
	WidgetManagerSetText(widget_manager, screen->widget, CardsScreenId_Hint, hint);
	WidgetManagerSetVisible(widget_manager, screen->widget, CardsScreenId_Other, page->other != CardsPage_None);
	WidgetManagerSetText(widget_manager, screen->widget, CardsScreenId_Other, page->other_text);
}
