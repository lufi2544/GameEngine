/* date = December 17th 2026 */

/* Serializer: any reflected type <-> text, through the reflection tables (no code per type).
 *
 * It only turns data into bytes in a memory buffer and bytes back into data. Where the bytes go is somebody else's
 * job (serializer_disk.h now, the network some day), so it never touches files.
 *
 * Text format, made to be read and edited by hand:
 *
 *     # comment until the end of the line
 *     transform
 *     {
 *         position { x 0 y -0.1 z 0 }
 *         scale { x 4 y 0.1 z 4 }
 *     }
 *
 *   - Structs are a block of "member value" lines, by member NAME: the order does not matter, a member missing from
 *     the text keeps the value it had (the caller sets the defaults first), and a member the type does not have any
 *     more is skipped with a warning. So old files still load after a type changes.
 *   - Enums are written by name (InputKey_G), so reordering an enum does not break files.
 *   - name_t members (name.h) are written as "text"; reading them asks the string table for the name.
 *     Pointers cannot be serialized: that is an error.
 *   - Supported primitives: u8 u16 u32 s8 s16 s32 f32 bool. f32 round trips exactly (text.h).
 *
 * Errors never crash: the writer / reader stops, b_error is set and (reader) error says where it happened. */

struct string_table_t;

#define SERIALIZER_ERROR_MAX  256
#define SERIALIZER_STRING_MAX 1024 // longest text (a name_t) in a file, in bytes

/////////////////////////////
/// WRITING: data -> text

struct serializer_writer_t
{
	u8 *data;
	u64 size;     // bytes written so far
	u64 capacity;
	u32 depth;    // block nesting, for the indentation
	b32 b_error;  // out of space or a type that cannot be written: the text is incomplete, do not use it
};

/** Reserves capacity bytes from the arena for the text. Nothing else is allocated while writing. */
global_f serializer_writer_t
SerializerWriterBegin(arena_t *arena, u64 capacity);

/** The text written so far (data + size). */
global_f buffer_t
SerializerWriterResult(serializer_writer_t *writer);

/** Writes "name value" for a value of a reflected type (meta_type from the generated meta_type enum). */
global_f void
SerializerWriteValue(serializer_writer_t *writer, char *name, u32 meta_type, void *data);

/** Writes only the member lines of a reflected struct, at the current depth: for a block opened with
 * SerializerWriteBlockBegin whose content is a struct, e.g. "component Mesh { file_name ... }". Read it back with
 * SerializerReadWord + SerializerReadValue. */
global_f void
SerializerWriteMembers(serializer_writer_t *writer, u32 meta_type, void *data);

/** One "key "text"" line for a name that is not a member of a reflected struct (NAME_NONE writes ""). */
global_f void
SerializerWriteNameValue(serializer_writer_t *writer, char *key, name_t value);

/** Copies only the reflected members of a struct (what levels save) from src to dest, leaving every other byte of
 * dest as it was: runtime fields (pointers to the renderer's proxies...) are not copied. A name stays the same name. Lists
 * (MY_PROPERTY(count=...)) and their counts are not copied either: the two would share one list's memory. */
global_f void
SerializerCopyMembers(u32 meta_type, void *dest, void *src);

/** True if one of the struct's own members is a list (MY_PROPERTY(count=...)); the structs it has inside are not looked at (whoever
 * asks finds them: the game's types are read before they are in use). */
global_f b32
SerializerTypeHasOwnLists(type_definition *type);

/** True if each list of the struct is a pointer whose count_offset is a u32 member marked as a count. The first one that is not, in
 * out_bad_member. The tool makes them right; this checks reflection that comes from elsewhere (a DLL, written by hand). */
global_f b32
SerializerTypeListsAreValid(type_definition *type, char **out_bad_member);

/** True if the reflected members of a and b (what levels save) are the same bytes; the other bytes do not count, nor do lists. */
global_f b32
SerializerMembersEqual(u32 meta_type, void *a, void *b);

/** Opens a block that is not a reflected type, e.g. "actor {" or "component Mesh {" (argument can be 0). */
global_f void
SerializerWriteBlockBegin(serializer_writer_t *writer, char *keyword, char *argument);

global_f void
SerializerWriteBlockEnd(serializer_writer_t *writer);

/////////////////////////////
/// READING: text -> data

struct serializer_token_t
{
	u32 type; // enum_serializer_token
	char *text;
	u32 length;
	u32 line;
};

struct serializer_reader_t
{
	char *text;
	u64 size;
	u64 at;
	u32 line;

	string_table_t *string_table; // where name_t members are interned; 0 if the data has none
	arena_t *arena;               // where the elements of lists go (MY_PROPERTY(count=...)); 0 = none: a list in the text is an error

	b32 b_error;
	char error[SERIALIZER_ERROR_MAX]; // first error, "line 12: ..."
	u32 warning_count;                // members skipped because the type does not have them
};

global_f serializer_reader_t
SerializerReaderBegin(buffer_t text, string_table_t *string_table, arena_t *arena);

/** Next key at the current block level, e.g. "actor" or a member name. Returns false at the '}' that closes the block
 * (not consumed, see SerializerReadBlockEnd), at the end of the text, or on error. */
global_f b32
SerializerReadKey(serializer_reader_t *reader, serializer_token_t *key);

/** The next key, which has to be expected ("version"): read once, and if it is another (or not a key) the reader fails with
 * "expected 'version'" and its line. */
global_f b32
SerializerReadExpectedKey(serializer_reader_t *reader, char *expected);

/** A bare word after a key, e.g. "Mesh" in "component Mesh { ... }". */
global_f b32
SerializerReadWord(serializer_reader_t *reader, serializer_token_t *word);

global_f b32
SerializerReadBlockBegin(serializer_reader_t *reader);

global_f b32
SerializerReadBlockEnd(serializer_reader_t *reader);

/** Reads a value of a reflected type into data. Struct members missing from the text are left untouched. */
global_f b32
SerializerReadValue(serializer_reader_t *reader, u32 meta_type, void *data);

/** Reads a name ("..." or "" = NAME_NONE) into *out, through the reader's string table. */
global_f b32
SerializerReadNameValue(serializer_reader_t *reader, name_t *out);

/** Skips the value after an unknown key: one word / string, or a whole { } block. */
global_f void
SerializerSkipValue(serializer_reader_t *reader);

/** The next token, without consuming it. */
global_f serializer_token_t
SerializerPeekToken(serializer_reader_t *reader);

/** True if the reader consumed all the text (only spaces and comments left). */
global_f b32
SerializerReaderAtEnd(serializer_reader_t *reader);

global_f b32
SerializerTokenEquals(serializer_token_t token, char *text);

/** Stops the reader with "line N: message 'token'" (for callers that find wrong data, e.g. an unknown component). */
global_f void
SerializerReaderFail(serializer_reader_t *reader, char *message, serializer_token_t token);

/** Copies an error message into error (SERIALIZER_ERROR_MAX chars), cut if it does not fit: for the functions that
 * load a file and give its error to the caller after the reader is gone. */
global_f void
SerializerCopyError(char *error, char *message);
