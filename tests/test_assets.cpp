/* assets.h: the project's assets, found by scanning folders. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("assets");

#define TESTS_ASSETS_ROOT "engine_tests_assets.tmp"

#define TESTS_TEXTURE_ASSET "version 1 asset Texture { source \"../data/a.png\" }"
#define TESTS_MESH_ASSET    "version 1 asset Mesh { source \"../data/a.obj\" }"

struct tests_asset_file_t
{
	const char *path;
	const char *text;
};

static const tests_asset_file_t k_tests_asset_files[] =
{
	{ TESTS_ASSETS_ROOT "/b.asset",              TESTS_TEXTURE_ASSET },
	{ TESTS_ASSETS_ROOT "/A.ASSET",              TESTS_TEXTURE_ASSET }, // extensions without case
	{ TESTS_ASSETS_ROOT "/crate.asset",          TESTS_MESH_ASSET },
	{ TESTS_ASSETS_ROOT "/notes.txt",            "x" },                 // not an asset
	{ TESTS_ASSETS_ROOT "/shader.hlsl",          "x" },
	{ TESTS_ASSETS_ROOT "/crate.png",            "x" },                 // what an asset comes from is not one itself
	{ TESTS_ASSETS_ROOT "/crate.obj",            "x" },
	{ TESTS_ASSETS_ROOT "/levels/alley.level",   "x" },
	{ TESTS_ASSETS_ROOT "/levels/deep/old.level", "x" },
	{ TESTS_ASSETS_ROOT "/editor/font.asset",    TESTS_TEXTURE_ASSET }, // the editor's own folder: skipped
	{ TESTS_ASSETS_ROOT "/asset",                "x" },                 // no dot: not an asset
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
	asset_registry_t *asset_registry;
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
			const tests_asset_file_t *file = &k_tests_asset_files[idx];
			REQUIRE(PlatformWriteFile((char*)file->path, (void*)file->text, cstr_size(file->text)));
		}
		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);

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
			PlatformDeleteFile((char*)k_tests_asset_files[idx].path);
		}
		for(s32 idx = (s32)(ArrayCount(k_tests_asset_folders)) - 1;
			idx >= 0;
			--idx)
		{
			TestsRemoveDirectory((char*)k_tests_asset_folders[idx]);
		}
	}

	string_t Path(u32 idx)
	{
		return TestsText(NameText(asset_registry->assets[idx].path));
	}
};

TEST_CASE_FIXTURE(tests_assets_fixture_t, "a scan finds the assets in every folder, sorted by type and path, and skips the rest")
{
	REQUIRE(AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	REQUIRE_EQ(asset_registry->count, 5u);
	CHECK(Path(0) == TESTS_ASSETS_ROOT "/crate.asset");
	CHECK(Path(1) == TESTS_ASSETS_ROOT "/A.ASSET");
	CHECK(Path(2) == TESTS_ASSETS_ROOT "/b.asset");
	CHECK(Path(3) == TESTS_ASSETS_ROOT "/levels/alley.level");
	CHECK(Path(4) == TESTS_ASSETS_ROOT "/levels/deep/old.level");
	CHECK_EQ(asset_registry->assets[0].type, (u32)AssetType_Mesh);
	CHECK_EQ(asset_registry->assets[1].type, (u32)AssetType_Texture);
	CHECK_EQ(asset_registry->assets[4].type, (u32)AssetType_Level);
	CHECK(TestsText(asset_registry->assets[4].name) == "old.level");
	CHECK_FALSE(asset_registry->b_full);
	CHECK_EQ(scratch.used, 0u); // the listings only live during the scan
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "an .asset's type is the one inside it; a broken one is left out and the rest goes on")
{
	const char *texture_path = TESTS_ASSETS_ROOT "/thing.asset";
	const char *broken_path = TESTS_ASSETS_ROOT "/broken.asset";
	char *text = (char*)"version 1 asset Texture { source \"../data/crate.png\" }";
	REQUIRE(PlatformWriteFile((char*)texture_path, (void*)text, cstr_size(text)));
	REQUIRE(PlatformWriteFile((char*)broken_path, (void*)"nope", 4));

	b32 b_ok = AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch);
	PlatformDeleteFile((char*)texture_path);
	PlatformDeleteFile((char*)broken_path);

	REQUIRE(b_ok);
	CHECK_EQ(asset_registry->count, 6u); // the fixture's 5 + thing.asset
	CHECK_EQ(scratch.used, 0u);
	asset_t *asset = AssetRegistryFind(asset_registry, NameFromText(TestsLevelStrings(), (char*)texture_path));
	REQUIRE(asset != nullptr);
	CHECK_EQ(asset->type, (u32)AssetType_Texture);
	CHECK_EQ(asset->desc.type, (u32)AssetType_Texture);
	CHECK(NameEquals(asset->desc.texture.source, NameFromText(TestsLevelStrings(), (char*)"../data/crate.png")));
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "an asset's path is the same interned string a component would hold")
{
	REQUIRE(AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	name_t component_path = NameFromText(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/b.asset");
	asset_t *asset = AssetRegistryFind(asset_registry, component_path);
	REQUIRE(asset != nullptr);
	CHECK(NameEquals(asset->path, component_path));
	CHECK(AssetRegistryFind(asset_registry, NAME_NONE) == nullptr);

	// A scan again (Refresh) gives the same pointers.
	REQUIRE(AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	CHECK_EQ(asset_registry->count, 5u);
	CHECK(AssetRegistryFind(asset_registry, component_path) != nullptr);
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "a full registry keeps what fits and says so; a missing root fails")
{
	asset_registry->capacity = 2;
	CHECK_FALSE(AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	CHECK_EQ(asset_registry->count, 2u);
	CHECK(asset_registry->b_full);
	CHECK_EQ(scratch.used, 0u);

	asset_registry->capacity = ASSETS_MAX;
	CHECK_FALSE(AssetRegistryScan(asset_registry, (char*)"engine_tests_no_such_folder", TestsLevelStrings(), &scratch));
	CHECK_EQ(asset_registry->count, 0u);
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
		CHECK((desc->extension != nullptr) != (desc->file_name != nullptr)); // a file by itself, or in an .asset
	}

	TestsInitEngineMemory();
	static asset_registry_t asset_registry;
	AssetRegistryInit(&asset_registry, 0, 0);
	static u8 scratch_memory[Kilobyte(256)];
	arena_t scratch = {};
	scratch.data = scratch_memory;
	scratch.size = sizeof(scratch_memory);
	REQUIRE(AssetRegistryScan(&asset_registry, AssetsDir(), TestsLevelStrings(), &scratch));
	CHECK(asset_registry.count > 0);
	name_t crate = NameFromText(TestsLevelStrings(), (char*)"../data/textures/crate.asset");
	CHECK(AssetRegistryFind(&asset_registry, crate) != nullptr);

	// Every .asset of the game: the file it comes from is there, and it is written like the writer writes it (so
	// saving one only changes what was edited). A broken one would be missing from the registry: see the log.
	static u8 text_memory[Kilobyte(64)];
	arena_t text_arena = {};
	text_arena.data = text_memory;
	text_arena.size = sizeof(text_memory);
	u32 files = 0;
	for(u32 idx = 0;
		idx < asset_registry.count;
		++idx)
	{
		asset_t *asset = &asset_registry.assets[idx];
		if(asset->desc.type == AssetType_None)
		{
			continue; // a level
		}
		string_t path = TestsText(NameText(asset->path));
		CAPTURE(path);
		++files;
		CHECK_EQ(asset->desc.warning_count, 0u);

		text_arena.used = 0;
		if(asset->type == AssetType_Actor)
		{
			// Same check through its own functions: loaded and saved, the same file.
			level_actor_desc_t actor;
			char error[SERIALIZER_ERROR_MAX];
			REQUIRE(ActorAssetLoad(&text_arena, NameText(asset->path), TestsLevelStrings(), &actor, error));
			REQUIRE(ActorAssetSave(&text_arena, (char*)"engine_tests_canonical.tmp", &actor));
			buffer_t original = {};
			buffer_t saved = {};
			REQUIRE(PlatformReadFile(&text_arena, NameText(asset->path), &original));
			REQUIRE(PlatformReadFile(&text_arena, (char*)"engine_tests_canonical.tmp", &saved));
			PlatformDeleteFile((char*)"engine_tests_canonical.tmp");
			CHECK(TestsText(original) == TestsText(saved));
			continue;
		}
		if(asset->type == AssetType_AddonShape)
		{
			// The same. It has its own memory: they are the long ones.
			static addon_shape_t shape;
			char error[SERIALIZER_ERROR_MAX];
			SCRATCH_ARENA(&g_memory.transient);
			REQUIRE(AddonShapeAssetLoad(temp_arena, NameText(asset->path), TestsLevelStrings(), &shape, error));
			REQUIRE(AddonShapeAssetSave(temp_arena, (char*)"engine_tests_canonical.tmp", &shape));
			buffer_t original = {};
			buffer_t saved = {};
			REQUIRE(PlatformReadFile(temp_arena, NameText(asset->path), &original));
			REQUIRE(PlatformReadFile(temp_arena, (char*)"engine_tests_canonical.tmp", &saved));
			PlatformDeleteFile((char*)"engine_tests_canonical.tmp");
			CHECK(TestsText(original) == TestsText(saved));
			continue;
		}
		if(asset->type == AssetType_Animation)
		{
			// The same, and its drawings are in their sheets.
			static animation_t animation;
			char error[SERIALIZER_ERROR_MAX];
			SCRATCH_ARENA(&g_memory.transient);
			REQUIRE(AnimationAssetLoad(temp_arena, NameText(asset->path), TestsLevelStrings(), &animation, error));
			CHECK(AnimationFindSheets(&animation, &asset_registry, temp_arena, error));
			REQUIRE(AnimationAssetSave(temp_arena, (char*)"engine_tests_canonical.tmp", &animation));
			buffer_t original = {};
			buffer_t saved = {};
			REQUIRE(PlatformReadFile(temp_arena, NameText(asset->path), &original));
			REQUIRE(PlatformReadFile(temp_arena, (char*)"engine_tests_canonical.tmp", &saved));
			PlatformDeleteFile((char*)"engine_tests_canonical.tmp");
			CHECK(TestsText(original) == TestsText(saved));
			continue;
		}
		if(asset->type == AssetType_Widget)
		{
			// The same: it is only data (no file it comes from), written as the widget tool writes it.
			static widget_asset_t widget;
			char error[SERIALIZER_ERROR_MAX];
			SCRATCH_ARENA(&g_memory.transient);
			REQUIRE(WidgetAssetLoad(temp_arena, NameText(asset->path), TestsLevelStrings(), &widget, error));
			REQUIRE(WidgetAssetSave(temp_arena, (char*)"engine_tests_canonical.tmp", &widget));
			buffer_t original = {};
			buffer_t saved = {};
			REQUIRE(PlatformReadFile(temp_arena, NameText(asset->path), &original));
			REQUIRE(PlatformReadFile(temp_arena, (char*)"engine_tests_canonical.tmp", &saved));
			PlatformDeleteFile((char*)"engine_tests_canonical.tmp");
			CHECK(TestsText(original) == TestsText(saved));
			continue;
		}
		if(asset->type >= GAME_ASSET_TYPE_FIRST)
		{
			// One of the game's classes (a dialog): only data too, written as the game asset tool writes it.
			game_asset_type_t *game_type = GameTypesFindAssetType(asset->type);
			REQUIRE(game_type);
			static u8 data[GAME_ASSET_SIZE_MAX];
			arena_t lists = {};
			lists.data = data + Kilobyte(4);
			lists.size = sizeof(data) - Kilobyte(4);
			char error[SERIALIZER_ERROR_MAX];
			SCRATCH_ARENA(&g_memory.transient);
			REQUIRE(GameAssetLoad(temp_arena, NameText(asset->path), TestsLevelStrings(), asset->type, data, &lists, error));
			REQUIRE(GameAssetSave(temp_arena, (char*)"engine_tests_canonical.tmp", asset->type, data));
			buffer_t original = {};
			buffer_t saved = {};
			REQUIRE(PlatformReadFile(temp_arena, NameText(asset->path), &original));
			REQUIRE(PlatformReadFile(temp_arena, (char*)"engine_tests_canonical.tmp", &saved));
			PlatformDeleteFile((char*)"engine_tests_canonical.tmp");
			CHECK(TestsText(original) == TestsText(saved));
			continue;
		}
		REQUIRE(!NameIsNone(AssetFileSource(&asset->desc)));
		CHECK(PlatformFileExists(NameText(AssetFileSource(&asset->desc))));
		buffer_t file = {};
		REQUIRE(PlatformReadFile(&text_arena, NameText(asset->path), &file));
		serializer_writer_t writer = SerializerWriterBegin(&text_arena, Kilobyte(16));
		AssetFileWrite(&writer, &asset->desc);
		buffer_t written = SerializerWriterResult(&writer);
		CHECK(TestsText(file) == TestsText(written));
	}
	CHECK(files > 0);
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "import writes an .asset for each file without one, never over another, and only once")
{
	// The fixture has crate.png and crate.obj, and crate.asset (a mesh from somewhere else) already has the name.
	const char *new_files[] =
	{
		TESTS_ASSETS_ROOT "/pair.obj",          // a mesh and its texture, same name
		TESTS_ASSETS_ROOT "/pair.PNG",
		TESTS_ASSETS_ROOT "/levels/deep/c.png",
		TESTS_ASSETS_ROOT "/editor/no.png",     // skipped folder
		TESTS_ASSETS_ROOT "/broken.png",
	};
	const char *written[] =
	{
		TESTS_ASSETS_ROOT "/pair.asset",
		TESTS_ASSETS_ROOT "/pair_Mesh.asset",
		TESTS_ASSETS_ROOT "/pair_Texture.asset",
		TESTS_ASSETS_ROOT "/levels/deep/c.asset",
		TESTS_ASSETS_ROOT "/editor/no.asset",
		TESTS_ASSETS_ROOT "/crate_Mesh.asset",
		TESTS_ASSETS_ROOT "/crate_Texture.asset",
		TESTS_ASSETS_ROOT "/broken.asset",
		TESTS_ASSETS_ROOT "/broken_Texture.asset",
	};
	for(const char *path : new_files)
	{
		REQUIRE(PlatformWriteFile((char*)path, (void*)"x", 1));
	}
	REQUIRE(PlatformWriteFile((char*)TESTS_ASSETS_ROOT "/broken.asset", (void*)"nope", 4)); // not touched

	u32 first = AssetRegistryImport(asset_registry, (char*)TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch);
	u32 count = asset_registry->count;
	u32 second = AssetRegistryImport(asset_registry, (char*)TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch);

	string_t existing = TestsText("");
	for(const char *path : written)
	{
		TestsAppend(&existing, (char*)(PlatformFileExists(path) ? "1" : "0"));
	}
	asset_t *pair = AssetRegistryFind(asset_registry, NameFromText(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/pair_Texture.asset"));
	asset_t *crate = AssetRegistryFind(asset_registry, NameFromText(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/crate.asset"));
	string_t crate_source = TestsText(crate ? NameText(AssetFileSource(&crate->desc)) : (char*)"");
	string_t pair_source = TestsText(pair ? NameText(AssetFileSource(&pair->desc)) : (char*)"");
	u64 used = scratch.used;
	for(const char *path : new_files)
	{
		PlatformDeleteFile((char*)path);
	}
	for(const char *path : written)
	{
		PlatformDeleteFile((char*)path);
	}

	CHECK_EQ(first, 5u);      // pair x2, c, crate x2
	CHECK_EQ(count, 5u + 5u); // the fixture's and these
	CHECK_EQ(second, 0u);
	CHECK(existing == "101101110");
	CHECK(pair_source == TESTS_ASSETS_ROOT "/pair.PNG");
	CHECK(crate_source == "../data/a.obj"); // the one that was there is as it was
	CHECK_EQ(used, 0u);
}

TEST_CASE_FIXTURE(tests_assets_fixture_t, "the source of an asset: only for an asset of the type that is asked for")
{
	REQUIRE(AssetRegistryScan(asset_registry, TESTS_ASSETS_ROOT, TestsLevelStrings(), &scratch));
	name_t texture = NameFromText(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/b.asset");
	name_t raw = NameFromText(TestsLevelStrings(), (char*)TESTS_ASSETS_ROOT "/crate.png");

	name_t source = AssetRegistrySource(asset_registry, texture, AssetType_Texture);
	REQUIRE(!NameIsNone(source));
	CHECK(TestsText(NameText(source)) == "../data/a.png");
	CHECK(NameIsNone(AssetRegistrySource(asset_registry, texture, AssetType_Mesh)));
	CHECK(NameIsNone(AssetRegistrySource(asset_registry, raw, AssetType_Texture)));
	CHECK(NameIsNone(AssetRegistrySource(asset_registry, NAME_NONE, AssetType_Texture)));
}

TEST_SUITE_END();
