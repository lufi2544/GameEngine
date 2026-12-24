/* Texts for the tests: string_t in an arena of their own, which is never reset (texts stay valid for the whole run).
 * No std:: in the tests either: what doctest uses inside is the only exception. */

#define TESTS_TEXT_MEMORY Megabyte(64)

static arena_t*
TestsTextArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		arena = push_arena(&g_memory.permanent, TESTS_TEXT_MEMORY);
		b_initialized = true;
	}
	return &arena;
}

/** An arena of a test (a static one), whole and empty: its memory is taken the first time. Its size too: push_arena cuts from the end, and
 * reset_arena does not give that back. */
static arena_t*
TestsArenaReset(arena_t *arena, u64 size)
{
	if(!arena->data)
	{
		*arena = push_arena(&g_memory.permanent, size);
	}
	arena->size = size;
	reset_arena(arena);
	return arena;
}

static void
TestsWriteTextFile(char *path, char *text)
{
	REQUIRE(PlatformWriteFile(path, text, cstr_size(text)));
}

/** A copy with its 0. Made here, two texts are == if their chars are. */
static string_t
TestsText(char *text, u64 length)
{
	string_t result;
	result.buffer = create_buffer(TestsTextArena(), length + 1);
	result.size = (u32)length;
	bytes_copy(result.buffer.data, text, (u32)length);
	result.buffer.data[length] = 0;
	return result;
}

static string_t
TestsText(char *text)
{
	return TestsText(text, cstr_size(text));
}

static string_t
TestsText(buffer_t buffer)
{
	return TestsText((char*)buffer.data, buffer.size);
}

/** text_format into a new text, as long as it needs. */
static string_t
TestsFormat(char *format, ...)
{
	arena_t *arena = TestsTextArena();
	char *text = (char*)arena->data + arena->used;
	va_list args;
	va_start(args, format);
	u32 length = text_format_args(text, (u32)(arena->size - arena->used), format, args);
	va_end(args);

	string_t result;
	result.buffer.data = (u8*)push_size(arena, length + 1);
	result.buffer.size = length + 1;
	result.size = length;
	return result;
}

/** text = text + more. */
static void
TestsAppend(string_t *text, char *more)
{
	*text = TestsFormat((char*)"%s%s", text->to_cstr(), more);
}

static string_t
TestsRepeat(char letter, u32 count)
{
	string_t result;
	result.buffer = create_buffer(TestsTextArena(), count + 1);
	result.size = count;
	bytes_set(result.buffer.data, (u32)letter, count);
	result.buffer.data[count] = 0;
	return result;
}

/** How many times `what` is in text. */
static u32
TestsCount(char *text, char *what)
{
	u32 text_size = cstr_size(text);
	u32 size = cstr_size(what);
	u32 count = 0;
	for(u32 at = 0;
		at + size <= text_size;
		++at)
	{
		if(bytes_compare(text + at, what, size))
		{
			++count;
		}
	}
	return count;
}

static b32
TestsContains(char *text, char *what)
{
	return TestsCount(text, what) > 0;
}

/** The line at *at (without its line end), and *at goes to the next one. False at the end of the text. */
static b32
TestsNextLine(string_t *text, u32 *at, string_t *line)
{
	if(*at >= text->size)
	{
		return false;
	}
	u32 end = *at;
	while((end < text->size) && (text->buffer.data[end] != '\n'))
	{
		++end;
	}
	*line = TestsText((char*)text->buffer.data + *at, end - *at);
	*at = end + 1;
	return true;
}

static u32
TestsF32Bits(f32 value)
{
	u32 bits;
	bytes_copy(&bits, &value, sizeof(bits));
	return bits;
}

static f32
TestsF32FromBits(u32 bits)
{
	f32 value;
	bytes_copy(&value, &bits, sizeof(value));
	return value;
}

// doctest shows a string_t of a failed check as its text.
namespace doctest
{
	template<> struct StringMaker<string_t>
	{
		static String convert(const string_t &text)
		{
			return String((char*)text.buffer.data, text.size);
		}
	};
}
