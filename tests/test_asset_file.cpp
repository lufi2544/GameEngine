/* asset_file.h: .asset files, text <-> asset_desc_t. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("asset_file");

static b32
TestsAssetRead(char *text, asset_desc_t *asset, string_t *error = 0)
{
	buffer_t buffer = {};
	buffer.data = (u8*)text;
	buffer.size = cstr_size(text);
	serializer_reader_t reader = SerializerReaderBegin(buffer, TestsLevelStrings());
	b32 b_ok = AssetFileRead(&reader, asset);
	if(error)
	{
		*error = TestsText(reader.error);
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
		if(AssetTypeDesc(type)->meta_type == MetaType_none) // levels have no .asset; actors, below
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
		PlatformDeleteFile((char*)path);
		REQUIRE(b_ok);
		CHECK_EQ(loaded.type, type);
		CHECK_EQ(loaded.warning_count, 0u);
		CHECK(SerializerMembersEqual(AssetTypeDesc(type)->meta_type, &asset.texture, &loaded.texture));
		CHECK_EQ(arena.used, 0u);
		++tested;
	}
	CHECK_EQ(tested, 2u);
}

TEST_CASE("an actor asset keeps what is of the kind and leaves out what is of the one actor")
{
	TestsInitEngineMemory();
	const char *path = "engine_tests_actor_asset.tmp";
	level_actor_desc_t actor = {};
	actor.name = StringTableRequestString(TestsLevelStrings(), (char*)"crate_07");
	actor.type = StringTableRequestString(TestsLevelStrings(), (char*)"../data/actors/old.asset");
	actor.transform = TransformIdentity();
	actor.transform.position = { 3.0f, 0.45f, -2.0f };
	actor.transform.rotation = { 0.0f, 0.5f, 0.0f };
	actor.transform.scale = { 0.45f, 0.5f, 0.45f };
	actor.component_count = 1;
	actor.components[0].type = ComponentType_Sprite;
	sprite_component_t *sprite = (sprite_component_t*)actor.components[0].data;
	*sprite = SpriteComponent();
	sprite->texture_name = StringTableRequestString(TestsLevelStrings(), (char*)"../data/textures/sprite_test.asset");
	sprite->height = 2.5f;

	static level_actor_desc_t loaded;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(ActorAssetSave(&g_memory.transient, (char*)path, &actor));
	b32 b_loaded = ActorAssetLoad(&g_memory.transient, (char*)path, TestsLevelStrings(), &loaded, error);
	asset_desc_t asset = {};
	b32 b_asset = AssetFileLoad(&g_memory.transient, (char*)path, TestsLevelStrings(), &asset, error);
	PlatformDeleteFile((char*)path);

	REQUIRE(b_loaded);
	CHECK(loaded.name == nullptr);
	CHECK(loaded.type == nullptr);
	CHECK_VEC3(loaded.transform.position, 0.0f, 0.45f, 0.0f);
	CHECK_VEC3(loaded.transform.rotation, 0.0f, 0.5f, 0.0f);
	CHECK_VEC3(loaded.transform.scale, 0.45f, 0.5f, 0.45f);
	REQUIRE_EQ(loaded.component_count, 1u);
	CHECK_EQ(loaded.components[0].type, (u8)ComponentType_Sprite);
	CHECK(SerializerMembersEqual(MetaType_sprite_component_t, loaded.components[0].data, sprite));
	CHECK_EQ(actor.transform.position.x, 3.0f); // saving does not touch the actor

	// The registry reads it as any other asset; a texture is not an actor.
	REQUIRE(b_asset);
	CHECK_EQ(asset.type, (u32)AssetType_Actor);
	CHECK_FALSE(ActorAssetLoad(&g_memory.transient, (char*)"../data/textures/crate.asset", TestsLevelStrings(), &loaded, error));
	CHECK(TestsText(error) == "it is not an actor asset");

	string_t why;
	CHECK_FALSE(TestsAssetRead("version 1 asset Actor { component Laser { } }", &asset, &why));
	CHECK(TestsContains(why.to_cstr(), "unknown component"));
}

TEST_CASE("a new actor asset is called like its actor and never goes over another")
{
	TestsInitEngineMemory();
	char *folder = (char*)"engine_tests_actors.tmp"; // made by the first save
	level_actor_desc_t actor = {};
	actor.transform = TransformIdentity();
	char *reason = 0;
	CHECK(ActorAssetSaveNew(&g_memory.transient, folder, TestsLevelStrings(), &actor, &reason) == nullptr); // no name
	REQUIRE(reason != nullptr);
	CHECK(TestsContains(reason, "needs a name"));

	actor.name = StringTableRequestString(TestsLevelStrings(), (char*)"crate a/b:c");
	const char *expected[] =
	{
		"engine_tests_actors.tmp/crate a_b_c.asset",
		"engine_tests_actors.tmp/crate a_b_c_2.asset",
		"engine_tests_actors.tmp/crate a_b_c_3.asset",
	};
	for(const char *path : expected)
	{
		actor.transform.scale.x += 1.0f;
		string_t *saved = ActorAssetSaveNew(&g_memory.transient, folder, TestsLevelStrings(), &actor);
		REQUIRE(saved != nullptr);
		CHECK(TestsText(saved->to_cstr()) == path);
	}
	level_actor_desc_t first;
	char error[SERIALIZER_ERROR_MAX];
	CHECK(ActorAssetLoad(&g_memory.transient, (char*)expected[0], TestsLevelStrings(), &first, error));
	CHECK_EQ(first.transform.scale.x, 2.0f); // still the first one

	actor.name = StringTableRequestString(TestsLevelStrings(), TestsRepeat('x', 400).to_cstr());
	CHECK(ActorAssetSaveNew(&g_memory.transient, folder, TestsLevelStrings(), &actor) == nullptr);

	for(const char *path : expected)
	{
		PlatformDeleteFile((char*)path);
	}
	CHECK(TestsRemoveDirectory((char*)folder)); // and nothing else was left in it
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
		CAPTURE(item.text);
		asset_desc_t asset = {};
		string_t error;
		CHECK_FALSE(TestsAssetRead((char*)item.text, &asset, &error));
		CAPTURE(error);
		CHECK(TestsContains(error.to_cstr(), (char*)item.error));
	}

	asset_desc_t asset = {};
	char error[SERIALIZER_ERROR_MAX];
	CHECK_FALSE(AssetFileLoad(&g_memory.transient, (char*)"engine_tests_no_such.asset", TestsLevelStrings(), &asset, error));
	CHECK(TestsText(error) == "could not read the file");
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
