/* log.h. (text_format has its own tests in MayoranaFramework.) */

TEST_SUITE_BEGIN("log");

TEST_CASE("LOG keeps the line, its category and its verbosity")
{
	u32 before = LogLinesWritten();
	LOG(LogAssetRegistry, Warning, "%s has no source (%u)", "crate.asset", 3u);
	LOG(LogEditor, Error, "no arguments");
	REQUIRE_EQ(LogLinesWritten(), before + 2);

	log_line_t line;
	REQUIRE(LogReadLine(before, &line));
	CHECK(TestsText(line.text) == "crate.asset has no source (3)");
	CHECK_EQ(line.length, (u32)cstr_size(line.text));
	CHECK_EQ(line.category, (u32)LogAssetRegistry);
	CHECK_EQ(line.verbosity, (u32)LogVerbosity_Warning);
	REQUIRE(LogReadLine(before + 1, &line));
	CHECK_EQ(line.category, (u32)LogEditor);
	CHECK_FALSE(LogReadLine(before + 2, &line)); // not written yet
}

TEST_CASE("past the maximum verbosity of its category a line is not written, nor its arguments evaluated")
{
	REQUIRE_EQ(LogCategoryMaxVerbosity(LogInput), (u32)LogVerbosity_Log);
	u32 before = LogLinesWritten();
	u32 evaluated = 0;
	LOG(LogInput, Verbose, "%u", ++evaluated);
	CHECK_EQ(LogLinesWritten(), before);
	CHECK_EQ(evaluated, 0u);
	CHECK(LogIsEnabled(LogInput, LogVerbosity_Error));
}

TEST_CASE("every log category has its name, from its enum")
{
	for(u32 category = 0; category < LogCategory_EngineNum; ++category)
	{
		CHECK(TestsContains(LogCategoryName(category), (char*)"Log"));
		CHECK(LogCategoryMaxVerbosity(category) < (u32)LogVerbosity_Num);
	}
}

TEST_CASE("a category's name is the word LOG() is written with")
{
	CHECK(TestsText(LogCategoryName(LogGameModule)) == "LogGameModule");
	CHECK(TestsText(LogCategoryName(LogCategory_EngineNum)) == "LogEngine"); // one that does not exist
}

TEST_CASE("a text with line ends is several lines; a long one is cut with dots")
{
	u32 before = LogLinesWritten();
	LOG(LogRenderer, Error, "%s", "first\r\nsecond\n\nthird\n");
	REQUIRE_EQ(LogLinesWritten(), before + 3);
	const char *expected[] = { "first", "second", "third" };
	log_line_t line;
	for(u32 idx = 0; idx < 3; ++idx)
	{
		REQUIRE(LogReadLine(before + idx, &line));
		CHECK(TestsText(line.text) == expected[idx]);
	}

	string_t huge = TestsRepeat('x', 600);
	LOG(LogRenderer, Log, "%s", huge.to_cstr());
	REQUIRE(LogReadLine(before + 3, &line));
	CHECK_EQ(line.length, (u32)LOG_LINE_MAX - 1);
	CHECK(cstr_compare(&line.text[LOG_LINE_MAX - 5], "x..."));
}

#define TESTS_LOG_LINES 3000 // each thread: several times around the ring
#define TESTS_LOG_LENGTH 40

struct tests_log_thread_t
{
	u32 category;
	char letter;
	u32 before;
	volatile s32 b_done;
	u32 broken;
};

static void
TestsLogWriterThread(void *data)
{
	tests_log_thread_t *thread = (tests_log_thread_t*)data;
	char text[TESTS_LOG_LENGTH];
	bytes_set(text, (u32)thread->letter, TESTS_LOG_LENGTH);
	for(u32 idx = 0;
		idx < TESTS_LOG_LINES;
		++idx)
	{
		LogStoreLine(thread->category, LogVerbosity_Log, text, TESTS_LOG_LENGTH); // no console: 6000 lines
	}
}

static void
TestsLogReaderThread(void *data)
{
	tests_log_thread_t *thread = (tests_log_thread_t*)data;
	log_line_t line;
	while(!PlatformAtomicLoad(&thread->b_done))
	{
		u32 written = LogLinesWritten();
		for(u32 back = 1;
			(back <= 64) && (written >= thread->before + back);
			++back)
		{
			if(!LogReadLine(written - back, &line))
			{
				continue;
			}
			char letter = (line.category == LogEngine) ? 'e' : 'r';
			b32 b_whole = (line.length == TESTS_LOG_LENGTH);
			for(u32 idx = 0;
				idx < TESTS_LOG_LENGTH;
				++idx)
			{
				b_whole = b_whole && (line.text[idx] == letter);
			}
			thread->broken += b_whole ? 0 : 1;
		}
	}
}

TEST_CASE("stress: two threads write and one reads, every line read is whole")
{
	u32 before = LogLinesWritten();
	tests_log_thread_t reader_data = { 0, 0, before, 0, 0 };
	tests_log_thread_t engine_data = { LogEngine, 'e' };
	tests_log_thread_t render_data = { LogRenderer, 'r' };
	mythread_t reader;
	mythread_t engine;
	mythread_t render;
	arena_t *arena = &g_memory.threads;
	start_thread(&reader, arena, STRING_V(arena, "tests_log_reader"), TestsLogReaderThread, &reader_data);
	start_thread(&engine, arena, STRING_V(arena, "tests_log_engine"), TestsLogWriterThread, &engine_data);
	start_thread(&render, arena, STRING_V(arena, "tests_log_render"), TestsLogWriterThread, &render_data);
	end_thread(&engine, true);
	end_thread(&render, true);
	PlatformAtomicExchange(&reader_data.b_done, 1);
	end_thread(&reader, true);

	u32 end = before + 2 * TESTS_LOG_LINES;
	CHECK_EQ(LogLinesWritten(), end);
	CHECK_EQ(reader_data.broken, 0u);
	log_line_t line;
	u32 whole = 0;
	for(u32 number = end - LOG_LINES_MAX; number < end; ++number)
	{
		whole += LogReadLine(number, &line) ? 1 : 0;
	}
	CHECK_EQ(whole, (u32)LOG_LINES_MAX); // all the last ones are there
	CHECK_FALSE(LogReadLine(before, &line)); // long gone
}

#define TESTS_LOG_FOLDER "engine_tests_log.tmp"
#define TESTS_LOG_FILE   TESTS_LOG_FOLDER "/run.one.log"
#define TESTS_LOG_PREV   TESTS_LOG_FOLDER "/run.one_prev.log"

TEST_CASE("the log file: what was before, every line with its time, and the last run kept")
{
	LOG(LogActor, Warning, "before the file");
	REQUIRE(LogOpenFile((char*)TESTS_LOG_FILE)); // makes the folder
	LOG(LogActor, Error, "first\nsecond");
	LOG(LogActor, Log, "%s", TestsRepeat('x', 600).to_cstr());

	// It is all there without closing it, as after a crash.
	// Opened as a text editor does, letting the log go on writing (PlatformReadFile does not).
	static char bytes[256 * 1024];
	u32 size = TestsReadFileBeingWritten((char*)TESTS_LOG_FILE, bytes, sizeof(bytes));
	REQUIRE(size > 0);
	REQUIRE(size < sizeof(bytes));
	string_t text = TestsText(bytes, size);
	buffer_t file = {};
	// The lines end as text files do on each platform (PLATFORM_LINE_END).
	CHECK(TestsContains(text.to_cstr(), " [LogActor] Warning: before the file" PLATFORM_LINE_END));
	CHECK(TestsContains(text.to_cstr(), " [LogActor] Error: first" PLATFORM_LINE_END));
	CHECK(TestsContains(text.to_cstr(), " [LogActor] Error: second" PLATFORM_LINE_END));
	CHECK(TestsContains(text.to_cstr(), TestsRepeat('x', 600).to_cstr())); // whole, not cut as in the ring
	string_t line;
	u32 at = 0;
	REQUIRE(TestsNextLine(&text, &at, &line));
	REQUIRE(line.size > 13);
	char *start = line.to_cstr();
	CHECK(((start[2] == ':') && (start[5] == ':') && (start[8] == '.') && (start[12] == ' '))); // 12:03:04.512

	// Another one running cannot take it.
	platform_append_file_t other = {};
	CHECK_FALSE(PlatformAppendFileOpen((char*)TESTS_LOG_FILE, &other));
	// Nor put it aside: it keeps its name and what it has.
	CHECK_FALSE(PlatformAppendFileOpen((char*)TESTS_LOG_FILE, &other, (char*)TESTS_LOG_PREV));
	CHECK(PlatformFileExists((char*)TESTS_LOG_FILE));
	CHECK_FALSE(PlatformFileExists((char*)TESTS_LOG_PREV));
	LogCloseFile();

	REQUIRE(LogOpenFile((char*)TESTS_LOG_FILE));
	LOG(LogActor, Log, "of the new run");
	LogCloseFile();
	LOG(LogActor, Log, "without a file");
	REQUIRE(PlatformReadFile(TestsTextArena(), (char*)TESTS_LOG_PREV, &file));
	CHECK(TestsText(file) == text);
	REQUIRE(PlatformReadFile(TestsTextArena(), (char*)TESTS_LOG_FILE, &file));
	CHECK(TestsContains((char*)file.data, "of the new run"));
	CHECK_FALSE(TestsContains((char*)file.data, "without a file"));

	PlatformDeleteFile((char*)TESTS_LOG_FILE);
	PlatformDeleteFile((char*)TESTS_LOG_PREV);
	TestsRemoveDirectory((char*)TESTS_LOG_FOLDER);
	CHECK_FALSE(LogOpenFile((char*)""));
}

TEST_SUITE_END();
