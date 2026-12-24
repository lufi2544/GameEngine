/* date = December 17th 2026 */

/* Numbers <-> text without the C runtime (no printf / atof).
 *
 * Writing: the text goes into dest with no 0 at the end. The functions return how many chars were written, or 0
 * (and write nothing) if it does not fit in capacity. TEXT_NUMBER_MAX_CHARS is always enough for one number.
 *
 * Parsing: the whole text must be the number (no spaces, nothing after it), otherwise it returns false and out is
 * not touched.
 *
 * f32: written with the fewest digits that read back as exactly the same float, so 0.1f is written "0.1" and
 * reading the text back always gives the same bits. Saving and loading a value never changes it. */

#define TEXT_NUMBER_MAX_CHARS 32

global_f u32
TextWriteU32(char *dest, u32 capacity, u32 value);

global_f u32
TextWriteS32(char *dest, u32 capacity, s32 value);

/** Decimal notation for "normal" magnitudes (0.0001 to 999999999), scientific outside ("1.5e-7", "3e12").
 * Special values: "0", "-0", "inf", "-inf", "nan". */
global_f u32
TextWriteF32(char *dest, u32 capacity, f32 value);

global_f b32
TextParseU32(char *text, u32 length, u32 *out);

global_f b32
TextParseS32(char *text, u32 length, s32 *out);

/** Accepts [+-]digits[.digits][e[+-]digits], ".5", "5.", "inf", "nan". A value too big for a f32 is an error. */
global_f b32
TextParseF32(char *text, u32 length, f32 *out);

/** The text (length chars, no 0 at the end) is exactly the literal. */
global_f b32
TextEqualsLiteral(char *text, u32 length, char *literal);
