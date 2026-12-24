/* date = December 23rd 2026 */
#pragma once

/* A card on the screen, wherever it is shown (the hand of a battle, the deck, the shop, a prize): a widget filled from its row of
 * k_cards. Calls the engine. */

#define CARD_WIDGET_ASSET       "../data/widgets/card.asset"       // at the bottom of the screen
#define CARD_WIDGET_SMALL_ASSET "../data/widgets/card_small.asset" // in the middle: a grid of them

/* The elements it uses, of any of the two. */
enum enum_card_widget_id
{
	CardWidgetId_Frame, // the button: the whole card
	CardWidgetId_Art,
	CardWidgetId_Name,
	CardWidgetId_Stats,
	CardWidgetId_Note,  // what whoever shows it wants to say: its price...

	CardWidgetId_Num
};

/** Its widget, of that asset, lit and with no note. WIDGET_HANDLE_NONE if it could not be made. */
internal_f widget_handle_t
CardWidgetMake(engine_shared_data_t *shared_data, char *asset, u32 card);

/** Its frame of the colour of what it does, dim if it is not lit. */
internal_f void
CardWidgetSetLit(engine_shared_data_t *shared_data, widget_handle_t widget, u32 card, b32 b_lit);
