/* date = December 23rd 2026 */

static const u32 k_deck_start[] =
{
	Card_Strike, Card_Strike, Card_Snipe, Card_Snipe, Card_Grenade, Card_Shove, Card_Shove, Card_Patch, Card_Patch, Card_Dash,
};
static_assert((ArrayCount(k_deck_start)) >= DECK_ACTIVE_MIN, "The first deck has to be enough to fight");
static_assert((ArrayCount(k_deck_start)) <= DECK_ACTIVE_MAX, "The first deck is all in use");

internal_f u32
DeckActiveCount(deck_t *deck)
{
	u32 count = 0;
	for(u32 idx = 0;
		idx < deck->count;
		++idx)
	{
		count += deck->cards[idx].b_active ? 1 : 0;
	}
	return count;
}

internal_f void
DeckStart(deck_t *deck)
{
	*deck = {};
	for(u32 idx = 0;
		idx < ArrayCount(k_deck_start);
		++idx)
	{
		DeckAdd(deck, k_deck_start[idx]);
	}
}

internal_f b32
DeckAdd(deck_t *deck, u32 card)
{
	if((card == Card_None) || (deck->count >= DECK_CARDS_MAX))
	{
		return false;
	}
	b32 b_active = DeckActiveCount(deck) < DECK_ACTIVE_MAX;
	deck->cards[deck->count].card = card;
	deck->cards[deck->count].b_active = b_active;
	++deck->count;
	return true;
}

internal_f b32
DeckRemove(deck_t *deck, u32 slot)
{
	if((slot >= deck->count) || (deck->cards[slot].b_active && (DeckActiveCount(deck) <= DECK_ACTIVE_MIN)))
	{
		return false;
	}
	for(u32 idx = slot + 1;
		idx < deck->count;
		++idx)
	{
		deck->cards[idx - 1] = deck->cards[idx];
	}
	--deck->count;
	deck->cards[deck->count] = {};
	return true;
}

internal_f b32
DeckToggle(deck_t *deck, u32 slot)
{
	if(slot >= deck->count)
	{
		return false;
	}
	u32 active = DeckActiveCount(deck);
	b32 b_active = deck->cards[slot].b_active;
	if((b_active && (active <= DECK_ACTIVE_MIN)) || (!b_active && (active >= DECK_ACTIVE_MAX)))
	{
		return false;
	}
	deck->cards[slot].b_active = !b_active;
	return true;
}

internal_f u32
DeckActiveCards(deck_t *deck, u32 *out_cards)
{
	u32 count = 0;
	for(u32 idx = 0;
		(idx < deck->count) && (count < DECK_ACTIVE_MAX);
		++idx)
	{
		if(deck->cards[idx].b_active)
		{
			out_cards[count++] = deck->cards[idx].card;
		}
	}
	return count;
}
