/* asset_file.h: .asset files, text <-> asset_desc_t. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("asset_file");

static b32
TestsAssetRead(std::string text, asset_desc_t *asset, std::string *error = 0)
{
	buffer_t buffer = {};
	buffer.data = (u8*)text.data();
	buffer.size = text.size();
	serializer_reader_t reader = SerializerReaderBegin(buffer, TestsLevelStrings());
	b32 b_ok = AssetFileRead(&reader, asset);
	if(error)
	{
		*error = reader.error;
	}
	return b_ok;
}

TEST_CASE("every type with an asset file is written and read back the same")
{
	TestsInitEngineMemory();
	static u8 memory[Kilobyte(64)];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);

	const char *path = "engine_tests_asset_file.tmp";
	u32 tested = 0;
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		if(!AssetTypeDesc(type)->file_name)
		{
			continue;
		}
		CAPTURE(type);
		asset_desc_t asset = {};
		asset.type = type;
		asset.texture.source = StringTableRequestString(TestsLevelStrings(), (char*)"../data/some file.bin");

		REQUIRE(AssetFileSave(&arena, (char*)path, &asset));
		asset_desc_t loaded = {};
		char error[SERIALIZER_ERROR_MAX];
		b32 b_ok = AssetFileLoad(&arena, (char*)path, TestsLevelStrings(), &loaded, error);
		DeleteFileA(path);
		REQUIRE(b_ok);
		CHECK_EQ(loaded.type, type);
		CHECK_EQ(loaded.warning_count, 0u);
		CHECK(SerializerMembersEqual(AssetTypeDesc(type)->meta_type, &asset.texture, &loaded.texture));
		CHECK_EQ(arena.used, 0u);
		++tested;
	}
	CHECK_EQ(tested, 2u);
}

TEST_CASE("wrong asset files fail and say why")
{
	TestsInitEngineMemory();
	struct { const char *text; const char *error; } cases[] =
	{
		{ "",                                              "starts with its version" },
		{ "asset Texture { source \"a.png\" }",            "starts with its version" },
		{ "version 2 asset Texture { source \"a.png\" }",  "not supported" },
		{ "version 1",                                     "expected 'asset'" },
		{ "version 1 asset Banana { source \"a.png\" }",   "unknown asset type" },
		{ "version 1 asset Level { source \"a.level\" }",  "unknown asset type" },
		{ "version 1 asset Texture { }",                   "no source" },
		{ "version 1 asset Texture { source \"\" }",       "no source" },
		{ "version 1 asset Mesh { source \"a.obj\" } asset Mesh { source \"b.obj\" }", "after the asset" },
	};
	for(auto &item : cases)
	{
		std::string text = item.text;
		CAPTURE(text);
		asset_desc_t asset = {};
		std::string error;
		CHECK_FALSE(TestsAssetRead(text, &asset, &error));
		CAPTURE(error);
		CHECK(error.find(item.error) != std::string::npos);
	}

	asset_desc_t asset = {};
	char error[SERIALIZER_ERROR_MAX];
	CHECK_FALSE(AssetFileLoad(&g_memory.transient, (char*)"engine_tests_no_such.asset", TestsLevelStrings(), &asset, error));
	CHECK(std::string(error) == "could not read the file");
}

TEST_CASE("an unknown property is a warning; a type without asset file cannot be written")
{
	TestsInitEngineMemory();
	asset_desc_t asset = {};
	REQUIRE(TestsAssetRead("version 1 asset Texture { filter point source \"a.png\" }", &asset));
	CHECK_EQ(asset.warning_count, 1u);

	asset.type = AssetType_Level;
	CHECK_FALSE(AssetFileSave(&g_memory.transient, (char*)"engine_tests_asset_file.tmp", &asset));
}

TEST_SUITE_END();
