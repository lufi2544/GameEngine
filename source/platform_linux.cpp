#include <dirent.h>    // getdents64
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>     // only rename: it is a system call, and this is where the C library has it
#include <sys/file.h>  // flock
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h> // the compiler's: __rdtsc, _mm_pause

#include "font_linux.cpp"

/////////////////////
//// CLIPBOARD (X11)

/* In X11 nobody keeps the text: who copies says "the clipboard is mine" and, each time another program pastes, gives it. So the
 * text stays here, and it is lost when this program closes (unless the desktop has a clipboard manager, which takes a copy).
 * On Windows the system keeps it. */

#define CLIPBOARD_TEXT_MAX Kilobyte(512) // the whole log of the Log panel fits

struct linux_clipboard_t
{
	char text[CLIPBOARD_TEXT_MAX];
	u32 length;
	Time time; // when it was taken: whoever asks may want to know
};

global linux_clipboard_t g_linux_clipboard; // engine thread

global_f b32
PlatformSetClipboardText(char *text, u32 length)
{
	if(!g_x11.display)
	{
		return false;
	}

	// The text comes with Windows line ends; here they are only '\n' and the '\r' would be seen when pasting.
	u32 count = 0;
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if((text[idx] != '\r') || ((idx + 1) >= length) || (text[idx + 1] != '\n'))
		{
			++count;
		}
	}

	// It goes out in one message: more than fits in one (a server without big messages takes 256 KB) would need to be cut.
	u64 message_max = (u64)XExtendedMaxRequestSize(g_x11.display) * 4;
	if(message_max == 0)
	{
		message_max = (u64)XMaxRequestSize(g_x11.display) * 4;
	}
	if((count > CLIPBOARD_TEXT_MAX) || ((u64)count + 64 > message_max)) // 64: what goes before the text
	{
		LOG(LogPlatform, Warning, "PlatformSetClipboardText: %u characters do not fit in the clipboard", count);
		return false;
	}

	Atom clipboard = g_x11.atoms[X11Atom_Clipboard];
	XSetSelectionOwner(g_x11.display, clipboard, g_x11.window, g_x11.last_event_time);
	if(XGetSelectionOwner(g_x11.display, clipboard) != g_x11.window)
	{
		return false; // another program took it after our last key or click
	}

	linux_clipboard_t *result = &g_linux_clipboard;
	result->length = 0;
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if((text[idx] != '\r') || ((idx + 1) >= length) || (text[idx + 1] != '\n'))
		{
			result->text[result->length++] = text[idx];
		}
	}
	result->time = g_x11.last_event_time;
	return true;
}

/** Another program pastes: the text goes into a property of its window, in the format it asks for. */
internal_f void
ClipboardAnswer(XSelectionRequestEvent *request)
{
	linux_clipboard_t *clipboard = &g_linux_clipboard;
	Atom *atoms = g_x11.atoms;
	Atom property = request->property ? request->property : request->target; // 0: how very old programs ask

	XEvent answer = {};
	answer.xselection.type = SelectionNotify;
	answer.xselection.requestor = request->requestor;
	answer.xselection.selection = request->selection;
	answer.xselection.target = request->target;
	answer.xselection.time = request->time;
	answer.xselection.property = property;

	if(request->target == atoms[X11Atom_Targets])
	{
		Atom targets[] = { atoms[X11Atom_Targets], atoms[X11Atom_Timestamp], atoms[X11Atom_UTF8], XA_STRING,
		                   atoms[X11Atom_TextUTF8], atoms[X11Atom_TextPlain] };
		XChangeProperty(g_x11.display, request->requestor, property, XA_ATOM, 32, PropModeReplace, (unsigned char*)targets,
		                ArrayCount(targets));
	}
	else if(request->target == atoms[X11Atom_Timestamp])
	{
		XChangeProperty(g_x11.display, request->requestor, property, XA_INTEGER, 32, PropModeReplace,
		                (unsigned char*)&clipboard->time, 1);
	}
	else if((request->target == atoms[X11Atom_UTF8]) || (request->target == XA_STRING) ||
			(request->target == atoms[X11Atom_TextUTF8]) || (request->target == atoms[X11Atom_TextPlain]))
	{
		XChangeProperty(g_x11.display, request->requestor, property, request->target, 8, PropModeReplace,
		                (unsigned char*)clipboard->text, (int)clipboard->length);
	}
	else
	{
		answer.xselection.property = 0; // "not in that format"
	}
	XSendEvent(g_x11.display, request->requestor, False, 0, &answer);
}

/////////////////////
//// EVENTS

/** Engine thread: what the X11 server has sent since the last frame. */
global_f void
PlatformUpdate()
{
	if(!g_x11.display)
	{
		return;
	}

	while(XPending(g_x11.display))
	{
		XEvent event;
		XNextEvent(g_x11.display, &event);
		switch(event.type)
		{
			case KeyPress:
			case KeyRelease:
			{
				g_x11.last_event_time = event.xkey.time;
				ProcessLinuxInputKey(&event.xkey, event.type == KeyPress);
			}break;

			case ButtonPress:
			case ButtonRelease:
			{
				g_x11.last_event_time = event.xbutton.time;
				ProcessLinuxMouseButton(&event.xbutton, event.type == ButtonPress);
			}break;

			case MotionNotify:
			{
				SetMousePosition(event.xmotion.x, event.xmotion.y);
			}break;

			case MappingNotify:
			{
				XRefreshKeyboardMapping(&event.xmapping); // the user changed the keyboard layout
			}break;

			case SelectionRequest:
			{
				ClipboardAnswer(&event.xselectionrequest);
			}break;

			default:
			{
				WindowProcessEvent(&event);
			}break;
		}
	}
	XFlush(g_x11.display); // the clipboard answers go now, not with the next call
}

/////////////////////
//// TIME

#define PLATFORM_WAIT_SPIN_NS 300000 // how long before its time PlatformWaitUntil wakes up, to spin the rest

global_f void
PlatformInit()
{
	// Nothing to prepare: the clocks have a fixed unit (ns) and sleeping is already precise.
}

internal_f u64
PlatformNanoseconds()
{
	timespec time;
	clock_gettime(CLOCK_MONOTONIC, &time);
	return (u64)time.tv_sec * 1000000000ull + (u64)time.tv_nsec;
}

global_f f64
PlatformNow()
{
	return (f64)PlatformNanoseconds() / 1000000.0;
}

global_f u64
PlatformCPUTimer()
{
	return __rdtsc();
}

global_f u64
PlatformOSTimer()
{
	return PlatformNanoseconds();
}

global_f u64
PlatformOSTimerFrequency()
{
	return 1000000000ull;
}

// Asking the system every time would cost more than what the telemetry measures. Windows does without thread_local
// because its release has no C runtime to prepare it; here there always is one.
global __thread u32 g_platform_thread_id;

global_f u32
PlatformThreadId()
{
	if(g_platform_thread_id == 0)
	{
		g_platform_thread_id = (u32)gettid();
	}
	return g_platform_thread_id;
}

global_f u32
PlatformCurrent()
{
	return Platform_Linux;
}

/** Sleeps until PlatformNanoseconds() is target. A signal that wakes the thread up does not cut it short. */
internal_f void
PlatformSleepUntil(u64 target)
{
	timespec time;
	time.tv_sec = (time_t)(target / 1000000000ull);
	time.tv_nsec = (long)(target % 1000000000ull);
	while(clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &time, 0) == EINTR)
	{
	}
}

global_f void
PlatformSleep(f64 sleep_for_ms)
{
	if(sleep_for_ms > 0.0)
	{
		PlatformSleepUntil(PlatformNanoseconds() + (u64)(sleep_for_ms * 1000000.0));
	}
}

global_f void
PlatformWaitUntil(f64 target_ms)
{
	if(target_ms <= 0.0)
	{
		return;
	}
	u64 target = (u64)(target_ms * 1000000.0);
	if(target > PlatformNanoseconds() + PLATFORM_WAIT_SPIN_NS)
	{
		PlatformSleepUntil(target - PLATFORM_WAIT_SPIN_NS);
	}
	while(PlatformNow() < target_ms)
	{
		_mm_pause();
	}
}

global_f platform_clock_t
PlatformClock()
{
	timespec time;
	clock_gettime(CLOCK_REALTIME, &time);
	tm local_time = {};
	localtime_r(&time.tv_sec, &local_time); // the C library is who knows the time zone of the system
	platform_clock_t result = { (u32)local_time.tm_hour, (u32)local_time.tm_min, (u32)local_time.tm_sec,
	                            (u32)(time.tv_nsec / 1000000) };
	return result;
}

/////////////////////
//// FILES

/* Linux lets anybody rename, replace or delete a file that another program has open. Windows does not, and the engine
 * counts on it: a second editor must not take the log of the first one. What is written a piece at a time
 * (PlatformAppendFileOpen) carries a lock (flock), and the functions that take a file's name away look at it. */

/** True (errno says it) if somebody has it open with PlatformAppendFileOpen. */
internal_f b32
PlatformFileInUse(char *path)
{
	int file = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if(file < 0)
	{
		return false;
	}
	b32 b_in_use = (flock(file, LOCK_EX | LOCK_NB) != 0) && (errno == EWOULDBLOCK);
	close(file);
	if(b_in_use)
	{
		errno = EWOULDBLOCK;
	}
	return b_in_use;
}

/** All of it: write may do only a part. */
internal_f b32
PlatformWriteAll(int file, void *data, u64 size)
{
	u64 done = 0;
	while(done < size)
	{
		ssize_t written = write(file, (u8*)data + done, size - done);
		if((written < 0) && (errno == EINTR))
		{
			continue;
		}
		if(written <= 0)
		{
			return false;
		}
		done += (u64)written;
	}
	return true;
}

/** "<path>.tmp" in out_path (PLATFORM_MAX_PATH). False if it does not fit. */
internal_f b32
PlatformTempPath(char *path, char *out_path)
{
	char suffix[] = ".tmp";
	u32 length = cstr_size(path);
	if((length + sizeof(suffix)) > PLATFORM_MAX_PATH)
	{
		return false;
	}
	bytes_copy(out_path, path, length);
	bytes_copy(out_path + length, suffix, sizeof(suffix)); // the 0 too
	return true;
}

/** The name of a file that was just renamed is safe from a power cut once its folder is on disk too. */
internal_f void
PlatformSyncFolderOf(char *path)
{
	char folder[PLATFORM_MAX_PATH];
	u32 length = cstr_size(path);
	while((length > 0) && (path[length - 1] != '/'))
	{
		--length;
	}
	if((length + 2) > PLATFORM_MAX_PATH)
	{
		return;
	}
	bytes_copy(folder, path, length);
	folder[length] = '.'; // "" -> ".", "../data/" -> "../data/."
	folder[length + 1] = 0;
	int file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if(file >= 0)
	{
		fsync(file);
		close(file);
	}
}

global_f b32
PlatformWriteFile(char *path, void *data, u64 size)
{
	// The same limit as on Windows: files over 4 GB are not something we write.
	if(size > 0xFFFFFFFF)
	{
		return false;
	}
	char temp_path[PLATFORM_MAX_PATH];
	if(!PlatformTempPath(path, temp_path))
	{
		LOG(LogPlatform, Warning, "PlatformWriteFile: path too long %s", path);
		return false;
	}

	int file = open(temp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if(file < 0)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not open %s (error %d)", temp_path, errno);
		return false;
	}

	// On disk before the swap: otherwise a power cut right after could leave the new name with no data in it.
	b32 b_ok = PlatformWriteAll(file, data, size) && (fsync(file) == 0);
	if(!b_ok)
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not write %s (error %d)", temp_path, errno);
		close(file);
		unlink(temp_path);
		return false;
	}
	close(file);

	// The swap: one operation for the file system, the old file is replaced whole or not at all.
	if(PlatformFileInUse(path) || (rename(temp_path, path) != 0))
	{
		LOG(LogPlatform, Error, "PlatformWriteFile: could not replace %s (error %d)", path, errno);
		unlink(temp_path);
		return false;
	}
	PlatformSyncFolderOf(path);
	return true;
}

global_f b32
PlatformReadFile(arena_t *arena, char *path, buffer_t *out)
{
	out->data = 0;
	out->size = 0;

	int file = open(path, O_RDONLY | O_CLOEXEC);
	if(file < 0)
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not open %s (error %d)", path, errno);
		return false;
	}

	struct stat info;
	if((fstat(file, &info) != 0) || !S_ISREG(info.st_mode) || ((u64)info.st_size >= 0xFFFFFFFF))
	{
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
	u64 done = 0;
	while(done < size)
	{
		ssize_t got = read(file, data + done, size - done);
		if((got < 0) && (errno == EINTR))
		{
			continue;
		}
		if(got <= 0) // 0: somebody made it shorter meanwhile
		{
			break;
		}
		done += (u64)got;
	}
	if(done != size)
	{
		LOG(LogPlatform, Warning, "PlatformReadFile: could not read %s (error %d)", path, errno);
		close(file);
		arena->used = used_before; // give the memory back
		return false;
	}
	close(file);

	data[size] = 0;
	out->data = data;
	out->size = size;
	return true;
}

global_f b32
PlatformFileExists(const char *path)
{
	return access(path, F_OK) == 0;
}

global_f b32
PlatformRenameFile(char *from, char *to)
{
	if(PlatformFileInUse(from) || PlatformFileInUse(to))
	{
		return false;
	}
	return rename(from, to) == 0;
}

/** The bytes and the date, which is what Windows copies: the hot reload tells two builds apart by it. */
internal_f b32
PlatformCopyContents(int from, int to)
{
	u8 bytes[Kilobyte(64)];
	for(;;)
	{
		ssize_t got = read(from, bytes, sizeof(bytes));
		if((got < 0) && (errno == EINTR))
		{
			continue;
		}
		if(got < 0)
		{
			return false;
		}
		if(got == 0)
		{
			break;
		}
		if(!PlatformWriteAll(to, bytes, (u64)got))
		{
			return false;
		}
	}

	struct stat info;
	if(fstat(from, &info) != 0)
	{
		return false;
	}
	timespec times[2] = { { 0, UTIME_OMIT }, info.st_mtim };
	return futimens(to, times) == 0;
}

global_f b32
PlatformCopyFile(char *from, char *to)
{
	// Never written over the file that is there: if it were a library that is loaded, the program using it would crash.
	// A new one takes its name, and who has the old one open keeps it.
	char temp_path[PLATFORM_MAX_PATH];
	if(!PlatformTempPath(to, temp_path))
	{
		errno = ENAMETOOLONG;
		return false;
	}
	int source = open(from, O_RDONLY | O_CLOEXEC);
	if(source < 0)
	{
		return false;
	}
	int dest = open(temp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if(dest < 0)
	{
		int error = errno;
		close(source);
		errno = error;
		return false;
	}

	b32 b_ok = PlatformCopyContents(source, dest) && !PlatformFileInUse(to) && (rename(temp_path, to) == 0);
	int error = errno; // closing may change it
	close(source);
	close(dest);
	if(!b_ok)
	{
		unlink(temp_path);
		errno = error;
	}
	return b_ok;
}

global_f b32
PlatformDeleteFile(char *path)
{
	return !PlatformFileInUse(path) && (unlink(path) == 0);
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
	*out_time = (u64)info.st_mtim.tv_sec * 1000000000ull + (u64)info.st_mtim.tv_nsec;
	return true;
}

global_f b32
PlatformAppendFileOpen(char *path, platform_append_file_t *out)
{
	out->handle = 0;
	// O_APPEND: Linux itself puts every write at the end, also with two threads. Emptied only once the lock is ours.
	int file = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
	if(file < 0)
	{
		return false;
	}
	if((flock(file, LOCK_EX | LOCK_NB) != 0) || (ftruncate(file, 0) != 0))
	{
		int error = errno;
		close(file);
		errno = error;
		return false;
	}
	out->handle = (void*)(ptr_t)(file + 1); // 0 is a good file for Linux, and "not open" for us
	return true;
}

global_f b32
PlatformAppendFileWrite(platform_append_file_t *file, void *data, u32 size)
{
	if(!file->handle)
	{
		return false;
	}
	return write((int)(ptr_t)file->handle - 1, data, size) == (ssize_t)size;
}

global_f void
PlatformAppendFileClose(platform_append_file_t *file)
{
	if(file->handle)
	{
		close((int)(ptr_t)file->handle - 1); // the lock goes with it
		file->handle = 0;
	}
}

global_f b32
PlatformCreateDirectory(const char *path)
{
	if(mkdir(path, 0777) == 0)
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

internal_f b32
PlatformEntryIsDirectory(int directory, dirent64 *entry)
{
	if((entry->d_type != DT_UNKNOWN) && (entry->d_type != DT_LNK))
	{
		return entry->d_type == DT_DIR;
	}
	// A link, or a file system that does not say.
	struct stat info;
	return (fstatat(directory, entry->d_name, &info, 0) == 0) && S_ISDIR(info.st_mode);
}

/** One pass over an open directory. entries 0: only counts, in out_count. Otherwise fills up to max entries and pushes
 * their names. False if the arena is full or the directory cannot be read. Not opendir: that one calls malloc. */
internal_f b32
PlatformReadDirectory(int directory, arena_t *arena, platform_directory_entry_t *entries, u32 max, u32 *out_count)
{
	u64 bytes[1024]; // u64: the entries are aligned to 8
	u32 count = 0;
	lseek(directory, 0, SEEK_SET);
	for(;;)
	{
		ssize_t size = getdents64(directory, bytes, sizeof(bytes));
		if(size < 0)
		{
			return false;
		}
		if(size == 0)
		{
			*out_count = count;
			return true;
		}

		ssize_t at = 0;
		while(at < size)
		{
			dirent64 *entry = (dirent64*)((u8*)bytes + at);
			at += entry->d_reclen;
			if(!PlatformIsDirectoryEntry(entry->d_name))
			{
				continue;
			}
			if(entries)
			{
				if(count >= max) // a file created between the passes is left out
				{
					continue;
				}
				u32 name_size = cstr_size(entry->d_name) + 1;
				if(arena->used + name_size > arena->size)
				{
					return false;
				}
				char *name = (char*)push_size(arena, name_size);
				bytes_copy(name, entry->d_name, name_size);
				entries[count].name = name;
				entries[count].b_directory = PlatformEntryIsDirectory(directory, entry);
			}
			++count;
		}
	}
}

/** True if a goes before b the way NTFS lists them: by letters, big and small ones the same. */
internal_f b32
PlatformNameGoesBefore(char *a, char *b)
{
	u32 at = 0;
	for(;;)
	{
		u8 letter_a = (u8)a[at];
		u8 letter_b = (u8)b[at];
		letter_a = ((letter_a >= 'a') && (letter_a <= 'z')) ? (u8)(letter_a - 'a' + 'A') : letter_a;
		letter_b = ((letter_b >= 'a') && (letter_b <= 'z')) ? (u8)(letter_b - 'a' + 'A') : letter_b;
		if(letter_a != letter_b)
		{
			return letter_a < letter_b;
		}
		if(letter_a == 0)
		{
			break;
		}
		++at;
	}
	// Here "a.png" and "A.png" are two files: one of them first, always the same one.
	for(at = 0;
		a[at] && (a[at] == b[at]);
		++at)
	{
	}
	return (u8)a[at] < (u8)b[at];
}

/* Linux gives the names in any order, another one on every PC. The import names its .asset by who comes first: without
 * this, the same files would give other assets than on Windows. One by one into its place: folders are small. */
internal_f void
PlatformSortEntries(platform_directory_entry_t *entries, u32 count)
{
	for(u32 idx = 1;
		idx < count;
		++idx)
	{
		platform_directory_entry_t entry = entries[idx];
		u32 at = idx;
		while((at > 0) && PlatformNameGoesBefore(entry.name, entries[at - 1].name))
		{
			entries[at] = entries[at - 1];
			--at;
		}
		entries[at] = entry;
	}
}

global_f b32
PlatformListDirectory(arena_t *arena, char *path, platform_directory_list_t *out)
{
	*out = {};

	int directory = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if(directory < 0)
	{
		LOG(LogPlatform, Warning, "PlatformListDirectory: cannot open the directory %s", path);
		return false;
	}

	// Two passes: count first, so the entries are one array; then the names after it.
	u32 count = 0;
	if(!PlatformReadDirectory(directory, 0, 0, 0, &count))
	{
		LOG(LogPlatform, Warning, "PlatformListDirectory: cannot read the directory %s (error %d)", path, errno);
		close(directory);
		return false;
	}

	u64 used_before = arena->used;
	u64 entries_size = (u64)count * sizeof(platform_directory_entry_t);
	if(arena->used + entries_size > arena->size)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for %u entries of %s", count, path);
		close(directory);
		return false;
	}
	platform_directory_entry_t *entries = (platform_directory_entry_t*)push_size(arena, entries_size);

	u32 filled = 0;
	b32 b_ok = PlatformReadDirectory(directory, arena, entries, count, &filled);
	close(directory);
	if(!b_ok)
	{
		LOG(LogPlatform, Error, "PlatformListDirectory: not enough memory for the names of %s", path);
		arena->used = used_before;
		return false;
	}

	PlatformSortEntries(entries, filled);
	out->entries = entries;
	out->count = filled;
	return true;
}

/////////////////////
//// LIBRARIES

global_f platform_library_t*
PlatformLibraryLoad(char *path)
{
	// NOW: a function it needs and nobody has fails here, not in the middle of a frame.
	void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if(!library)
	{
		LOG(LogPlatform, Warning, "PlatformLibraryLoad: %s", dlerror()); // errno does not say why
	}
	return (platform_library_t*)library;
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

/////////////////////
//// PROCESSES

global_f b32
PlatformExecutablePath(char *out_path, u32 capacity)
{
	ssize_t length = readlink("/proc/self/exe", out_path, capacity);
	if((length <= 0) || ((u32)length >= capacity)) // cut: exactly capacity
	{
		return false;
	}
	out_path[length] = 0;

	// Built again while it runs (Windows does not allow it): Linux adds this to the name. The new one is at the old name.
	char deleted[] = " (deleted)";
	u32 deleted_length = sizeof(deleted) - 1;
	if(((u32)length > deleted_length) && !PlatformFileExists(out_path) &&
	   bytes_compare(out_path + length - deleted_length, deleted, deleted_length))
	{
		out_path[length - deleted_length] = 0;
	}
	return true;
}

global_f u32
PlatformProcessId()
{
	return (u32)getpid();
}

#define PLATFORM_PROCESS_COMMAND_MAX 4096
#define PLATFORM_PROCESS_ARGS_MAX    64

/** The new process, between fork and the program it runs. Only system calls: the other threads are not in this copy of the
 * process, and whatever they were holding (the log, the memory of the C library) stays held for ever. */
internal_f void
PlatformProcessChild(char **args, char *working_dir, int output, int error_pipe)
{
	setsid(); // Ctrl+C in the console of the engine is not for it
	// Out of 0, 1 and 2, which are about to be replaced: they land there if the engine was started with its own closed.
	// O_CLOEXEC in all of them: the program gets its 0, 1 and 2 and nothing else.
	error_pipe = fcntl(error_pipe, F_DUPFD_CLOEXEC, 3);
	output = fcntl(output, F_DUPFD_CLOEXEC, 3);
	int input = fcntl(open("/dev/null", O_RDONLY | O_CLOEXEC), F_DUPFD_CLOEXEC, 3);
	if((input >= 0) && (dup2(input, STDIN_FILENO) >= 0) && (dup2(output, STDOUT_FILENO) >= 0) &&
	   (dup2(output, STDERR_FILENO) >= 0) && (chdir(working_dir) == 0))
	{
		execvp(args[0], args); // only comes back if it fails
	}
	int error = errno;
	ssize_t written = write(error_pipe, &error, sizeof(error));
	(void)written;
	_exit(127);
}

global_f platform_process_t*
PlatformProcessStart(char *command_line, char *working_dir, char *output_path)
{
	// Windows takes the text whole; Linux, the arguments already cut.
	char storage[PLATFORM_PROCESS_COMMAND_MAX];
	char *args[PLATFORM_PROCESS_ARGS_MAX + 1];
	u32 command_size = cstr_size(command_line);
	if(command_size + 1 > sizeof(storage))
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: command too long (%u chars)", command_size);
		return 0;
	}
	s32 arg_num = CommandLineSplit(command_line, storage, args, PLATFORM_PROCESS_ARGS_MAX);
	if(arg_num <= 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: no program, or too many arguments: '%s'", command_line);
		return 0;
	}
	args[arg_num] = 0;

	int output = open(output_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if(output < 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not open %s (error %d)", output_path, errno);
		return 0;
	}

	// How the new process says that it could not run the program: it writes why. If it could, the pipe closes by itself
	// (O_CLOEXEC) and there is nothing to read.
	int error_pipe[2];
	if(pipe2(error_pipe, O_CLOEXEC) != 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not run '%s' (error %d)", command_line, errno);
		close(output);
		return 0;
	}
	pid_t process = fork();
	if(process == 0)
	{
		PlatformProcessChild(args, working_dir, output, error_pipe[1]);
	}
	int error = (process < 0) ? errno : 0;
	close(output);
	close(error_pipe[1]);
	if(process > 0)
	{
		int child_error = 0;
		ssize_t got = 0;
		do
		{
			got = read(error_pipe[0], &child_error, sizeof(child_error));
		}
		while((got < 0) && (errno == EINTR));
		if(got == (ssize_t)sizeof(child_error))
		{
			error = child_error;
			while((waitpid(process, 0, 0) < 0) && (errno == EINTR))
			{
			}
		}
	}
	close(error_pipe[0]);
	if(error != 0)
	{
		LOG(LogPlatform, Error, "PlatformProcessStart: could not run '%s' (error %d)", command_line, error);
		return 0;
	}
	return (platform_process_t*)(ptr_t)process;
}

global_f b32
PlatformProcessPoll(platform_process_t *process, u32 *out_exit_code)
{
	if(!process)
	{
		return false;
	}
	// WNOWAIT: it stays there to be asked again, until PlatformProcessClose.
	siginfo_t info = {};
	if((waitid(P_PID, (id_t)(ptr_t)process, &info, WEXITED | WNOHANG | WNOWAIT) != 0) || (info.si_pid == 0))
	{
		return false;
	}
	// Killed by a signal (a crash): 128 + its number, as the console says it.
	*out_exit_code = (info.si_code == CLD_EXITED) ? (u32)info.si_status : (128 + (u32)info.si_status);
	return true;
}

global_f void
PlatformProcessClose(platform_process_t *process)
{
	if(process)
	{
		// Finished: Linux forgets it. Still running: it goes on, and Linux forgets it when this program ends.
		waitpid((pid_t)(ptr_t)process, 0, WNOHANG);
	}
}

/////////////////////
//// EVENTS

struct platform_event_t
{
	pthread_mutex_t mutex;
	pthread_cond_t cond;
	b32 b_signaled;
};

global_f platform_event_t*
PlatformEventCreate(arena_t *arena)
{
	platform_event_t *result = (platform_event_t*)push_size(arena, sizeof(platform_event_t));
	pthread_mutex_init(&result->mutex, 0);
	pthread_cond_init(&result->cond, 0);
	result->b_signaled = false;
	return result;
}

global_f void
PlatformEventWait(platform_event_t *event)
{
	pthread_mutex_lock(&event->mutex);
	while(!event->b_signaled)
	{
		pthread_cond_wait(&event->cond, &event->mutex);
	}
	event->b_signaled = false;
	pthread_mutex_unlock(&event->mutex);
}

global_f void
PlatformEventSignal(platform_event_t *event)
{
	pthread_mutex_lock(&event->mutex);
	event->b_signaled = true;
	pthread_cond_signal(&event->cond);
	pthread_mutex_unlock(&event->mutex);
}

/////////////////////
//// ATOMICS (the compiler's own, g++ and clang: the same on ARM)

global_f void
PlatformMemoryBarrier()
{
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
}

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
	return __sync_add_and_fetch(value, 1);
}

global_f s32
PlatformAtomicDecrement(volatile s32 *value)
{
	return __sync_sub_and_fetch(value, 1);
}

global_f s32
PlatformAtomicExchange(volatile s32 *target, s32 new_value)
{
	return __atomic_exchange_n(target, new_value, __ATOMIC_SEQ_CST);
}

global_f s32
PlatformAtomicCompareExchange(volatile s32 *target, s32 new_value, s32 expected)
{
	return __sync_val_compare_and_swap(target, expected, new_value);
}

global_f s32
PlatformAtomicLoad(volatile s32 *value)
{
	// Like Windows: compare-exchange with the same value never changes it, and it is a full barrier, which a load is not.
	return __sync_val_compare_and_swap(value, 0, 0);
}

global_f s64
PlatformAtomicExchange64(volatile s64 *target, s64 new_value)
{
	return __atomic_exchange_n(target, new_value, __ATOMIC_SEQ_CST);
}

global_f s64
PlatformAtomicLoad64(volatile s64 *value)
{
	return __sync_val_compare_and_swap(value, 0, 0);
}
