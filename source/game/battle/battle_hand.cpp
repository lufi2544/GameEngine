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
		battle_card_t swap = hand->deck[idx - 1];
		hand->deck[idx - 1] = hand->deck[other];
		hand->deck[other] = swap;
	}
}

global_f void
BattleHandBegin(battle_hand_t *hand, battle_units_t *units, u32 seed, u32 plays_per_turn)
{
	*hand = {};
	hand->random = seed ? seed : k_game_config_default.battle.hand_seed; // xorshift never leaves 0
	hand->plays_per_turn = plays_per_turn;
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
			if(BattleCardDesc(it->cards[idx]) && (hand->deck_count < BATTLE_DECK_MAX))
			{
				hand->deck[hand->deck_count].card = it->cards[idx];
				hand->deck[hand->deck_count].owner = unit;
				++hand->deck_count;
			}
		}
	}
	BattleHandShuffle(hand);
}

global_f void
BattleHandDraw(battle_hand_t *hand, battle_units_t *units)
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
		battle_card_t card = hand->deck[--hand->deck_count];
		if(!units->units[card.owner].b_alive)
		{
			continue; // its hero fell: the card goes with it
		}
		hand->cards[hand->count++] = card;
	}
}

global_f void
BattleHandBeginTurn(battle_hand_t *hand, battle_units_t *units)
{
	// A fallen hero's cards leave the hand too.
	u32 kept = 0;
	for(u32 idx = 0;
		idx < hand->count;
		++idx)
	{
		if(units->units[hand->cards[idx].owner].b_alive)
		{
			hand->cards[kept++] = hand->cards[idx];
		}
	}
	hand->count = kept;
	hand->plays_left = hand->plays_per_turn;
	BattleHandDraw(hand, units);
}

global_f b32
BattleHandCanPlay(battle_hand_t *hand, battle_units_t *units, u32 slot)
{
	return (slot < hand->count) && (hand->plays_left > 0) && units->units[hand->cards[slot].owner].b_alive;
}

global_f void
BattleHandPlay(battle_hand_t *hand, u32 slot)
{
	if(slot >= hand->count)
	{
		return;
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
	hand->plays_left = (hand->plays_left > 0) ? (hand->plays_left - 1) : 0;
}
