/* date = December 20th 2026 */

/* The heroes' shared hand: a deck made of the cards every hero brings (its Unit), drawn in an order that is the same every time for
 * the same seed (a battle can be played again, and tested), a hand of BATTLE_HAND_MAX, and so many plays a turn (the seed and the
 * plays: the game's configuration, game_config.h). A
 * card is played by the hero who brought it: a fallen hero's cards leave the deck. Only rules. */

#define BATTLE_HAND_MAX        5
#define BATTLE_DECK_MAX        (BATTLE_UNITS_MAX * UNIT_CARDS_MAX)
#define BATTLE_NO_CARD         0xFFFFFFFF

struct battle_card_t
{
	u32 card;  // enum_card
	u32 owner; // the unit that plays it
};

struct battle_hand_t
{
	battle_card_t deck[BATTLE_DECK_MAX];    // still to draw, the next one last
	u32 deck_count;
	battle_card_t discard[BATTLE_DECK_MAX]; // played: shuffled back in when the deck runs out
	u32 discard_count;
	battle_card_t cards[BATTLE_HAND_MAX];   // in the hand, in order
	u32 count;
	u32 plays_left;
	u32 plays_per_turn;                     // battle.plays_per_turn of the game's configuration
	u32 random;                             // the draw's state (xorshift)
};

/** The deck from the heroes' cards, shuffled from seed; the hand empty; plays_per_turn plays a turn (both: the game's configuration). */
global_f void
BattleHandBegin(battle_hand_t *hand, battle_units_t *units, u32 seed, u32 plays_per_turn);

/** The player's turn begins: its plays back, and the hand filled up. */
global_f void
BattleHandBeginTurn(battle_hand_t *hand, battle_units_t *units);

/** Cards drawn until the hand is full or there are none (the played ones are shuffled back when the deck is empty). */
global_f void
BattleHandDraw(battle_hand_t *hand, battle_units_t *units);

/** It can be played now: in the hand, a play left, and its hero alive. */
global_f b32
BattleHandCanPlay(battle_hand_t *hand, battle_units_t *units, u32 slot);

/** Played: out of the hand (the rest close up), onto the played ones, a play less. */
global_f void
BattleHandPlay(battle_hand_t *hand, u32 slot);
