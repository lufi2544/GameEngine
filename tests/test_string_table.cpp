/* string_table.h: persistent unique strings. */

TEST_SUITE_BEGIN("string_table");

TEST_CASE("requesting the same string twice returns the same entry")
{
	TestsInitEngineMemory();
	string_table_t string_table = {};
	StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), 0);
	
	string_t *a = StringTableRequestString(&string_table, "../data/drone.obj");
	string_t *b = StringTableRequestString(&string_table, "../data/drone.obj");
	
	REQUIRE_NE(a, nullptr);
	CHECK_EQ(a, b);
	CHECK(cstr_compare(a->to_cstr(), "../data/drone.obj"));
}

TEST_CASE("different strings return different entries with their own content")
{
	TestsInitEngineMemory();
	string_table_t string_table = {};
	StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), 0);
	
	string_t *a = StringTableRequestString(&string_table, "../data/efa.obj");
	string_t *b = StringTableRequestString(&string_table, "../data/efa.png");
	REQUIRE_NE(a, nullptr);
	REQUIRE_NE(b, nullptr);
	CHECK_NE(a, b);
	CHECK(cstr_compare(a->to_cstr(), "../data/efa.obj"));
	CHECK(cstr_compare(b->to_cstr(), "../data/efa.png"));
}

TEST_CASE("strings with the same bytes in a different order are different entries")
{
	TestsInitEngineMemory();
	string_table_t string_table = {};
	StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), 0);
	
	string_t *ab = StringTableRequestString(&string_table, "ab");
	string_t *ba = StringTableRequestString(&string_table, "ba");
	REQUIRE_NE(ab, nullptr);
	REQUIRE_NE(ba, nullptr);
	CHECK(cstr_compare(ab->to_cstr(), "ab"));
	CHECK(cstr_compare(ba->to_cstr(), "ba"));
}

TEST_CASE("many similar strings are all unique and found again")
{
	TestsInitEngineMemory();
	string_table_t string_table = {};
	StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), 0);
	
	// NOTE: (const char*) casts: string_table.h declares the functions with `char*` but string_table.cpp
	// defines them with `const char*`, so a non-const char* would pick the declared-but-undefined overload.
	const int count = STRING_TABLE_MAX_STRINGS;
	static string_t *entries[count];
	char name[32];
	
	for(int i = 0; i < count; ++i)
	{
		text_format(name, sizeof(name), "asset_%d", i);
		entries[i] = StringTableRequestString(&string_table, name);
		REQUIRE_NE(entries[i], nullptr);
	}
	
	// Full: a new one is not added, and the log says it.
	u32 line_number = LogLinesWritten();
	CHECK_EQ(StringTableRequestString(&string_table, "one_too_many"), nullptr);
	log_line_t line;
	REQUIRE(LogReadLine(LogLinesWritten() - 1, &line));
	CHECK(LogLinesWritten() > line_number);
	CHECK_EQ(line.verbosity, (u32)LogVerbosity_Error);
	CHECK(TestsContains(line.text, "one_too_many"));
	
	for(int i = 0; i < count; ++i)
	{
		text_format(name, sizeof(name), "asset_%d", i);
		string_t *again = StringTableRequestString(&string_table, name);
		CHECK_EQ(again, entries[i]);
		CHECK(cstr_compare(again->to_cstr(), (char*)name));
	}
}

TEST_CASE("names: the same text is the same name, compared by pointer; empty is none")
{
	TestsInitEngineMemory();
	string_table_t *string_table = SUBSYSTEM(&g_engine->shared_data, StringTable); // the tests' engine's
	name_t a = NameFromText(string_table, (char*)"../data/textures/kira.asset");
	name_t b = NameFromText(string_table, (char*)"../data/textures/kira.asset");
	name_t c = NameFromText(string_table, (char*)"../data/textures/jax.asset");
	CHECK(NameEquals(a, b));
	CHECK(a.string == b.string);
	CHECK_FALSE(NameEquals(a, c));
	CHECK(TestsText(NameText(a)) == "../data/textures/kira.asset");
	CHECK_FALSE(NameIsNone(a));
	CHECK(NameIsNone(NameFromText(string_table, (char*)"")));
	CHECK(NameIsNone(NameFromText(string_table, 0)));
	CHECK(NameIsNone(NAME_NONE));
	CHECK(TestsText(NameText(NAME_NONE)) == "");
	CHECK(NameEquals(NAME_NONE, NameFromText(string_table, (char*)"")));
}

TEST_CASE("names in the files: a plain string, read back as the same name; none is an empty one")
{
	TestsInitEngineMemory();
	string_table_t *string_table = SUBSYSTEM(&g_engine->shared_data, StringTable); // the tests' engine's
	name_t name = NameFromText(string_table, (char*)"../data/widgets/dialog_widget.asset");
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, Kilobyte(4));
	SerializerWriteValue(&writer, "widget", MetaType_name_t, &name);
	name_t none = NAME_NONE;
	SerializerWriteValue(&writer, "other", MetaType_name_t, &none);
	REQUIRE_FALSE(writer.b_error);
	buffer_t text = SerializerWriterResult(&writer);
	CHECK(TestsText(text) == "widget \"../data/widgets/dialog_widget.asset\"\nother \"\"\n"); // as a string_t* was: the files do not change

	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	serializer_token_t key;
	name_t read = NAME_NONE;
	REQUIRE(SerializerReadKey(&reader, &key));
	REQUIRE(SerializerReadValue(&reader, MetaType_name_t, &read));
	CHECK(NameEquals(read, name)); // the same pointer: interned
	name_t read_none = name;
	REQUIRE(SerializerReadKey(&reader, &key));
	REQUIRE(SerializerReadValue(&reader, MetaType_name_t, &read_none));
	CHECK(NameIsNone(read_none));
}

TEST_CASE("a text with letters that are not English is the same one every time: its bytes are over 127, and a char has a sign")
{
	TestsInitEngineMemory();
	name_t name = NameFromText(TestsLevelStrings(), (char*)"Mu\xC3\xB1oz");
	CHECK(NameEquals(name, NameFromText(TestsLevelStrings(), (char*)"Mu\xC3\xB1oz")));
	CHECK_FALSE(NameEquals(name, NameFromText(TestsLevelStrings(), (char*)"Mu\xC3\xB2oz")));
}

TEST_SUITE_END();
