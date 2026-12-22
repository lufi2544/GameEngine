/* serializer.h: any reflected type <-> text through the reflection tables, and serializer_disk.h. */

TEST_SUITE_BEGIN("serializer");

static arena_t*
TestsSerializerArena()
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

static string_t
TestsWriteValue(char *name, u32 meta_type, void *data)
{
	serializer_writer_t writer = SerializerWriterBegin(TestsSerializerArena(), Kilobyte(64));
	SerializerWriteValue(&writer, name, meta_type, data);
	REQUIRE_FALSE(writer.b_error);
	buffer_t text = SerializerWriterResult(&writer);
	return TestsText(text);
}

static serializer_reader_t
TestsReader(char *text, string_table_t *string_table = 0, arena_t *arena = 0)
{
	buffer_t buffer;
	buffer.data = (u8*)text;
	buffer.size = cstr_size(text);
	return SerializerReaderBegin(buffer, string_table, arena);
}

/** Reads "name value" from text the way a caller does: the key, then the value. */
static b32
TestsReadNamed(serializer_reader_t *reader, char *expected_name, u32 meta_type, void *data)
{
	serializer_token_t key;
	if(!SerializerReadKey(reader, &key) || !SerializerTokenEquals(key, expected_name))
	{
		return false;
	}
	return SerializerReadValue(reader, meta_type, data);
}

static b32
TestsSameBits(const void *a, const void *b, size_t size)
{
	return bytes_compare((void*)a, (void*)b, (u32)size);
}

TEST_CASE("the primitive table matches the generated meta types")
{
	for(u32 idx = 0;
		idx < ArrayCount(k_serializer_primitives);
		++idx)
	{
		CAPTURE(idx);
		CHECK(k_serializer_primitives[idx].meta_type == idx + 1);
		CHECK(k_serializer_primitives[idx].size == all_type_definitions[idx + 1]->size);
	}
}

TEST_CASE("transform_t is written as readable text")
{
	transform_t transform = TransformIdentity();
	transform.position = { 1.5f, -0.1f, 0.0f };
	transform.scale = { 4.0f, 0.1f, 4.0f };

	string_t text = TestsWriteValue("transform", MetaType_transform_t, &transform);
	CHECK(text ==
		  "transform\n"
		  "{\n"
		  "\tposition { x 1.5 y -0.1 z 0 }\n"
		  "\trotation { x 0 y 0 z 0 }\n"
		  "\tscale { x 4 y 0.1 z 4 }\n"
		  "}\n");
}

TEST_CASE("transform_t round trip gives the same bits")
{
	transform_t original;
	original.position = { 1.0f / 3.0f, -123.456f, 1e-7f };
	original.rotation = { 3.14159265f, -0.0f, 2.5f };
	original.scale = { 0.1f, 1e10f, -7.0f };

	string_t text = TestsWriteValue("transform", MetaType_transform_t, &original);

	transform_t read = TransformIdentity();
	serializer_reader_t reader = TestsReader(text.to_cstr());
	REQUIRE(TestsReadNamed(&reader, "transform", MetaType_transform_t, &read));
	CHECK(SerializerReaderAtEnd(&reader));
	CHECK(TestsSameBits(&read, &original, sizeof(transform_t)));
}

TEST_CASE("members can be in any order, on one line, with comments")
{
	char *text =
		"# a hand written transform\n"
		"transform { scale { z 3 y 2 x 1 } position { y 5 } }  # trailing comment\n";

	transform_t read = TransformIdentity();
	serializer_reader_t reader = TestsReader(text);
	REQUIRE(TestsReadNamed(&reader, "transform", MetaType_transform_t, &read));
	CHECK(SerializerReaderAtEnd(&reader));

	CHECK(read.scale.x == 1.0f);
	CHECK(read.scale.y == 2.0f);
	CHECK(read.scale.z == 3.0f);
	CHECK(read.position.y == 5.0f);
}

TEST_CASE("missing members keep their value, unknown members are skipped with a warning")
{
	// "velocity" is not a member (anymore): the file must still load, and position must keep x and z.
	char *text =
		"transform\n"
		"{\n"
		"\tposition { y 2 }\n"
		"\tvelocity { x 1 y 1 z 1 }\n"
		"\tcolor red\n"
		"}\n";

	transform_t read = TransformIdentity();
	read.position = { 7.0f, 7.0f, 7.0f };

	serializer_reader_t reader = TestsReader(text);
	REQUIRE(TestsReadNamed(&reader, "transform", MetaType_transform_t, &read));
	CHECK(reader.warning_count == 2);
	CHECK(read.position.x == 7.0f);
	CHECK(read.position.y == 2.0f);
	CHECK(read.position.z == 7.0f);
	CHECK(read.scale.x == 1.0f); // still the identity default
}

TEST_CASE("enums are written and read by name")
{
	InputKey key = InputKey_G;
	string_t text = TestsWriteValue("key", MetaType_InputKey, &key);
	CHECK(text == "key InputKey_G\n");

	InputKey read = InputKey_None;
	serializer_reader_t reader = TestsReader("key InputKey_Escape");
	REQUIRE(TestsReadNamed(&reader, "key", MetaType_InputKey, &read));
	CHECK(read == InputKey_Escape);

	serializer_reader_t bad = TestsReader("key InputKey_Banana");
	CHECK_FALSE(TestsReadNamed(&bad, "key", MetaType_InputKey, &read));
	CHECK(TestsText(bad.error) == "line 1: unknown enum value 'InputKey_Banana'");
}

TEST_CASE("name_t members are plain strings through the string table (as string_t* were: the files did not change), other members are not saved")
{
	TestsInitEngineMemory();
	string_table_t string_table = {};
	StringTableInit(&string_table, EngineRequestMemory(enum_memory_sandbox_string_table), 0);

	mesh_component_t mesh = MeshComponent();
	mesh.file_name = NameFromText(&string_table, "../data/cube_simple_uv.obj");
	mesh.texture_name = NameFromText(&string_table, "../data/a \"quoted\" \\ name.png");
	mesh.vertex_num = 36; // runtime data: not a MY_PROPERTY, must not be in the text

	string_t text = TestsWriteValue("mesh", MetaType_mesh_component_t, &mesh);
	CHECK(text ==
		  "mesh\n"
		  "{\n"
		  "\tfile_name \"../data/cube_simple_uv.obj\"\n"
		  "\ttexture_name \"../data/a \\\"quoted\\\" \\\\ name.png\"\n"
		  "\temissive 0\n"
		  "\twetness 0\n"
		  "}\n");

	mesh_component_t read = MeshComponent();
	serializer_reader_t reader = TestsReader(text.to_cstr(), &string_table);
	REQUIRE(TestsReadNamed(&reader, "mesh", MetaType_mesh_component_t, &read));

	// Same string table entries as the originals: the strings are unique in the table.
	CHECK(NameEquals(read.file_name, mesh.file_name));
	CHECK(NameEquals(read.texture_name, mesh.texture_name));
	CHECK(read.vertex_num == 0);
}

TEST_CASE("an empty string reads back as no string")
{
	mesh_component_t mesh = MeshComponent();
	string_t text = TestsWriteValue("mesh", MetaType_mesh_component_t, &mesh);
	CHECK(text == "mesh\n{\n\tfile_name \"\"\n\ttexture_name \"\"\n\temissive 0\n\twetness 0\n}\n");

	mesh_component_t read = MeshComponent();
	serializer_reader_t reader = TestsReader(text.to_cstr()); // no string table needed: nothing to create
	REQUIRE(TestsReadNamed(&reader, "mesh", MetaType_mesh_component_t, &read));
	CHECK(NameIsNone(read.file_name));
}

TEST_CASE("blocks that are not types: keyword, argument and nesting")
{
	transform_t transform = TransformIdentity();

	serializer_writer_t writer = SerializerWriterBegin(TestsSerializerArena(), Kilobyte(4));
	SerializerWriteBlockBegin(&writer, "actor", 0);
	SerializerWriteValue(&writer, "transform", MetaType_transform_t, &transform);
	SerializerWriteBlockBegin(&writer, "component", "Mesh");
	SerializerWriteBlockEnd(&writer);
	SerializerWriteBlockEnd(&writer);
	REQUIRE_FALSE(writer.b_error);

	buffer_t buffer = SerializerWriterResult(&writer);
	string_t text = TestsText(buffer);
	CHECK(text ==
		  "actor\n"
		  "{\n"
		  "\ttransform\n"
		  "\t{\n"
		  "\t\tposition { x 0 y 0 z 0 }\n"
		  "\t\trotation { x 0 y 0 z 0 }\n"
		  "\t\tscale { x 1 y 1 z 1 }\n"
		  "\t}\n"
		  "\tcomponent Mesh\n"
		  "\t{\n"
		  "\t}\n"
		  "}\n");

	// Reading it back with the block API.
	serializer_reader_t reader = TestsReader(text.to_cstr());
	serializer_token_t key;
	REQUIRE(SerializerReadKey(&reader, &key));
	CHECK(SerializerTokenEquals(key, "actor"));
	REQUIRE(SerializerReadBlockBegin(&reader));

	REQUIRE(SerializerReadKey(&reader, &key));
	CHECK(SerializerTokenEquals(key, "transform"));
	REQUIRE(SerializerReadValue(&reader, MetaType_transform_t, &transform));

	REQUIRE(SerializerReadKey(&reader, &key));
	CHECK(SerializerTokenEquals(key, "component"));
	serializer_token_t word;
	REQUIRE(SerializerReadWord(&reader, &word));
	CHECK(SerializerTokenEquals(word, "Mesh"));
	REQUIRE(SerializerReadBlockBegin(&reader));
	CHECK_FALSE(SerializerReadKey(&reader, &key)); // empty block: at its '}'
	REQUIRE(SerializerReadBlockEnd(&reader));

	CHECK_FALSE(SerializerReadKey(&reader, &key));
	REQUIRE(SerializerReadBlockEnd(&reader));
	CHECK(SerializerReaderAtEnd(&reader));
	CHECK_FALSE(reader.b_error);
}

TEST_CASE("broken texts fail with the line of the problem, never crash")
{
	struct broken_case_t
	{
		const char *text;
		const char *error;
	};

	broken_case_t cases[] =
	{
		{ "transform\n{\n\tposition { x abc }\n}", "line 3: not a valid number 'abc'" },
		{ "transform\n{\n\tposition { x 1 }\n", "line 4: expected '}' (end of the text)" },
		{ "transform\n{\n\tposition { x 1 \n}", "line 4: expected '}' (end of the text)" },
		{ "transform position", "line 1: expected '{' 'position'" },
		{ "transform { position { x } }", "line 1: expected a number '}'" },
		{ "transform { velocity { x 1 } ", "line 1: expected '}' (end of the text)" },
		{ "transform { velocity { x 1 ", "line 1: block without its '}' (end of the text)" },
		{ "transform { { } }", "line 1: expected a name '{'" },
		{ "transform { position { x 1e999 } }", "line 1: not a valid number '1e999'" },
	};

	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		CAPTURE(cases[idx].text);
		transform_t read = TransformIdentity();
		serializer_reader_t reader = TestsReader((char*)cases[idx].text);
		CHECK_FALSE(TestsReadNamed(&reader, "transform", MetaType_transform_t, &read));
		CHECK(reader.b_error);
		CHECK(TestsText(reader.error) == cases[idx].error);
	}
}

TEST_CASE("broken strings")
{
	mesh_component_t read = MeshComponent();

	serializer_reader_t unterminated = TestsReader("mesh { file_name \"abc\n}");
	CHECK_FALSE(TestsReadNamed(&unterminated, "mesh", MetaType_mesh_component_t, &read));
	CHECK(TestsText(unterminated.error) == "line 1: expected a \"string\" 'abc'");

	serializer_reader_t not_string = TestsReader("mesh { file_name abc }");
	CHECK_FALSE(TestsReadNamed(&not_string, "mesh", MetaType_mesh_component_t, &read));

	serializer_reader_t no_table = TestsReader("mesh { file_name \"abc\" }");
	CHECK_FALSE(TestsReadNamed(&no_table, "mesh", MetaType_mesh_component_t, &read));
	CHECK(TestsText(no_table.error) == "line 1: string found but the reader has no string table 'abc'");
}

TEST_CASE("pointers cannot be written (a text is a name_t)")
{
	// buffer_t is reflected with a u8* member.
	u8 bytes[4] = {};
	buffer_t buffer;
	buffer.data = bytes;
	buffer.size = 4;

	serializer_writer_t writer = SerializerWriterBegin(TestsSerializerArena(), Kilobyte(4));
	SerializerWriteValue(&writer, "buffer", MetaType_buffer_t, &buffer);
	CHECK(writer.b_error);
}

TEST_CASE("the writer never writes past its capacity")
{
	arena_t *arena = TestsSerializerArena();
	serializer_writer_t writer = SerializerWriterBegin(arena, 10);
	u8 *after = (u8*)push_size(arena, 1);
	*after = 0xAB;

	transform_t transform = TransformIdentity();
	SerializerWriteValue(&writer, "transform", MetaType_transform_t, &transform);
	CHECK(writer.b_error);
	CHECK(writer.size <= 10);
	CHECK(*after == 0xAB);

	// Not enough memory for the buffer itself: an error, not an assert.
	arena_t tiny_arena = push_arena(arena, 16);
	serializer_writer_t no_memory = SerializerWriterBegin(&tiny_arena, 1000);
	CHECK(no_memory.b_error);
}

TEST_CASE("disk: write the buffer to a file and read it back")
{
	transform_t original = TransformIdentity();
	original.position = { 0.5f, -2.25f, 3.0f };

	arena_t *arena = TestsSerializerArena();
	serializer_writer_t writer = SerializerWriterBegin(arena, Kilobyte(4));
	SerializerWriteValue(&writer, "transform", MetaType_transform_t, &original);
	REQUIRE(SerializerDiskWrite("engine_tests_serializer.tmp", SerializerWriterResult(&writer)));

	buffer_t file = {};
	REQUIRE(SerializerDiskRead(arena, "engine_tests_serializer.tmp", &file));
	PlatformDeleteFile((char*)"engine_tests_serializer.tmp");

	transform_t read = TransformIdentity();
	serializer_reader_t reader = SerializerReaderBegin(file, 0, 0);
	REQUIRE(TestsReadNamed(&reader, "transform", MetaType_transform_t, &read));
	CHECK(TestsSameBits(&read, &original, sizeof(transform_t)));

	CHECK_FALSE(SerializerDiskRead(arena, "engine_tests_no_such_file.tmp", &file));
}

TEST_CASE("copying and comparing members leave lists out: two structs would share one list's memory")
{
	tests_lists_types_scope_t lists_types;
	u32 lists_type = TestsListsMetaType((char*)"tests_lists_t");

	tests_line_t lines_a[2] = {};
	tests_line_t lines_b[1] = {};
	tests_lists_t a = {};
	a.title = NameFromText(TestsLevelStrings(), (char*)"a");
	a.lines = lines_a;
	a.line_count = 2;
	tests_lists_t b = {};
	b.lines = lines_b;
	b.line_count = 1;

	// Copied: the title, not the list nor its count.
	SerializerCopyMembers(lists_type, &b, &a);
	CHECK(NameEquals(b.title, a.title));
	CHECK(b.lines == lines_b);
	CHECK(b.line_count == 1);

	// Compared: only the lists differ, so they are equal; another title is not.
	CHECK(SerializerMembersEqual(lists_type, &a, &b));
	b.title = NAME_NONE;
	CHECK_FALSE(SerializerMembersEqual(lists_type, &a, &b));
}

TEST_CASE("an expected key: read once and the reader goes on after it; another one, or the end, is an error with its line")
{
	// The one expected: the next value is read right after it.
	serializer_reader_t reader = TestsReader((char*)"version 3");
	CHECK(SerializerReadExpectedKey(&reader, (char*)"version"));
	u32 version = 0;
	CHECK(SerializerReadValue(&reader, MetaType_u32, &version));
	CHECK(version == 3);

	// Another key.
	reader = TestsReader((char*)"\nasset Texture");
	CHECK_FALSE(SerializerReadExpectedKey(&reader, (char*)"version"));
	CAPTURE(reader.error);
	CHECK(TestsContains(reader.error, (char*)"line 2"));
	CHECK(TestsContains(reader.error, (char*)"expected 'version'"));

	// Not a key, and the end of the text.
	reader = TestsReader((char*)"{ }");
	CHECK_FALSE(SerializerReadExpectedKey(&reader, (char*)"version"));
	reader = TestsReader((char*)"");
	CHECK_FALSE(SerializerReadExpectedKey(&reader, (char*)"version"));
}

/////////////
/// Lists (MY_PROPERTY(count=...)), with the types of tests_lists_types_t

/** A tests_lists_t with something in each list: two lines, three weights, two groups (the first with two ids, the second with none). */
struct tests_lists_data_t
{
	tests_line_t lines[2];
	f32 weights[3];
	u32 ids[2];
	tests_group_t groups[2];
	tests_lists_t lists;

	tests_lists_data_t()
	{
		string_table_t *string_table = TestsLevelStrings();
		lines[0] = { NameFromText(string_table, (char*)"Kira"), 0.5f };
		lines[1] = { NameFromText(string_table, (char*)"Jax"), 1.0f };
		weights[0] = 0.25f;
		weights[1] = 2.0f;
		weights[2] = -1.0f;
		ids[0] = 4;
		ids[1] = 7;
		groups[0] = { NameFromText(string_table, (char*)"first"), ids, 2 };
		groups[1] = { NameFromText(string_table, (char*)"empty"), 0, 0 };
		lists = {};
		lists.title = NameFromText(string_table, (char*)"Night");
		lists.lines = lines;
		lists.line_count = 2;
		lists.weights = weights;
		lists.weight_count = 3;
		lists.groups = groups;
		lists.group_count = 2;
	}
};

/** An arena over a buffer of the test, for the elements a reader reads. */
static arena_t
TestsListsArena(u8 *memory, u64 size)
{
	arena_t arena = {};
	arena.data = memory;
	arena.size = size;
	return arena;
}

TEST_CASE("lists: written as a block of values without names, their counts not written, and read back the same")
{
	tests_lists_types_scope_t lists_types;
	u32 lists_type = TestsListsMetaType((char*)"tests_lists_t");
	tests_lists_data_t data;

	// Written: each list a block, its elements one level in (a struct with names in a block, a number on its line); an empty list (the
	// second group's ids) not written; no count anywhere.
	string_t text = TestsWriteValue((char*)"lists", lists_type, &data.lists);
	CHECK(text == TestsText(
		"lists\n"
		"{\n"
		"\ttitle \"Night\"\n"
		"\tlines\n"
		"\t{\n"
		"\t\t{\n"
		"\t\t\tspeaker \"Kira\"\n"
		"\t\t\tdelay 0.5\n"
		"\t\t}\n"
		"\t\t{\n"
		"\t\t\tspeaker \"Jax\"\n"
		"\t\t\tdelay 1\n"
		"\t\t}\n"
		"\t}\n"
		"\tweights\n"
		"\t{\n"
		"\t\t0.25\n"
		"\t\t2\n"
		"\t\t-1\n"
		"\t}\n"
		"\tgroups\n"
		"\t{\n"
		"\t\t{\n"
		"\t\t\tname \"first\"\n"
		"\t\t\tids\n"
		"\t\t\t{\n"
		"\t\t\t\t4\n"
		"\t\t\t\t7\n"
		"\t\t\t}\n"
		"\t\t}\n"
		"\t\t{\n"
		"\t\t\tname \"empty\"\n"
		"\t\t}\n"
		"\t}\n"
		"}\n"));

	// Read back: the elements in the arena given, the same values, the counts set by the lists.
	u8 memory[1024];
	arena_t arena = TestsListsArena(memory, sizeof(memory));
	tests_lists_t read = {};
	serializer_reader_t reader = TestsReader(text.to_cstr(), TestsLevelStrings(), &arena);
	REQUIRE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
	CHECK(reader.warning_count == 0);
	CHECK(NameEquals(read.title, data.lists.title));
	REQUIRE(read.line_count == 2);
	CHECK(NameEquals(read.lines[0].speaker, data.lines[0].speaker));
	CHECK(read.lines[1].delay == 1.0f);
	REQUIRE(read.weight_count == 3);
	CHECK(read.weights[2] == -1.0f);
	REQUIRE(read.group_count == 2);
	REQUIRE(read.groups[0].id_count == 2);
	CHECK(read.groups[0].ids[1] == 7);
	CHECK(read.groups[1].id_count == 0);
	CHECK(read.groups[1].ids == nullptr);
	CHECK((u8*)read.lines >= memory);
	CHECK((u8*)read.lines < memory + sizeof(memory));

	// Written again: the same text.
	CHECK(TestsWriteValue((char*)"lists", lists_type, &read) == text);
}

TEST_CASE("lists: empty in the text or not there, and a count written by hand")
{
	tests_lists_types_scope_t lists_types;
	u32 lists_type = TestsListsMetaType((char*)"tests_lists_t");
	u8 memory[256];
	arena_t arena = TestsListsArena(memory, sizeof(memory));

	// "lines { }" and a list that is not there: no elements, nothing taken from the arena.
	tests_lists_t read = {};
	serializer_reader_t reader = TestsReader((char*)"lists { title \"x\" lines { } }", TestsLevelStrings(), &arena);
	REQUIRE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
	CHECK(read.line_count == 0);
	CHECK(read.lines == nullptr);
	CHECK(read.weight_count == 0);
	CHECK(arena.used == 0);

	// A count in the text: a warning, skipped; the list says how many.
	tests_lists_t counted = {};
	reader = TestsReader((char*)"lists { line_count 9 weights { 1 2 } }", TestsLevelStrings(), &arena);
	REQUIRE(TestsReadNamed(&reader, (char*)"lists", lists_type, &counted));
	CHECK(reader.warning_count == 1);
	CHECK(counted.line_count == 0);
	CHECK(counted.weight_count == 2);

	// A member an element does not have: a warning, as in any struct.
	tests_lists_t unknown = {};
	reader = TestsReader((char*)"lists { lines { { speaker \"a\" mood 3 } } }", TestsLevelStrings(), &arena);
	REQUIRE(TestsReadNamed(&reader, (char*)"lists", lists_type, &unknown));
	CHECK(reader.warning_count == 1);
	CHECK(unknown.line_count == 1);
}

TEST_CASE("lists that cannot be read: no arena, no room, a broken text; the reader says why")
{
	tests_lists_types_scope_t lists_types;
	u32 lists_type = TestsListsMetaType((char*)"tests_lists_t");
	tests_lists_t read = {};

	SUBCASE("a reader with nowhere to put them")
	{
		serializer_reader_t reader = TestsReader((char*)"lists { weights { 1 2 } }", TestsLevelStrings(), 0);
		CHECK_FALSE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
		CHECK(TestsContains(reader.error, (char*)"nowhere to put it"));
	}
	SUBCASE("an arena too small: nothing taken from it")
	{
		u8 memory[4];
		arena_t arena = TestsListsArena(memory, sizeof(memory));
		serializer_reader_t reader = TestsReader((char*)"lists { weights { 1 2 3 } }", TestsLevelStrings(), &arena);
		CHECK_FALSE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
		CHECK(TestsContains(reader.error, (char*)"does not fit"));
		CHECK(arena.used == 0);
	}
	SUBCASE("a broken element: the error with its line")
	{
		u8 memory[256];
		arena_t arena = TestsListsArena(memory, sizeof(memory));
		serializer_reader_t reader = TestsReader((char*)"lists\n{\n\tlines\n\t{\n\t\t{ speaker \"a\" delay }\n\t}\n}\n", TestsLevelStrings(),
		                                         &arena);
		CHECK_FALSE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
		CAPTURE(reader.error);
		CHECK(TestsContains(reader.error, (char*)"line 5"));
	}
	SUBCASE("a list without its '}'")
	{
		u8 memory[256];
		arena_t arena = TestsListsArena(memory, sizeof(memory));
		serializer_reader_t reader = TestsReader((char*)"lists { weights { 1 2 ", TestsLevelStrings(), &arena);
		CHECK_FALSE(TestsReadNamed(&reader, (char*)"lists", lists_type, &read));
	}
}

TEST_SUITE_END();
