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

			// F10 comes as a "system" key (it opens the window menu). It is a normal key here: not dispatched, so
			// DefWindowProc does not enter the menu mode (which would eat the next key). Alt+F4 and the rest go on.
			case WM_SYSKEYDOWN:
			case WM_SYSKEYUP:
			{
				if(msg.wParam == VK_F10)
				{
					ProcessWindowsInputKey(msg.wParam, msg.message == WM_SYSKEYDOWN);
					continue;
				}
				break;
			}

			// Made by TranslateMessage from the key messages: the text, with the keyboard layout and repeats.
			case WM_CHAR:
			{
				InputAddTextChar((u32)msg.wParam);
				break;
			}
			default:
			{
				ProcessWindowsMouse(&msg);
			}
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


#include <intrin.h> // the compiler's: __rdtsc

global_f u64
PlatformCPUTimer()
{
	return __rdtsc();
}

global_f u64
PlatformOSTimer()
{
	LARGE_INTEGER ticks;
	QueryPerformanceCounter(&ticks);
	return (u64)ticks.QuadPart;
}

global_f u64
PlatformOSTimerFrequency()
{
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	return (u64)frequency.QuadPart;
}

global_f u32
PlatformThreadId()
{
	return (u32)GetCurrentThreadId();
}

global_f u32
PlatformCurrent()
{
	return Platform_Windows;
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
PlatformWriteFile(char *path, void *data, u64 size)
{
	// WriteFile takes a 32 bit size, files over 4 GB are not something we write.
	if(size > 0xFFFFFFFF)
	{
		return false;
	}

	// "<path>.tmp"
	char temp_suffix[] = ".tmp";
	char temp_path[PLATFORM_MAX_PATH];
	u32 length = 0;
	while(path[length])
	{
		++length;
	}
	if((length + sizeof(temp_suffix)) > sizeof(temp_path))
	{
		LOG(LogPlatform, Warning, "PlatformWriteFile: path too long %s", path);
		return false;
	}
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		temp_path[idx] = path[idx];
	}
	for(u32 idx = 0;
		idx < sizeof(temp_suffix); // the 0 too
		++idx)
	{
		temp_path[length + idx] = temp_suffix[idx];
	}

	HANDLE file = CreateFileA(temp_path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	if(file == INVALID_HANDLE_VALUE)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not open %s (error %lu)", temp_path, GetLastError());
		return false;
	}

	DWORD written = 0;
	BOOL b_ok = WriteFile(file, data, (DWORD)size, &written, 0);
	// On disk before the swap: otherwise a power cut right after could leave the new name with no data in it.
	b_ok = b_ok && FlushFileBuffers(file);
	CloseHandle(file);

	if(!b_ok || written != (DWORD)size)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not write %s (error %lu)", temp_path, GetLastError());
		DeleteFileA(temp_path);
		return false;
	}

	// The swap: one operation for the file system, the old file is replaced whole or not at all.
	if(!MoveFileExA(temp_path, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not replace %s (error %lu)", path, GetLastError());
		DeleteFileA(temp_path);
		return false;
	}

	return true;
}

global_f b32
PlatformReadFile(arena_t *arena, char *path, buffer_t *out)
{
	out->data = 0;
	out->size = 0;

	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
	if(file == INVALID_HANDLE_VALUE)
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not open %s (error %lu)", path, GetLastError());
		return false;
	}

	LARGE_INTEGER file_size = {};
	if(!GetFileSizeEx(file, &file_size) || (file_size.QuadPart >= 0xFFFFFFFF))
	{
		// ReadFile takes a 32 bit size, files over 4 GB are not something we read in one go.
		LOG(LogPlatform, Warning, "PlatformReadFile: could not get a usable size for %s", path);
		CloseHandle(file);
		return false;
	}

	// push_size asserts when the arena is full, so the space is checked first: a big file must fail softly.
	u64 size = (u64)file_size.QuadPart;
	if(arena->used + size + 1 > arena->size)
	{
		LOG(LogPlatform, Error, "PlatformReadFile: %s (%llu bytes) does not fit in the arena", path, size);
		CloseHandle(file);
		return false;
	}

	u64 used_before = arena->used;
	u8 *data = (u8*)push_size(arena, size + 1);

	DWORD read = 0;
	BOOL b_ok = ReadFile(file, data, (DWORD)size, &read, 0);
	CloseHandle(file);

	if(!b_ok || (read != (DWORD)size))
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not read %s (error %lu)", path, GetLastError());
		arena->used = used_before; // give the memory back
		return false;
	}

	data[size] = 0;
	out->data = data;
	out->size = size;
	return true;
}

global_f b32
PlatformMapFile(char *path, buffer_t *out)
{
	*out = {};
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
	if(file == INVALID_HANDLE_VALUE)
	{
		return false;
	}
	LARGE_INTEGER file_size = {};
	void *data = 0;
	if(GetFileSizeEx(file, &file_size) && (file_size.QuadPart > 0))
	{
		HANDLE mapping = CreateFileMappingA(file, 0, PAGE_READONLY, 0, 0, 0);
		if(mapping)
		{
			data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
			CloseHandle(mapping); // the view keeps it
		}
	}
	CloseHandle(file);
	if(!data)
	{
		return false;
	}
	out->data = (u8*)data;
	out->size = (u64)file_size.QuadPart;
	return true;
}

global_f void
PlatformUnmapFile(buffer_t *file)
{
	if(file->data)
	{
		UnmapViewOfFile(file->data);
	}
	*file = {};
}

global_f b32
PlatformUserDir(char *out_path, u32 capacity)
{
	DWORD length = GetEnvironmentVariableA("LOCALAPPDATA", out_path, capacity);
	return (length > 0) && (length < capacity); // it does not fit: the size it needs
}

global_f void
PlatformShowMessage(char *title, char *text)
{
	MessageBoxA(0, text, title, MB_OK | MB_ICONERROR);
}

global_f b32
PlatformFileExists(const char *path)
{
	DWORD attributes = GetFileAttributesA(path);
	return attributes != INVALID_FILE_ATTRIBUTES;
}

global_f b32
PlatformRenameFile(char *from, char *to)
{
	return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
}

global_f b32
PlatformCopyFile(char *from, char *to)
{
	return CopyFileA(from, to, FALSE) != 0;
}

global_f b32
PlatformDeleteFile(char *path)
{
	return DeleteFileA(path) != 0;
}

global_f u32
PlatformLastError()
{
	return (u32)GetLastError();
}

global_f b32
PlatformFileWriteTime(char *path, u64 *out_time)
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	if(!GetFileAttributesExA(path, GetFileExInfoStandard, &data))
	{
		return false;
	}
	*out_time = ((u64)data.ftLastWriteTime.dwHighDateTime << 32) | (u64)data.ftLastWriteTime.dwLowDateTime;
	return true;
}

global_f b32
PlatformFileSize(char *path, u64 *out_size)
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	if(!GetFileAttributesExA(path, GetFileExInfoStandard, &data))
	{
		return false;
	}
	*out_size = ((u64)data.nFileSizeHigh << 32) | (u64)data.nFileSizeLow;
	return true;
}

global_f platform_library_t*
PlatformLibraryLoad(char *path)
{
	return (platform_library_t*)LoadLibraryA(path);
}

global_f void*
PlatformLibraryFunction(platform_library_t *library, char *name)
{
	if(!library)
	{
		return 0;
	}
	return (void*)GetProcAddress((HMODULE)library, name);
}

global_f void
PlatformLibraryUnload(platform_library_t *library)
{
	if(library)
	{
		FreeLibrary((HMODULE)library);
	}
}

global_f b32
PlatformSetWorkingDirectory(char *path)
{
	if(!SetCurrentDirectoryA(path))
	{
		LOG(LogPlatform, Error, "PlatformSetWorkingDirectory: could not go to %s (error %u)", path, (u32)GetLastError());
		return false;
	}
	return true;
}

global_f b32
PlatformExecutablePath(char *out_path, u32 capacity)
{
	DWORD length = GetModuleFileNameA(0, out_path, capacity);
	return (length > 0) && (length < capacity); // cut: exactly capacity
}

global_f u32
PlatformProcessId()
{
	return (u32)GetCurrentProcessId();
}

#define PLATFORM_PROCESS_COMMAND_MAX 1024

global_f platform_process_t*
PlatformProcessStart(char *command_line, char *working_dir, char *output_path)
{
	// CreateProcessA may write into the command line: a copy of our own.
	char command[PLATFORM_PROCESS_COMMAND_MAX];
	u32 command_size = cstr_size(command_line);
	if(command_size + 1 > sizeof(command))
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: command too long (%u chars)", command_size);
		return 0;
	}
	bytes_copy(command, command_line, command_size + 1);

	// Inheritable, so the new process writes in it; FILE_SHARE_READ so it can be read while it is still being written.
	SECURITY_ATTRIBUTES security = {};
	security.nLength = sizeof(security);
	security.bInheritHandle = TRUE;
	HANDLE output = CreateFileA(output_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
	                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	if(output == INVALID_HANDLE_VALUE)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not open %s (error %lu)", output_path, GetLastError());
		return 0;
	}

	STARTUPINFOA startup = {};
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESTDHANDLES;
	startup.hStdInput = 0;
	startup.hStdOutput = output;
	startup.hStdError = output;

	PROCESS_INFORMATION process = {};
	BOOL b_created = CreateProcessA(0, command, 0, 0, TRUE, CREATE_NO_WINDOW, 0, working_dir, &startup, &process);
	DWORD error = GetLastError();

	// The new process has its own copy of the file handle: ours is no longer needed.
	CloseHandle(output);
	if(!b_created)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not run '%s' (error %lu)", command_line, error);
		return 0;
	}
	CloseHandle(process.hThread);
	return (platform_process_t*)process.hProcess;
}

global_f b32
PlatformProcessPoll(platform_process_t *process, u32 *out_exit_code)
{
	if(!process)
	{
		return false;
	}
	if(WaitForSingleObject((HANDLE)process, 0) != WAIT_OBJECT_0)
	{
		return false;
	}
	DWORD exit_code = 0;
	GetExitCodeProcess((HANDLE)process, &exit_code);
	*out_exit_code = (u32)exit_code;
	return true;
}

global_f void
PlatformProcessKill(platform_process_t *process)
{
	if(process)
	{
		TerminateProcess((HANDLE)process, 1);
	}
}

global_f void
PlatformProcessClose(platform_process_t *process)
{
	if(process)
	{
		CloseHandle((HANDLE)process);
	}
}

global_f b32
PlatformAppendFileOpen(char *path, platform_append_file_t *out, char *previous)
{
	if(previous)
	{
		PlatformRenameFile(path, previous); // there may not be one; Windows refuses it if somebody has it open
	}
	// Only FILE_APPEND_DATA (no FILE_WRITE_DATA): Windows itself puts every write at the end, also with two threads.
	HANDLE file = CreateFileA(path, FILE_APPEND_DATA | SYNCHRONIZE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	out->handle = (file == INVALID_HANDLE_VALUE) ? 0 : file;
	return out->handle != 0;
}

global_f b32
PlatformAppendFileWrite(platform_append_file_t *file, void *data, u32 size)
{
	if(!file->handle)
	{
		return false;
	}
	DWORD written = 0;
	return WriteFile(file->handle, data, size, &written, 0) && (written == size);
}

global_f void
PlatformAppendFileClose(platform_append_file_t *file)
{
	if(file->handle)
	{
		CloseHandle(file->handle);
		file->handle = 0;
	}
}

global_f platform_clock_t
PlatformClock()
{
	SYSTEMTIME time;
	GetLocalTime(&time);
	platform_clock_t result = { time.wHour, time.wMinute, time.wSecond, time.wMilliseconds };
	return result;
}

global_f b32
PlatformSetClipboardText(char *text, u32 length)
{
	// The memory of the clipboard has to be GlobalAlloc's: it becomes Windows', for other programs to read after this one
	// quits. The only memory that does not come from our arenas.
	HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (u64)length + 1);
	if(!memory)
	{
		return false;
	}
	u8 *dest = (u8*)GlobalLock(memory);
	bytes_copy(dest, text, length);
	dest[length] = 0;
	GlobalUnlock(memory);

	b32 b_ok = false;
	if(OpenClipboard(0)) // fails if another program has it open right now
	{
		EmptyClipboard();
		b_ok = SetClipboardData(CF_TEXT, memory) != 0;
		CloseClipboard();
	}
	if(!b_ok)
	{
		GlobalFree(memory); // still ours
	}
	return b_ok;
}

/** The Explorer with this file (that exists): options go before its path, that it wants whole and with its own '\\'. */
internal_f b32
PlatformRunExplorer(char *options, char *path)
{
	char whole[PLATFORM_MAX_PATH];
	char command[PLATFORM_MAX_PATH + 32];
	if(!PlatformFileExists(path) || !PathsAbsolute(whole, sizeof(whole), path))
	{
		return false;
	}
	for(char *at = whole;
		*at;
		++at)
	{
		*at = (*at == '/') ? '\\' : *at;
	}
	text_format(command, sizeof(command), "explorer.exe %s\"%s\"", options, whole);
	STARTUPINFOA startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process = {};
	if(!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &startup, &process))
	{
		return false;
	}
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return true;
}

global_f b32
PlatformShowInFolder(char *path)
{
	return PlatformRunExplorer((char*)"/select,", path);
}

global_f b32
PlatformOpenFile(char *path)
{
	return PlatformRunExplorer((char*)"", path); // a file alone: with its program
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

/** "." and ".." are not entries: they are the directory itself and its parent. */
internal_f b32
PlatformIsDirectoryEntry(WIN32_FIND_DATAA *find)
{
	char *name = find->cFileName;
	b32 b_dot = (name[0] == '.') && (name[1] == 0);
	b32 b_dot_dot = (name[0] == '.') && (name[1] == '.') && (name[2] == 0);
	return !b_dot && !b_dot_dot;
}

/** Calls FindFirstFile on "<path>/*". INVALID_HANDLE_VALUE if the path does not fit or does not exist. */
internal_f HANDLE
PlatformFindFirst(char *path, WIN32_FIND_DATAA *find)
{
	char pattern[PLATFORM_MAX_PATH];
	u32 length = cstr_size(path);
	if(length + 3 > PLATFORM_MAX_PATH)
	{
		return INVALID_HANDLE_VALUE;
	}
	bytes_copy(pattern, path, length);
	pattern[length + 0] = '/';
	pattern[length + 1] = '*';
	pattern[length + 2] = 0;
	return FindFirstFileA(pattern, find);
}

global_f b32
PlatformListDirectory(arena_t *arena, char *path, platform_directory_list_t *out)
{
	*out = {};

	// Two passes: count first, so the entries are one array; then the names after it.
	WIN32_FIND_DATAA find = {};
	HANDLE handle = PlatformFindFirst(path, &find);
	if(handle == INVALID_HANDLE_VALUE)
	{
		LOG(LogPlatform, Warning, "PlatformListDirectory: cannot open the directory %s", path);
		return false;
	}
	u32 count = 0;
	do
	{
		if(PlatformIsDirectoryEntry(&find))
		{
			++count;
		}
	}
	while(FindNextFileA(handle, &find));
	FindClose(handle);

	u64 used_before = arena->used;
	u64 entries_size = (u64)count * sizeof(platform_directory_entry_t);
	if(arena->used + entries_size > arena->size)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for %u entries of %s", count, path);
		return false;
	}
	platform_directory_entry_t *entries = (platform_directory_entry_t*)push_size(arena, entries_size);

	handle = PlatformFindFirst(path, &find);
	if(handle == INVALID_HANDLE_VALUE)
	{
		arena->used = used_before;
		return false;
	}
	u32 filled = 0;
	b32 b_ok = true;
	do
	{
		if(!PlatformIsDirectoryEntry(&find) || (filled >= count)) // a file created between the passes is left out
		{
			continue;
		}
		u32 name_size = cstr_size(find.cFileName) + 1;
		if(arena->used + name_size > arena->size)
		{
			b_ok = false;
			break;
		}
		char *name = (char*)push_size(arena, name_size);
		bytes_copy(name, find.cFileName, name_size);
		entries[filled].name = name;
		entries[filled].b_directory = (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		++filled;
	}
	while(FindNextFileA(handle, &find));
	FindClose(handle);

	if(!b_ok)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for the names of %s", path);
		arena->used = used_before;
		return false;
	}

	out->entries = entries;
	out->count = filled;
	return true;
}

/////////////////////
//// FONTS (GDI)

/** push_size asserts when the arena is full: fonts check first and fail softly. */
internal_f void*
PlatformFontPush(arena_t *arena, u64 size)
{
	if((arena->used + size) > arena->size)
	{
		return 0;
	}
	return push_size(arena, size);
}

/** The glyphs of an open GDI font (selected into dc), into out. */
internal_f b32
PlatformFontRasterizeGlyphs(arena_t *arena, HDC dc, u32 first_char, u32 char_count, platform_font_t *out)
{
	TEXTMETRICA metrics = {};
	if(!GetTextMetricsA(dc, &metrics))
	{
		return false;
	}
	out->ascent = (f32)metrics.tmAscent;
	out->line_height = (f32)(metrics.tmHeight + metrics.tmExternalLeading);

	out->glyphs = (platform_glyph_t*)PlatformFontPush(arena, sizeof(platform_glyph_t) * char_count);
	if(!out->glyphs)
	{
		return false;
	}
	out->glyph_count = char_count;

	MAT2 identity = {}; // no transform: GDI wants it anyway
	identity.eM11.value = 1;
	identity.eM22.value = 1;

	for(u32 idx = 0;
		idx < char_count;
		++idx)
	{
		UINT character = first_char + idx;
		platform_glyph_t *glyph = &out->glyphs[idx];
		*glyph = {};

		// GRAY8: 65 levels of coverage (0..64), rows padded to 4 bytes. First call: how many bytes; second: the image.
		GLYPHMETRICS glyph_metrics = {};
		DWORD bytes = GetGlyphOutlineA(dc, character, GGO_GRAY8_BITMAP, &glyph_metrics, 0, 0, &identity);
		if(bytes == GDI_ERROR)
		{
			return false;
		}
		glyph->advance = (f32)glyph_metrics.gmCellIncX;
		if(bytes == 0)
		{
			continue; // nothing to draw (space): GDI still reports a 1 x 1 box, ignored
		}

		u8 *gdi_bits = (u8*)PlatformFontPush(arena, bytes);
		if(!gdi_bits ||
		   (GetGlyphOutlineA(dc, character, GGO_GRAY8_BITMAP, &glyph_metrics, bytes, gdi_bits, &identity) == GDI_ERROR))
		{
			return false;
		}

		glyph->width = glyph_metrics.gmBlackBoxX;
		glyph->height = glyph_metrics.gmBlackBoxY;
		glyph->offset_x = glyph_metrics.gmptGlyphOrigin.x;
		glyph->offset_y = -glyph_metrics.gmptGlyphOrigin.y; // GDI: up from the baseline; ours: down
		glyph->coverage = (u8*)PlatformFontPush(arena, (u64)glyph->width * glyph->height);
		if(!glyph->coverage)
		{
			return false;
		}

		u32 pitch = (glyph->width + 3) & ~3u;
		for(u32 y = 0;
			y < glyph->height;
			++y)
		{
			for(u32 x = 0;
				x < glyph->width;
				++x)
			{
				u32 level = gdi_bits[y * pitch + x]; // 0..64
				glyph->coverage[y * glyph->width + x] = (u8)((level * 255 + 32) / 64);
			}
		}
	}
	return true;
}

global_f b32
PlatformRasterizeFont(arena_t *arena, buffer_t file, char *path, char *family_name, u32 pixel_size, u32 first_char, u32 char_count,
                      platform_font_t *out)
{
	*out = {};

	// From memory: the font exists only for this process while we use it, nothing is installed in the system.
	DWORD font_count = 0;
	HANDLE font_resource = AddFontMemResourceEx(file.data, (DWORD)file.size, 0, &font_count);
	if(!font_resource)
	{
		LOG(LogPlatform, Error, "PlatformRasterizeFont: could not load %s", path);
		return false;
	}

	u64 arena_used = arena->used;
	b32 b_ok = false;
	HDC dc = CreateCompatibleDC(0);
	// Negative height = the em is pixel_size pixels (positive would include the line gap). ANTIALIASED: grey edges.
	HFONT font = CreateFontA(-(s32)pixel_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
	                         OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, family_name);
	if(dc && font)
	{
		HGDIOBJ previous = SelectObject(dc, font);

		// GDI never fails on an unknown name: it silently picks another font. Checked, so a typo is noticed.
		char face[LF_FACESIZE] = {};
		GetTextFaceA(dc, LF_FACESIZE, face);
		if(!cstr_compare(face, family_name))
		{
			LOG(LogPlatform, Warning, "PlatformRasterizeFont: %s is not the family \"%s\" (Windows gave \"%s\")", path, family_name, face);
		}
		else if(!PlatformFontRasterizeGlyphs(arena, dc, first_char, char_count, out))
		{
			LOG(LogPlatform, Warning, "PlatformRasterizeFont: could not draw the glyphs of %s (or the arena is full)", path);
		}
		else
		{
			b_ok = true;
		}

		SelectObject(dc, previous);
	}

	if(font)
	{
		DeleteObject(font);
	}
	if(dc)
	{
		DeleteDC(dc);
	}
	RemoveFontMemResourceEx(font_resource);

	if(!b_ok)
	{
		arena->used = arena_used; // nothing half done stays in the arena
		*out = {};
	}
	return b_ok;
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


// On x64 a normal write and a normal read already are release and acquire for the CPU; volatile says it to MSVC.
global_f void
PlatformStoreRelease(volatile u32 *target, u32 value)
{
	*target = value;
}

global_f u32
PlatformLoadAcquire(volatile u32 *value)
{
	return *value;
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

global_f s64
PlatformAtomicExchange64(volatile s64 *target, s64 new_value)
{
	return (s64)InterlockedExchange64((volatile LONG64*)target, (LONG64)new_value);
}

global_f s64
PlatformAtomicLoad64(volatile s64 *value)
{
	return (s64)InterlockedCompareExchange64((volatile LONG64*)value, 0, 0);
}