/* The game's classes of asset (game_module_data.h, asset_file.h, asset_manager.h): types the game declares (kind GameTypeKind_Asset)
 * with numbers of its own, rows like the engine's classes, found by the scan, read and written with the game's reflection (its lists,
 * MY_PROPERTY(count=...), as blocks of elements), and kept by AssetManagerGet, which checks the class the caller expects. The game's tables
 * are made here, as a DLL would give them. */

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

TEST_SUITE_BEGIN("game_assets");

#define TESTS_GAME_ASSETS_ROOT  "engine_tests_game_assets.tmp"
#define TESTS_GAME_ASSET_NOTES  TESTS_GAME_ASSETS_ROOT "/notes.asset"
#define TESTS_GAME_ASSET_OTHER  TESTS_GAME_ASSETS_ROOT "/other.asset"
#define TESTS_GAME_ASSET_SAVED  TESTS_GAME_ASSETS_ROOT "/saved.asset"
#define TESTS_GAME_ASSET_TYPE   GAME_TYPE_FIRST

#define TESTS_GAME_ASSET_TEXT \
	"version 1\n" \
	"asset Notes\n" \
	"{\n" \
	"	level 3\n" \
	"	notes { { text \"first\" count 1 } { text \"second\" count 2 } }\n" \
	"	tags { { value 7 } }\n" \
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
	tests_note_t *notes;
	u32 note_count;
	tests_tag_t *tags;
	u32 tag_count;
};

enum enum_tests_game_meta
{
	TestsGameMeta_none,
	TestsGameMeta_name_t,
	TestsGameMeta_soft_asset_t,
	TestsGameMeta_u32,
	TestsGameMeta_note,
	TestsGameMeta_tag,
	TestsGameMeta_notes,

	TestsGameMeta_num
};

/* A game's types with one class of asset, Notes, as its reflection and GameModuleData would give them. */
struct tests_game_asset_types_t
{
	member_definition note_members[2];
	member_definition tag_members[1];
	member_definition notes_members[6];
	type_definition types[TestsGameMeta_num];
	type_definition *table[TestsGameMeta_num];
	game_type_desc_t game_types[2];
	game_module_data_t types_of_game;

	tests_game_asset_types_t()
	{
		note_members[0] = { (char*)"text",  TestsGameMeta_name_t, OFFSET_OF(tests_note_t, text),  0 };
		note_members[1] = { (char*)"count", TestsGameMeta_u32,    OFFSET_OF(tests_note_t, count), 0 };
		tag_members[0] = { (char*)"value", TestsGameMeta_u32, OFFSET_OF(tests_tag_t, value), 0 };
		notes_members[0] = { (char*)"widget", TestsGameMeta_soft_asset_t, OFFSET_OF(tests_notes_asset_t, widget), 0 };
		notes_members[1] = { (char*)"level",  TestsGameMeta_u32,          OFFSET_OF(tests_notes_asset_t, level),  0 };
		notes_members[2] = { (char*)"notes",      TestsGameMeta_note, OFFSET_OF(tests_notes_asset_t, notes), MemberFlag_IsPointer | MemberFlag_HasCount,
		                     OFFSET_OF(tests_notes_asset_t, note_count) };
		notes_members[3] = { (char*)"note_count", TestsGameMeta_u32,  OFFSET_OF(tests_notes_asset_t, note_count), MemberFlag_IsCount, 0 };
		notes_members[4] = { (char*)"tags",       TestsGameMeta_tag,  OFFSET_OF(tests_notes_asset_t, tags), MemberFlag_IsPointer | MemberFlag_HasCount,
		                     OFFSET_OF(tests_notes_asset_t, tag_count) };
		notes_members[5] = { (char*)"tag_count",  TestsGameMeta_u32,  OFFSET_OF(tests_notes_asset_t, tag_count), MemberFlag_IsCount, 0 };
		types[TestsGameMeta_none] = {};
		types[TestsGameMeta_name_t] = { (char*)"name_t", sizeof(name_t), 0, 0, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_soft_asset_t] = { (char*)"soft_asset_t", sizeof(soft_asset_t), 0, 0, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_u32] = { (char*)"u32", sizeof(u32), 0, 0, TypeFlag_IsPrimitive, 0 };
		types[TestsGameMeta_note] = { (char*)"tests_note_t", sizeof(tests_note_t), note_members, 2, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_tag] = { (char*)"tests_tag_t", sizeof(tests_tag_t), tag_members, 1, TypeFlag_IsStruct, 0 };
		types[TestsGameMeta_notes] = { (char*)"tests_notes_asset_t", sizeof(tests_notes_asset_t), notes_members, 6, TypeFlag_IsStruct, 0 };
		for(u32 idx = 0;
			idx < TestsGameMeta_num;
			++idx)
		{
			table[idx] = idx ? &types[idx] : 0;
		}
		game_types[0] = { GameTypeKind_Asset, TESTS_GAME_ASSET_TYPE,     (char*)"Notes", TestsGameMeta_notes, 0 };
		game_types[1] = { GameTypeKind_Asset, TESTS_GAME_ASSET_TYPE + 1, (char*)"Other", TestsGameMeta_tag,   0 };
		types_of_game = {};
		types_of_game.reflection = table;
		types_of_game.reflection_count = TestsGameMeta_num;
		types_of_game.types = game_types;
		types_of_game.type_count = 1;
	}

	b32 Use()
	{
		if(!GameModuleDataRead(&types_of_game, (char*)"tests"))
		{
			return false;
		}
		GameModuleDataApplyPending();
		return true;
	}
};

struct tests_game_assets_fixture_t
{
	tests_game_asset_types_t types;
	asset_registry_t *asset_registry;
	asset_manager_t *asset_manager;
	arena_t scratch;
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
		static u8 scratch_memory[Kilobyte(512)]; // a writer takes REFLECTED_ASSET_FILE_MAX_SIZE
		scratch = {};
		scratch.data = scratch_memory;
		scratch.size = sizeof(scratch_memory);
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_GAME_ASSETS_ROOT, TestsLevelStrings(), &scratch));
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);

		// An asset manager of its own, its reflected slots from memory of the tests (a copy: AssetManagerInit cuts what it takes).
		arena_t memory = TestsReflectedAssetMemory();
		static asset_manager_t static_manager; // big: not on the stack
		asset_manager = &static_manager;
		REQUIRE(AssetManagerInit(asset_manager, &memory, &g_engine->shared_data));
	}

	~tests_game_assets_fixture_t()
	{
		AssetManagerClearReflected(asset_manager);
		registry_scope->~tests_subsystem_scope_t();
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_NOTES);
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_OTHER);
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_SAVED);
		TestsRemoveDirectory((char*)TESTS_GAME_ASSETS_ROOT);
		TestsUseRealGameModuleData(); // the game's, as every other test expects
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
		return &asset->notes[idx];
	}
};

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "a game's class of asset: a row like the engine's, after them, its lists in its reflection")
{
	asset_type_desc_t *notes = GameModuleDataFindAssetType(TESTS_GAME_ASSET_TYPE);
	REQUIRE(notes != nullptr);
	CHECK(notes->asset_type == TESTS_GAME_ASSET_TYPE);
	CHECK(TestsText(notes->file_name) == "Notes");
	CHECK(TestsText(notes->name) == "Notes");
	CHECK(notes->defaults == nullptr);
	CHECK(AssetTypeDesc(TESTS_GAME_ASSET_TYPE) == notes);
	CHECK(AssetTypeDesc(TESTS_GAME_ASSET_TYPE + 1) == nullptr);
	CHECK(GameModuleDataAssetTypeCount() == 1);
	CHECK(GameModuleDataAssetTypeAt(0) == notes);

	// Every class: the engine's (without None), then the game's.
	REQUIRE(AssetTypeCount() == (AssetType_Num - 1) + 1);
	CHECK(AssetTypeAt(0) == AssetTypeDesc(AssetType_Actor));
	CHECK(AssetTypeAt(AssetType_Num - 1) == notes);

	// Its struct and its lists: the reflection's, nothing said again.
	type_definition *type = SerializerFindType(notes->meta_type);
	REQUIRE(type != nullptr);
	CHECK(type->size == sizeof(tests_notes_asset_t));
	CHECK(type->members[2].flags == (MemberFlag_IsPointer | MemberFlag_HasCount));
	CHECK(type->members[2].count_offset == OFFSET_OF(tests_notes_asset_t, note_count));
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "a class's default values are copied, with their lists empty: a list's memory would be the DLL's")
{
	tests_note_t dll_notes[3] = {};
	tests_notes_asset_t defaults = {};
	defaults.level = 4;
	defaults.notes = dll_notes;
	defaults.note_count = 3;
	tests_game_asset_types_t with_defaults;
	with_defaults.game_types[0].defaults = &defaults;
	REQUIRE(with_defaults.Use());

	asset_type_desc_t *notes = GameModuleDataFindAssetType(TESTS_GAME_ASSET_TYPE);
	REQUIRE(notes != nullptr);
	REQUIRE(notes->defaults != nullptr);
	CHECK(notes->defaults != (void*)&defaults); // copied
	tests_notes_asset_t *copied = (tests_notes_asset_t*)notes->defaults;
	CHECK(copied->level == 4);
	CHECK(copied->notes == nullptr);
	CHECK(copied->note_count == 0);
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "classes of asset that are not valid are refused")
{
	tests_game_asset_types_t bad;
	SUBCASE("a number below the game's")
	{
		bad.game_types[0].id = AssetType_Widget;
	}
	SUBCASE("a number past the game's")
	{
		bad.game_types[0].id = GAME_TYPE_FIRST + GAME_TYPES_MAX;
	}
	SUBCASE("two with the same number")
	{
		bad.game_types[1].id = bad.game_types[0].id;
		bad.types_of_game.type_count = 2;
	}
	SUBCASE("a component with the number of a class")
	{
		u32 defaults = 0;
		bad.game_types[1] = { GameTypeKind_Component, TESTS_GAME_ASSET_TYPE, (char*)"Tagged", TestsGameMeta_tag, &defaults };
		bad.types_of_game.type_count = 2;
	}
	SUBCASE("two with the same name")
	{
		bad.game_types[1].name = (char*)"Notes";
		bad.types_of_game.type_count = 2;
	}
	SUBCASE("the name of one of the engine's classes")
	{
		bad.game_types[0].name = (char*)"Widget";
	}
	SUBCASE("the name of one of the engine's components")
	{
		bad.game_types[0].name = (char*)"Mesh";
	}
	SUBCASE("a struct that is not one")
	{
		bad.game_types[0].meta_type = TestsGameMeta_u32;
	}
	SUBCASE("a kind the engine does not know")
	{
		bad.game_types[0].kind = GameTypeKind_Num;
	}
	CHECK_FALSE(GameModuleDataRead(&bad.types_of_game, (char*)"tests"));
	CHECK(GameModuleDataFindAssetType(TESTS_GAME_ASSET_TYPE) != nullptr); // the ones in use stay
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
	REQUIRE(AssetFileLoadReflected(&scratch, (char*)TESTS_GAME_ASSET_NOTES, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &arena,
	                               error, &warnings));
	CHECK(asset.level == 3);
	CHECK(TestsText(NameText(asset.widget.path)) == "../data/widgets/w.asset");
	REQUIRE(asset.note_count == 2);
	CHECK(TestsText(NameText(Note(&asset, 0)->text)) == "first");
	CHECK(Note(&asset, 0)->count == 1);
	CHECK(TestsText(NameText(Note(&asset, 1)->text)) == "second");
	CHECK(Note(&asset, 1)->count == 2);
	REQUIRE(asset.tag_count == 1);
	CHECK(asset.tags[0].value == 7);
	CHECK(arena.used == 2 * sizeof(tests_note_t) + sizeof(tests_tag_t)); // exactly what the file has
	CHECK(warnings == 1); // mystery

	SUBCASE("written back and read again: the same")
	{
		REQUIRE(AssetFileSaveReflected(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TESTS_GAME_ASSET_TYPE, &asset));
		buffer_t text = {};
		REQUIRE(SerializerDiskRead(&scratch, (char*)TESTS_GAME_ASSET_SAVED, &text));
		CHECK(TestsText((char*)text.data, (u32)text.size) ==
		      "version 1\n"
		      "asset Notes\n"
		      "{\n"
		      "\twidget \"../data/widgets/w.asset\"\n"
		      "\tlevel 3\n"
		      "\tnotes\n"
		      "\t{\n"
		      "\t\t{\n"
		      "\t\t\ttext \"first\"\n"
		      "\t\t\tcount 1\n"
		      "\t\t}\n"
		      "\t\t{\n"
		      "\t\t\ttext \"second\"\n"
		      "\t\t\tcount 2\n"
		      "\t\t}\n"
		      "\t}\n"
		      "\ttags\n"
		      "\t{\n"
		      "\t\t{ value 7 }\n"
		      "\t}\n"
		      "}\n");
		tests_notes_asset_t again;
		REQUIRE(AssetFileLoadReflected(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &again, &arena,
		                               error, &warnings));
		CHECK(warnings == 0);
		CHECK(again.level == asset.level);
		CHECK(NameEquals(again.widget.path, asset.widget.path));
		REQUIRE(again.note_count == asset.note_count);
		CHECK(NameEquals(Note(&again, 1)->text, Note(&asset, 1)->text));
		CHECK(Note(&again, 1)->count == 2);
		REQUIRE(again.tag_count == asset.tag_count);
		CHECK(again.tags[0].value == 7);
	}
	SUBCASE("an asset of another class is not read as this one, and the arena gets back what it took")
	{
		u64 used = arena.used;
		CHECK_FALSE(AssetFileLoadReflected(&scratch, (char*)TESTS_GAME_ASSET_OTHER, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset,
		                                   &arena, error));
		CHECK(arena.used == used);
	}
	SUBCASE("lists that do not fit in the arena: an error, nothing taken")
	{
		arena_t small = {};
		small.data = memory;
		small.size = sizeof(tests_note_t);
		CHECK_FALSE(AssetFileLoadReflected(&scratch, (char*)TESTS_GAME_ASSET_NOTES, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset,
		                                   &small, error));
		CHECK(small.used == 0);
	}
	SUBCASE("no lists: empty")
	{
		Write(TESTS_GAME_ASSET_SAVED, "version 1 asset Notes { level 1 }");
		REQUIRE(AssetFileLoadReflected(&scratch, (char*)TESTS_GAME_ASSET_SAVED, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &asset, &arena,
		                               error));
		CHECK(asset.note_count == 0);
		CHECK(asset.notes == nullptr);
		CHECK(NameIsNone(asset.widget.path));
	}
}

TEST_CASE_FIXTURE(tests_game_assets_fixture_t, "AssetManagerGet: of the class asked for, read once and kept by path, read again when it changes")
{
	tests_notes_asset_t *asset = (tests_notes_asset_t*)AssetManagerGet(asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES),
	                                                                TESTS_GAME_ASSET_TYPE);
	REQUIRE(asset != nullptr);
	CHECK(asset->level == 3);
	CHECK(asset->note_count == 2);
	CHECK(AssetManagerGet(asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), TESTS_GAME_ASSET_TYPE) == asset); // kept

	CHECK(AssetManagerGet(asset_manager, Soft((char*)TESTS_GAME_ASSET_OTHER), TESTS_GAME_ASSET_TYPE) == nullptr); // another class
	CHECK(AssetManagerGet(asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), AssetType_Widget) == nullptr);    // not what it is
	CHECK(AssetManagerGet(asset_manager, SOFT_ASSET_NONE, TESTS_GAME_ASSET_TYPE) == nullptr);

	SUBCASE("its file changes: read again in the same place")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level 9 notes { { text \"only\" } } }");
		asset_manager->reflected[0].write_time = 0; // whatever the clock of the file system says
		AssetManagerUpdate(asset_manager, REFLECTED_ASSET_RELOAD_SECONDS);
		CHECK(asset->level == 9);
		REQUIRE(asset->note_count == 1);
		CHECK(TestsText(NameText(Note(asset, 0)->text)) == "only");
		CHECK(asset->tag_count == 0);
	}
	SUBCASE("its file breaks: empty, in the same place")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level");
		asset_manager->reflected[0].write_time = 0;
		AssetManagerUpdate(asset_manager, REFLECTED_ASSET_RELOAD_SECONDS);
		CHECK(asset->level == 0);
		CHECK(asset->note_count == 0);
		CHECK(AssetManagerGet(asset_manager, Soft((char*)TESTS_GAME_ASSET_NOTES), TESTS_GAME_ASSET_TYPE) == asset);
	}
	SUBCASE("not before its time")
	{
		Write(TESTS_GAME_ASSET_NOTES, "version 1 asset Notes { level 9 }");
		asset_manager->reflected[0].write_time = 0;
		AssetManagerUpdate(asset_manager, REFLECTED_ASSET_RELOAD_SECONDS * 0.5f);
		CHECK(asset->level == 3);
	}
	SUBCASE("the game stops: every slot free")
	{
		AssetManagerClearReflected(asset_manager);
		CHECK(NameIsNone(asset_manager->reflected[0].path));
	}
}

TEST_CASE("GameModuleReadTypes: only the types of a game, in use; the library is not held")
{
	TestsInitEngineMemory();
	CHECK(GameModuleReadTypes((char*)TESTS_LIBRARY("test_game_components")));
	CHECK(ComponentFindTypeByName((char*)"Stats", 5) != nullptr);
	CHECK_FALSE(GameModuleReadTypes((char*)TESTS_LIBRARY("no_such_game")));
	char copy[GAME_PATH_MAX];
	text_format(copy, sizeof(copy), (char*)"%sgame_module_data_%u" PLATFORM_LIBRARY_EXTENSION, LoadedDir(), PlatformProcessId());
	CHECK_FALSE(PlatformFileExists(copy)); // its copy, let go of and deleted
	TestsUseRealGameModuleData();
}

TEST_SUITE_END();
