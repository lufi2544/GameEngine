/* log.h and TextFormat (text.h). printf's own formatting is the reference. */

#include <thread>

TEST_SUITE_BEGIN("log");

static std::string
TestsFormat(char *format, ...)
{
	char text[512];
	va_list args;
	va_start(args, format);
	u32 length = TextFormatArgs(text, sizeof(text), format, args);
	va_end(args);
	REQUIRE_EQ(strlen(text), (size_t)length);
	return text;
}

#define CHECK_FORMAT(format, ...)                                        \
	{                                                                    \
		char expected[512];                                              \
		snprintf(expected, sizeof(expected), format, ##__VA_ARGS__);     \
		std::string written = TestsFormat((char*)format, ##__VA_ARGS__);   \
		CHECK(written == expected);                                      \
	}

TEST_CASE("TextFormat writes what printf does")
{
	CHECK_FORMAT("nothing to fill, 100%%");
	CHECK_FORMAT("%s and %s", "one", "");
	CHECK_FORMAT("%.*s|%.2s|%5s|%-5s|", 3, "abcdef", "abcdef", "ab", "ab");
	CHECK_FORMAT("%c%c", 'a', 'b');
	CHECK_FORMAT("%u %u %d %i", 0u, 4294967295u, -2147483647 - 1, 12);
	CHECK_FORMAT("%lu %ld %llu %lld", 4000000000ul, -5l, 18446744073709551615ull, -9223372036854775807ll - 1);
	CHECK_FORMAT("%zu", (size_t)123456789012ull);
	CHECK_FORMAT("%x %X %08lx %08X %llx", 255u, 0xABCDu, 0x1234ul, 0xFFu, 0x123456789ABCull);
	CHECK_FORMAT("%5d|%-5d|%05d|%05d", 42, 42, 42, -42);
	CHECK_FORMAT("%.3f %.0f %f %.1f %8.2f %.2f", 1.23456, 2.6, 0.1, -0.04, 3.14159, 0.995001);
	CHECK_FORMAT("%.3f %.3f %.2f", 1234567.0, 0.9996, -12.5);
	CHECK_FORMAT("%ls", L"../data/grid_vs.hlsl");
}

TEST_CASE("TextFormat: nulls, unknown specs and texts that do not fit")
{
	CHECK(TestsFormat((char*)"%s", (char*)0) == "(null)");
	// What follows an unknown one is left as it is: it would read the wrong argument.
	CHECK(TestsFormat((char*)"%u then %q %u", 1u, 2u) == "1 then %q %u");

	char short_text[8];
	CHECK_EQ(TextFormat(short_text, sizeof(short_text), (char*)"%s", "0123456789"), 7u);
	CHECK(std::string(short_text) == "0123456");
	CHECK_EQ(TextFormat(short_text, sizeof(short_text), (char*)"abcde%u", 12345u), 7u);
	CHECK(std::string(short_text) == "abcde12");
	CHECK_EQ(TextFormat(short_text, 0, (char*)"a"), 0u);
}

TEST_CASE("LOG keeps the line, its category and its verbosity")
{
	u32 before = LogLinesWritten();
	LOG(LogAssetRegistry, Warning, "%s has no source (%u)", "crate.asset", 3u);
	LOG(LogEditor, Error, "no arguments");
	REQUIRE_EQ(LogLinesWritten(), before + 2);

	log_line_t line;
	REQUIRE(LogReadLine(before, &line));
	CHECK(std::string(line.text) == "crate.asset has no source (3)");
	CHECK_EQ(line.length, (u32)strlen(line.text));
	CHECK_EQ(line.category, (u32)LogAssetRegistry);
	CHECK_EQ(line.verbosity, (u32)LogVerbosity_Warning);
	REQUIRE(LogReadLine(before + 1, &line));
	CHECK_EQ(line.category, (u32)LogEditor);
	CHECK_FALSE(LogReadLine(before + 2, &line)); // not written yet
}

TEST_CASE("past the maximum verbosity of its category a line is not written, nor its arguments evaluated")
{
	REQUIRE_EQ(LogCategoryDesc(LogInput)->max_verbosity, (u32)LogVerbosity_Log);
	u32 before = LogLinesWritten();
	u32 evaluated = 0;
	LOG(LogInput, Verbose, "%u", ++evaluated);
	CHECK_EQ(LogLinesWritten(), before);
	CHECK_EQ(evaluated, 0u);
	CHECK(LogIsEnabled(LogInput, LogVerbosity_Error));
}

TEST_CASE("every log category is in its own row")
{
	for(u32 category = 0; category < LogCategory_EngineNum; ++category)
	{
		CHECK_EQ(LogCategoryDesc(category)->category, category);
		CHECK(LogCategoryDesc(category)->max_verbosity < (u32)LogVerbosity_Num);
	}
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
		CHECK(std::string(line.text) == expected[idx]);
	}

	std::string huge(600, 'x');
	LOG(LogRenderer, Log, "%s", huge.c_str());
	REQUIRE(LogReadLine(before + 3, &line));
	CHECK_EQ(line.length, (u32)LOG_LINE_MAX - 1);
	CHECK(std::string(line.text).substr(LOG_LINE_MAX - 5) == "x...");
}

TEST_CASE("stress: two threads write and one reads, every line read is whole")
{
	const u32 count = 3000; // several times around the ring
	u32 before = LogLinesWritten();
	auto write = [](u32 category, char letter)
	{
		char text[41];
		memset(text, letter, 40);
		text[40] = 0;
		for(u32 idx = 0; idx < 3000; ++idx)
		{
			LogStoreLine(category, LogVerbosity_Log, text, 40); // no console: 6000 lines
		}
	};
	volatile s32 b_done = 0;
	u32 broken = 0;
	std::thread reader([&]()
	{
		log_line_t line;
		while(!PlatformAtomicLoad(&b_done))
		{
			u32 written = LogLinesWritten();
			for(u32 back = 1; (back <= 64) && (written >= before + back); ++back)
			{
				if(LogReadLine(written - back, &line))
				{
					std::string expected(40, (line.category == LogEngine) ? 'e' : 'r');
					broken += (expected != line.text) ? 1 : 0;
				}
			}
		}
	});
	std::thread engine(write, (u32)LogEngine, 'e');
	std::thread render(write, (u32)LogRenderer, 'r');
	engine.join();
	render.join();
	PlatformAtomicExchange(&b_done, 1);
	reader.join();

	u32 end = before + 2 * count;
	CHECK_EQ(LogLinesWritten(), end);
	CHECK_EQ(broken, 0u);
	log_line_t line;
	u32 whole = 0;
	for(u32 number = end - LOG_LINES_MAX; number < end; ++number)
	{
		whole += LogReadLine(number, &line) ? 1 : 0;
	}
	CHECK_EQ(whole, (u32)LOG_LINES_MAX); // all the last ones are there
	CHECK_FALSE(LogReadLine(before, &line)); // long gone
}

TEST_SUITE_END();
