/* date = December 18th 2026 */

/* What the C library did without being asked, for the release build, which does not link it (build.bat: WITH_CRT=0):
 * the place where the program starts, and the functions the compiler calls on its own. In debug the library stays,
 * because its checks find bugs (a local buffer written past its end). */

#if !WITH_CRT

#include <intrin.h> // the compiler's: __movsb, __stosb

extern "C"
{
	// The compiler asks for it when there are decimals anywhere.
	int _fltused = 1;

	// It turns copies of structs and loops that copy bytes into calls to these two.
	void* memcpy(void *dest, void const *source, size_t size);
	void* memset(void *dest, int value, size_t size);
}

#pragma function(memcpy, memset) // these are the real ones, not its own

/* 16 bytes at a time, and the last ones again from the end (they overlap what is already done: no loop for the rest).
 * Big ones with the CPU's own instruction, which is the fastest from about 1 KB on. */
#define CRT_BIG_SIZE 768

void*
memcpy(void *dest, void const *source, size_t size)
{
	u8 *to = (u8*)dest;
	u8 *from = (u8*)source;
	if(size >= CRT_BIG_SIZE)
	{
		__movsb(to, from, size);
		return dest;
	}
	if(size >= 16)
	{
		__m128i last = _mm_loadu_si128((__m128i*)(from + size - 16));
		for(size_t at = 0;
			at + 16 < size;
			at += 16)
		{
			_mm_storeu_si128((__m128i*)(to + at), _mm_loadu_si128((__m128i*)(from + at)));
		}
		_mm_storeu_si128((__m128i*)(to + size - 16), last);
		return dest;
	}
	if(size >= 8)
	{
		u64 first = *(u64*)from;
		u64 last = *(u64*)(from + size - 8);
		*(u64*)to = first;
		*(u64*)(to + size - 8) = last;
		return dest;
	}
	if(size >= 4)
	{
		u32 first = *(u32*)from;
		u32 last = *(u32*)(from + size - 4);
		*(u32*)to = first;
		*(u32*)(to + size - 4) = last;
		return dest;
	}
	if(size > 0)
	{
		// 1 to 3: the first, the middle and the last are all of them.
		u8 first = from[0];
		u8 middle = from[size / 2];
		u8 last = from[size - 1];
		to[0] = first;
		to[size / 2] = middle;
		to[size - 1] = last;
	}
	return dest;
}

void*
memset(void *dest, int value, size_t size)
{
	u8 *to = (u8*)dest;
	if((size >= CRT_BIG_SIZE) || (size < 16))
	{
		__stosb(to, (u8)value, size);
		return dest;
	}
	__m128i bytes = _mm_set1_epi8((char)value);
	for(size_t at = 0;
		at + 16 < size;
		at += 16)
	{
		_mm_storeu_si128((__m128i*)(to + at), bytes);
	}
	_mm_storeu_si128((__m128i*)(to + size - 16), bytes);
	return dest;
}

#define CRT_COMMAND_LINE_MAX 32768 // the longest Windows allows
#define CRT_ARGUMENTS_MAX    128

// Global variables with a constructor (there are none today): the compiler leaves a list of functions to call before main
// in sections that the linker sorts by name. These two are its ends.
typedef void (*crt_initializer_t)();
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
extern "C" __declspec(allocate(".CRT$XCA")) crt_initializer_t g_crt_initializers_first = 0;
extern "C" __declspec(allocate(".CRT$XCZ")) crt_initializer_t g_crt_initializers_last = 0;

/** Where Windows starts the program. */
extern "C" void
mainCRTStartup()
{
	for(crt_initializer_t *initializer = &g_crt_initializers_first;
		initializer < &g_crt_initializers_last;
		++initializer)
	{
		if(*initializer)
		{
			(*initializer)();
		}
	}

	static char storage[CRT_COMMAND_LINE_MAX];
	static char *args[CRT_ARGUMENTS_MAX];
	s32 count = CommandLineSplit(GetCommandLineA(), storage, args, CRT_ARGUMENTS_MAX);
	if(count < 0)
	{
		LOG(LogCommandLine, Error, "More than %d arguments", CRT_ARGUMENTS_MAX);
		ExitProcess(EngineExitCode_BadCommandLine);
	}
	ExitProcess((UINT)main(count, args));
}

#endif // !WITH_CRT
