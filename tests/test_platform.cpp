/* platform.h (each platform's implementation): timer, precise wait, atomics, events, files. */

TEST_SUITE_BEGIN("platform");

TEST_CASE("PlatformNow never goes backwards")
{
	TestsInitPlatform();
	
	f64 previous = PlatformNow();
	for(int i = 0; i < 100000; ++i)
	{
		f64 now = PlatformNow();
		REQUIRE(now >= previous);
		previous = now;
	}
}

TEST_CASE("PlatformWaitUntil wakes up on time")
{
	TestsInitPlatform();
	
	// The engine paces frames with this, so precision matters. Windows can preempt the thread at any
	// moment, so a single wait can occasionally be ~1 ms late: we check the statistics, not every wait.
	const int waits = 50;
	f64 overshoot[waits];
	for(int i = 0; i < waits; ++i)
	{
		f64 target = PlatformNow() + 5.0;
		PlatformWaitUntil(target);
		overshoot[i] = PlatformNow() - target;
		
		// Never early.
		CHECK(overshoot[i] >= 0.0);
	}
	
	// Insertion sort.
	for(int i = 1; i < waits; ++i)
	{
		f64 value = overshoot[i];
		int at = i;
		while((at > 0) && (overshoot[at - 1] > value))
		{
			overshoot[at] = overshoot[at - 1];
			--at;
		}
		overshoot[at] = value;
	}
	f64 median = overshoot[waits / 2];
	f64 p95 = overshoot[(waits * 95) / 100];
	f64 worst = overshoot[waits - 1];
	MESSAGE("PlatformWaitUntil overshoot (ms): median " << median << ", p95 " << p95 << ", worst " << worst);
	
	CHECK(p95 < 0.5);
	CHECK(worst < 3.0);
}

TEST_CASE("atomics return what platform.h documents")
{
	volatile s32 value = 5;
	
	CHECK_EQ(PlatformAtomicIncrement(&value), 6);
	CHECK_EQ(PlatformAtomicDecrement(&value), 5);
	
	CHECK_EQ(PlatformAtomicExchange(&value, 42), 5);
	CHECK_EQ(PlatformAtomicLoad(&value), 42);
	
	// Succeeds: value == expected.
	CHECK_EQ(PlatformAtomicCompareExchange(&value, 7, 42), 42);
	CHECK_EQ(value, 7);
	
	// Fails: value != expected, value untouched.
	CHECK_EQ(PlatformAtomicCompareExchange(&value, 100, 42), 7);
	CHECK_EQ(value, 7);
}

static volatile s32 g_tests_event_woken;

static void
TestsEventWaiterThread(void *data)
{
	platform_event_t *event = (platform_event_t*)data;
	PlatformEventWait(event);
	PlatformAtomicExchange(&g_tests_event_woken, 1);
}

TEST_CASE("an event signalled from one thread wakes a waiting thread")
{
	TestsInitPlatform();
	
	platform_event_t *event = PlatformEventCreate(&g_memory.permanent);
	g_tests_event_woken = 0;
	
	mythread_t waiter;
	start_thread(&waiter, &g_memory.threads, STRING_V(&g_memory.threads, "tests_event_waiter"), TestsEventWaiterThread, event);
	
	// The waiter must still be sleeping before the signal.
	PlatformSleep(20.0);
	CHECK_EQ(PlatformAtomicLoad(&g_tests_event_woken), 0);
	
	PlatformEventSignal(event);
	end_thread(&waiter, true);
	
	CHECK_EQ(PlatformAtomicLoad(&g_tests_event_woken), 1);
}

static arena_t*
TestsFileArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(1));
		b_initialized = true;
	}
	reset_arena(&arena);
	return &arena;
}

#define TESTS_FILE_PATH "engine_tests_read_file.tmp"

TEST_CASE("PlatformReadFile reads back exactly what PlatformWriteFile wrote, plus a 0")
{
	u8 bytes[300];
	for(u32 idx = 0;
		idx < sizeof(bytes);
		++idx)
	{
		bytes[idx] = (u8)(idx * 7); // includes 0 bytes and \r \n: it is binary, no text conversion
	}
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, bytes, sizeof(bytes)));

	arena_t *arena = TestsFileArena();
	buffer_t file = {};
	REQUIRE(PlatformReadFile(arena, TESTS_FILE_PATH, &file));
	CHECK(file.size == sizeof(bytes));
	CHECK(bytes_compare(file.data, bytes, sizeof(bytes)));
	CHECK(file.data[file.size] == 0);
	CHECK(arena->used == sizeof(bytes) + 1);

	PlatformDeleteFile((char*)TESTS_FILE_PATH);
}

static string_t
TestsReadWholeFile(const char *path)
{
	buffer_t file = {};
	if(!PlatformReadFile(TestsFileArena(), (char*)path, &file))
	{
		return TestsText("<missing>");
	}
	return TestsText(file);
}

TEST_CASE("PlatformWriteFile replaces the whole file and leaves no .tmp behind")
{
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"a long first version", 20));
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"short", 5));
	CHECK_EQ(TestsReadWholeFile(TESTS_FILE_PATH), "short");
	CHECK_FALSE(PlatformFileExists((char*)TESTS_FILE_PATH ".tmp"));
	PlatformDeleteFile((char*)TESTS_FILE_PATH);
}

TEST_CASE("PlatformWriteFile: if the file cannot be replaced, the old one stays whole")
{
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"old level", 9));

	// Somebody has the file and does not let it be replaced (an editor, an antivirus...): the swap fails.
	tests_file_block_t block = {};
	REQUIRE(TestsBlockFile((char*)TESTS_FILE_PATH, &block));
	CHECK_FALSE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"new level, longer", 17));
	TestsUnblockFile(&block);

	CHECK_EQ(TestsReadWholeFile(TESTS_FILE_PATH), "old level");
	CHECK_FALSE(PlatformFileExists((char*)TESTS_FILE_PATH ".tmp"));
	PlatformDeleteFile((char*)TESTS_FILE_PATH);
}

TEST_CASE("PlatformWriteFile: a folder that does not exist fails and creates nothing")
{
	CHECK_FALSE(PlatformWriteFile((char*)"engine_tests_no_such_folder/file.tmp", (void*)"x", 1));
	CHECK_FALSE(PlatformFileExists((char*)"engine_tests_no_such_folder/file.tmp.tmp"));
}

TEST_CASE("PlatformReadFile: an empty file is valid")
{
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"", 0));

	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsFileArena(), TESTS_FILE_PATH, &file));
	CHECK(file.size == 0);
	CHECK(file.data[0] == 0);

	PlatformDeleteFile((char*)TESTS_FILE_PATH);
}

#define TESTS_DIRECTORY_PATH "engine_tests_directory.tmp"

TEST_CASE("PlatformListDirectory: files and directories, without . and .., not what is inside them")
{
	PlatformCreateDirectory(TESTS_DIRECTORY_PATH);
	PlatformCreateDirectory(TESTS_DIRECTORY_PATH "/inner");
	REQUIRE(PlatformWriteFile(TESTS_DIRECTORY_PATH "/a.png", (void*)"a", 1));
	REQUIRE(PlatformWriteFile(TESTS_DIRECTORY_PATH "/b.obj", (void*)"b", 1));
	REQUIRE(PlatformWriteFile(TESTS_DIRECTORY_PATH "/inner/c.level", (void*)"c", 1));

	arena_t *arena = TestsFileArena();
	platform_directory_list_t list = {};
	REQUIRE(PlatformListDirectory(arena, TESTS_DIRECTORY_PATH, &list));
	CHECK_EQ(list.count, 3u);
	struct { char *name; b32 b_directory; u32 found; } expected[] =
	{
		{ (char*)"a.png", false, 0 },
		{ (char*)"b.obj", false, 0 },
		{ (char*)"inner", true,  0 },
	};
	for(auto &item : expected)
	{
		for(u32 idx = 0;
			idx < list.count;
			++idx)
		{
			if(cstr_compare(list.entries[idx].name, item.name))
			{
				++item.found;
				CHECK_EQ(list.entries[idx].b_directory != 0, item.b_directory != 0);
			}
		}
		CAPTURE(item.name);
		CHECK_EQ(item.found, 1u);
	}

	// Not enough memory: false and nothing pushed.
	static u8 tiny_memory[sizeof(platform_directory_entry_t) * 3 + 4]; // the entries fit, the names do not
	arena_t tiny = {};
	tiny.data = tiny_memory;
	tiny.size = sizeof(tiny_memory);
	platform_directory_list_t tiny_list = {};
	CHECK_FALSE(PlatformListDirectory(&tiny, TESTS_DIRECTORY_PATH, &tiny_list));
	CHECK_EQ(tiny.used, 0u);
	CHECK_EQ(tiny_list.count, 0u);

	// Missing directory.
	CHECK_FALSE(PlatformListDirectory(arena, "engine_tests_no_such_directory", &tiny_list));

	PlatformDeleteFile((char*)TESTS_DIRECTORY_PATH "/inner/c.level");
	PlatformDeleteFile((char*)TESTS_DIRECTORY_PATH "/a.png");
	PlatformDeleteFile((char*)TESTS_DIRECTORY_PATH "/b.obj");
	TestsRemoveDirectory((char*)TESTS_DIRECTORY_PATH "/inner");
	TestsRemoveDirectory((char*)TESTS_DIRECTORY_PATH);
}

TEST_CASE("PlatformReadFile fails softly: missing file or not enough memory")
{
	arena_t *arena = TestsFileArena();
	buffer_t file = {};
	CHECK_FALSE(PlatformReadFile(arena, "this_file_does_not_exist.tmp", &file));
	CHECK(file.data == nullptr);
	CHECK(arena->used == 0);

	u8 bytes[64] = {};
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, bytes, sizeof(bytes)));

	arena_t tiny_arena = push_arena(arena, 32);
	CHECK_FALSE(PlatformReadFile(&tiny_arena, TESTS_FILE_PATH, &file));
	CHECK(tiny_arena.used == 0);

	PlatformDeleteFile((char*)TESTS_FILE_PATH);
}

TEST_CASE("PlatformCopyFile copies over the old file; PlatformFileWriteTime changes when the file is written again")
{
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"first", 5));
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH ".copy", (void*)"an older, longer copy", 21));
	REQUIRE(PlatformCopyFile(TESTS_FILE_PATH, TESTS_FILE_PATH ".copy"));
	CHECK_EQ(TestsReadWholeFile(TESTS_FILE_PATH ".copy"), "first");
	CHECK_FALSE(PlatformCopyFile((char*)"this_file_does_not_exist.tmp", TESTS_FILE_PATH ".copy"));

	u64 first_time = 0;
	REQUIRE(PlatformFileWriteTime(TESTS_FILE_PATH, &first_time));
	PlatformSleep(30.0); // the file system's clock does not move every millisecond
	REQUIRE(PlatformWriteFile(TESTS_FILE_PATH, (void*)"second", 6));
	u64 second_time = 0;
	REQUIRE(PlatformFileWriteTime(TESTS_FILE_PATH, &second_time));
	CHECK(second_time > first_time);
	u64 untouched = 7;
	CHECK_FALSE(PlatformFileWriteTime((char*)"this_file_does_not_exist.tmp", &untouched));
	CHECK_EQ(untouched, 7u);

	CHECK(PlatformDeleteFile(TESTS_FILE_PATH ".copy"));
	CHECK(PlatformDeleteFile(TESTS_FILE_PATH));
	CHECK_FALSE(PlatformDeleteFile(TESTS_FILE_PATH));
}

TEST_CASE("PlatformLibraryLoad: a library and its functions; missing files and files that are not libraries give 0")
{
	platform_library_t *library = PlatformLibraryLoad((char*)TESTS_SYSTEM_LIBRARY);
	REQUIRE(library != nullptr);
	CHECK(PlatformLibraryFunction(library, (char*)TESTS_SYSTEM_FUNCTION) != nullptr);
	CHECK(PlatformLibraryFunction(library, (char*)"NoFunctionIsCalledThis") == nullptr);
	PlatformLibraryUnload(library);

	CHECK(PlatformLibraryLoad((char*)TESTS_LIBRARY("engine_tests_no_such_library")) == nullptr);
	REQUIRE(PlatformWriteFile(TESTS_LIBRARY(TESTS_FILE_PATH), (void*)"not a library", 13));
	CHECK(PlatformLibraryLoad(TESTS_LIBRARY(TESTS_FILE_PATH)) == nullptr);
	CHECK(PlatformLibraryFunction(0, (char*)"GameUpdate") == nullptr);
	PlatformDeleteFile(TESTS_LIBRARY(TESTS_FILE_PATH));
}

/** Waits for a process started by a test (10 s at most) and gives its exit code. */
static u32
TestsWaitProcess(platform_process_t *process)
{
	u32 exit_code = 0xFFFFFFFF;
	for(u32 tries = 0;
		tries < 1000;
		++tries)
	{
		if(PlatformProcessPoll(process, &exit_code))
		{
			break;
		}
		PlatformSleep(10.0);
	}
	return exit_code;
}

TEST_CASE("PlatformProcessStart: runs a command in a folder, its output goes to the file, its exit code comes back")
{
	platform_process_t *process = PlatformProcessStart((char*)TESTS_SHELL_ECHO, (char*)"..", TESTS_FILE_PATH);
	REQUIRE(process != nullptr);
	CHECK_EQ(TestsWaitProcess(process), 3u);
	PlatformProcessClose(process);

	string_t output = TestsReadWholeFile(TESTS_FILE_PATH);
	CAPTURE(output);
	CHECK(TestsContains(output.to_cstr(), (char*)"hello from "));
	CHECK(TestsContains(output.to_cstr(), (char*)"to stderr"));
	CHECK_FALSE(TestsContains(output.to_cstr(), (char*)TESTS_BIN_IN_PATH)); // it ran in "..", not here
	PlatformDeleteFile(TESTS_FILE_PATH);

	CHECK(PlatformProcessStart((char*)TESTS_PROGRAM("engine_tests_no_such_program"), (char*)".", TESTS_FILE_PATH) == nullptr);
	CHECK(PlatformProcessStart((char*)TESTS_SHELL_EXIT_0, (char*)"engine_tests_no_such_folder", TESTS_FILE_PATH) == nullptr);
	PlatformDeleteFile(TESTS_FILE_PATH);
	u32 untouched = 7;
	CHECK_FALSE(PlatformProcessPoll(0, &untouched));
	CHECK_EQ(untouched, 7u);
}

TEST_CASE("PlatformProcessStart: a relative program with a folder is found in the folder it runs in (like the game's build)")
{
	// From bin/, the script is in ../tests/data/process: "./exit_7.sh" means that folder's, as "./build.sh" means engine/'s.
	platform_process_t *process = PlatformProcessStart((char*)TESTS_RELATIVE_SCRIPT, (char*)"../tests/data/process", TESTS_FILE_PATH);
	REQUIRE(process != nullptr);
	CHECK_EQ(TestsWaitProcess(process), 7u);
	PlatformProcessClose(process);
	PlatformDeleteFile(TESTS_FILE_PATH);
}

TEST_CASE("PlatformProcessPoll does not wait: a process still running is not finished (slow)")
{
	platform_process_t *process = PlatformProcessStart((char*)TESTS_SHELL_ONE_SECOND, (char*)".", TESTS_FILE_PATH);
	REQUIRE(process != nullptr);
	u32 exit_code = 7;
	CHECK_FALSE(PlatformProcessPoll(process, &exit_code));
	CHECK_EQ(exit_code, 7u);
	CHECK_EQ(TestsWaitProcess(process), 0u);
	PlatformProcessClose(process);
	PlatformDeleteFile(TESTS_FILE_PATH);
}

TEST_SUITE_END();
