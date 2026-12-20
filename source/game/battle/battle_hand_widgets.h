/* date = December 20th 2026 */

/* The hand on the screen: a widget of card.asset per card (the player controller's), in a row at the bottom. The mouse over one lifts
 * it, a click picks it (the mode asks: BattleHandWidgetsTakeClick). It only shows battle_hand.h: when the hand changes, its widgets
 * are made again. Calls the engine. */

#define BATTLE_CARD_ASSET   "../data/widgets/card.asset"
#define BATTLE_CARD_SPACING 78.0f // design pixels between two cards
#define BATTLE_CARD_LIFT    14.0f // ... how much the one under the mouse (or picked) goes up

/* The elements of card.asset it uses. */
enum enum_card_widget_id
{
	CardWidgetId_Frame, // the button: the whole card
	CardWidgetId_Art,
	CardWidgetId_Name,
	CardWidgetId_Stats,
	CardWidgetId_Owner,

	CardWidgetId_Num
};

struct battle_hand_widgets_t
{
	widget_handle_t cards[BATTLE_HAND_MAX];
	battle_card_t shown[BATTLE_HAND_MAX]; // what they show
	u32 shown_count;
	u32 hovered;                          // the slot under the mouse, BATTLE_NO_CARD = none
	u32 clicked;                          // a slot clicked since the mode last asked
	event_handle_t widget_event;
};

global_f void
BattleHandWidgetsBegin(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data);

/** As the hand is now: its cards (made again if it changed), where each one is, the one picked lifted, dim if it cannot be played.
 * b_shown: the hand is seen (the player's turn). */
global_f void
BattleHandWidgetsUpdate(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data, battle_hand_t *hand, battle_units_t *units,
                        u32 picked_slot, b32 b_shown);

/** The slot clicked since it was last asked, BATTLE_NO_CARD if none. */
global_f u32
BattleHandWidgetsTakeClick(battle_hand_widgets_t *hand_widgets);

global_f void
BattleHandWidgetsEnd(battle_hand_widgets_t *hand_widgets, engine_shared_data_t *shared_data);
