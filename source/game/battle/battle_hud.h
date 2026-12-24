/* date = December 20th 2026 */

/* What the player sees of the battle on the screen, all widgets (widgets.md): whose turn it is, the unit picked, the End turn button,
 * the result; and a health bar over every unit. Made when the battle begins, gone when it ends. Calls the engine. */

#define BATTLE_HUD_ASSET      "../data/widgets/battle_hud.asset"
#define BATTLE_UNIT_BAR_ASSET "../data/widgets/unit_bar.asset"

/* The elements of battle_hud.asset it uses. */
enum enum_battle_hud_id
{
	BattleHudId_Turn,
	BattleHudId_InfoPanel,
	BattleHudId_Info,
	BattleHudId_EndTurn,
	BattleHudId_Result,
	BattleHudId_ResultText,

	BattleHudId_Num
};

/* ... and of unit_bar.asset. */
enum enum_unit_bar_id
{
	UnitBarId_Health,

	UnitBarId_Num
};

struct battle_hud_t
{
	widget_handle_t hud;
	widget_handle_t bars[BATTLE_UNITS_MAX]; // by unit
	u32 bar_count;                          // of the units, the ones that got theirs
	event_handle_t widget_event;
	b32 b_end_turn_clicked;                 // since the last frame (its event writes it)
};

global_f void
BattleHudBegin(battle_hud_t *hud, engine_shared_data_t *shared_data, battle_units_t *units);

/** What it shows, from the battle as it is now. info_unit: the unit it tells about (picked or under the mouse), BATTLE_NO_UNIT = none.
 * info_card: a card it tells about instead, Card_None = none. b_show_result: its own Victory or Defeat (a level with a BattleReward has
 * its screen, battle_result.h). */
global_f void
BattleHudUpdate(battle_hud_t *hud, engine_shared_data_t *shared_data, battle_units_t *units, battle_turns_t *turns, battle_hand_t *hand,
                u32 info_unit, u32 info_card, b32 b_can_end_turn, b32 b_show_result);

/** True once if End turn was clicked since it was last asked. */
global_f b32
BattleHudTakeEndTurn(battle_hud_t *hud);

global_f void
BattleHudEnd(battle_hud_t *hud, engine_shared_data_t *shared_data);
