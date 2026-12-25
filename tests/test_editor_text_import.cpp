/* editor_text_import.h: the dialogs of the .txt of a folder, with the game's own code reading them (DialogImportText): what is written and what is
 * never touched, one that changes by itself, and how the Data Asset Inspector shows one. No GPU. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("editor_text_import");

#define TESTS_TEXT_IMPORT_ROOT   "engine_tests_text_import.tmp/"
#define TESTS_TEXT_IMPORT_FOLDER TESTS_TEXT_IMPORT_ROOT "dialogs/"
#define TESTS_TEXT_IMPORT_BAR    TESTS_TEXT_IMPORT_FOLDER "bar.txt"
#define TESTS_TEXT_IMPORT_OTHER  TESTS_TEXT_IMPORT_FOLDER "other.txt"
#define TESTS_TEXT_IMPORT_HELLO  TESTS_TEXT_IMPORT_FOLDER "hello.asset"
#define TESTS_TEXT_IMPORT_BYE    TESTS_TEXT_IMPORT_FOLDER "bye.asset"
#define TESTS_TEXT_IMPORT_HAND   TESTS_TEXT_IMPORT_FOLDER "hand.asset"

#define TESTS_TEXT_IMPORT_TEXT "Kira = #FF73BF\nRook = #FFB040\n== hello\nKira: Hi.\nRook: \"You\" again.\n== bye\nKira: Bye.\n"

struct tests_text_import_t
{
	asset_registry_t *asset_registry;
	tests_subsystem_scope_t *registry_scope;
	editor_text_import_t text_import;
	editor_text_import_result_t result;
	dialog_asset_t dialog; // the last one read (Read)

	tests_text_import_t()
	{
		TestsInitEngineMemory();
		REQUIRE(TestsUseRealGameModuleData());
		DeleteFiles();
		PlatformCreateDirectory((char*)TESTS_TEXT_IMPORT_ROOT);
		PlatformCreateDirectory((char*)TESTS_TEXT_IMPORT_FOLDER);
		TestsWriteTextFile(TESTS_TEXT_IMPORT_BAR, (char*)TESTS_TEXT_IMPORT_TEXT);
		TestsWriteTextFile(TESTS_TEXT_IMPORT_HAND, (char*)"version 1 asset Dialog { lines { { speaker \"\" text \"Mine.\" } } }");
		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);
		text_import = {};
		result = {};
		Scan();
	}

	~tests_text_import_t()
	{
		registry_scope->~tests_subsystem_scope_t();
		DeleteFiles();
	}

	void DeleteFiles()
	{
		const char *files[] = { TESTS_TEXT_IMPORT_BAR, TESTS_TEXT_IMPORT_OTHER, TESTS_TEXT_IMPORT_HELLO, TESTS_TEXT_IMPORT_BYE, TESTS_TEXT_IMPORT_HAND };
		for(u32 idx = 0;
			idx < ArrayCount(files);
			++idx)
		{
			PlatformDeleteFile((char*)files[idx]);
		}
		TestsRemoveDirectory((char*)TESTS_TEXT_IMPORT_FOLDER);
		TestsRemoveDirectory((char*)TESTS_TEXT_IMPORT_ROOT);
	}

	void Scan()
	{
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_TEXT_IMPORT_ROOT, TestsSharedData()));
	}

	/** As the editor does it. True if nothing is wrong. */
	b32 Import(b32 b_changed_only = false)
	{
		EditorTextImport(&text_import, TestsSharedData(), (char*)TESTS_TEXT_IMPORT_ROOT, GameImportText_Generated, b_changed_only, &result);
		Scan();
		return result.failed_count == 0;
	}

	/** The text written again: its date is another one, even if the disk's clock did not move. */
	void Write(const char *path, const char *text)
	{
		TestsWriteTextFile((char*)path, (char*)text);
		for(u32 idx = 0;
			idx < text_import.file_count;
			++idx)
		{
			text_import.files[idx].write_time -= cstr_compare(NameText(text_import.files[idx].path), (char*)path) ? 1 : 0;
		}
	}

	dialog_asset_t *Read(const char *path)
	{
		char error[SERIALIZER_ERROR_MAX];
		REQUIRE_MESSAGE(AssetFileLoadReflected(TestsSharedData(), (char*)path, GameType_Dialog, &dialog, error), error);
		return &dialog;
	}
};

TEST_CASE_FIXTURE(tests_text_import_t, "a text to its dialogs: each one in its file, with the text it comes from; the same text again writes nothing")
{
	REQUIRE_MESSAGE(Import(), result.error);
	CHECK_EQ(result.text_count, 1u);
	CHECK_EQ(result.asset_count, 2u);
	CHECK_EQ(result.written_count, 2u);
	CHECK_EQ(asset_registry->count, 3u); // and the one made by hand; the text is no asset
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->source)) == TESTS_TEXT_IMPORT_BAR);
	CHECK_EQ(DialogLineCount(&dialog), 2u);
	CHECK(TestsText(NameText(dialog.lines[1].text)) == "\"You\" again.");
	CHECK(TestsText(NameText(dialog.speakers[1].name)) == "Rook");

	REQUIRE(Import());
	CHECK_EQ(result.asset_count, 2u);
	CHECK_EQ(result.written_count, 0u);

	// One line changes: only its dialog is written.
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\nRook = #FFB040\n== hello\nKira: Hi.\nRook: \"You\" again.\n== bye\nKira: So long.\n");
	REQUIRE(Import());
	CHECK_EQ(result.written_count, 1u);
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_BYE)->lines[0].text)) == "So long.");
}

TEST_CASE_FIXTURE(tests_text_import_t, "never over a dialog made by hand or of another text; with anything wrong nothing is written, and it says where")
{
	string_t hand = TestsReadWholeFile(TESTS_TEXT_IMPORT_HAND);
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: Hi.\n== hand\nKira: Yours.\n");
	CHECK_FALSE(Import());
	CHECK(TestsContains(result.error, (char*)"bar.txt, line 4: there is a hand already, made in the editor"));
	CHECK(TestsReadWholeFile(TESTS_TEXT_IMPORT_HAND) == hand);
	CHECK_FALSE(PlatformFileExists((char*)TESTS_TEXT_IMPORT_HELLO)); // all of it or nothing

	// Of another text.
	Write(TESTS_TEXT_IMPORT_BAR, TESTS_TEXT_IMPORT_TEXT);
	REQUIRE(Import());
	Write(TESTS_TEXT_IMPORT_OTHER, "Zed = #FFFFFF\n== hello\nZed: Me.\n");
	CHECK_FALSE(Import());
	CHECK_EQ(result.failed_count, 1u);
	CHECK_EQ(result.asset_count, 2u); // the good one is still imported
	CHECK(TestsContains(result.error, (char*)"other.txt, line 2: there is a hello already, from bar.txt"));
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->lines[0].speaker)) == "Kira");

	// A line wrong in the text: what the game says, with its line.
	PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_OTHER);
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: Changed.\nKria: Hi.\n");
	CHECK_FALSE(Import());
	CHECK(TestsContains(result.error, (char*)"bar.txt, line 4: Kria is not at the top"));
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->lines[0].text)) == "Hi.");
}

TEST_CASE_FIXTURE(tests_text_import_t, "a dialog that the text no longer has stays, and it is said; so are the letters that are not drawn")
{
	REQUIRE(Import());
	CHECK_FALSE(result.warning[0]);
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: Hi.\n");
	REQUIRE(Import());
	CHECK(PlatformFileExists((char*)TESTS_TEXT_IMPORT_BYE));
	CHECK(TestsContains(result.warning, (char*)"bar.txt: it no longer has bye.asset"));

	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: Hi.\n== bye\nKira: Adi\xC3\xB3s.\n");
	REQUIRE(Import());
	CHECK(TestsContains(result.warning, (char*)"bar.txt, line 5: it has letters"));
}

TEST_CASE_FIXTURE(tests_text_import_t, "by itself: only a text that was imported before, when it changes; a wrong one is said once")
{
	// Not imported yet: somebody may be in the middle of writing it.
	REQUIRE(Import(true));
	CHECK_EQ(result.text_count, 0u);
	Write(TESTS_TEXT_IMPORT_BAR, TESTS_TEXT_IMPORT_TEXT);
	REQUIRE(Import(true));
	CHECK_EQ(result.text_count, 0u);
	CHECK_FALSE(PlatformFileExists((char*)TESTS_TEXT_IMPORT_HELLO));

	REQUIRE(Import());
	REQUIRE(Import(true));
	CHECK_EQ(result.text_count, 0u);
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: New.\n== bye\nKira: Bye.\n");
	REQUIRE(Import(true));
	CHECK_EQ(result.written_count, 1u); // bye says the same
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->lines[0].text)) == "New.");

	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira:\n");
	CHECK_FALSE(Import(true));
	CHECK(Import(true));
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->lines[0].text)) == "New.");

	// Changed while the editor was closed: the first look sees it.
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\n== hello\nKira: Newer.\n");
	text_import = {};
	REQUIRE(Import(true));
	CHECK_EQ(result.written_count, 1u);
}

TEST_CASE_FIXTURE(tests_text_import_t, "without texts, without the folder, or without a game that reads them: nothing, and it says so")
{
	// GameModuleImportText without a game.
	text_import_t import = {};
	import.asset_type = GameType_Dialog;
	static game_module_t no_game;
	no_game = {};
	{
		tests_subsystem_scope_t scope(Subsystem_GameModule, &no_game);
		CHECK_FALSE(GameModuleImportText(TestsSharedData(), &import));
		CHECK(TestsContains(import.error, (char*)"there is no game"));
	}

	PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_BAR);
	REQUIRE(Import());
	CHECK_EQ(result.text_count, 0u);
	EditorTextImport(&text_import, TestsSharedData(), (char*)"engine_tests_no_such_folder/", GameImportText_Generated, false, &result);
	CHECK_EQ(result.text_count, 0u);
	CHECK_FALSE(PlatformOpenFile((char*)TESTS_TEXT_IMPORT_BAR)); // it is not there
}

TEST_CASE_FIXTURE(tests_text_import_t, "the Inspector: one from a text is only seen, is read again when it is imported, and is edited once its text is gone")
{
	REQUIRE(Import());
	static data_asset_inspector_t tool;
	static u8 *memory_data = (u8*)push_size(&g_memory.permanent, DATA_ASSET_INSPECTOR_MEMORY + 64);
	arena_t memory = {};
	memory.data = memory_data;
	memory.size = DATA_ASSET_INSPECTOR_MEMORY + 64;
	DataAssetInspectorInit(&tool, &memory, TestsSharedData(), AssetTypeDesc(GameType_Dialog));
	tests_ui_t window;
	window.input.window_width = 1600.0f;
	window.input.window_height = 900.0f;
	InputReleaseAll();
	auto frame = [&](f32 dt)
	{
		UIDrawClear(&g_tests_ui_draw);
		DataAssetInspectorUpdate(&tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, dt);
	};
	REQUIRE(DataAssetInspectorOpen(&tool, NameFromText(TestsLevelStrings(), (char*)TESTS_TEXT_IMPORT_HELLO)));
	tool.selected_list = 1; // lines, after speakers
	tool.selected_element = 1;
	frame(0.016f);
	frame(0.016f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"From bar.txt: change it there", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Open the text", true) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"\"You\" again.", false) != nullptr); // the line picked, whole
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"\"You\" again.", true) == nullptr);  // and not to be written in
	CHECK_FALSE(DataAssetInspectorSave(&tool));

	// Imported again: seen, with the same line picked.
	Write(TESTS_TEXT_IMPORT_BAR, "Kira = #FF73BF\nRook = #FFB040\n== hello\nKira: Hi.\nRook: Oh.\n== bye\nKira: Bye.\n");
	REQUIRE(Import());
	tool.write_time -= 1; // the disk's clock may not have moved
	frame(EDITOR_TEXT_IMPORT_SECONDS + 0.1f);
	CHECK(TestsText(NameText(((dialog_asset_t*)tool.working)->lines[1].text)) == "Oh.");
	CHECK_EQ(tool.selected_element, 1u);

	// Its text is gone: it is edited here, and saved it is made by hand.
	PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_BAR);
	frame(EDITOR_TEXT_IMPORT_SECONDS + 0.1f);
	frame(0.016f);
	CHECK(NameIsNone(tool.text_source));
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Open the text", true) == nullptr);
	REQUIRE(DataAssetInspectorSave(&tool));
	CHECK(NameIsNone(Read(TESTS_TEXT_IMPORT_HELLO)->source));
	InputReleaseAll();
}

TEST_SUITE_END();

#endif // WITH_EDITOR
