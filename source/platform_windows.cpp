/* date = January 22nd 2026 7:53 pm */

/////////////////////
//// WINDOWS PLATFORM UPDATE

/** For windows this is the messate handling */
global_f void
PlatformUpdate()
{
	MSG msg;
	/* In here we have PeekMessage, since GetMessage blocks the thread until a message is received, while PeekMessage will return non-zero
until we have no more messages in the message queue.
 */
	while(PeekMessage(&msg, 0, 0, 0, PM_REMOVE))
	{						
		// related to keyboard intput.
		TranslateMessage(&msg);		
				
		switch(msg.message)
		{				
			case WM_QUIT:
			{
				g_engine->is_running = false;
				return;
			};
			
			case WM_KEYDOWN:
			{
				WPARAM wParam = msg.wParam;
				ProcessWindowsInputKey(wParam, true);
				break;
			}
			
			case WM_KEYUP:
			{
				WPARAM wParam = msg.wParam;
				ProcessWindowsInputKey(wParam, false);
				break;
			}
			default:;
		}
		
		// Calling the window proc in the window this message was pulled from.
		DispatchMessage(&msg);	
	}	
}


global f64 g_platform_ms_per_tick;

// High resolution waitable timer (Windows 10 1803+): sleeps with ~0.5 ms precision without spinning.
// Null if the OS does not support it, then we fall back to Sleep.
global HANDLE g_platform_wait_timer;

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

global_f void
PlatformInit()
{
	// QueryPerformanceCounter ticks at a fixed frequency (usually 10 MHz), we convert ticks to ms once here.
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_platform_ms_per_tick = 1000.0 / (f64)frequency.QuadPart;
	
	// By default the Windows scheduler wakes threads every ~15.6 ms, so Sleep(1) can sleep 15 ms.
	// Asking for 1 ms granularity makes Sleep usable for frame pacing.
	timeBeginPeriod(1);
	
	g_platform_wait_timer = CreateWaitableTimerExW(0, 0, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
}

global_f f64
PlatformNow()
{
	LARGE_INTEGER ticks;
	QueryPerformanceCounter(&ticks);
	return (f64)ticks.QuadPart * g_platform_ms_per_tick;
}


global_f void
PlatformSleep(f64 sleep_for_ms)
{
	if(sleep_for_ms >= 1.0)
	{
		Sleep((DWORD)sleep_for_ms);
	}
}

global_f void
PlatformWaitUntil(f64 target_ms)
{
	f64 remaining = target_ms - PlatformNow();
	
	if(g_platform_wait_timer)
	{
		// The high resolution timer sometimes wakes ~1 ms late (measured in tests/test_platform.cpp),
		// so we wake 1.5 ms early and spin the rest. Costs a bit of CPU, gives precise frames.
		if(remaining > 1.5)
		{
			LARGE_INTEGER due_time;
			due_time.QuadPart = -(LONGLONG)((remaining - 1.5) * 10000.0); // negative = relative, in 100 ns units
			SetWaitableTimerEx(g_platform_wait_timer, &due_time, 0, 0, 0, 0, 0);
			WaitForSingleObject(g_platform_wait_timer, INFINITE);
		}
	}
	else if(remaining > 2.0)
	{
		// Sleep can wake up ~1 ms late, so we sleep until 2 ms before the target and spin the rest.
		PlatformSleep(remaining - 2.0);
	}
	
	while(PlatformNow() < target_ms)
	{
		YieldProcessor();
	}
}

global_f b32
PlatformWriteFile(const char *path, const void *data, u64 size)
{
	// WriteFile takes a 32 bit size, files over 4 GB are not something we write.
	if(size > 0xFFFFFFFF)
	{
		return false;
	}

	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	if(file == INVALID_HANDLE_VALUE)
	{
		MAYORANA_LOG("PlatformWriteFile: could not open %s (error %lu)", path, GetLastError());
		return false;
	}

	DWORD written = 0;
	BOOL b_ok = WriteFile(file, data, (DWORD)size, &written, 0);
	CloseHandle(file);

	if(!b_ok || written != (DWORD)size)
	{
		MAYORANA_LOG("PlatformWriteFile: could not write %s (error %lu)", path, GetLastError());
		return false;
	}

	return true;
}

global_f b32
PlatformFileExists(const char *path)
{
	DWORD attributes = GetFileAttributesA(path);
	return attributes != INVALID_FILE_ATTRIBUTES;
}

global_f b32
PlatformCreateDirectory(const char *path)
{
	if(CreateDirectoryA(path, 0))
	{
		return true;
	}

	return GetLastError() == ERROR_ALREADY_EXISTS;
}



struct platform_event_t
{
	HANDLE handle;
};

global_f platform_event_t*
PlatformEventCreate(arena_t *arena)
{
	platform_event_t *result = (platform_event_t*)push_size(arena, sizeof(platform_event_t));
	result->handle = CreateEvent(NULL, FALSE, FALSE, NULL);
	
	return result;
}

global_f void 
PlatformEventWait(platform_event_t *event)
{
	WaitForSingleObject(event->handle, INFINITE);
}


global_f void
PlatformEventSignal(platform_event_t *event)
{
	SetEvent(event->handle);
}


global_f void
PlatformMemoryBarrier()
{
	MemoryBarrier();
}

// NOTE: LONG and s32 are both 32 bit on Windows, the Interlocked* functions are full barriers.
global_f s32
PlatformAtomicIncrement(volatile s32 *value)
{
	return (s32)InterlockedIncrement((volatile LONG*)value);
}

global_f s32
PlatformAtomicDecrement(volatile s32 *value)
{
	return (s32)InterlockedDecrement((volatile LONG*)value);
}

global_f s32
PlatformAtomicExchange(volatile s32 *target, s32 new_value)
{
	return (s32)InterlockedExchange((volatile LONG*)target, (LONG)new_value);
}

global_f s32
PlatformAtomicCompareExchange(volatile s32 *target, s32 new_value, s32 expected)
{
	return (s32)InterlockedCompareExchange((volatile LONG*)target, (LONG)new_value, (LONG)expected);
}

global_f s32
PlatformAtomicLoad(volatile s32 *value)
{
	// Compare-exchange with the same value never changes it, but gives us a barriered read.
	return (s32)InterlockedCompareExchange((volatile LONG*)value, 0, 0);
}