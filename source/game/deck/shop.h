/* date = December 23rd 2026 */
#pragma once

/* The card shop: what it sells (k_shop_cards), at the price of each card (k_cards, battle_cards.h); it buys yours at half of it. Only
 * rules: no engine call. */

/** What it sells: their count, and each one by its index (enum_card). */
internal_f u32
ShopCardCount();

internal_f u32
ShopCardAt(u32 idx);

/** What it pays for a card; 0: it does not want it (the special ones). */
internal_f u32
ShopSellPrice(u32 card);

/** The card is bought, into the deck. False, nothing done, if there are not enough credits or no room. */
internal_f b32
ShopBuy(progress_t *progress, u32 card);

/** A card of the deck is sold. False if it is not wanted, or the deck cannot let it go (DeckRemove). */
internal_f b32
ShopSell(progress_t *progress, u32 slot);
