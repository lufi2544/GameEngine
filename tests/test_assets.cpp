/* assets.h: the project's assets, found by scanning folders. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("assets");

#define TESTS_ASSETS_ROOT "engine_tests_assets.tmp"

static const char *k_tests_asset_files[] =
{
	TESTS_ASSETS_ROOT "/b.png",
	TESTS_ASSETS_ROOT "/A.PNG",          // extensions without case
	TESTS_ASSETS_ROOT "/crate.obj",
	TESTS_ASSETS_ROOT "/notes.txt",      // not an asset
	TESTS_ASSETS_ROOT "/shader.hlsl",    // not an asset
	TESTS_ASSETS_ROOT "/levels/alley.level",
	TESTS_ASSETS_ROOT "/levels/deep/old.level",
	TESTS_ASSETS_ROOT "/editor/font.png", // the editor's own folder: skipped
	TESTS_ASSETS_ROOT "/png",             // no dot: not an asset
};

static const char *k_tests_asset_folders[] =
{
	TESTS_ASSETS_ROOT,
	TESTS_ASSETS_ROOT "/levels",
	TESTS_ASSETS_ROOT "/levels/deep",
	TESTS_ASSETS_ROOT "/editor",
};

struct tests_assets_fixture_t
{
	asset_registry_t *registry;
	arena_t scratch;

	tests_assets_fixture_t()
	{
		TestsInitEngineMemory();
		for(u32 idx = 0;
			idx < ArrayCount(k_tests_asset_folders);
			++idx)
		{
			PlatformCreateDirectory(k_tests_asset_folders[idx]);
		}
		for(u32 idx = 0;
			idx < ArrayCount(k_tests_asset_files);
			++idx)
		{
			REQUIRE(PlatformWriteFile((char*)k_tests_asset_files[idx], (void*)"x", 1));
		}
		static asset_registry_t static_registry; // big: not on the stack
		registry = &static_registry;
		AssetRegistryInit(registry);

		static u8 scratch_memory[Kilobyte(64)];
		scratch = {};
		scratch.data = scratch_memory;
		scratch.size = sizeof(scratch_memory);
	}

	~tests_assets_fixture_t()
	{
		for(u32 idx = 0;
			idx < ArrayCount(k_tests_asset_files);
			++idx)
		{
			DeleteFileA(k_tests_asset_files[idx]);
		}
		for(s32 idx = (s32)(ArrayCount(k_tests_asset_folders)) - 1;
			idx >= 0;
			--idx)
		{
			RemoveDirectoryA(k_tests_asset_folders[idx]);
		}
	}

	std::string Path(u32 idx)
	{
		return registry->assets[idx].path->to_cstr();
	}
};

TEST_CASE_FIXTURE(tests_assets_fixture_t, "a scan finds the assets in every folder, sorted by type and path, and skips the rest")
{
	REQUIRE(AssetRegistryScan(registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	REQUIRE_EQ(registry->count, 5u);
	CHECK(Path(0) == TESTS_ASSETS_ROOT "/crate.obj");
	CHECK(Path(1) == TESTS_ASSETS_ROOT "/A.PNG");
	CHECK(Path(2) == TESTS_ASSETS_ROOT "/b.png");
	CHECK(Path(3) == TESTS_ASSETS_ROOT "/levels/alley.level");
	CHECK(Path(4) == TESTS_ASSETS_ROOT "/levels/deep/old.level");
	CHECK_EQ(registry->assets[0].type, (u32)AssetType_Mesh);
	CHECK_EQ(registry->assets[1].type, (u32)AssetType_Texture);
	CHECK_EQ(registry->assets[4].type, (u32)AssetType_Level);
	CHECK(std::string(registry->assets[4].name) == "old.level");
	CHECK_FALSE(registry->b_full);
	CHECK_EQ(scratch.used, 0u); // the listings only live during the scan
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "an asset's path is the same interned string a component would hold")
{
	REQUIRE(AssetRegistryScan(registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	string_t *component_path = StringTableRequestString(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/b.png");
	asset_t *asset = AssetRegistryFind(registry, component_path);
	REQUIRE(asset != nullptr);
	CHECK(asset->path == component_path);
	CHECK(AssetRegistryFind(registry, 0) == nullptr);

	// A scan again (Refresh) gives the same pointers.
	REQUIRE(AssetRegistryScan(registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	CHECK_EQ(registry->count, 5u);
	CHECK(AssetRegistryFind(registry, component_path) != nullptr);
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "a full registry keeps what fits and says so; a missing root fails")
{
	registry->capacity = 2;
	CHECK_FALSE(AssetRegistryScan(registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	CHECK_EQ(registry->count, 2u);
	CHECK(registry->b_full);
	CHECK_EQ(scratch.used, 0u);

	registry->capacity = ASSETS_MAX;
	CHECK_FALSE(AssetRegistryScan(registry, (char*)"engine_tests_no_such_folder", TestsLevelStrings(), &scratch));
	CHECK_EQ(registry->count, 0u);
}

TEST_CASE("every asset type has a category name; the game's data folder scans without filling up")
{
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		asset_type_desc_t *desc = AssetTypeDesc(type);
		REQUIRE(desc != nullptr);
		CHECK_EQ(desc->type, type);
		CHECK(desc->extension != nullptr);
	}

	TestsInitEngineMemory();
	static asset_registry_t registry;
	AssetRegistryInit(&registry);
	static u8 scratch_memory[Kilobyte(256)];
	arena_t scratch = {};
	scratch.data = scratch_memory;
	scratch.size = sizeof(scratch_memory);
	REQUIRE(AssetRegistryScan(&registry, ASSETS_ROOT, TestsLevelStrings(), &scratch));
	CHECK(registry.count > 0);
	string_t *crate = StringTableRequestString(TestsLevelStrings(), (char*)"../data/crate.png");
	CHECK(AssetRegistryFind(&registry, crate) != nullptr);
}

TEST_SUITE_END();
