/* date = December 20th 2026 */

/* The hand of a battle: a deck of cards (the player's own, deck/deck.h; or what the heroes of the level bring, their Unit), drawn in an
 * order that is the same every time for the same seed (a battle can be played again, and tested), a hand of BATTLE_HAND_MAX, and so many
 * plays a turn (the seed and the plays: the game's configuration, game_config.h). A card is nobody's: the hero picked plays it. Echo is
 * the last card played this turn, and costs no play. Only rules. */

#define BATTLE_HAND_MAX        5
#define BATTLE_DECK_MAX        (BATTLE_UNITS_MAX * UNIT_CARDS_MAX)
#define BATTLE_NO_CARD         0xFFFFFFFF

struct battle_hand_t
{
	u32 deck[BATTLE_DECK_MAX];    // enum_card: still to draw, the next one last
	u32 deck_count;
	u32 discard[BATTLE_DECK_MAX]; // played: shuffled back in when the deck runs out
	u32 discard_count;
	u32 cards[BATTLE_HAND_MAX];   // in the hand, in order
	u32 count;
	u32 plays_left;
	u32 plays_per_turn;                     // battle.plays_per_turn of the game's configuration
	u32 last_card;                          // played this turn (never Echo), Card_None = none yet
	u32 random;                             // the draw's state (xorshift)
};

/** What the heroes of the battle bring (their Unit): out_cards (BATTLE_DECK_MAX), their count. */
global_f u32
BattleHandUnitCards(battle_units_t *units, u32 *out_cards);

/** The deck: those cards, shuffled from seed; the hand empty; plays_per_turn plays a turn (both: the game's configuration). */
global_f void
BattleHandBegin(battle_hand_t *hand, u32 *cards, u32 count, u32 seed, u32 plays_per_turn);

/** The player's turn begins: its plays back, and the hand filled up. */
global_f void
BattleHandBeginTurn(battle_hand_t *hand);

/** Cards drawn until the hand is full or there are none (the played ones are shuffled back when the deck is empty). */
global_f void
BattleHandDraw(battle_hand_t *hand);

/** What that card of the hand does when it is played: itself, or for Echo the last one played this turn (Card_None: none yet). */
global_f u32
BattleHandCardPlayed(battle_hand_t *hand, u32 slot);

/** It can be played now: in the hand, it does something, and a play left (Echo needs none). */
global_f b32
BattleHandCanPlay(battle_hand_t *hand, u32 slot);

/** Played: out of the hand (the rest close up), onto the played ones, a play less (but Echo). */
global_f void
BattleHandPlay(battle_hand_t *hand, u32 slot);
