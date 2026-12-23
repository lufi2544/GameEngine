/* date = December 20th 2026 */

static const card_desc_t k_cards[] =
{
	//  card            name         art                                        target            range shape             dmg heal push  move   stun  boost price text
	{ Card_None,      "",          "",                                         CardTarget_Self,  0, CardShape_Single, 0, 0,  0, false, false, 0, 0,  "" },
	{ Card_Strike,    "Strike",    "../data/textures/cards/strike.asset",      CardTarget_Enemy, 1, CardShape_Single, 6, 0,  0, false, false, 0, 20, "A hard hit on an enemy next to the hero" },
	{ Card_Snipe,     "Snipe",     "../data/textures/cards/snipe.asset",       CardTarget_Enemy, 5, CardShape_Single, 4, 0,  0, false, false, 0, 30, "A shot at an enemy far away" },
	{ Card_Grenade,   "Grenade",   "../data/textures/cards/grenade.asset",     CardTarget_Tile,  4, CardShape_Cross,  3, 0,  0, false, false, 0, 40, "Hits every enemy in a cross of tiles" },
	{ Card_Shove,     "Shove",     "../data/textures/cards/shove.asset",       CardTarget_Enemy, 1, CardShape_Single, 2, 0,  2, false, false, 0, 20, "Pushes an enemy two tiles away" },
	{ Card_Patch,     "Patch",     "../data/textures/cards/patch.asset",       CardTarget_Ally,  3, CardShape_Single, 0, 5,  0, false, false, 0, 30, "Heals a hero" },
	{ Card_Dash,      "Dash",      "../data/textures/cards/dash.asset",        CardTarget_Self,  0, CardShape_Single, 0, 0,  0, true,  false, 0, 25, "The hero may walk again this turn" },
	{ Card_Hook,      "Hook",      "../data/textures/cards/hook.asset",        CardTarget_Enemy, 4, CardShape_Single, 2, 0, -3, false, false, 0, 40, "Pulls an enemy up to three tiles closer" },
	{ Card_Nova,      "Nova",      "../data/textures/cards/nova.asset",        CardTarget_Self,  0, CardShape_Around, 5, 0,  0, false, false, 0, 60, "Hits every enemy around the hero" },
	{ Card_FieldKit,  "Medkit", "../data/textures/cards/field_kit.asset",   CardTarget_Tile,  3, CardShape_Cross,  0, 4,  0, false, false, 0, 55, "Heals the heroes in a cross of tiles" },
	{ Card_Emp,       "EMP",       "../data/textures/cards/emp.asset",         CardTarget_Enemy, 4, CardShape_Single, 1, 0,  0, false, true,  0, 70, "The enemy loses its next turn" },
	{ Card_Overclock, "Boost", "../data/textures/cards/overclock.asset",   CardTarget_Self,  0, CardShape_Single, 0, 0,  0, false, false, 3, 50, "The hero hits 3 harder this turn" },
	{ Card_Echo,      "Echo",      "../data/textures/cards/echo.asset",        CardTarget_Self,  0, CardShape_Single, 0, 0,  0, false, false, 0, 0,  "Repeats the turn's last card, for free" },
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
			idx < ArrayCount(k_battle_neighbours);
			++idx)
		{
			battle_tile_t next = { tile.x + k_battle_neighbours[idx].x, tile.z + k_battle_neighbours[idx].z };
			if(BattleBoardInside(board, next))
			{
				out_tiles[count++] = next;
			}
		}
	}
	if(desc->shape == CardShape_Around)
	{
		for(s32 z = -1;
			z <= 1;
			++z)
		{
			for(s32 x = -1;
				x <= 1;
				++x)
			{
				battle_tile_t next = { tile.x + x, tile.z + z };
				if(((x != 0) || (z != 0)) && BattleBoardInside(board, next))
				{
					out_tiles[count++] = next;
				}
			}
		}
	}
	return count;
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
		if((desc->damage > 0) && BattleUnitsDamage(units, board, there, desc->damage + it->damage_bonus))
		{
			*out_fallen |= (1u << there);
			continue;
		}
		if(desc->push != 0)
		{
			BattleUnitsPush(units, board, there, from, desc->push);
		}
		if(desc->b_stun)
		{
			unit->b_stunned = true;
		}
	}
	if(desc->b_move_again)
	{
		it->b_moved = false;
	}
	it->damage_bonus += desc->boost;
}
