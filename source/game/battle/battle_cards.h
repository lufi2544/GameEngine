/* date = December 20th 2026 */

/* The battle's cards: what each one does is a row of k_cards (whom it aims at, how far, which tiles it covers, what it does to the
 * units there), and one resolver carries out any of them from that data. A new card = its enum (game_components.h) + its row. Only
 * rules: no engine call. */

#define BATTLE_CARD_AREA_MAX 9

enum enum_card_target
{
	CardTarget_Enemy, // a tile with an enemy of the user
	CardTarget_Ally,  // a tile with a unit of its side (itself too)
	CardTarget_Tile,  // any tile of the board
	CardTarget_Self,  // the user's own tile
};

enum enum_card_shape
{
	CardShape_Single, // the tile aimed at
	CardShape_Cross,  // ... and the four next to it
	CardShape_Around, // ... and the eight around it
};

struct card_desc_t
{
	u32 card;       // enum_card
	char *name;
	char *art;      // its picture on the card: a Texture asset
	u32 target;     // enum_card_target
	u32 range;      // tiles from the user (along the grid)
	u32 shape;      // enum_card_shape
	s32 damage;     // to the enemies of the user in the area
	s32 heal;       // to the units of its side in the area
	s32 push;       // tiles the enemies hit are pushed away from the user; negative: pulled toward it
	b32 b_move_again; // the user may walk again this turn
	b32 b_stun;     // the enemies hit lose their next turn
	s32 boost;      // more damage of the user, the rest of this turn
	u32 price;      // credits in the shop; 0 = not for sale, nor bought
	char *text;     // what it does, for the player (< 48 letters)
};

/** Its row; 0 for Card_None or a number out of the table. */
global_f card_desc_t*
BattleCardDesc(u32 card);

/** The user may play it on that tile: in range, and the tile is what the card aims at. */
global_f b32
BattleCardCanTarget(battle_board_t *board, battle_units_t *units, u32 user, u32 card, battle_tile_t tile);

/** The tiles of the board it covers aimed at tile: out_tiles (BATTLE_CARD_AREA_MAX), their count. */
global_f u32
BattleCardArea(battle_board_t *board, u32 card, battle_tile_t tile, battle_tile_t *out_tiles);

/** Carries it out: damage, healing, pushes, walking again, stuns, hitting harder. out_fallen: the units it killed, a bit each. */
global_f void
BattleCardApply(battle_board_t *board, battle_units_t *units, u32 user, u32 card, battle_tile_t tile, u32 *out_fallen);
