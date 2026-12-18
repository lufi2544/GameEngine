/* date = December 18th 2026 */

/* What the C library did without being asked, for the release build, which does not link it (build.bat: WITH_CRT=0):
 * the place where the program starts, and the functions the compiler calls on its own. In debug the library stays,
 * because its checks find bugs (a local buffer written past its end). */

#if !WITH_CRT

#include "win32_crt_memory.cpp" // memcpy, memset, _fltused: game.dll needs them too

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
