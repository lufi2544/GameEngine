/* date = December 23rd 2026 */

/* Fixed arrays (cards[8]): indexing one with its size checked. A C array checks nothing, and what writes into one past its end writes over
 * whatever is after it. The files and the editor never do (they look at the size); code written by hand can: ARRAY_AT is its net. Only
 * types and inline functions: game.dll includes it too. */

/** idx, after checking it is one of the count elements (an assert: going past the end is a mistake of the code, not of the data). */
inline u32
ArrayIndexChecked(u32 idx, u32 count)
{
	MAYORANA_ASSERT(idx < count);
	return idx;
}

/** array[idx], checked against the array's size (ArrayCount): to read it or to write it.
 *     ARRAY_AT(unit->cards, idx) = Card_Fire; */
#define ARRAY_AT(array, idx) ((array)[ArrayIndexChecked((u32)(idx), (u32)(ArrayCount(array)))])
