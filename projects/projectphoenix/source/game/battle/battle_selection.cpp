/* date = December 20th 2026 */

#define BATTLE_DRAW_Y        0.01f // just over the ground (the overlay is drawn with the scene's depth: equal passes)
#define BATTLE_GRID_LINE     0.03f
#define BATTLE_TILE_INSET    0.06f
#define BATTLE_COLOR_GRID    DEBUG_COLOR(200, 210, 230, 60)
#define BATTLE_COLOR_REACH   DEBUG_COLOR(40, 200, 230, 110)
#define BATTLE_COLOR_TARGET  DEBUG_COLOR(235, 60, 50, 140)
#define BATTLE_COLOR_PICKED  DEBUG_COLOR(255, 140, 0, 170)
#define BATTLE_COLOR_DONE    DEBUG_COLOR(120, 120, 130, 110)
#define BATTLE_COLOR_HOVER   DEBUG_COLOR(255, 255, 255, 90)
#define BATTLE_COLOR_CARD    DEBUG_COLOR(250, 200, 60, 70)   // where the card picked reaches
#define BATTLE_COLOR_AREA    DEBUG_COLOR(250, 120, 40, 150)  // what it covers aimed under the mouse

global_f void
BattleSelectionClear(battle_selection_t *selection)
{
	selection->unit = BATTLE_NO_UNIT;
	selection->card_slot = BATTLE_NO_CARD;
}

global_f void
BattleSelectionPickCard(battle_selection_t *selection, battle_units_t *units, battle_hand_t *hand, u32 slot)
{
	if(slot >= hand->count)
	{
		return;
	}
	selection->card_slot = slot;
	if((selection->unit != BATTLE_NO_UNIT) && units->units[selection->unit].b_alive && !units->units[selection->unit].b_lost_turn)
	{
		return;
	}
	selection->unit = BATTLE_NO_UNIT;
	for(u32 idx = 0;
		(idx < units->count) && (selection->unit == BATTLE_NO_UNIT);
		++idx)
	{
		if(units->units[idx].b_alive && !units->units[idx].b_lost_turn && (units->units[idx].team == UnitTeam_Player))
		{
			selection->unit = idx;
		}
	}
}

global_f void
BattleSelectionPick(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, u32 unit)
{
	selection->unit = unit;
	selection->card_slot = BATTLE_NO_CARD;
	battle_unit_t *it = &units->units[unit];
	// One that moved (or attacked: it is done) walks no more this turn.
	u32 steps = (it->b_moved || it->b_attacked) ? 0 : it->move_range;
	BattleBoardReach(board, it->tile, steps, &selection->reach);
}

global_f battle_order_t
BattleSelectionClick(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, battle_hand_t *hand, battle_tile_t tile)
{
	battle_order_t order = {};
	if(selection->card_slot < hand->count)
	{
		u32 card = BattleHandCardPlayed(hand, selection->card_slot);
		if(BattleHandCanPlay(hand, selection->card_slot) && BattleCardCanTarget(board, units, selection->unit, card, tile))
		{
			order.type = BattleOrder_Card;
			order.unit = selection->unit;
			order.card = card;
			order.card_slot = selection->card_slot;
			order.tile = tile;
			selection->card_slot = BATTLE_NO_CARD;
			return order;
		}
		u32 there = BattleUnitsAt(units, board, tile);
		if((there != BATTLE_NO_UNIT) && (units->units[there].team == UnitTeam_Player))
		{
			selection->unit = there; // another hero plays it
		}
		return order;
	}
	u32 clicked = BattleUnitsAt(units, board, tile);
	b32 b_hero = (clicked != BATTLE_NO_UNIT) && (units->units[clicked].team == UnitTeam_Player);
	if(b_hero)
	{
		BattleSelectionPick(selection, board, units, clicked);
		return order;
	}
	u32 picked = selection->unit;
	if(picked == BATTLE_NO_UNIT)
	{
		return order;
	}
	battle_unit_t *it = &units->units[picked];
	if((clicked != BATTLE_NO_UNIT) && !it->b_attacked && BattleUnitsCanAttack(units, picked, it->tile, clicked))
	{
		order.type = BattleOrder_Attack;
		order.unit = picked;
		order.target = clicked;
		order.damage = it->attack_damage + it->damage_bonus;
		return order;
	}
	b32 b_may_walk = !it->b_moved && !it->b_attacked;
	if(b_may_walk)
	{
		// From where it is now: a card may have changed who is picked, or moved somebody, since it was looked at.
		BattleBoardReach(board, it->tile, it->move_range, &selection->reach);
	}
	if(b_may_walk && BattleReachHas(board, &selection->reach, tile))
	{
		order.type = BattleOrder_Move;
		order.unit = picked;
		order.path_count = BattleReachPath(board, &selection->reach, tile, order.path);
		return order;
	}
	BattleSelectionClear(selection);
	return order;
}

/////////////////////
//// Drawing (calls the engine)

/* A flat rectangle on the ground, from (x0, z0) to (x1, z1) world. */
internal_f void
BattleDrawGroundRect(debug_draw_list_t *list, f32 x0, f32 z0, f32 x1, f32 z1, debug_color_t color)
{
	vec3_t a = { x0, BATTLE_DRAW_Y, z0 };
	vec3_t b = { x1, BATTLE_DRAW_Y, z0 };
	vec3_t c = { x1, BATTLE_DRAW_Y, z1 };
	vec3_t d = { x0, BATTLE_DRAW_Y, z1 };
	DebugDrawTriangle(list, a, b, c, color, 0);
	DebugDrawTriangle(list, a, c, d, color, 0);
}

internal_f void
BattleDrawTile(debug_draw_list_t *list, battle_board_t *board, battle_tile_t tile, f32 inset, debug_color_t color)
{
	vec3_t centre = BattleBoardTileCentre(board, tile);
	f32 half = 0.5f - inset;
	BattleDrawGroundRect(list, centre.x - half, centre.z - half, centre.x + half, centre.z + half, color);
}

/* With a card picked: every tile it reaches, and what it covers aimed at the tile under the mouse (if it can be). */
internal_f void
BattleSelectionDrawCard(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, battle_hand_t *hand,
                        debug_draw_list_t *list)
{
	u32 card = BattleHandCardPlayed(hand, selection->card_slot);
	u32 user = selection->unit;
	if((card == Card_None) || (user >= units->count) || !units->units[user].b_alive)
	{
		return;
	}
	BattleDrawTile(list, board, units->units[user].tile, BATTLE_TILE_INSET, BATTLE_COLOR_PICKED);
	for(u32 z = 0;
		z < board->depth;
		++z)
	{
		for(u32 x = 0;
			x < board->width;
			++x)
		{
			battle_tile_t tile = { (s32)x, (s32)z };
			if(BattleCardCanTarget(board, units, user, card, tile))
			{
				BattleDrawTile(list, board, tile, BATTLE_TILE_INSET, BATTLE_COLOR_CARD);
			}
		}
	}
	if(selection->b_hover && BattleCardCanTarget(board, units, user, card, selection->hover))
	{
		battle_tile_t area[BATTLE_CARD_AREA_MAX];
		u32 count = BattleCardArea(board, card, selection->hover, area);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			BattleDrawTile(list, board, area[idx], BATTLE_TILE_INSET, BATTLE_COLOR_AREA);
		}
	}
}

global_f void
BattleSelectionDraw(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, battle_hand_t *hand, game_mode_frame_t *frame,
                    b32 b_player_turn)
{
	debug_draw_list_t *list = frame->world_overlay;
	if(!list)
	{
		return;
	}

	// The grid: a line between every two tiles, and around.
	f32 board_x0 = (f32)board->origin_x - 0.5f;
	f32 board_z0 = (f32)board->origin_z - 0.5f;
	f32 board_x1 = board_x0 + (f32)board->width;
	f32 board_z1 = board_z0 + (f32)board->depth;
	f32 half = BATTLE_GRID_LINE * 0.5f;
	for(u32 x = 0;
		x <= board->width;
		++x)
	{
		BattleDrawGroundRect(list, board_x0 + (f32)x - half, board_z0, board_x0 + (f32)x + half, board_z1, BATTLE_COLOR_GRID);
	}
	for(u32 z = 0;
		z <= board->depth;
		++z)
	{
		BattleDrawGroundRect(list, board_x0, board_z0 + (f32)z - half, board_x1, board_z0 + (f32)z + half, BATTLE_COLOR_GRID);
	}

	// The heroes that may still act, and the ones that are done.
	for(u32 idx = 0;
		b_player_turn && (idx < units->count);
		++idx)
	{
		battle_unit_t *unit = &units->units[idx];
		if(!unit->b_alive || (unit->team != UnitTeam_Player) || (idx == selection->unit))
		{
			continue;
		}
		if(BattleUnitsIsDone(units, idx))
		{
			BattleDrawTile(list, board, unit->tile, BATTLE_TILE_INSET, BATTLE_COLOR_DONE);
		}
	}

	u32 picked = selection->unit;
	if(b_player_turn && (selection->card_slot < hand->count))
	{
		BattleSelectionDrawCard(selection, board, units, hand, list);
	}
	else if(b_player_turn && (picked != BATTLE_NO_UNIT) && units->units[picked].b_alive)
	{
		battle_unit_t *it = &units->units[picked];
		BattleDrawTile(list, board, it->tile, BATTLE_TILE_INSET, BATTLE_COLOR_PICKED);
		for(u32 z = 0;
			z < board->depth;
			++z)
		{
			for(u32 x = 0;
				x < board->width;
				++x)
			{
				battle_tile_t tile = { (s32)x, (s32)z };
				if(BattleReachHas(board, &selection->reach, tile))
				{
					BattleDrawTile(list, board, tile, BATTLE_TILE_INSET, BATTLE_COLOR_REACH);
				}
			}
		}
		for(u32 target = 0;
			!it->b_attacked && (target < units->count);
			++target)
		{
			if(BattleUnitsCanAttack(units, picked, it->tile, target))
			{
				BattleDrawTile(list, board, units->units[target].tile, BATTLE_TILE_INSET, BATTLE_COLOR_TARGET);
			}
		}
	}

	if(b_player_turn && selection->b_hover)
	{
		BattleDrawTile(list, board, selection->hover, 0.0f, BATTLE_COLOR_HOVER);
	}
}
