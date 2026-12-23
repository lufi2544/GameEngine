/* date = December 23rd 2026 */
#pragma once

/* The player's cards: everything they own (at most DECK_CARDS_MAX, a card may be there several times) and which of them are in use
 * (at most DECK_ACTIVE_MAX): a battle draws from those (battle_hand.h). Only rules: no engine call. */

#define DECK_CARDS_MAX  25
#define DECK_ACTIVE_MAX 15
#define DECK_ACTIVE_MIN 5  // a hand: fewer in use and there is nothing to fight with

struct deck_card_t
{
	u32 card; // enum_card
	b32 b_active;
};

struct deck_t
{
	deck_card_t cards[DECK_CARDS_MAX];
	u32 count;
};

/** The cards the game starts with, all in use. */
internal_f void
DeckStart(deck_t *deck);

/** One more card, in use if there is room for it. False if it owns DECK_CARDS_MAX already. */
internal_f b32
DeckAdd(deck_t *deck, u32 card);

/** Lets a card go (the rest close up). False if it is in use and only DECK_ACTIVE_MIN are. */
internal_f b32
DeckRemove(deck_t *deck, u32 slot);

/** In use or not. False if it cannot change: DECK_ACTIVE_MAX in use already, or only DECK_ACTIVE_MIN. */
internal_f b32
DeckToggle(deck_t *deck, u32 slot);

internal_f u32
DeckActiveCount(deck_t *deck);

/** The ones in use: out_cards (DECK_ACTIVE_MAX), their count. */
internal_f u32
DeckActiveCards(deck_t *deck, u32 *out_cards);
