/* date = December 18th 2026 */

/* What the compiler calls on its own when the C library is not linked (release, WITH_CRT 0): the engine's executables
 * (win32_crt.cpp) and game.dll (game_main.cpp of the project) each include it. */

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

#endif // !WITH_CRT
