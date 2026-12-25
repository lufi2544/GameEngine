/* tests_platform.h for Windows. */

#define TESTS_PROGRAM(name) "..\\..\\..\\bin\\" name ".exe" // from the project's saved/
#define TESTS_COOKED_PROGRAM "..\\..\\..\\cooked\\windows_test\\%s\\%s.exe" // the copy run_tests.bat cook makes; twice the program's name

#define TESTS_RENDER_PLATFORM "windows"       // tests/data/render/<this>/: its goldens
#define TESTS_RENDER_DEVICE   "--device warp" // D3D11 in software: the same image on every PC

#define TESTS_SYSTEM_LIBRARY  "kernel32.dll"  // a library every Windows has
#define TESTS_SYSTEM_FUNCTION "GetTickCount"  // and a function it exports

// A command that writes to its output and to its errors, says which folder it runs in, and ends with 3.
#define TESTS_SHELL_ECHO "cmd /c echo hello from %CD%& echo to stderr 1>&2& exit 3"
#define TESTS_SHELL_EXIT_0 "cmd /c exit 0"
// A relative program with a folder, run in its own folder (like the game's build: ".\build.bat" from engine/). Exits with 7.
#define TESTS_RELATIVE_SCRIPT "cmd /c \"set NoDefaultCurrentDirectoryInExePath=&& .\\exit_7.bat\""
#define TESTS_WORKING_IN_PATH "\\saved" // how the working folder ends in what that command writes
#define TESTS_SHELL_ONE_SECOND "ping -n 2 127.0.0.1" // ends with 0 after a second (between its two pings)

static void
TestsSpinPause()
{
	YieldProcessor();
}

static b32
TestsRemoveDirectory(char *path)
{
	return RemoveDirectoryA(path) != 0;
}

struct tests_file_block_t
{
	HANDLE handle;
};

static b32
TestsBlockFile(char *path, tests_file_block_t *out)
{
	// Open and shared with nobody: nothing can replace it, delete it or read it.
	out->handle = CreateFileA(path, GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
	return out->handle != INVALID_HANDLE_VALUE;
}

static void
TestsUnblockFile(tests_file_block_t *block)
{
	if(block->handle != INVALID_HANDLE_VALUE)
	{
		CloseHandle(block->handle);
		block->handle = INVALID_HANDLE_VALUE;
	}
}

static u32
TestsReadFileBeingWritten(char *path, char *dest, u32 capacity)
{
	// Letting the other program go on writing (PlatformReadFile does not).
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
	if(file == INVALID_HANDLE_VALUE)
	{
		return 0;
	}
	DWORD size = 0;
	ReadFile(file, dest, capacity, &size, 0);
	DWORD more = 0;
	char extra = 0;
	ReadFile(file, &extra, 1, &more, 0);
	CloseHandle(file);
	return (more > 0) ? (capacity + 1) : (u32)size;
}

/** The window of a process: the first visible one gets its X (WM_CLOSE). */
static BOOL CALLBACK
TestsFindWindowOf(HWND window, LPARAM data)
{
	DWORD *process_and_window = (DWORD*)data;
	DWORD process = 0;
	GetWindowThreadProcessId(window, &process);
	if((process != process_and_window[0]) || !IsWindowVisible(window))
	{
		return TRUE;
	}
	PostMessageA(window, WM_CLOSE, 0, 0); // its X
	process_and_window[1] = 1;
	return FALSE;
}

static b32
TestsAskToClose(platform_process_t *process)
{
	DWORD found[2] = { GetProcessId((HANDLE)process), 0 };
	EnumWindows(TestsFindWindowOf, (LPARAM)found);
	return found[1] != 0;
}
