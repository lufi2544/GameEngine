/* date = December 20th 2026 */

static const widget_element_name_desc_t k_battle_hud_names[] =
{
	{ BattleHudId_Turn,       "turn"        },
	{ BattleHudId_InfoPanel,  "info_panel"  },
	{ BattleHudId_Info,       "info"        },
	{ BattleHudId_EndTurn,    "end_turn"    },
	{ BattleHudId_Result,     "result"      },
	{ BattleHudId_ResultText, "result_text" },
};
static_assert((ArrayCount(k_battle_hud_names)) == BattleHudId_Num, "A name per element of the HUD, in enum order");

static const widget_element_name_desc_t k_unit_bar_names[] =
{
	{ UnitBarId_Health, "health" },
};
static_assert((ArrayCount(k_unit_bar_names)) == UnitBarId_Num, "A name per element of the bar, in enum order");

struct battle_team_desc_t
{
	u32 team;   // enum_unit_team
	char *name;
	color_t bar;
};

static const battle_team_desc_t k_battle_teams[] =
{
	{ UnitTeam_Player, "Hero",  { 0.25f, 0.85f, 0.35f, 1.0f } },
	{ UnitTeam_Enemy,  "Enemy", { 0.9f,  0.25f, 0.2f,  1.0f } },
};
static_assert((ArrayCount(k_battle_teams)) == UnitTeam_Num, "A row per team, in enum order");

/* Over a unit's head: its sprite is about 1.8 high. */
#define BATTLE_UNIT_BAR_HEIGHT 2.1f
#define BATTLE_STUNNED_COLOR   { 0.35f, 0.6f, 1.0f, 1.0f } // its bar while it is going to lose a turn

internal_f void
BattleHudOnWidgetEvent(void *context, void *payload)
{
	battle_hud_t *hud = (battle_hud_t*)context;
	widget_event_t *event = (widget_event_t*)payload;
	if((event->widget.value == hud->hud.value) && (event->id == BattleHudId_EndTurn) && (event->type == WidgetEvent_Clicked))
	{
		hud->b_end_turn_clicked = true;
	}
}

/* A bar over the head of every unit that has none yet: all of them at the start, then whoever comes in the middle of the fight. */
internal_f void
BattleHudMakeBars(battle_hud_t *hud, engine_shared_data_t *shared_data, battle_units_t *units)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	for(;
		hud->bar_count < units->count;
		++hud->bar_count)
	{
		battle_unit_t *unit = &units->units[hud->bar_count];
		widget_handle_t bar = WidgetManagerSpawn(widget_manager, SUBSYSTEM(shared_data, PlayerController), (char*)BATTLE_UNIT_BAR_ASSET,
		                                         WIDGET_HANDLE_NONE, 0, (widget_element_name_desc_t*)k_unit_bar_names,
		                                         ArrayCount(k_unit_bar_names));
		vec3_t over_head = { 0.0f, (unit->bar_height > 0.0f) ? unit->bar_height : BATTLE_UNIT_BAR_HEIGHT, 0.0f };
		WidgetManagerFollowActor(widget_manager, bar, unit->actor, over_head);
		hud->bars[hud->bar_count] = bar;
	}
}

global_f void
BattleHudBegin(battle_hud_t *hud, engine_shared_data_t *shared_data, battle_units_t *units)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	player_controller_t *player = SUBSYSTEM(shared_data, PlayerController);
	*hud = {};
	hud->hud = WidgetManagerSpawn(widget_manager, player, (char*)BATTLE_HUD_ASSET, WIDGET_HANDLE_NONE, 0,
	                              (widget_element_name_desc_t*)k_battle_hud_names, ArrayCount(k_battle_hud_names));
	WidgetManagerSetVisible(widget_manager, hud->hud, BattleHudId_Result, false);
	BattleHudMakeBars(hud, shared_data, units);
	hud->widget_event = EventManagerBind(SUBSYSTEM(shared_data, EventManager), WidgetManagerEvent(widget_manager),
	                                     BattleHudOnWidgetEvent, hud, EventOwner_Game);
}

global_f void
BattleHudUpdate(battle_hud_t *hud, engine_shared_data_t *shared_data, battle_units_t *units, battle_turns_t *turns, battle_hand_t *hand,
                u32 info_unit, u32 info_card, b32 b_can_end_turn, b32 b_show_result)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	char text[64];
	if(turns->phase == BattlePhase_PlayerTurn)
	{
		text_format(text, sizeof(text), (char*)"Turn %u: yours, %u plays", BattleTurnsRound(turns), hand->plays_left);
	}
	else
	{
		text_format(text, sizeof(text), (char*)"Turn %u: the enemy's", BattleTurnsRound(turns));
	}
	WidgetManagerSetText(widget_manager, hud->hud, BattleHudId_Turn, text);

	text[0] = 0;
	if(info_unit < units->count)
	{
		battle_unit_t *unit = &units->units[info_unit];
		char name[24];
		u32 hero = BattleUnitsHeroNumber(units, info_unit);
		if(!NameIsNone(unit->name))
		{
			text_format(name, sizeof(name), (char*)"%s", NameText(unit->name));
		}
		else if(hero > 0)
		{
			text_format(name, sizeof(name), (char*)"%s %u", k_battle_teams[unit->team % UnitTeam_Num].name, hero);
		}
		else
		{
			text_format(name, sizeof(name), (char*)"%s", k_battle_teams[unit->team % UnitTeam_Num].name);
		}
		text_format(text, sizeof(text), (char*)"%s HP %d/%d move %u range %u hit %d", name, unit->health, unit->max_health,
		            unit->move_range, unit->attack_range, unit->attack_damage + unit->damage_bonus);
	}
	card_desc_t *card = BattleCardDesc(info_card);
	if(card)
	{
		text_format(text, sizeof(text), (char*)"%s", card->text);
	}
	WidgetManagerSetText(widget_manager, hud->hud, BattleHudId_Info, text);
	WidgetManagerSetVisible(widget_manager, hud->hud, BattleHudId_InfoPanel, card || (info_unit < units->count));
	WidgetManagerSetVisible(widget_manager, hud->hud, BattleHudId_EndTurn, b_can_end_turn);

	b32 b_over = BattleTurnsIsOver(turns);
	WidgetManagerSetVisible(widget_manager, hud->hud, BattleHudId_Result, b_over && b_show_result);
	if(b_over)
	{
		WidgetManagerSetText(widget_manager, hud->hud, BattleHudId_ResultText,
		                     (turns->phase == BattlePhase_Victory) ? (char*)"Victory" : (char*)"Defeat");
	}

	BattleHudMakeBars(hud, shared_data, units);
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		battle_unit_t *unit = &units->units[idx];
		if(!unit->b_alive)
		{
			WidgetManagerDestroy(widget_manager, hud->bars[idx]); // a handle of one gone: nothing
			hud->bars[idx] = WIDGET_HANDLE_NONE;
			continue;
		}
		WidgetManagerSetValue(widget_manager, hud->bars[idx], UnitBarId_Health, (f32)unit->health / (f32)unit->max_health);
		color_t stunned = BATTLE_STUNNED_COLOR;
		WidgetManagerSetColor(widget_manager, hud->bars[idx], UnitBarId_Health,
		                      (unit->b_stunned || unit->b_lost_turn) ? stunned : k_battle_teams[unit->team % UnitTeam_Num].bar);
	}
}

global_f b32
BattleHudTakeEndTurn(battle_hud_t *hud)
{
	b32 b_clicked = hud->b_end_turn_clicked;
	hud->b_end_turn_clicked = false;
	return b_clicked;
}

global_f void
BattleHudEnd(battle_hud_t *hud, engine_shared_data_t *shared_data)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	EventManagerUnbind(SUBSYSTEM(shared_data, EventManager), hud->widget_event);
	WidgetManagerDestroy(widget_manager, hud->hud);
	for(u32 idx = 0;
		idx < BATTLE_UNITS_MAX;
		++idx)
	{
		WidgetManagerDestroy(widget_manager, hud->bars[idx]);
	}
	*hud = {};
}
