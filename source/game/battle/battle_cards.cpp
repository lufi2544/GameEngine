/* date = December 20th 2026 */

static const card_desc_t k_cards[] =
{
	//  card          name       art                                      target             range shape              dmg heal push move again
	{ Card_None,    "",        "",                                       CardTarget_Self,   0,    CardShape_Single,  0,  0,   0,   false },
	{ Card_Strike,  "Strike",  "../data/textures/cards/strike.asset",    CardTarget_Enemy,  1,    CardShape_Single,  6,  0,   0,   false },
	{ Card_Snipe,   "Snipe",   "../data/textures/cards/snipe.asset",     CardTarget_Enemy,  5,    CardShape_Single,  4,  0,   0,   false },
	{ Card_Grenade, "Grenade", "../data/textures/cards/grenade.asset",   CardTarget_Tile,   4,    CardShape_Cross,   3,  0,   0,   false },
	{ Card_Shove,   "Shove",   "../data/textures/cards/shove.asset",     CardTarget_Enemy,  1,    CardShape_Single,  2,  0,   2,   false },
	{ Card_Patch,   "Patch",   "../data/textures/cards/patch.asset",     CardTarget_Ally,   3,    CardShape_Single,  0,  5,   0,   false },
	{ Card_Dash,    "Dash",    "../data/textures/cards/dash.asset",      CardTarget_Self,   0,    CardShape_Single,  0,  0,   0,   true  },
};
static_assert((ArrayCount(k_cards)) == Card_Num, "A row per card, in enum order");

global_f card_desc_t*
BattleCardDesc(u32 card)
{
	if((card == Card_None) || (card >= Card_Num))
	{
		return 0;
	}
	return (card_desc_t*)&k_cards[card];
}

global_f b32
BattleCardCanTarget(battle_board_t *board, battle_units_t *units, u32 user, u32 card, battle_tile_t tile)
{
	card_desc_t *desc = BattleCardDesc(card);
	if(!desc || (user >= units->count) || !units->units[user].b_alive || !BattleBoardInside(board, tile))
	{
		return false;
	}
	battle_unit_t *it = &units->units[user];
	if(BattleTileDistance(it->tile, tile) > desc->range)
	{
		return false;
	}
	u32 there = BattleUnitsAt(units, board, tile);
	if(desc->target == CardTarget_Enemy)
	{
		return (there != BATTLE_NO_UNIT) && (units->units[there].team != it->team);
	}
	if(desc->target == CardTarget_Ally)
	{
		return (there != BATTLE_NO_UNIT) && (units->units[there].team == it->team);
	}
	if(desc->target == CardTarget_Self)
	{
		return there == user;
	}
	return true;
}

/* The four tiles next to one (battle_board.cpp has its own: these are the card's). */
static const battle_tile_t k_card_cross[] =
{
	{  1,  0 },
	{ -1,  0 },
	{  0,  1 },
	{  0, -1 },
};

global_f u32
BattleCardArea(battle_board_t *board, u32 card, battle_tile_t tile, battle_tile_t *out_tiles)
{
	card_desc_t *desc = BattleCardDesc(card);
	if(!desc || !BattleBoardInside(board, tile))
	{
		return 0;
	}
	u32 count = 0;
	out_tiles[count++] = tile;
	if(desc->shape == CardShape_Cross)
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_card_cross);
			++idx)
		{
			battle_tile_t next = { tile.x + k_card_cross[idx].x, tile.z + k_card_cross[idx].z };
			if(BattleBoardInside(board, next))
			{
				out_tiles[count++] = next;
			}
		}
	}
	return count;
}

/* Pushed tiles away from from, along the grid's axis it is most away on, until something is in the way. */
internal_f void
BattleCardPush(battle_board_t *board, battle_units_t *units, u32 unit, battle_tile_t from, u32 tiles)
{
	battle_tile_t at = units->units[unit].tile;
	s32 dx = at.x - from.x;
	s32 dz = at.z - from.z;
	s32 adx = (dx < 0) ? -dx : dx;
	s32 adz = (dz < 0) ? -dz : dz;
	battle_tile_t step = {};
	if(adx >= adz)
	{
		step.x = (dx < 0) ? -1 : 1;
	}
	else
	{
		step.z = (dz < 0) ? -1 : 1;
	}
	battle_tile_t to = at;
	for(u32 idx = 0;
		idx < tiles;
		++idx)
	{
		battle_tile_t next = { to.x + step.x, to.z + step.z };
		if(!BattleBoardIsFree(board, next))
		{
			break;
		}
		to = next;
	}
	if((to.x != at.x) || (to.z != at.z))
	{
		b32 b_moved = units->units[unit].b_moved; // pushed is not walked: what it may still do stays
		BattleUnitsMove(units, board, unit, to);
		units->units[unit].b_moved = b_moved;
	}
}

global_f void
BattleCardApply(battle_board_t *board, battle_units_t *units, u32 user, u32 card, battle_tile_t tile, u32 *out_fallen)
{
	*out_fallen = 0;
	card_desc_t *desc = BattleCardDesc(card);
	if(!desc || !BattleCardCanTarget(board, units, user, card, tile))
	{
		return;
	}
	battle_unit_t *it = &units->units[user];
	battle_tile_t from = it->tile;
	battle_tile_t area[BATTLE_CARD_AREA_MAX];
	u32 count = BattleCardArea(board, card, tile, area);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u32 there = BattleUnitsAt(units, board, area[idx]);
		if(there == BATTLE_NO_UNIT)
		{
			continue;
		}
		battle_unit_t *unit = &units->units[there];
		if(unit->team == it->team)
		{
			unit->health += desc->heal;
			unit->health = (unit->health < unit->max_health) ? unit->health : unit->max_health;
			continue;
		}
		if((desc->damage > 0) && BattleUnitsDamage(units, board, there, desc->damage))
		{
			*out_fallen |= (1u << there);
			continue;
		}
		if(desc->push > 0)
		{
			BattleCardPush(board, units, there, from, desc->push);
		}
	}
	if(desc->b_move_again)
	{
		it->b_moved = false;
	}
}
