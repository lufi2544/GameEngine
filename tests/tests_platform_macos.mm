/* tests_platform.h for macOS. */

#define TESTS_PROGRAM(name) "../../../bin/" name // from the project's saved/
#define TESTS_COOKED_PROGRAM "../../../cooked/macos_test/%s.app/Contents/MacOS/%s" // the copy run_tests.sh cook makes; twice the program's name

#define TESTS_RENDER_PLATFORM "macos"             // tests/data/render/<this>/: its goldens
#define TESTS_RENDER_DEVICE   "--device hardware" // the GPU: there is no software Metal

#define TESTS_SYSTEM_LIBRARY  "/usr/lib/libSystem.B.dylib" // the library every macOS program has
#define TESTS_SYSTEM_FUNCTION "getpid"                     // and a function it exports

// A command that writes to its output and to its errors, says which folder it runs in, and ends with 3.
#define TESTS_SHELL_ECHO "/bin/sh -c \"echo hello from $(pwd); echo to stderr 1>&2; exit 3\""
#define TESTS_SHELL_EXIT_0 "/bin/sh -c \"exit 0\""
// A relative program with a folder, run in its own folder (like the game's build: "./build.sh" from engine/). Exits with 7.
#define TESTS_RELATIVE_SCRIPT "./exit_7.sh"
#define TESTS_WORKING_IN_PATH "/saved\n" // how the working folder ends in what that command writes
#define TESTS_SHELL_ONE_SECOND "/bin/sleep 1" // ends with 0 after a second

static void
TestsSpinPause()
{
	PlatformSpinPause(); // platform_macos.mm
}

static b32
TestsRemoveDirectory(char *path)
{
	return rmdir(path) == 0;
}

struct tests_file_block_t
{
	char path[PLATFORM_MAX_PATH];
	mode_t mode; // what it had, to give it back
	b32 b_blocked;
};

static b32
TestsBlockFile(char *path, tests_file_block_t *out)
{
	// macOS has no file another program can hold shut. The same effect: nobody may read it (mode 0), and it cannot be
	// replaced or deleted (the immutable flag; rename over it fails as on Windows).
	*out = {};
	struct stat info = {};
	if((stat(path, &info) != 0) || (cstr_size(path) + 1 > sizeof(out->path)))
	{
		return false;
	}
	bytes_copy(out->path, path, cstr_size(path) + 1);
	out->mode = info.st_mode & 07777;
	out->b_blocked = (chmod(path, 0) == 0) && (chflags(path, UF_IMMUTABLE) == 0);
	return out->b_blocked;
}

static void
TestsUnblockFile(tests_file_block_t *block)
{
	if(block->path[0])
	{
		chflags(block->path, 0);
		chmod(block->path, block->mode);
		block->b_blocked = false;
	}
}

static u32
TestsReadFileBeingWritten(char *path, char *dest, u32 capacity)
{
	int file = open(path, O_RDONLY);
	if(file < 0)
	{
		return 0;
	}
	u32 size = 0;
	for(;;)
	{
		ssize_t got = read(file, dest + size, (size < capacity) ? (capacity - size) : 1);
		if(got <= 0)
		{
			break;
		}
		if(size >= capacity)
		{
			size = capacity + 1;
			break;
		}
		size += (u32)got;
	}
	close(file);
	return size;
}

static b32
TestsAskToClose(platform_process_t *process)
{
	// Its window first: before it the engine has not taken SIGTERM as its X yet (PlatformInit), and the signal would end
	// it. The windows' owners are seen without asking the user for any permission.
	pid_t pid = PlatformProcessPid(process);
	b32 b_found = false;
	CFArrayRef windows = CGWindowListCopyWindowInfo(kCGWindowListOptionAll, kCGNullWindowID);
	for(CFIndex idx = 0;
		windows && (idx < CFArrayGetCount(windows)) && !b_found;
		++idx)
	{
		CFDictionaryRef window = (CFDictionaryRef)CFArrayGetValueAtIndex(windows, idx);
		s32 owner = 0;
		s32 layer = -1;
		CFNumberGetValue((CFNumberRef)CFDictionaryGetValue(window, kCGWindowOwnerPID), kCFNumberSInt32Type, &owner);
		CFNumberGetValue((CFNumberRef)CFDictionaryGetValue(window, kCGWindowLayer), kCFNumberSInt32Type, &layer);
		b_found = (owner == pid) && (layer == 0); // layer 0: a normal window
	}
	if(windows)
	{
		CFRelease(windows);
	}
	if(b_found)
	{
		kill(pid, SIGTERM); // the engine takes it as its window's X (platform_macos.mm)
	}
	return b_found;
}
