/* date = December 20th 2026 */

/* What the player has picked in their turn and what the board shows for it: where the unit can walk, whom it can hit, the tile under
 * the mouse. A click becomes an order (move there, attack that one), which battle_actions.h carries out. The rules do not call the
 * engine; drawing does. */

enum enum_battle_order
{
	BattleOrder_None,
	BattleOrder_Move,
	BattleOrder_Attack,
	BattleOrder_Card,   // a card of the hand played on a tile
};

/* What a unit is told to do. */
struct battle_order_t
{
	u32 type;    // enum_battle_order
	u32 unit;
	u32 target;  // attack: the unit hit
	s32 damage;  // attack: how much
	u32 card;    // card: which (enum_card), its slot in the hand, and the tile it is aimed at
	u32 card_slot;
	battle_tile_t tile;
	battle_tile_t path[BATTLE_PATH_MAX]; // move: the tiles it walks, without the one it is on
	u32 path_count;
};

struct battle_selection_t
{
	u32 unit;            // BATTLE_NO_UNIT = nobody picked
	u32 card_slot;       // a card of the hand picked (unit plays it): BATTLE_NO_CARD = none
	battle_reach_t reach; // where the picked one can walk (if it has not moved)
	b32 b_hover;         // the mouse is over a tile of the board
	battle_tile_t hover;
};

global_f void
BattleSelectionClear(battle_selection_t *selection);

/** That unit picked: where it can walk is worked out. */
global_f void
BattleSelectionPick(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, u32 unit);

/** A card of the hand picked: the hero picked plays it (nobody picked: the first one alive), the board shows where it reaches. */
global_f void
BattleSelectionPickCard(battle_selection_t *selection, battle_units_t *units, battle_hand_t *hand, u32 slot);

/** A click on a tile in the player's turn: picks a hero, or gives the picked one an order (its tile reached: walk; an enemy in range:
 * attack), or lets it go. With a card picked: played there if it can be; else a hero there is who plays it now, and the card stays picked. The order, BattleOrder_None if
 * the click only picked or let go. */
global_f battle_order_t
BattleSelectionClick(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, battle_hand_t *hand, battle_tile_t tile);

/** The board for the player: its tiles, where the picked one walks (cyan), whom it hits (red), the tile under the mouse. Calls the
 * engine (the world overlay of the mode's frame). */
global_f void
BattleSelectionDraw(battle_selection_t *selection, battle_board_t *board, battle_units_t *units, battle_hand_t *hand, game_mode_frame_t *frame,
                    b32 b_player_turn);
