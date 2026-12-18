/* trace.h and trace_file.h: what each thread records, and the file and back. */

TEST_SUITE_BEGIN("trace");

#define TESTS_TRACE_PATH "engine_tests_trace.tmp"

// The engine's buffers would be shared with whatever else records: the tests have their own, small.
#define TESTS_TRACE_EVENTS 4096

/** Every test starts and ends without anything recording, with room for `events` in each thread. */
struct tests_trace_scope_t
{
	trace_t *before;

	tests_trace_scope_t(u32 events = TESTS_TRACE_EVENTS)
	{
		static arena_t arena;
		static trace_t copy;
		if(!arena.data)
		{
			arena = push_arena(&g_memory.permanent, (u32)(sizeof(trace_event_t) * TRACE_MAX_THREADS * TESTS_TRACE_EVENTS));
		}
		TestsInitPlatform();
		before = &copy;
		copy = g_trace;
		g_trace = {};
		arena_t own = arena;
		own.size = sizeof(trace_event_t) * TRACE_MAX_THREADS * events;
		TraceInit(&own);
		TraceNameThread((char*)TRACE_THREAD_ENGINE);
	}

	~tests_trace_scope_t()
	{
		g_trace = *before;
		PlatformDeleteFile((char*)TESTS_TRACE_PATH);
	}
};

static arena_t*
TestsTraceArena()
{
	static arena_t arena;
	if(!arena.data)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(4));
	}
	reset_arena(&arena);
	return &arena;
}

static u32
TestsTraceRecurse(u32 times)
{
	TRACE(Recurse);
	return (times > 1) ? TestsTraceRecurse(times - 1) + 1 : 1;
}

static void
TestsTraceParent()
{
	TRACE(Parent);
	{
		TRACE_BANDWIDTH(Child, 1000);
	}
	{
		TRACE_WAIT(Rest);
	}
}

TEST_CASE("a TRACE is recorded with its name, inside of which ones it is, and after what it calls")
{
	tests_trace_scope_t scope;
	TestsTraceParent(); // nobody records
	REQUIRE(StartTrace());
	CHECK_FALSE(StartTrace()); // already
	TestsTraceParent();
	REQUIRE(StopTrace());
	CHECK_FALSE(StopTrace());
	TestsTraceParent();

	trace_event_t *events = 0;
	REQUIRE_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 3u);
	CHECK(TestsText(g_trace.names[events[0].name]) == "Child");
	CHECK(TestsText(g_trace.names[events[1].name]) == "Rest");
	CHECK(TestsText(g_trace.names[events[2].name]) == "Parent");
	CHECK_EQ(events[0].value, 1000u);
	CHECK_EQ((u32)events[0].depth, 1u);
	CHECK_EQ((u32)events[1].kind, (u32)TraceKind_Wait);
	CHECK_EQ((u32)events[2].depth, 0u);
	CHECK(events[2].begin <= events[0].begin);
	CHECK(events[0].end <= events[1].begin);
	CHECK(events[1].end <= events[2].end);
}

TEST_CASE("recursion goes down one level each time")
{
	tests_trace_scope_t scope;
	REQUIRE(StartTrace());
	CHECK_EQ(TestsTraceRecurse(300), 300u);
	StopTrace();
	trace_event_t *events = 0;
	REQUIRE_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 300u);
	CHECK_EQ((u32)events[299].depth, 0u);
	CHECK_EQ((u32)events[298].depth, 1u);
	CHECK_EQ((u32)events[0].depth, 255u); // 299: as deep as it can say
	CHECK_EQ(g_trace.threads[0].depth, 0u);
}

TEST_CASE("a TRACE open when a recording starts or stops is not in it, and the next recording is not confused")
{
	tests_trace_scope_t scope;
	{
		TRACE(OpenBefore);
		StartTrace();
		{
			TRACE(Whole);
		}
		{
			TRACE(OpenAtTheEnd);
			StopTrace();
			StartTrace();
			TRACE(Second);
		}
		StopTrace();
	}
	trace_event_t *events = 0;
	REQUIRE_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 1u);
	CHECK(TestsText(g_trace.names[events[0].name]) == "Second");
	CHECK_EQ((u32)events[0].depth, 0u);
}

TEST_CASE("the speed of the CPU's clock comes out right")
{
	tests_trace_scope_t scope;
	REQUIRE(StartTrace());
	f64 begin = PlatformNow();
	{
		TRACE(TwentyMs);
		PlatformWaitUntil(begin + 20.0);
	}
	StopTrace();
	trace_event_t *events = 0;
	REQUIRE_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 1u);
	f64 ms = 1000.0 * (f64)(events[0].end - events[0].begin) / (f64)g_trace.cpu_frequency;
	CHECK(ms > 19.9);
	CHECK(ms < 40.0); // another program may have taken the CPU for a moment
}

TEST_CASE("without room the recording says so and keeps what it had")
{
	tests_trace_scope_t scope(10);
	REQUIRE(StartTrace());
	for(u32 idx = 0;
		idx < 25;
		++idx)
	{
		TRACE(Small);
	}
	CHECK(g_trace.b_full);
	StopTrace();
	trace_event_t *events = 0;
	CHECK_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 10u);
	REQUIRE(StartTrace()); // and again from nothing
	CHECK_FALSE(g_trace.b_full);
	CHECK_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 0u);
	StopTrace();
}

#define TESTS_TRACE_THREAD_EVENTS 3000

static volatile s32 g_tests_trace_go;

static void
TestsTraceThread(void *data)
{
	TraceNameThread((char*)data);
	while(PlatformAtomicLoad(&g_tests_trace_go) == 0)
	{
		YieldProcessor();
	}
	for(u32 idx = 0;
		idx < TESTS_TRACE_THREAD_EVENTS;
		++idx)
	{
		TRACE_BANDWIDTH(InThread, idx);
	}
}

TEST_CASE("threads record at the same time, each its own, while somebody saves")
{
	tests_trace_scope_t scope;
	g_tests_trace_go = 0;
	REQUIRE(StartTrace());
	mythread_t threads[2];
	char *names[2] = { (char*)"First", (char*)"Second" };
	for(u32 idx = 0; idx < 2; ++idx)
	{
		start_thread(&threads[idx], &g_memory.threads, STRING_V(&g_memory.threads, "tests_trace"), TestsTraceThread, names[idx]);
	}
	PlatformAtomicExchange(&g_tests_trace_go, 1);
	g_trace.cpu_frequency = 1; // saving in the middle: there is no StopTrace yet
	g_trace.end_cpu = g_trace.begin_cpu;
	for(u32 idx = 0; idx < 10; ++idx)
	{
		REQUIRE(TraceFileWrite((char*)TESTS_TRACE_PATH));
		static trace_file_t half;
		char *reason = 0;
		CHECK_MESSAGE(TraceFileRead(TestsTraceArena(), (char*)TESTS_TRACE_PATH, &half, &reason), reason);
	}
	end_thread(&threads[0], true);
	end_thread(&threads[1], true);
	StopTrace();

	u32 found = 0;
	for(u32 idx = 0; idx < TRACE_MAX_THREADS; ++idx)
	{
		trace_thread_t *thread = &g_trace.threads[idx];
		if(!cstr_compare(thread->name, names[0]) && !cstr_compare(thread->name, names[1]))
		{
			continue;
		}
		++found;
		trace_event_t *events = 0;
		REQUIRE_EQ(TraceThreadEvents(thread, &events), (u32)TESTS_TRACE_THREAD_EVENTS);
		u32 wrong = 0;
		for(u32 event = 0; event < TESTS_TRACE_THREAD_EVENTS; ++event)
		{
			wrong += (events[event].value != event) ? 1 : 0;
		}
		CHECK_EQ(wrong, 0u);
	}
	CHECK_EQ(found, 2u);
}

TEST_CASE("a trace saved and read is the same; a broken one is refused and leaves nothing behind")
{
	tests_trace_scope_t scope;
	REQUIRE(StartTrace());
	for(u32 idx = 0; idx < 5; ++idx)
	{
		TRACE_FRAME(idx + 1);
		TestsTraceParent();
	}
	StopTrace();
	REQUIRE(TraceFileWrite((char*)TESTS_TRACE_PATH));

	static trace_file_t file;
	char *reason = 0;
	arena_t *arena = TestsTraceArena();
	REQUIRE_MESSAGE(TraceFileRead(arena, (char*)TESTS_TRACE_PATH, &file, &reason), reason);
	CHECK_EQ(file.header->platform, PlatformCurrent());
	CHECK_EQ(file.header->cpu_frequency, g_trace.cpu_frequency);
	REQUIRE_EQ(file.header->thread_count, 1u);
	CHECK(TestsText(file.threads[0].name) == TRACE_THREAD_ENGINE);
	trace_event_t *events = 0;
	u32 count = TraceThreadEvents(&g_trace.threads[0], &events);
	REQUIRE_EQ(count, 20u);
	REQUIRE_EQ(file.threads[0].event_count, count);
	CHECK(bytes_compare(file.events[0], events, count * sizeof(trace_event_t)));
	CHECK(TestsText(file.names[events[0].name]) == "Child");

	// Cut at every length, and every byte changed: never a crash, and what is refused leaves the arena as it was.
	buffer_t whole = {};
	REQUIRE(PlatformReadFile(arena, (char*)TESTS_TRACE_PATH, &whole));
	u8 *copy = (u8*)push_size(arena, whole.size);
	u32 accepted = 0;
	for(u32 size = 0; size < whole.size; ++size)
	{
		bytes_copy(copy, whole.data, size);
		buffer_t cut = {};
		cut.data = copy;
		cut.size = size;
		file = {};
		accepted += TraceFileParse(cut, &file) ? 0 : 1;
	}
	CHECK_EQ(accepted, 0u);
	for(u32 at = 0; at < whole.size; ++at)
	{
		bytes_copy(copy, whole.data, (u32)whole.size);
		copy[at] ^= 0xFF;
		buffer_t broken = {};
		broken.data = copy;
		broken.size = whole.size;
		file = {};
		if(!TraceFileParse(broken, &file))
		{
			// Taken as good: then all it points to has to be there.
			for(u32 idx = 0; idx < file.threads[0].event_count; ++idx)
			{
				REQUIRE(file.names[file.events[0][idx].name] != nullptr);
			}
		}
	}

	u64 used = arena->used;
	copy[0] ^= 0xFF;
	REQUIRE(PlatformWriteFile((char*)TESTS_TRACE_PATH, (void*)"not a trace", 11));
	CHECK_FALSE(TraceFileRead(arena, (char*)TESTS_TRACE_PATH, &file, &reason));
	CHECK(TestsText(reason) == "it is not a trace");
	CHECK_EQ(arena->used, used);
	CHECK_FALSE(TraceFileRead(arena, (char*)"engine_tests_no_such.trace", &file, &reason));
}

TEST_CASE("a counter is a number in its place, and nothing while nobody records")
{
	tests_trace_scope_t scope;
	TRACE_COUNTER(Crates, 1);
	REQUIRE(StartTrace());
	{
		TRACE(Around);
		TRACE_COUNTER(Crates, 7);
		TRACE_COUNTER(Big one, 0xFFFFFFFFFFull);
	}
	StopTrace();
	trace_event_t *events = 0;
	REQUIRE_EQ(TraceThreadEvents(&g_trace.threads[0], &events), 3u);
	CHECK(TestsText(g_trace.names[events[0].name]) == "Crates");
	CHECK_EQ(events[0].value, 7u);
	CHECK_EQ((u32)events[0].kind, (u32)TraceKind_Counter);
	CHECK_EQ(events[0].begin, events[0].end);
	CHECK_EQ(events[1].value, 0xFFFFFFFFu); // as big as it can say
	CHECK_EQ((u32)events[2].depth, 0u);
}

TEST_CASE("what the GPU did goes to a row of its own, only of the recording it was in, and into the file")
{
	tests_trace_scope_t scope;
	trace_event_t event = {};
	event.begin = PlatformCPUTimer();
	event.end = event.begin + 100;
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, 0, TRACE_NAME("Nobody"), event);
	REQUIRE(StartTrace());
	u32 session = g_trace.recording;
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, session, TRACE_NAME("Shadows"), event);
	event.end = event.begin + 50; // one that says it ended before the one before
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, session, TRACE_NAME("Bloom"), event);
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, session + 1, TRACE_NAME("Other"), event);
	CHECK(TraceCPUFrequencySoFar() > 0.0);
	StopTrace();
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, session, TRACE_NAME("Late"), event);

	REQUIRE(TraceFileWrite((char*)TESTS_TRACE_PATH));
	static trace_file_t file;
	char *reason = 0;
	arena_t *arena = TestsTraceArena();
	REQUIRE_MESSAGE(TraceFileRead(arena, (char*)TESTS_TRACE_PATH, &file, &reason), reason);
	REQUIRE_EQ(file.header->thread_count, 1u);
	CHECK(TestsText(file.threads[0].name) == TRACE_THREAD_GPU);
	REQUIRE_EQ(file.threads[0].event_count, 2u);
	CHECK(TestsText(file.names[file.events[0][0].name]) == "Shadows");
	CHECK_EQ(file.events[0][1].end, file.events[0][0].end);

	// A file of version 1 is the same without these two things; one of a version still to come is refused.
	buffer_t whole = {};
	REQUIRE(PlatformReadFile(arena, (char*)TESTS_TRACE_PATH, &whole));
	trace_file_header_t *header = (trace_file_header_t*)whole.data;
	u32 versions[] = { 0, 1, TRACE_FILE_VERSION, TRACE_FILE_VERSION + 1 };
	for(u32 idx = 0; idx < (ArrayCount(versions)); ++idx)
	{
		header->version = versions[idx];
		file = {};
		b32 b_read = (TraceFileParse(whole, &file) == 0);
		CHECK_EQ(b_read, (b32)((versions[idx] >= 1) && (versions[idx] <= TRACE_FILE_VERSION)));
	}
}

TEST_CASE("the game's names are copied, and forgotten when its code changes")
{
	tests_trace_scope_t scope;
	char name[] = "InTheDLL";
	u32 index = TRACE_GAME_FIRST_NAME + 3;
	trace_scope_data_t data = {};
	StartTrace();
	TraceBegin(&data, index, name, 0, TraceKind_Work);
	TraceEnd(&data);
	StopTrace();
	name[0] = 'X'; // the DLL goes away
	CHECK(TestsText(g_trace.names[index]) == "InTheDLL");
	TraceForgetGameNames();
	CHECK_EQ(g_trace.names[index], nullptr);
}

TEST_CASE("what a TRACE costs (slow)")
{
	tests_trace_scope_t scope;
	u32 times = 1000000;
	f64 begin = PlatformNow();
	for(u32 idx = 0; idx < times; ++idx)
	{
		TRACE(NotRecorded);
	}
	f64 idle_ns = (PlatformNow() - begin) * 1.0e6 / times;
	StartTrace();
	f64 recording_ns = 1.0e9;
	for(u32 round = 0; round < 50; ++round)
	{
		g_trace.threads[0].event_count = 0;
		begin = PlatformNow();
		for(u32 idx = 0; idx < TESTS_TRACE_EVENTS; ++idx)
		{
			TRACE(Recorded);
		}
		f64 ns = (PlatformNow() - begin) * 1.0e6 / TESTS_TRACE_EVENTS;
		recording_ns = (ns < recording_ns) ? ns : recording_ns;
	}
	StopTrace();
	MESSAGE("a TRACE: " << idle_ns << " ns without recording, " << recording_ns << " ns recording");
	CHECK(idle_ns < 50.0);
	CHECK(recording_ns < 1000.0);
}

TEST_SUITE_END();
