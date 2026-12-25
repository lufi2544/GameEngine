/* date = December 23rd 2026 */

static const u32 k_shop_cards[] =
{
	Card_Hook, Card_Nova, Card_FieldKit, Card_Emp, Card_Overclock, Card_Snipe, Card_Grenade, Card_Dash,
};

internal_f u32
ShopCardCount()
{
	return ArrayCount(k_shop_cards);
}

internal_f u32
ShopCardAt(u32 idx)
{
	return (idx < ArrayCount(k_shop_cards)) ? k_shop_cards[idx] : (u32)Card_None;
}

internal_f u32
ShopSellPrice(u32 card)
{
	card_desc_t *desc = BattleCardDesc(card);
	return desc ? desc->price / 2 : 0;
}

internal_f b32
ShopBuy(progress_t *progress, u32 card)
{
	card_desc_t *desc = BattleCardDesc(card);
	if(!desc || (desc->price == 0) || (desc->price > progress->credits) || !DeckAdd(&progress->deck, card))
	{
		return false;
	}
	progress->credits -= desc->price;
	return true;
}

internal_f b32
ShopSell(progress_t *progress, u32 slot)
{
	if(slot >= progress->deck.count)
	{
		return false;
	}
	u32 price = ShopSellPrice(progress->deck.cards[slot].card);
	if((price == 0) || !DeckRemove(&progress->deck, slot))
	{
		return false;
	}
	progress->credits += price;
	return true;
}
