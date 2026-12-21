/* date = December 21st 2026 */
#pragma once

/* A name: a text in the string table (string_table.h), like Unreal's FName. The same text is always the same string_t*, so two names
 * are compared by their pointer, and nobody frees one: it lives as long as the table. Every text the engine keeps (a file of an asset,
 * an element's name, a level's mode...) is a name_t; texts that are made and thrown away in a function are char*.
 *
 * Made with NameFromText (string_table.h, it needs the table). In the files, a name is a plain string ("../data/textures/kira.asset"):
 * the serializer writes and reads it so. Only types and inline functions: game.dll includes it, and its reflection. */

MY_STRUCT()
struct name_t
{
	MY_PROPERTY()
	string_t *string; // in the string table; 0 = none
};

#define NAME_NONE (name_t{ 0 })
static_assert(sizeof(name_t) == sizeof(string_t*), "a name is its string_t*: copied and compared as one");

/** Its text, "" if it is none. Good as long as the string table lives. */
inline char*
NameText(name_t name)
{
	return (name.string && name.string->buffer.data) ? name.string->to_cstr() : (char*)"";
}

/** Its length in bytes (without the 0), 0 if it is none. */
inline u32
NameSize(name_t name)
{
	return name.string ? (u32)name.string->size : 0;
}

inline b32
NameIsNone(name_t name)
{
	return name.string == 0;
}

/** The same text: the same string in the table. */
inline b32
NameEquals(name_t a, name_t b)
{
	return a.string == b.string;
}
