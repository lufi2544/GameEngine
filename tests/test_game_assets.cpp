/* The game's classes of asset (asset_types.h, game_types.h, game_asset_file.h, game_asset_manager.h): declared by the game with
 * numbers of their own, found by the scan, read and written with the game's reflection (its lists as repeated blocks), and kept by
 * GameAssetGet, which checks the class the caller expects. The game's tables are made here, as a DLL would give them. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("game_assets");

#define TESTS_GAME_ASSETS_ROOT  "engine_tests_game_assets.tmp"
#define TESTS_GAME_ASSET_NOTES  TESTS_GAME_ASSETS_ROOT "/notes.asset"
#define TESTS_GAME_ASSET_OTHER  TESTS_GAME_ASSETS_ROOT "/other.asset"
#define TESTS_GAME_ASSET_SAVED  TESTS_GAME_ASSETS_ROOT "/saved.asset"
#define TESTS_GAME_ASSET_TYPE   GAME_ASSET_TYPE_FIRST

#define TESTS_GAME_ASSET_TEXT \
	"version 1\n" \
	"asset Notes\n" \
	"{\n" \
	"	level 3\n" \
	"	note { text \"first\" count 1 }\n" \
	"	tag { value 7 }\n" \
	"	note { text \"second\" count 2 }\n" \
	"	widget \"../data/widgets/w.asset\"\n" \
	"	mystery 5\n" \
	"}\n"

// What the game's structs would be.
struct tests_note_t
{
	name_t text;
	u32 count;
};

struct tests_tag_t
{
	u32 value;
};

struct tests_notes_asset_t
{
	soft_asset_t widget;
	u32 level;
	buffer_t notes; // tests_note_t
	buffer_t tags;  // tests_tag_t
};

enum enum_tests_game_meta
{
	TestsGameMeta_none,
	TestsGameMeta_name_t,
	TestsGameMeta_soft_asset_t,
	TestsGameMeta_u32,
	TestsGameMeta_buffer_t,
	TestsGameMeta_note,
	TestsGameMeta_tag,
	TestsGameMeta_notes,

	TestsGameMeta_num
};

/* A game's types with one class of asset, Notes, as its reflection and GameTypes would give them. */
struct tests_game_asset_types_t
{
	member_definition note_members[2];
	member_definition tag_members[1];
	member_definition notes_members[4];
	type_definition types[TestsGameMeta_num];
	type_definition *table[TestsGameMeta_num];
	game_asset_list_desc_t lists[2];
	game_asset_type_desc_t asset_types[2];
	game_types_t types_of_game;

	tests_game_asset_types_t()
	{
		note_members[0] = { (char*)"text",  TestsGameMeta_name_t, OFFSET_OF(tests_note_t, text),  0 };
		note_members[1] = { (char*)"count", TestsGameMeta_u32,    OFFSET_OF(tests_note_t, count), 0 };
		tag_members[0] = { (char*)"value", TestsGameMeta_u32, OFFSET_OF(tests_tag_t, value), 0 };
		notes_members[0] = { (char*)"widget", TestsGameMeta_soft_asset_t, OFFSET_OF(tests_notes_asset_t, widget), 0 };
		notes_members[1] = { (char*)"level",  TestsGameMeta_u32,          OFFSET_OF(tests_notes_asset_t, level),  0 };
		notes_members[2] = { (char*)"notes",  TestsGameMeta_buffer_t,     OFFSET_OF(tests_notes_asset_t, notes),  0 };
		notes_members[3] = { (char*)"tags",   TestsGameMeta_buffer_t,     OFFSET_OF(tests_notes_asset_t, tags),   0 };
		types[TestsGameMeta_none] = {};
		types[TestsGameMeta_name_t] = { (char*)"name_t", sizeof(name_t), 0, 0, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_soft_asset_t] = { (char*)"soft_asset_t", sizeof(soft_asset_t), 0, 0, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_u32] = { (char*)"u32", sizeof(u32), 0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsGameMeta_buffer_t] = { (char*)"buffer_t", sizeof(buffer_t), 0, 0, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_note] = { (char*)"tests_note_t", sizeof(tests_note_t), note_members, 2, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_tag] = { (char*)"tests_tag_t", sizeof(tests_tag_t), tag_members, 1, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_notes] = { (char*)"tests_notes_asset_t", sizeof(tests_notes_asset_t), notes_members, 4, TypeFlag_IsStruct, 0 };
		for(u32 idx = 0;
			idx < TestsGameMeta_num;
			++idx)
		{
			table[idx] = idx ? &types[idx] : 0;
		}
		lists[0] = { (char*)"notes", (char*)"note", TestsGameMeta_note };
		lists[1] = { (char*)"tags",  (char*)"tag",  TestsGameMeta_tag };
		asset_types[0] = { TESTS_GAME_ASSET_TYPE, (char*)"Notes", (char*)"notes", TestsGameMeta_notes, lists, 2 };
		asset_types[1] = { TESTS_GAME_ASSET_TYPE + 1, (char*)"Other", (char*)"others", TestsGameMeta_tag, 0, 0 };
		types_of_game = {};
		types_of_game.reflection = table;
		types_of_game.reflection_count = TestsGameMeta_num;
		types_of_game.asset_types = asset_types;
		types_of_game.asset_type_count = 1;
	}

	b32 Use()
	{
		if(!GameTypesRead(&types_of_game, (char*)"tests"))
		{
			return false;
		}
		GameTypesApplyPending();
		return true;
	}
};

struct tests_game_assets_fixture_t
{
	tests_game_asset_types_t types;
	asset_registry_t *asset_registry;
	game_asset_manager_t *game_asset_manager;
	arena_t scratch;
	arena_t sandbox_before;
	tests_subsystem_scope_t *registry_scope;

	tests_game_assets_fixture_t()
	{
		TestsInitEngineMemory();
		REQUIRE(types.Use());
		PlatformCreateDirectory((char*)TESTS_GAME_ASSETS_ROOT);
		Write(TESTS_GAME_ASSET_NOTES, TESTS_GAME_ASSET_TEXT);
		Write(TESTS_GAME_ASSET_OTHER, "version 1 asset Texture { source \"../data/a.png\" }");

		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		static u8 scratch_memory[Kilobyte(512)]; // a writer takes GAME_ASSET_FILE_MAX_SIZE
		scratch = {};
		scratch.data = scratch_memory;
		scratch.size = sizeof(scratch_memory);
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_GAME_ASSETS_ROOT, TestsLevelStrings(), &scratch));
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);

		// Its slots from its own sandbox, given back whole at the end (push_arena cuts what it gives).
		arena_t *sandbox = EngineRequestMemory(enum_memory_sandbox_game_asset_manager);
		sandbox_before = *sandbox;
		static game_asset_manager_t static_manager;
		game_asset_manager = &static_manager;
		REQUIRE(GameAssetManagerInit(game_asset_manager, sandbox, &g_engine->shared_data));
	}

	~tests_game_assets_fixture_t()
	{
		GameAssetManagerClear(game_asset_manager);
		*EngineRequestMemory(enum_memory_sandbox_game_asset_manager) = sandbox_before;
		registry_scope->~tests_subsystem_scope_t();
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_NOTES);
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_OTHER);
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_SAVED);
		TestsRemoveDirectory((char*)TESTS_GAME_ASSETS_ROOT);
		TestsUseRealGameTypes(); // the game's, as every other test expects
	}

	void Write(char *path, char *text)
	{
		REQUIRE(PlatformWriteFile(path, text, cstr_size(text)));
	}

	soft_asset_t Soft(char *path)
	{
		soft_asset_t soft = { NameFromText(TestsLevelStrings(), path) };
		return soft;
	}

	tests_note_t *Note(tests_notes_asset_t *asset, u32 idx)
	{
		return (tests_note_t*)asset->notes.data + idx;
	}
};

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "a game's class of asset: by its number, after the engine's, with its lists found in its reflection")
{
	game_asset_type_t *notes = GameTypesFindAssetType(TESTS_GAME_ASSET_TYPE);
	REQUIRE(notes != nullptr);
	CHECK(TestsText(notes->desc.file_name) == "Notes");
	CHECK(TestsText(notes->folder) == "notes");
	CHECK(AssetTypeDesc(TESTS_GAME_ASSET_TYPE) == &notes->desc);
	CHECK(AssetTypeDesc(TESTS_GAME_ASSET_TYPE + 1) == nullptr);
	CHECK(GameTypesAssetTypeCount() == 1);
	CHECK(GameTypesAssetTypeAt(0) == notes);

	REQUIRE(notes->list_count == 2);
	CHECK(TestsText(notes->lists[0].element_name) == "note");
	CHECK(notes->lists[0].offset == OFFSET_OF(tests_notes_asset_t, notes)); // from the reflection, not said again
	CHECK(notes->lists[0].element_size == sizeof(tests_note_t));
	CHECK(notes->lists[1].offset == OFFSET_OF(tests_notes_asset_t, tags));
	CHECK(SerializerFindType(notes->desc.meta_type)->size == sizeof(tests_notes_asset_t));
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "classes of asset that are not valid are refused")
{
	tests_game_asset_types_t bad;
	SUBCASE("a number below the game's")
	{
		bad.asset_types[0].type = AssetType_Widget;
	}
	SUBCASE("a number past the game's")
	{
		bad.asset_types[0].type = GAME_ASSET_TYPE_FIRST + GAME_ASSET_TYPES_MAX;
	}
	SUBCASE("two with the same number")
	{
		bad.asset_types[1].type = bad.asset_types[0].type;
		bad.types_of_game.asset_type_count = 2;
	}
	SUBCASE("two with the same name")
	{
		bad.asset_types[1].name = (char*)"Notes";
		bad.types_of_game.asset_type_count = 2;
	}
	SUBCASE("the name of one of the engine's")
	{
		bad.asset_types[0].name = (char*)"Widget";
	}
	SUBCASE("no folder")
	{
		bad.asset_types[0].folder = 0;
	}
	SUBCASE("a list that is not a buffer_t member")
	{
		bad.lists[0].member = (char*)"level";
	}
	SUBCASE("a list that is not a member")
	{
		bad.lists[0].member = (char*)"nothing";
	}
	SUBCASE("a list's elements called like a member")
	{
		bad.lists[0].element_name = (char*)"level";
	}
	SUBCASE("a list's elements that are not a struct")
	{
		bad.lists[0].element_meta_type = TestsGameMeta_u32;
	}
	CHECK_FALSE(GameTypesRead(&bad.types_of_game, (char*)"tests"));
	CHECK(GameTypesFindAssetType(TESTS_GAME_ASSET_TYPE) != nullptr); // the ones in use stay
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "the scan knows its files, after the engine's; a soft asset is of a class or it is not")
{
	REQUIRE(asset_registry->count == 2);
	CHECK(asset_registry->assets[0].type == AssetType_Texture);
	CHECK(asset_registry->assets[1].type == TESTS_GAME_ASSET_TYPE);

	CHECK(AssetRegistryIsOfType(asset_registry, Soft((char*)TESTS_GAME_ASSET_NOTES), TESTS_GAME_ASSET_TYPE));
	CHECK_FALSE(AssetRegistryIsOfType(asset_registry, Soft((char*)TESTS_GAME_ASSET_NOTES), AssetType_Widget));
	CHECK_FALSE(AssetRegistryIsOfType(asset_registry, Soft((char*)TESTS_GAME_ASSET_OTHER), TESTS_GAME_ASSET_TYPE));
	CHECK(AssetRegistryIsOfType(asset_registry, Soft((char*)TESTS_GAME_ASSET_OTHER), AssetType_Texture));
	CHECK_FALSE(AssetRegistryIsOfType(asset_registry, Soft((char*)TESTS_GAME_ASSETS_ROOT "/nothing.asset"), TESTS_GAME_ASSET_TYPE));
	CHECK_FALSE(AssetRegistryIsOfType(asset_registry, SOFT_ASSET_NONE, TESTS_GAME_ASSET_TYPE));
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "read: its members by name, its lists in order and of their exact size; what it does not have is skipped")
{
	static u8 memory[Kilobyte(4)];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	tests_notes_asset_t asset;
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 0;
	REQUIRE(GameAssetLoad(&scratch, (char*)TESTS_GAME_ASSET_NOTES, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &arena, error,
	                      &warnings));
	CHECK(asset.level == 3);
	CHECK(TestsText(NameText(asset.widget.path)) == "../data/widgets/w.asset");
	REQUIRE(asset.notes.size == 2 * sizeof(tests_note_t));
	CHECK(TestsText(NameText(Note(&asset, 0)->text)) == "first");
	CHECK(Note(&asset, 0)->count == 1);
	CHECK(TestsText(NameText(Note(&asset, 1)->text)) == "second");
	CHECK(Note(&asset, 1)->count == 2);
	REQUIRE(asset.tags.size == sizeof(tests_tag_t));
	CHECK(((tests_tag_t*)asset.tags.data)->value == 7);
	CHECK(arena.used == 2 * sizeof(tests_note_t) + sizeof(tests_tag_t)); // exactly what the file has
	CHECK(warnings == 1); // mystery

	SUBCASE("written back and read again: the same")
	{
		REQUIRE(GameAssetSave(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TESTS_GAME_ASSET_TYPE, &asset));
		buffer_t text = {};
		REQUIRE(SerializerDiskRead(&scratch, (char*)TESTS_GAME_ASSET_SAVED, &text));
		CHECK(TestsText((char*)text.data, (u32)text.size) ==
		      "version 1\n"
		      "asset Notes\n"
		      "{\n"
		      "\twidget \"../data/widgets/w.asset\"\n"
		      "\tlevel 3\n"
		      "\tnote\n"
		      "\t{\n"
		      "\t\ttext \"first\"\n"
		      "\t\tcount 1\n"
		      "\t}\n"
		      "\tnote\n"
		      "\t{\n"
		      "\t\ttext \"second\"\n"
		      "\t\tcount 2\n"
		      "\t}\n"
		      "\ttag { value 7 }\n"
		      "}\n");
		tests_notes_asset_t again;
		REQUIRE(GameAssetLoad(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &again, &arena, error,
		                      &warnings));
		CHECK(warnings == 0);
		CHECK(again.level == asset.level);
		CHECK(NameEquals(again.widget.path, asset.widget.path));
		REQUIRE(again.notes.size == asset.notes.size);
		CHECK(NameEquals(Note(&again, 1)->text, Note(&asset, 1)->text));
		CHECK(Note(&again, 1)->count == 2);
		REQUIRE(again.tags.size == asset.tags.size);
		CHECK(((tests_tag_t*)again.tags.data)->value == 7);
	}
	SUBCASE("an asset of another class is not read as this one, and the arena gets back what it took")
	{
		u64 used = arena.used;
		CHECK_FALSE(GameAssetLoad(&scratch, (char*)TESTS_GAME_ASSET_OTHER, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &arena,
		                          error));
		CHECK(arena.used == used);
	}
	SUBCASE("lists that do not fit in the arena: an error, nothing taken")
	{
		arena_t small = {};
		small.data = memory;
		small.size = sizeof(tests_note_t);
		CHECK_FALSE(GameAssetLoad(&scratch, (char*)TESTS_GAME_ASSET_NOTES, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &small,
		                          error));
		CHECK(small.used == 0);
	}
	SUBCASE("no lists: empty buffers")
	{
		Write(TESTS_GAME_ASSET_SAVED, "version 1 asset Notes { level 1 }");
		REQUIRE(GameAssetLoad(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &arena, error));
		CHECK(asset.notes.size == 0);
		CHECK(asset.notes.data == nullptr);
		CHECK(NameIsNone(asset.widget.path));
	}
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "GameAssetGet: of the class asked for, read once and kept by path, read again when it changes")
{
	tests_notes_asset_t *asset = (tests_notes_asset_t*)GameAssetGet(game_asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES),
	                                                                TESTS_GAME_ASSET_TYPE);
	REQUIRE(asset != nullptr);
	CHECK(asset->level == 3);
	CHECK(asset->notes.size == 2 * sizeof(tests_note_t));
	CHECK(GameAssetGet(game_asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), TESTS_GAME_ASSET_TYPE) == asset); // kept

	CHECK(GameAssetGet(game_asset_manager, Soft((char*)TESTS_GAME_ASSET_OTHER), TESTS_GAME_ASSET_TYPE) == nullptr); // another class
	CHECK(GameAssetGet(game_asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), AssetType_Widget) == nullptr);    // not what it is
	CHECK(GameAssetGet(game_asset_manager, SOFT_ASSET_NONE, TESTS_GAME_ASSET_TYPE) == nullptr);

	SUBCASE("its file changes: read again in the same place")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level 9 note { text \"only\" } }");
		game_asset_manager->slots[0].write_time = 0; // whatever the clock of the file system says
		GameAssetManagerUpdate(game_asset_manager, GAME_ASSET_RELOAD_SECONDS);
		CHECK(asset->level == 9);
		REQUIRE(asset->notes.size == sizeof(tests_note_t));
		CHECK(TestsText(NameText(Note(asset, 0)->text)) == "only");
		CHECK(asset->tags.size == 0);
	}
	SUBCASE("its file breaks: empty, in the same place")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level");
		game_asset_manager->slots[0].write_time = 0;
		GameAssetManagerUpdate(game_asset_manager, GAME_ASSET_RELOAD_SECONDS);
		CHECK(asset->level == 0);
		CHECK(asset->notes.size == 0);
		CHECK(GameAssetGet(game_asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), TESTS_GAME_ASSET_TYPE) == asset);
	}
	SUBCASE("not before its time")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level 9 }");
		game_asset_manager->slots[0].write_time = 0;
		GameAssetManagerUpdate(game_asset_manager, GAME_ASSET_RELOAD_SECONDS * 0.5f);
		CHECK(asset->level == 3);
	}
	SUBCASE("the game stops: every slot free")
	{
		GameAssetManagerClear(game_asset_manager);
		CHECK(NameIsNone(game_asset_manager->slots[0].path));
	}
}

TEST_CASE("GameModuleReadTypes: only the types of a game, in use; the library is not held")
{
	TestsInitEngineMemory();
	CHECK(GameModuleReadTypes((char*)TESTS_LIBRARY("test_game_components")));
	CHECK(ComponentFindTypeByName((char*)"Stats", 5) != nullptr);
	CHECK_FALSE(GameModuleReadTypes((char*)TESTS_LIBRARY("no_such_game")));
	char copy[GAME_PATH_MAX];
	text_format(copy, sizeof(copy), (char*)"%sgame_types_%u" PLATFORM_LIBRARY_EXTENSION, LoadedDir(), PlatformProcessId());
	CHECK_FALSE(PlatformFileExists(copy)); // its copy, let go of and deleted
	TestsUseRealGameTypes();
}

TEST_SUITE_END();
