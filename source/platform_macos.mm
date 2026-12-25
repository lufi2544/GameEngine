/* date = December 19th 2026 */

/* platform.h for macOS: Cocoa for the events, the POSIX calls of libSystem (macOS's own API, like kernel32 on Windows) for
 * files, processes and threads, mach for the clocks, CoreText for the fonts. The system's headers are in macos_includes.h,
 * included first by the translation unit. */

/////////////////////
//// MACOS PLATFORM UPDATE

global NSApplication *g_app = nil; // made with the first window (window_macos.mm); 0 = no window, no events

// SIGTERM (`kill <pid>`) is taken as the window's X: the tests ask a process to close like that (on Windows they post
// WM_CLOSE to its window). Only a flag in the handler: nothing else is safe there.
global volatile sig_atomic_t g_platform_close_signal;

forward_f void
WindowMacOSCloseAsked(window_t *window); // window_macos.mm: the same as its X

internal_f void
PlatformSignalTerminate(int signal_number)
{
	g_platform_close_signal = 1;
}

/** The events of the windows: keys, mouse, focus, size, close. The keys are read here and not given to Cocoa: it would
 * beep for every key nobody handles, and it never sends the key up of a key pressed with Cmd held. */
global_f void
PlatformUpdate()
{
	if(g_platform_close_signal)
	{
		g_platform_close_signal = 0;
		if(g_engine)
		{
			WindowMacOSCloseAsked(&g_engine->main_window);
		}
	}

	if(!g_app)
	{
		return;
	}

	@autoreleasepool
	{
		for(;;)
		{
			NSEvent *event = [g_app nextEventMatchingMask:NSEventMaskAny
			                                    untilDate:[NSDate distantPast]
			                                       inMode:NSDefaultRunLoopMode
			                                      dequeue:YES];
			if(!event)
			{
				break;
			}

			if(MacOSProcessKeyEvent(event))
			{
				continue;
			}
			MacOSProcessMouseEvent(event);

			// Cocoa does the rest: moving and resizing the window, its buttons, the focus.
			[g_app sendEvent:event];
		}

		// Whether each window can be seen: the renderer only asks it for an image then (a minimized one would make it wait).
		for(u32 idx = 0;
			g_engine && (idx < WINDOWS_MAX);
			++idx)
		{
			window_t *window = WindowManagerGet(&g_engine->window_manager, idx);
			NSWindow *cocoa_window = window ? (NSWindow*)window->handle : nil;
			if(cocoa_window)
			{
				b32 b_visible = (([cocoa_window occlusionState] & NSWindowOcclusionStateVisible) != 0) && ![cocoa_window isMiniaturized];
				PlatformAtomicExchange(&window->b_presentable, b_visible ? 1 : 0);
			}
		}
	}
}

/////////////////////
//// TIME

global f64 g_platform_ms_per_tick;
global u64 g_platform_ticks_per_second;

global_f void
PlatformInit()
{
	// mach_absolute_time ticks at a fixed speed (24 MHz on Apple Silicon): numer / denom nanoseconds per tick.
	mach_timebase_info_data_t timebase = {};
	mach_timebase_info(&timebase);
	g_platform_ms_per_tick = ((f64)timebase.numer / (f64)timebase.denom) / 1000000.0;
	g_platform_ticks_per_second = (u64)(1000000000.0 * (f64)timebase.denom / (f64)timebase.numer);

	struct sigaction action = {};
	action.sa_handler = PlatformSignalTerminate;
	sigaction(SIGTERM, &action, 0);
}

global_f f64
PlatformNow()
{
	return (f64)mach_absolute_time() * g_platform_ms_per_tick;
}

/** The CPU's own counter. It depends on the CPU (context/engine.md, "Al portar"): ARM has a virtual counter register at a
 * fixed speed, the same in every core; x64, the time stamp counter. */
global_f u64
PlatformCPUTimer()
{
#if defined(__aarch64__)
	u64 value;
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(value));
	return value;
#else
	return __builtin_ia32_rdtsc();
#endif
}

global_f u64
PlatformOSTimer()
{
	return mach_absolute_time();
}

global_f u64
PlatformOSTimerFrequency()
{
	return g_platform_ticks_per_second;
}

global_f u32
PlatformThreadId()
{
	u64 id = 0;
	pthread_threadid_np(0, &id); // unique in the system while it runs, never 0
	return (u32)id;
}

global_f u32
PlatformCurrent()
{
	return Platform_MacOS;
}

global_f void
PlatformSleep(f64 sleep_for_ms)
{
	if(sleep_for_ms >= 1.0)
	{
		struct timespec time;
		time.tv_sec = (time_t)(sleep_for_ms / 1000.0);
		time.tv_nsec = (long)((sleep_for_ms - (f64)time.tv_sec * 1000.0) * 1000000.0);
		nanosleep(&time, 0);
	}
}

/** The CPU told "this loop is waiting": it saves power and lets the other core of the pair run. Depends on the CPU. */
internal_f void
PlatformSpinPause()
{
#if defined(__aarch64__)
	__asm__ volatile("yield");
#else
	__builtin_ia32_pause();
#endif
}

global_f void
PlatformWaitUntil(f64 target_ms)
{
	// The scheduler can wake a thread ~1 ms late: sleep until 2 ms before the target and spin the rest.
	f64 remaining = target_ms - PlatformNow();
	if(remaining > 2.0)
	{
		PlatformSleep(remaining - 2.0);
	}

	while(PlatformNow() < target_ms)
	{
		PlatformSpinPause();
	}
}

/////////////////////
//// FILES

/** "<path><suffix>" into out (PLATFORM_MAX_PATH). False if it does not fit. */
internal_f b32
PlatformPathWithSuffix(char *path, char *suffix, char *out)
{
	u32 length = cstr_size(path);
	u32 suffix_length = cstr_size(suffix);
	if(length + suffix_length + 1 > PLATFORM_MAX_PATH)
	{
		return false;
	}
	bytes_copy(out, path, length);
	bytes_copy(out + length, suffix, suffix_length + 1);
	return true;
}

/** All of it, even if the OS takes it in pieces. */
internal_f b32
PlatformWriteAll(int file, u8 *data, u64 size)
{
	u64 total = 0;
	while(total < size)
	{
		ssize_t written = write(file, data + total, size - total);
		if(written <= 0)
		{
			return false;
		}
		total += (u64)written;
	}
	return true;
}

global_f b32
PlatformWriteFile(char *path, void *data, u64 size)
{
	char temp_path[PLATFORM_MAX_PATH];
	if(!PlatformPathWithSuffix(path, (char*)".tmp", temp_path))
	{
		LOG(LogPlatform, Warning, "PlatformWriteFile: path too long %s", path);
		return false;
	}

	int file = open(temp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if(file < 0)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not open %s (error %d)", temp_path, errno);
		return false;
	}

	b32 b_ok = PlatformWriteAll(file, (u8*)data, size);
	// On disk before the swap: otherwise a power cut right after could leave the new name with no data in it.
	b_ok = b_ok && (fsync(file) == 0);
	close(file);

	if(!b_ok)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not write %s (error %d)", temp_path, errno);
		unlink(temp_path);
		return false;
	}

	// The swap: one operation for the file system, the old file is replaced whole or not at all.
	if(rename(temp_path, path) != 0)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not replace %s (error %d)", path, errno);
		unlink(temp_path);
		return false;
	}

	return true;
}

global_f b32
PlatformReadFile(arena_t *arena, char *path, buffer_t *out)
{
	out->data = 0;
	out->size = 0;

	int file = open(path, O_RDONLY);
	if(file < 0)
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not open %s (error %d)", path, errno);
		return false;
	}

	struct stat info = {};
	if((fstat(file, &info) != 0) || (info.st_size >= 0xFFFFFFFF))
	{
		// Files over 4 GB are not something we read in one go (the same limit as Windows' ReadFile).
		LOG(LogPlatform, Warning, "PlatformReadFile: could not get a usable size for %s", path);
		close(file);
		return false;
	}

	// push_size asserts when the arena is full, so the space is checked first: a big file must fail softly.
	u64 size = (u64)info.st_size;
	if(arena->used + size + 1 > arena->size)
	{
		LOG(LogPlatform, Error, "PlatformReadFile: %s (%llu bytes) does not fit in the arena", path, size);
		close(file);
		return false;
	}

	u64 used_before = arena->used;
	u8 *data = (u8*)push_size(arena, size + 1);

	u64 total = 0;
	b32 b_ok = true;
	while(b_ok && (total < size))
	{
		ssize_t got = read(file, data + total, size - total);
		b_ok = (got > 0);
		if(b_ok)
		{
			total += (u64)got;
		}
	}
	close(file);

	if(!b_ok)
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not read %s (error %d)", path, errno);
		arena->used = used_before; // give the memory back
		return false;
	}

	data[size] = 0;
	out->data = data;
	out->size = size;
	return true;
}

global_f b32
PlatformFileExists(const char *path)
{
	struct stat info;
	return stat(path, &info) == 0;
}

global_f b32
PlatformRenameFile(char *from, char *to)
{
	return rename(from, to) == 0;
}

global_f b32
PlatformCopyFile(char *from, char *to)
{
	// The bytes and the dates, as CopyFile on Windows. UNLINK: the old one goes first and the copy is a new file. A library
	// that is loaded from `to` keeps its old bytes, and loading the copy loads the new ones (the OS knows them by file).
	return copyfile(from, to, 0, COPYFILE_DATA | COPYFILE_STAT | COPYFILE_UNLINK) == 0;
}

global_f b32
PlatformDeleteFile(char *path)
{
	return unlink(path) == 0;
}

global_f u32
PlatformLastError()
{
	return (u32)errno;
}

global_f b32
PlatformFileWriteTime(char *path, u64 *out_time)
{
	struct stat info;
	if(stat(path, &info) != 0)
	{
		return false;
	}
	*out_time = (u64)info.st_mtimespec.tv_sec * 1000000000ull + (u64)info.st_mtimespec.tv_nsec;
	return true;
}

global_f b32
PlatformFileSize(char *path, u64 *out_size)
{
	struct stat info;
	if(stat(path, &info) != 0)
	{
		return false;
	}
	*out_size = (u64)info.st_size;
	return true;
}

global_f platform_library_t*
PlatformLibraryLoad(char *path)
{
	// A name without a folder is looked for in the system's folders, never in the current one: "./" makes it the file
	// here, as LoadLibrary does on Windows.
	char local_path[PLATFORM_MAX_PATH];
	b32 b_has_folder = false;
	for(char *at = path;
		*at;
		++at)
	{
		if(*at == '/')
		{
			b_has_folder = true;
		}
	}
	if(!b_has_folder)
	{
		u32 length = cstr_size(path);
		if(length + 3 > sizeof(local_path))
		{
			return 0;
		}
		local_path[0] = '.';
		local_path[1] = '/';
		bytes_copy(local_path + 2, path, length + 1);
		path = local_path;
	}
	return (platform_library_t*)dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

global_f void*
PlatformLibraryFunction(platform_library_t *library, char *name)
{
	if(!library)
	{
		return 0;
	}
	return dlsym(library, name);
}

global_f void
PlatformLibraryUnload(platform_library_t *library)
{
	if(library)
	{
		dlclose(library);
	}
}

global_f b32
PlatformSetWorkingDirectory(char *path)
{
	if(chdir(path) != 0)
	{
		LOG(LogPlatform, Error, "PlatformSetWorkingDirectory: could not go to %s (error %d)", path, errno);
		return false;
	}
	return true;
}

global_f b32
PlatformExecutablePath(char *out_path, u32 capacity)
{
	// The path it was started with (it can be relative to where): made whole, so it works from any folder.
	char started[PLATFORM_MAX_PATH];
	u32 size = sizeof(started);
	if(_NSGetExecutablePath(started, &size) != 0)
	{
		return false;
	}
	char whole[PATH_MAX];
	if(!realpath(started, whole))
	{
		return false;
	}
	u32 length = cstr_size(whole);
	if(length + 1 > capacity)
	{
		return false;
	}
	bytes_copy(out_path, whole, length + 1);
	return true;
}

global_f u32
PlatformProcessId()
{
	return (u32)getpid();
}

/////////////////////
//// PROCESSES

#define PLATFORM_PROCESS_COMMAND_MAX 1024
#define PLATFORM_PROCESS_ARGUMENTS_MAX 64

/* The process' number, as the pointer (+1: never 0). platform_process_t is never looked into. */
internal_f pid_t
PlatformProcessPid(platform_process_t *process)
{
	return (pid_t)((ptr_t)process - 1);
}

/** The command line is cut into arguments with the same rules on every platform (CommandLineSplit: spaces, "..."), and the
 * program runs without a shell, like CreateProcess. A program with a folder in its name ("./build.sh") is taken from
 * working_dir, as Windows does. */
global_f platform_process_t*
PlatformProcessStart(char *command_line, char *working_dir, char *output_path)
{
	char storage[PLATFORM_PROCESS_COMMAND_MAX];
	char *args[PLATFORM_PROCESS_ARGUMENTS_MAX + 1];
	if(cstr_size(command_line) + 1 > sizeof(storage))
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: command too long (%u chars)", cstr_size(command_line));
		return 0;
	}
	s32 count = CommandLineSplit(command_line, storage, args, PLATFORM_PROCESS_ARGUMENTS_MAX);
	if(count <= 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not cut '%s' into arguments", command_line);
		return 0;
	}
	args[count] = 0;

	struct stat folder = {};
	if((stat(working_dir, &folder) != 0) || !S_ISDIR(folder.st_mode))
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: %s is not a folder", working_dir);
		return 0;
	}

	// A relative program with a folder ("./build.sh", "../bin/editor") is relative to working_dir, as in a shell started there
	// (cmd on Windows). The path is made absolute: the new process changes folder before it looks for its program, so a path
	// made relative to here would be looked for from there (it was: "../build.sh" from engine/, error 2).
	char folder_path[PATH_MAX];
	if(!realpath(working_dir, folder_path))
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: %s is not a folder", working_dir);
		return 0;
	}
	char program[PLATFORM_MAX_PATH];
	char *program_path = args[0];
	b32 b_has_folder = false;
	for(char *at = args[0];
		*at;
		++at)
	{
		if(*at == '/')
		{
			b_has_folder = true;
		}
	}
	if(b_has_folder && (args[0][0] != '/'))
	{
		text_format(program, sizeof(program), "%s/%s", folder_path, args[0]);
		program_path = program;
	}

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&actions, 1, output_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_adddup2(&actions, 1, 2);
	posix_spawn_file_actions_addchdir(&actions, working_dir);

	extern char **environ;
	pid_t pid = 0;
	// posix_spawnp: a program without a folder ("sh") is looked for in the PATH.
	int error = posix_spawnp(&pid, program_path, &actions, 0, args, environ);
	posix_spawn_file_actions_destroy(&actions);
	if(error != 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not run '%s' (error %d)", command_line, error);
		return 0;
	}
	return (platform_process_t*)((ptr_t)pid + 1);
}

global_f b32
PlatformProcessPoll(platform_process_t *process, u32 *out_exit_code)
{
	if(!process)
	{
		return false;
	}
	int status = 0;
	if(waitpid(PlatformProcessPid(process), &status, WNOHANG) <= 0)
	{
		return false;
	}
	// Killed by a signal: no exit code of its own. 128 + the signal, as shells say it.
	*out_exit_code = WIFEXITED(status) ? (u32)WEXITSTATUS(status) : (u32)(128 + WTERMSIG(status));
	return true;
}

global_f void
PlatformProcessKill(platform_process_t *process)
{
	if(process)
	{
		kill(PlatformProcessPid(process), SIGKILL);
	}
}

global_f void
PlatformProcessClose(platform_process_t *process)
{
	// Nothing to give back: the number is all there is. One that has not finished keeps running.
}

/////////////////////
//// APPEND FILES (the log)

global_f b32
PlatformAppendFileOpen(char *path, platform_append_file_t *out, char *previous)
{
	out->handle = 0;
	// The one there was is kept, but not from somebody who has it: here a file that is open can be renamed, and its lock says it.
	if(previous)
	{
		int before = open(path, O_WRONLY);
		if(before >= 0)
		{
			b32 b_free = (flock(before, LOCK_EX | LOCK_NB) == 0) && PlatformRenameFile(path, previous);
			close(before);
			if(!b_free)
			{
				return false;
			}
		}
	}
	// O_APPEND: the OS itself puts every write at the end, also with two threads.
	int file = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
	if(file < 0)
	{
		return false;
	}
	// Another engine running has it: it is not taken from it (on Windows, the file is not shared for writing).
	if(flock(file, LOCK_EX | LOCK_NB) != 0)
	{
		close(file);
		return false;
	}
	if(ftruncate(file, 0) != 0) // a new empty file, over the one there was
	{
		close(file);
		return false;
	}
	out->handle = (void*)((ptr_t)file + 1);
	return true;
}

global_f b32
PlatformAppendFileWrite(platform_append_file_t *file, void *data, u32 size)
{
	if(!file->handle)
	{
		return false;
	}
	int descriptor = (int)((ptr_t)file->handle - 1);
	return write(descriptor, data, size) == (ssize_t)size;
}

global_f void
PlatformAppendFileClose(platform_append_file_t *file)
{
	if(file->handle)
	{
		close((int)((ptr_t)file->handle - 1)); // closing lets the lock go
		file->handle = 0;
	}
}

/////////////////////
//// CLOCK, CLIPBOARD, FOLDERS

global CFTimeZoneRef g_platform_time_zone; // made once, never changes: any thread reads it

global_f platform_clock_t
PlatformClock()
{
	if(!__atomic_load_n(&g_platform_time_zone, __ATOMIC_ACQUIRE))
	{
		CFTimeZoneRef zone = CFTimeZoneCopySystem();
		CFTimeZoneRef none = 0;
		if(!__atomic_compare_exchange_n(&g_platform_time_zone, &none, zone, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		{
			CFRelease(zone); // another thread made it first
		}
	}

	struct timespec now = {};
	clock_gettime(CLOCK_REALTIME, &now);
	// Seconds from the start of 2001 (CoreFoundation's), to ask the zone how far it is from UTC at this moment.
	CFAbsoluteTime absolute = (CFAbsoluteTime)now.tv_sec - kCFAbsoluteTimeIntervalSince1970;
	s64 local_seconds = (s64)now.tv_sec + (s64)CFTimeZoneGetSecondsFromGMT(g_platform_time_zone, absolute);
	s64 of_the_day = local_seconds % 86400;
	if(of_the_day < 0)
	{
		of_the_day += 86400;
	}

	platform_clock_t result;
	result.hour = (u32)(of_the_day / 3600);
	result.minute = (u32)((of_the_day / 60) % 60);
	result.second = (u32)(of_the_day % 60);
	result.millisecond = (u32)(now.tv_nsec / 1000000);
	return result;
}

global_f b32
PlatformSetClipboardText(char *text, u32 length)
{
	// The pasteboard keeps its own copy: other programs read it after this one quits.
	@autoreleasepool
	{
		NSString *string = [[NSString alloc] initWithBytes:text length:length encoding:NSASCIIStringEncoding];
		if(!string)
		{
			return false;
		}
		NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
		[pasteboard clearContents];
		b32 b_ok = [pasteboard setString:string forType:NSPasteboardTypeString];
		[string release];
		return b_ok;
	}
}

global_f b32
PlatformOpenFile(char *path)
{
	@autoreleasepool
	{
		// A relative path is from the working directory (bin/).
		NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
		return url && PlatformFileExists(path) && [[NSWorkspace sharedWorkspace] openURL:[url absoluteURL]];
	}
}

global_f b32
PlatformShowInFolder(char *path)
{
	@autoreleasepool
	{
		// A relative path is from the working directory (bin/).
		NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
		if(!url || !PlatformFileExists(path))
		{
			return false;
		}
		[[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ [url absoluteURL] ]];
		return true;
	}
}

global_f b32
PlatformCreateDirectory(const char *path)
{
	if(mkdir(path, 0755) == 0)
	{
		return true;
	}
	struct stat info;
	return (errno == EEXIST) && (stat(path, &info) == 0) && S_ISDIR(info.st_mode);
}

/** "." and ".." are not entries: they are the directory itself and its parent. */
internal_f b32
PlatformIsDirectoryEntry(char *name)
{
	b32 b_dot = (name[0] == '.') && (name[1] == 0);
	b32 b_dot_dot = (name[0] == '.') && (name[1] == '.') && (name[2] == 0);
	return !b_dot && !b_dot_dot;
}

/** a goes before b: by name without caring for capitals, then byte by byte (the same names differ only in capitals). */
internal_f b32
PlatformNameBefore(char *a, char *b)
{
	u32 idx = 0;
	while(a[idx] && b[idx])
	{
		u8 lower_a = ((a[idx] >= 'A') && (a[idx] <= 'Z')) ? (u8)(a[idx] - 'A' + 'a') : (u8)a[idx];
		u8 lower_b = ((b[idx] >= 'A') && (b[idx] <= 'Z')) ? (u8)(b[idx] - 'A' + 'a') : (u8)b[idx];
		if(lower_a != lower_b)
		{
			return lower_a < lower_b;
		}
		++idx;
	}
	if(a[idx] != b[idx])
	{
		return a[idx] == 0; // the shorter first
	}
	idx = 0;
	while(a[idx] && (a[idx] == b[idx]))
	{
		++idx;
	}
	return (u8)a[idx] < (u8)b[idx];
}

/** Whether the entry of path is a directory. Some file systems do not say it in the entry: then it is asked. */
internal_f b32
PlatformEntryIsDirectory(char *path, struct dirent *entry)
{
	if(entry->d_type != DT_UNKNOWN)
	{
		return entry->d_type == DT_DIR;
	}
	char whole[PLATFORM_MAX_PATH];
	text_format(whole, sizeof(whole), "%s/%s", path, entry->d_name);
	struct stat info;
	return (stat(whole, &info) == 0) && S_ISDIR(info.st_mode);
}

global_f b32
PlatformListDirectory(arena_t *arena, char *path, platform_directory_list_t *out)
{
	*out = {};

	// Two passes: count first, so the entries are one array; then the names after it.
	DIR *directory = opendir(path);
	if(!directory)
	{
		LOG(LogPlatform, Warning, "PlatformListDirectory: cannot open the directory %s", path);
		return false;
	}
	u32 count = 0;
	for(struct dirent *entry = readdir(directory);
		entry;
		entry = readdir(directory))
	{
		if(PlatformIsDirectoryEntry(entry->d_name))
		{
			++count;
		}
	}

	u64 used_before = arena->used;
	u64 entries_size = (u64)count * sizeof(platform_directory_entry_t);
	if(arena->used + entries_size > arena->size)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for %u entries of %s", count, path);
		closedir(directory);
		return false;
	}
	platform_directory_entry_t *entries = (platform_directory_entry_t*)push_size(arena, entries_size);

	rewinddir(directory);
	u32 filled = 0;
	b32 b_ok = true;
	for(struct dirent *entry = readdir(directory);
		entry;
		entry = readdir(directory))
	{
		if(!PlatformIsDirectoryEntry(entry->d_name) || (filled >= count)) // a file created between the passes is left out
		{
			continue;
		}
		u32 name_size = cstr_size(entry->d_name) + 1;
		if(arena->used + name_size > arena->size)
		{
			b_ok = false;
			break;
		}
		char *name = (char*)push_size(arena, name_size);
		bytes_copy(name, entry->d_name, name_size);
		entries[filled].name = name;
		entries[filled].b_directory = PlatformEntryIsDirectory(path, entry);
		++filled;
	}
	closedir(directory);

	if(!b_ok)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for the names of %s", path);
		arena->used = used_before;
		return false;
	}

	// In the order Windows gives them (NTFS: by name, without caring for capitals). APFS gives them in no order, and what
	// depends on it (which file of a pair gets the plain name when importing) would be different on each platform.
	for(u32 idx = 1;
		idx < filled;
		++idx)
	{
		platform_directory_entry_t entry = entries[idx];
		u32 at = idx;
		while((at > 0) && PlatformNameBefore(entry.name, entries[at - 1].name))
		{
			entries[at] = entries[at - 1];
			--at;
		}
		entries[at] = entry;
	}

	out->entries = entries;
	out->count = filled;
	return true;
}

/////////////////////
//// THE SHIPPED GAME

global_f b32
PlatformMapFile(char *path, buffer_t *out)
{
	*out = {};
	int file = open(path, O_RDONLY);
	if(file < 0)
	{
		return false;
	}
	struct stat info = {};
	void *data = MAP_FAILED;
	if((fstat(file, &info) == 0) && (info.st_size > 0))
	{
		data = mmap(0, (size_t)info.st_size, PROT_READ, MAP_PRIVATE, file, 0);
	}
	close(file); // the map keeps it
	if(data == MAP_FAILED)
	{
		return false;
	}
	out->data = (u8*)data;
	out->size = (u64)info.st_size;
	return true;
}

global_f void
PlatformUnmapFile(buffer_t *file)
{
	if(file->data)
	{
		munmap(file->data, (size_t)file->size);
	}
	*file = {};
}

global_f b32
PlatformUserDir(char *out_path, u32 capacity)
{
	b32 b_ok = false;
	@autoreleasepool
	{
		NSArray *folders = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
		char *folder = ([folders count] > 0) ? (char*)[[folders objectAtIndex:0] fileSystemRepresentation] : 0;
		u32 length = folder ? cstr_size(folder) : 0;
		if((length > 0) && (length + 1 <= capacity))
		{
			bytes_copy(out_path, folder, length + 1);
			b_ok = true;
		}
	}
	return b_ok;
}

global_f void
PlatformShowMessage(char *title, char *text)
{
	// Not Cocoa's: this one works also before there is an application.
	CFStringRef header = CFStringCreateWithCString(0, title, kCFStringEncodingUTF8);
	CFStringRef message = CFStringCreateWithCString(0, text, kCFStringEncodingUTF8);
	if(header && message)
	{
		CFOptionFlags response = 0;
		CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, 0, 0, 0, header, message, 0, 0, 0, &response);
	}
	if(header)
	{
		CFRelease(header);
	}
	if(message)
	{
		CFRelease(message);
	}
}

/////////////////////
//// FONTS (CoreText)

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

/** The descriptor of the font of that family in the file (its bytes), 0 if it has none (retained: the caller releases it). */
internal_f CTFontDescriptorRef
PlatformFontFindFamily(buffer_t file, char *family_name)
{
	CTFontDescriptorRef result = 0;
	CFDataRef data = CFDataCreate(0, file.data, (CFIndex)file.size);
	CFArrayRef descriptors = data ? CTFontManagerCreateFontDescriptorsFromData(data) : 0;
	CFStringRef wanted = CFStringCreateWithCString(0, family_name, kCFStringEncodingASCII);
	if(descriptors && wanted)
	{
		for(CFIndex idx = 0;
			(idx < CFArrayGetCount(descriptors)) && !result;
			++idx)
		{
			CTFontDescriptorRef descriptor = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descriptors, idx);
			CFStringRef family = (CFStringRef)CTFontDescriptorCopyAttribute(descriptor, kCTFontFamilyNameAttribute);
			if(family && (CFStringCompare(family, wanted, 0) == kCFCompareEqualTo))
			{
				result = (CTFontDescriptorRef)CFRetain(descriptor);
			}
			if(family)
			{
				CFRelease(family);
			}
		}
	}
	if(wanted)
	{
		CFRelease(wanted);
	}
	if(descriptors)
	{
		CFRelease(descriptors);
	}
	if(data)
	{
		CFRelease(data);
	}
	return result;
}

/** The glyphs of an open CoreText font, into out: the same numbers GDI gives (whole pixels, y down from the baseline). */
internal_f b32
PlatformFontRasterizeGlyphs(arena_t *arena, CTFontRef font, u32 first_char, u32 char_count, platform_font_t *out)
{
	// GDI: tmAscent and tmHeight + tmExternalLeading, whole pixels.
	f32 ascent = (f32)F32Floor((f32)CTFontGetAscent(font) + 0.5f);
	f32 descent = (f32)F32Floor((f32)CTFontGetDescent(font) + 0.5f);
	f32 leading = (f32)F32Floor((f32)CTFontGetLeading(font) + 0.5f);
	out->ascent = ascent;
	out->line_height = ascent + descent + leading;

	out->glyphs = (platform_glyph_t*)PlatformFontPush(arena, sizeof(platform_glyph_t) * char_count);
	if(!out->glyphs)
	{
		return false;
	}
	out->glyph_count = char_count;

	CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
	b32 b_ok = true;
	for(u32 idx = 0;
		(idx < char_count) && b_ok;
		++idx)
	{
		platform_glyph_t *glyph = &out->glyphs[idx];
		*glyph = {};

		UniChar character = (UniChar)(first_char + idx);
		CGGlyph font_glyph = 0;
		CTFontGetGlyphsForCharacters(font, &character, &font_glyph, 1);

		CGSize advance = {};
		CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &font_glyph, &advance, 1);
		glyph->advance = F32Floor((f32)advance.width + 0.5f); // GDI's are whole pixels

		// The box of its ink, from the pen on the baseline, y up. Whole pixels around it.
		CGRect bounds = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &font_glyph, 0, 1);
		if((bounds.size.width <= 0.0) || (bounds.size.height <= 0.0))
		{
			continue; // nothing to draw (space)
		}
		s32 x0 = (s32)F32Floor((f32)bounds.origin.x);
		s32 y0 = (s32)F32Floor((f32)bounds.origin.y);
		s32 x1 = -(s32)F32Floor(-(f32)(bounds.origin.x + bounds.size.width));
		s32 y1 = -(s32)F32Floor(-(f32)(bounds.origin.y + bounds.size.height));
		glyph->width = (u32)(x1 - x0);
		glyph->height = (u32)(y1 - y0);
		glyph->offset_x = x0;
		glyph->offset_y = -y1; // the top of the image, down from the baseline (negative: above it)
		glyph->coverage = (u8*)PlatformFontPush(arena, (u64)glyph->width * glyph->height);
		if(!glyph->coverage)
		{
			b_ok = false;
			break;
		}
		bytes_set(glyph->coverage, 0, (u64)glyph->width * glyph->height);

		// Drawn white on black straight into our memory: the grey of each pixel is how much the letter covers. The first
		// row in memory is the top of the image.
		CGContextRef context = CGBitmapContextCreate(glyph->coverage, glyph->width, glyph->height, 8, glyph->width, gray,
		                                             kCGImageAlphaNone);
		if(!context)
		{
			b_ok = false;
			break;
		}
		CGContextSetShouldAntialias(context, true);
		CGContextSetShouldSmoothFonts(context, false); // grey edges, not coloured ones
		CGContextSetGrayFillColor(context, 1.0, 1.0);
		CGPoint position = CGPointMake((CGFloat)-x0, (CGFloat)-y0);
		CTFontDrawGlyphs(font, &font_glyph, &position, 1, context);
		CGContextRelease(context);
	}
	CGColorSpaceRelease(gray);
	return b_ok;
}

global_f b32
PlatformRasterizeFont(arena_t *arena, buffer_t file, char *path, char *family_name, u32 pixel_size, u32 first_char, u32 char_count,
                      platform_font_t *out)
{
	*out = {};

	// Only from those bytes and only for this process: nothing is installed in the system.
	CTFontDescriptorRef descriptor = PlatformFontFindFamily(file, family_name);
	if(!descriptor)
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: %s is not the family \"%s\" (or could not be read)", path, family_name);
		return false;
	}

	u64 arena_used = arena->used;
	// The em at pixel_size: one point is one pixel (the window draws one pixel per point, window_macos.mm).
	CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, (CGFloat)pixel_size, 0);
	b32 b_ok = false;
	if(!font)
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: could not open the font of %s", path);
	}
	else if(!PlatformFontRasterizeGlyphs(arena, font, first_char, char_count, out))
	{
		LOG(LogPlatform, Warning, "PlatformRasterizeFont: could not draw the glyphs of %s (or the arena is full)", path);
	}
	else
	{
		b_ok = true;
	}

	if(font)
	{
		CFRelease(font);
	}
	CFRelease(descriptor);

	if(!b_ok)
	{
		arena->used = arena_used; // nothing half done stays in the arena
		*out = {};
	}
	return b_ok;
}

/////////////////////
//// EVENTS AND ATOMICS

/* Like Windows' auto reset event: a signal wakes one wait, and is used up by it. A signal with nobody waiting stays until
 * the next wait. */
struct platform_event_t
{
	pthread_mutex_t mutex;
	pthread_cond_t condition;
	b32 b_signaled;
};

global_f platform_event_t*
PlatformEventCreate(arena_t *arena)
{
	platform_event_t *result = (platform_event_t*)push_size(arena, sizeof(platform_event_t));
	pthread_mutex_init(&result->mutex, 0);
	pthread_cond_init(&result->condition, 0);
	result->b_signaled = false;
	return result;
}

global_f void
PlatformEventWait(platform_event_t *event)
{
	pthread_mutex_lock(&event->mutex);
	// A condition can wake without a signal: only the flag says it was one.
	while(!event->b_signaled)
	{
		pthread_cond_wait(&event->condition, &event->mutex);
	}
	event->b_signaled = false;
	pthread_mutex_unlock(&event->mutex);
}

global_f void
PlatformEventSignal(platform_event_t *event)
{
	pthread_mutex_lock(&event->mutex);
	event->b_signaled = true;
	pthread_cond_signal(&event->condition);
	pthread_mutex_unlock(&event->mutex);
}

/* The compiler's atomics. They order memory for real: ARM reorders reads and writes between cores, x64 does not (there a
 * volatile was enough). */

global_f void
PlatformStoreRelease(volatile u32 *target, u32 value)
{
	__atomic_store_n(target, value, __ATOMIC_RELEASE);
}

global_f u32
PlatformLoadAcquire(volatile u32 *value)
{
	return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

global_f s32
PlatformAtomicIncrement(volatile s32 *value)
{
	return __atomic_add_fetch(value, 1, __ATOMIC_SEQ_CST);
}

global_f s32
PlatformAtomicDecrement(volatile s32 *value)
{
	return __atomic_sub_fetch(value, 1, __ATOMIC_SEQ_CST);
}

global_f s32
PlatformAtomicExchange(volatile s32 *target, s32 new_value)
{
	return __atomic_exchange_n(target, new_value, __ATOMIC_SEQ_CST);
}

global_f s32
PlatformAtomicCompareExchange(volatile s32 *target, s32 new_value, s32 expected)
{
	__atomic_compare_exchange_n(target, &expected, new_value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	return expected; // what it had: == the expected one if it was written
}

global_f s32
PlatformAtomicLoad(volatile s32 *value)
{
	return __atomic_load_n(value, __ATOMIC_SEQ_CST);
}

global_f s64
PlatformAtomicExchange64(volatile s64 *target, s64 new_value)
{
	return __atomic_exchange_n(target, new_value, __ATOMIC_SEQ_CST);
}

global_f s64
PlatformAtomicLoad64(volatile s64 *value)
{
	return __atomic_load_n(value, __ATOMIC_SEQ_CST);
}
