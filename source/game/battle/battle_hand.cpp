/* date = December 20th 2026 */

/* The next number of the draw (xorshift32: small, fast, the same everywhere). */
internal_f u32
BattleHandRandom(battle_hand_t *hand)
{
	u32 x = hand->random;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	hand->random = x;
	return x;
}

internal_f void
BattleHandShuffle(battle_hand_t *hand)
{
	// Fisher-Yates.
	for(u32 idx = hand->deck_count;
		idx > 1;
		--idx)
	{
		u32 other = BattleHandRandom(hand) % idx;
		u32 swap = hand->deck[idx - 1];
		hand->deck[idx - 1] = hand->deck[other];
		hand->deck[other] = swap;
	}
}

global_f u32
BattleHandUnitCards(battle_units_t *units, u32 *out_cards)
{
	u32 count = 0;
	for(u32 unit = 0;
		unit < units->count;
		++unit)
	{
		battle_unit_t *it = &units->units[unit];
		if(it->team != UnitTeam_Player)
		{
			continue;
		}
		for(u32 idx = 0;
			idx < UNIT_CARDS_MAX;
			++idx)
		{
			if(BattleCardDesc(it->cards[idx]) && (count < BATTLE_DECK_MAX))
			{
				out_cards[count++] = it->cards[idx];
			}
		}
	}
	return count;
}

global_f void
BattleHandBegin(battle_hand_t *hand, u32 *cards, u32 count, u32 seed, u32 plays_per_turn)
{
	*hand = {};
	hand->random = seed ? seed : k_game_config_default.battle.hand_seed; // xorshift never leaves 0
	hand->plays_per_turn = plays_per_turn;
	for(u32 idx = 0;
		(idx < count) && (hand->deck_count < BATTLE_DECK_MAX);
		++idx)
	{
		if(BattleCardDesc(cards[idx]))
		{
			hand->deck[hand->deck_count++] = cards[idx];
		}
	}
	BattleHandShuffle(hand);
}

global_f void
BattleHandDraw(battle_hand_t *hand)
{
	while(hand->count < BATTLE_HAND_MAX)
	{
		if(hand->deck_count == 0)
		{
			if(hand->discard_count == 0)
			{
				return;
			}
			for(u32 idx = 0;
				idx < hand->discard_count;
				++idx)
			{
				hand->deck[idx] = hand->discard[idx];
			}
			hand->deck_count = hand->discard_count;
			hand->discard_count = 0;
			BattleHandShuffle(hand);
		}
		hand->cards[hand->count++] = hand->deck[--hand->deck_count];
	}
}

global_f void
BattleHandBeginTurn(battle_hand_t *hand)
{
	hand->plays_left = hand->plays_per_turn;
	hand->last_card = Card_None;
	BattleHandDraw(hand);
}

global_f u32
BattleHandCardPlayed(battle_hand_t *hand, u32 slot)
{
	if(slot >= hand->count)
	{
		return Card_None;
	}
	return (hand->cards[slot] == Card_Echo) ? hand->last_card : hand->cards[slot];
}

global_f b32
BattleHandCanPlay(battle_hand_t *hand, u32 slot)
{
	if(BattleHandCardPlayed(hand, slot) == Card_None)
	{
		return false;
	}
	return (hand->plays_left > 0) || (hand->cards[slot] == Card_Echo);
}

global_f void
BattleHandPlay(battle_hand_t *hand, u32 slot)
{
	if(slot >= hand->count)
	{
		return;
	}
	if(hand->cards[slot] != Card_Echo)
	{
		hand->last_card = hand->cards[slot];
		hand->plays_left = (hand->plays_left > 0) ? (hand->plays_left - 1) : 0;
	}
	if(hand->discard_count < BATTLE_DECK_MAX)
	{
		hand->discard[hand->discard_count++] = hand->cards[slot];
	}
	for(u32 idx = slot + 1;
		idx < hand->count;
		++idx)
	{
		hand->cards[idx - 1] = hand->cards[idx];
	}
	--hand->count;
}
