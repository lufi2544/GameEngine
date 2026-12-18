/* text.h: numbers <-> text without the CRT. The important property is that saving a f32 as text and reading it back
 * gives exactly the same bits, so a level saved and loaded never drifts. strtof is the reference parser: the
 * only CRT function in the tests, because checking our numbers needs somebody else's. */

TEST_SUITE_BEGIN("text");

static string_t
TestsWriteF32(f32 value)
{
	char text[TEXT_NUMBER_MAX_CHARS];
	u32 length = TextWriteF32(text, sizeof(text), value);
	return TestsText(text, length);
}

static u32
TestsF32Bits(f32 value)
{
	u32 bits;
	bytes_copy(&bits, &value, sizeof(bits));
	return bits;
}

static f32
TestsF32FromBits(u32 bits)
{
	f32 value;
	bytes_copy(&value, &bits, sizeof(value));
	return value;
}

/** Writes the value, reads it back with our parser and with strtof: both must give the same bits. */
static void
TestsCheckF32RoundTrip(f32 value)
{
	string_t text = TestsWriteF32(value);
	CAPTURE(text);

	f32 read_back = 0.0f;
	REQUIRE(TextParseF32(text.to_cstr(), text.size, &read_back));
	CHECK(TestsF32Bits(read_back) == TestsF32Bits(value));

	// Our text is a correct decimal for this float: the CRT reads the same value from it.
	CHECK(TestsF32Bits(strtof(text.to_cstr(), 0)) == TestsF32Bits(value));
}

TEST_CASE("f32 is written short and readable")
{
	CHECK(TestsWriteF32(0.0f) == "0");
	CHECK(TestsWriteF32(-0.0f) == "-0");
	CHECK(TestsWriteF32(1.0f) == "1");
	CHECK(TestsWriteF32(4.0f) == "4");
	CHECK(TestsWriteF32(-0.25f) == "-0.25");
	CHECK(TestsWriteF32(0.1f) == "0.1");
	CHECK(TestsWriteF32(-4.25f) == "-4.25");
	CHECK(TestsWriteF32(1200.0f) == "1200");
	CHECK(TestsWriteF32(0.0001f) == "0.0001");
	// Floats this big are 8 apart: 123456789 becomes 123456792, and "123456790" is already enough to name it.
	CHECK(TestsWriteF32(123456789.0f) == "123456790");
	CHECK(TestsWriteF32(1.5e-7f) == "1.5e-7");
	CHECK(TestsWriteF32(3e12f) == "3e12");
}

TEST_CASE("f32 special values")
{
	CHECK(TestsWriteF32(TestsF32FromBits(0x7F800000)) == "inf");
	CHECK(TestsWriteF32(TestsF32FromBits(0xFF800000)) == "-inf");
	CHECK(TestsWriteF32(TestsF32FromBits(0x7FC00000)) == "nan");

	f32 value = 0.0f;
	REQUIRE(TextParseF32("-inf", 4, &value));
	CHECK(TestsF32Bits(value) == 0xFF800000);
	REQUIRE(TextParseF32("nan", 3, &value));
	CHECK(value != value);
}

TEST_CASE("f32 round trip: edge values")
{
	f32 values[] =
	{
		0.0f, -0.0f, 1.0f, -1.0f, 0.1f, 0.2f, 0.3f, 1.0f / 3.0f, 3.14159265f, 2.0f / 3.0f, 100.0f, 0.5f,
		-0.1f, 4.0f, 0.45f, 1.35f, -4.25f, 1e-4f, 9.99999e-5f, 999999999.0f, 1e9f, 16777216.0f, 16777217.0f,
		TestsF32FromBits(0x00000001), // smallest denormal
		TestsF32FromBits(0x007FFFFF), // largest denormal
		TestsF32FromBits(0x00800000), // smallest normal (FLT_MIN)
		TestsF32FromBits(0x7F7FFFFF), // largest float (FLT_MAX)
		TestsF32FromBits(0xFF7FFFFF), // -FLT_MAX
		TestsF32FromBits(0x3F7FFFFF), // just under 1
		TestsF32FromBits(0x3F800001), // just over 1
	};

	for(u32 idx = 0;
		idx < ArrayCount(values);
		++idx)
	{
		TestsCheckF32RoundTrip(values[idx]);
	}
}

TEST_CASE("f32 round trip: millions of random floats (slow)")
{
	// Random bit patterns cover every exponent, denormals included. Fixed seed: same floats on every run.
	u32 random = 1234;
	u32 checked = 0;
	u32 failures = 0;
	while(checked < 2000000)
	{
		// xorshift32: goes through every u32 but 0.
		random ^= random << 13;
		random ^= random >> 17;
		random ^= random << 5;
		u32 bits = random;
		if(((bits >> 23) & 0xFF) == 0xFF)
		{
			continue; // inf / nan, covered above
		}

		f32 value = TestsF32FromBits(bits);
		char text[TEXT_NUMBER_MAX_CHARS + 1]; // not a TestsText: millions of them
		u32 length = TextWriteF32(text, TEXT_NUMBER_MAX_CHARS, value);
		text[length] = 0;
		f32 read_back = 0.0f;
		b32 b_ok = TextParseF32(text, length, &read_back);
		if(!b_ok || (TestsF32Bits(read_back) != bits) || (TestsF32Bits(strtof(text, 0)) != bits))
		{
			if(failures < 10)
			{
				MESSAGE("round trip failed for bits " << bits << " text " << text);
			}
			++failures;
		}
		++checked;
	}
	CHECK(failures == 0);
}

TEST_CASE("f32 round trip: every float between 0.001 and 1000 in steps (slow)")
{
	// Dense walk over the range levels live in (positions, scales), one float out of every 97.
	u32 failures = 0;
	for(u32 bits = TestsF32Bits(0.001f);
		bits <= TestsF32Bits(1000.0f);
		bits += 97)
	{
		f32 value = TestsF32FromBits(bits);
		char text[TEXT_NUMBER_MAX_CHARS + 1]; // not a TestsText: millions of them
		u32 length = TextWriteF32(text, TEXT_NUMBER_MAX_CHARS, value);
		text[length] = 0;
		f32 read_back = 0.0f;
		if(!TextParseF32(text, length, &read_back) || (TestsF32Bits(read_back) != bits))
		{
			++failures;
		}
	}
	CHECK(failures == 0);
}

TEST_CASE("f32 parsing agrees with strtof on hand written texts")
{
	const char *texts[] =
	{
		"0", "-0", "1", "+1", "1.5", "-1.5", ".5", "5.", "0.000123", "123.456", "1e3", "1E3", "1e-3", "1.5e+2",
		"3.14159265358979323846", "0.1000000000000000055511151231257827", "100000000000000000000000",
		"0.00000000000000000000000000000000000000000000140129846", "340282346638528859811704183484516925440",
	};

	for(u32 idx = 0;
		idx < ArrayCount(texts);
		++idx)
	{
		CAPTURE(texts[idx]);
		f32 value = 0.0f;
		REQUIRE(TextParseF32((char*)texts[idx], (u32)cstr_size(texts[idx]), &value));
		CHECK(TestsF32Bits(value) == TestsF32Bits(strtof(texts[idx], 0)));
	}
}

TEST_CASE("f32 parsing rejects what is not a number")
{
	const char *texts[] = { "", "-", "+", ".", "e5", "1e", "1e+", "1.2.3", "1,5", "abc", " 1", "1 ", "1x", "--1", "1e999", "-1e39" };

	for(u32 idx = 0;
		idx < ArrayCount(texts);
		++idx)
	{
		CAPTURE(texts[idx]);
		f32 value = 7.0f;
		CHECK_FALSE(TextParseF32((char*)texts[idx], (u32)cstr_size(texts[idx]), &value));
		CHECK(value == 7.0f); // untouched on failure
	}
}

TEST_CASE("u32 and s32 write and parse")
{
	char text[TEXT_NUMBER_MAX_CHARS];

	u32 length = TextWriteU32(text, sizeof(text), 4294967295u);
	CHECK(TestsText(text, length) == "4294967295");
	length = TextWriteS32(text, sizeof(text), -2147483647 - 1);
	CHECK(TestsText(text, length) == "-2147483648");
	length = TextWriteS32(text, sizeof(text), 0);
	CHECK(TestsText(text, length) == "0");

	u32 u = 0;
	CHECK(TextParseU32("4294967295", 10, &u));
	CHECK(u == 4294967295u);
	CHECK_FALSE(TextParseU32("4294967296", 10, &u));
	CHECK_FALSE(TextParseU32("-1", 2, &u));
	CHECK_FALSE(TextParseU32("", 0, &u));

	s32 s = 0;
	CHECK(TextParseS32("-2147483648", 11, &s));
	CHECK(s == -2147483647 - 1);
	CHECK(TextParseS32("2147483647", 10, &s));
	CHECK(s == 2147483647);
	CHECK_FALSE(TextParseS32("2147483648", 10, &s));
	CHECK_FALSE(TextParseS32("-2147483649", 11, &s));
	CHECK_FALSE(TextParseS32("-", 1, &s));
}

TEST_CASE("writing never goes past the capacity")
{
	char text[4] = { 'x', 'x', 'x', 'x' };
	CHECK(TextWriteU32(text, 3, 12345) == 0);
	CHECK(TextWriteF32(text, 3, 0.125f) == 0);
	CHECK(TextWriteS32(text, 2, -10) == 0);
	CHECK(text[0] == 'x');
	CHECK(TextWriteU32(text, 3, 123) == 3);
	CHECK(text[3] == 'x');
}

TEST_SUITE_END();
