/* string_table.h: persistent unique strings. */

TEST_SUITE_BEGIN("string_table");

TEST_CASE("requesting the same string twice returns the same entry")
{
	TestsInitEngineMemory();
	string_table_t table = {};
	StringTableInit(&table);
	
	string_t *a = StringTableRequestString(&table, "../data/drone.obj");
	string_t *b = StringTableRequestString(&table, "../data/drone.obj");
	
	REQUIRE_NE(a, nullptr);
	CHECK_EQ(a, b);
	CHECK(cstr_compare(a->to_cstr(), "../data/drone.obj"));
}

TEST_CASE("different strings return different entries with their own content")
{
	TestsInitEngineMemory();
	string_table_t table = {};
	StringTableInit(&table);
	
	string_t *a = StringTableRequestString(&table, "../data/efa.obj");
	string_t *b = StringTableRequestString(&table, "../data/efa.png");
	REQUIRE_NE(a, nullptr);
	REQUIRE_NE(b, nullptr);
	CHECK_NE(a, b);
	CHECK(cstr_compare(a->to_cstr(), "../data/efa.obj"));
	CHECK(cstr_compare(b->to_cstr(), "../data/efa.png"));
}

TEST_CASE("strings with the same bytes in a different order are different entries")
{
	TestsInitEngineMemory();
	string_table_t table = {};
	StringTableInit(&table);
	
	string_t *ab = StringTableRequestString(&table, "ab");
	string_t *ba = StringTableRequestString(&table, "ba");
	REQUIRE_NE(ab, nullptr);
	REQUIRE_NE(ba, nullptr);
	CHECK(cstr_compare(ab->to_cstr(), "ab"));
	CHECK(cstr_compare(ba->to_cstr(), "ba"));
}

TEST_CASE("many similar strings are all unique and found again")
{
	TestsInitEngineMemory();
	string_table_t table = {};
	StringTableInit(&table);
	
	// The table map has 100 slots, stay below.
	// NOTE: (const char*) casts: string_table.h declares the functions with `char*` but string_table.cpp
	// defines them with `const char*`, so a non-const char* would pick the declared-but-undefined overload.
	const int count = 90;
	string_t *entries[count];
	char name[32];
	
	for(int i = 0; i < count; ++i)
	{
		text_format(name, sizeof(name), "asset_%d", i);
		entries[i] = StringTableRequestString(&table, name);
		REQUIRE_NE(entries[i], nullptr);
	}
	
	for(int i = 0; i < count; ++i)
	{
		text_format(name, sizeof(name), "asset_%d", i);
		string_t *again = StringTableRequestString(&table, name);
		CHECK_EQ(again, entries[i]);
		CHECK(cstr_compare(again->to_cstr(), (char*)name));
	}
}

TEST_SUITE_END();
