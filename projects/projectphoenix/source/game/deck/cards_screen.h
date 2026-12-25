/* date = December 23rd 2026 */
#pragma once

/* The screen of the player's cards, over Explore: the deck (which ones are in use; or which one to let go when one more was won with the
 * deck full) and the shop (what it sells, and selling yours). A grid of cards: the mouse over one says what it does, a click does what
 * the page is for. The rules are deck.h's and shop.h's. Calls the engine. */

#define CARDS_SCREEN_ASSET "../data/widgets/cards_screen.asset"

enum enum_cards_page
{
	CardsPage_None, // closed
	CardsPage_Deck,
	CardsPage_Buy,
	CardsPage_Sell,

	CardsPage_Num
};

/* The elements of cards_screen.asset it uses. */
enum enum_cards_screen_id
{
	CardsScreenId_Title,
	CardsScreenId_Counts, // how many it has, in use, the credits
	CardsScreenId_Hint,   // what the card under the mouse does, or why a click did nothing
	CardsScreenId_Other,  // a button: from buying to selling, and back
	CardsScreenId_Close,

	CardsScreenId_Num
};

struct cards_screen_t
{
	u32 page;                          // enum_cards_page
	widget_handle_t widget;
	widget_handle_t cards[DECK_CARDS_MAX];
	u32 shown[DECK_CARDS_MAX];         // enum_card: what they show
	u32 shown_count;
	u32 hovered;                       // of the cards, DECK_CARDS_MAX = none
	u32 clicked;                       // ... since the last frame
	b32 b_other_clicked;
	b32 b_close_clicked;
	char *notice;                      // why the last click did nothing, until the mouse goes to another card
	event_handle_t widget_event;
};

internal_f b32
CardsScreenIsOpen(cards_screen_t *screen);

internal_f void
CardsScreenOpen(cards_screen_t *screen, engine_shared_data_t *shared_data, u32 page);

/** Its frame: the clicks since the last one, and what it shows. b_close: the player wants it closed. */
internal_f void
CardsScreenUpdate(cards_screen_t *screen, engine_shared_data_t *shared_data, progress_t *progress, b32 b_close);

/** Nothing if it is closed. */
internal_f void
CardsScreenClose(cards_screen_t *screen, engine_shared_data_t *shared_data);
