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

TEST_CASE_FIXTURE(tests_text_import_t, "one made from a text gets its name there, and a copy of it is made by hand")
{
	REQUIRE(Import());
	name_t hello = NameFromText(TestsLevelStrings(), (char*)TESTS_TEXT_IMPORT_HELLO);
	asset_files_renamed_t renamed;
	CHECK_FALSE(AssetFilesRename(TestsTextArena(), TestsSharedData(), (char*)TESTS_TEXT_IMPORT_ROOT, hello, (char*)"other", &renamed));
	CHECK(TestsText(renamed.reason) == "its name is the one it has in bar.txt: change it there");
	char *reason = 0;
	name_t copy = AssetFilesDuplicate(TestsSharedData(), hello, &reason);
	REQUIRE_FALSE(NameIsNone(copy));
	CHECK(NameIsNone(Read(NameText(copy))->source));
	CHECK_EQ(DialogLineCount(&dialog), 2u);
	PlatformDeleteFile(NameText(copy));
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

//// The assets, against the text they come from

struct tests_text_import_line_t
{
	const char *speaker;
	const char *text;
};

/** The .asset on disk is this dialog and nothing else: its text, who speaks in it with their colours, and every line in its order. */
internal_f void
TestsTextImportCheckAsset(dialog_asset_t *dialog, const char *source, dialog_speaker_t *speakers, u32 speaker_count, const tests_text_import_line_t *lines,
                          u32 line_count)
{
	CHECK(TestsText(NameText(dialog->source)) == source);
	CHECK(NameIsNone(dialog->widget.path));
	for(u32 idx = 0;
		idx < ArrayCount(dialog->speakers);
		++idx)
	{
		CAPTURE(idx);
		dialog_speaker_t none = {};
		dialog_speaker_t *expected = (idx < speaker_count) ? &speakers[idx] : &none;
		CHECK(NameEquals(dialog->speakers[idx].name, expected->name));
		CHECK_EQ(dialog->speakers[idx].color.r, expected->color.r);
		CHECK_EQ(dialog->speakers[idx].color.g, expected->color.g);
		CHECK_EQ(dialog->speakers[idx].color.b, expected->color.b);
		CHECK_EQ(dialog->speakers[idx].color.a, expected->color.a);
	}
	CHECK_EQ(DialogLineCount(dialog), line_count);
	for(u32 idx = 0;
		idx < line_count;
		++idx)
	{
		CAPTURE(idx);
		CHECK(cstr_compare(NameText(dialog->lines[idx].speaker), (char*)lines[idx].speaker));
		CHECK(cstr_compare(NameText(dialog->lines[idx].text), (char*)lines[idx].text));
	}
}

/** How many assets of the texts of this folder, and of the ones inside it, do not say what their text says (or are not there). checked: the ones looked at, added. A text with
 * none of its assets made is a draft, not imported yet: it is not looked at. */
internal_f u32
TestsTextImportCountStaleIn(char *folder, u32 *checked)
{
	u32 stale = 0;
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	REQUIRE(PlatformListDirectory(temp_arena, folder, &list));
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		if(list.entries[idx].b_directory)
		{
			char inside[PLATFORM_MAX_PATH];
			text_format(inside, sizeof(inside), "%s%s/", folder, list.entries[idx].name);
			stale += TestsTextImportCountStaleIn(inside, checked);
			continue;
		}
		if(!AssetsHasExtension(list.entries[idx].name, (char*)".txt"))
		{
			continue;
		}

		// What the text says now.
		char source[PLATFORM_MAX_PATH];
		text_format(source, sizeof(source), "%s%s", folder, list.entries[idx].name);
		buffer_t text = {};
		REQUIRE(PlatformReadFile(temp_arena, source, &text));
		text_import_t import = {};
		import.asset_type = GameType_Dialog;
		import.arena = temp_arena;
		import.text = (char*)text.data;
		import.size = (u32)text.size;
		REQUIRE_MESSAGE(GameImportText_Generated(TestsSharedData(), &import), source << ", line " << import.error_line << ": " << import.error);

		// The files, byte by byte.
		u32 there = 0;
		u32 different = 0;
		for(u32 said = 0;
			said < import.count;
			++said)
		{
			char path[PLATFORM_MAX_PATH];
			text_format(path, sizeof(path), "%s%s" ASSET_FILE_EXTENSION, folder, NameText(import.assets[said].name));
			*AssetFileTextSource(GameType_Dialog, import.assets[said].data) = NameFromText(TestsLevelStrings(), source);
			buffer_t expected = {};
			REQUIRE(AssetFileWriteText(temp_arena, GameType_Dialog, import.assets[said].data, &expected));
			buffer_t file = {};
			b32 b_there = PlatformFileExists(path) && PlatformReadFile(temp_arena, path, &file);
			there += b_there ? 1 : 0;
			if(!b_there || !(TestsText(file) == TestsText(expected)))
			{
				MESSAGE(path << " does not say what " << source << " says: press Import");
				++different;
			}
		}
		if(there > 0)
		{
			*checked += import.count;
			stale += different;
		}
	}
	return stale;
}

/** The same, of root/dialogs/, from none. */
internal_f u32
TestsTextImportCountStale(char *root, u32 *checked)
{
	*checked = 0;
	char folder[PLATFORM_MAX_PATH];
	text_format(folder, sizeof(folder), "%sdialogs/", root);
	return TestsTextImportCountStaleIn(folder, checked);
}

TEST_CASE_FIXTURE(tests_text_import_t, "the example, imported: each .asset has all that its part of the text says, and nothing else")
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t example = {};
	REQUIRE(PlatformReadFile(temp_arena, (char*)"../source/game/examples/dialogs.txt", &example));
	REQUIRE(SerializerDiskWrite((char*)TESTS_TEXT_IMPORT_BAR, example));
	const char *paths[] = { TESTS_TEXT_IMPORT_FOLDER "example_bar_rook.asset", TESTS_TEXT_IMPORT_FOLDER "example_bar_rook_after.asset" };
	b32 b_imported = Import();
	dialog_asset_t dialogs[2] = {};
	string_t after_file = TestsReadWholeFile(paths[1]);
	u32 types[2] = {};
	for(u32 idx = 0;
		idx < ArrayCount(paths);
		++idx)
	{
		// Read as the game reads them; gone before anything is checked, or the folder would stay.
		char error[SERIALIZER_ERROR_MAX];
		asset_t *asset = AssetRegistryFind(asset_registry, NameFromText(TestsLevelStrings(), (char*)paths[idx]));
		types[idx] = asset ? asset->type : 0;
		b_imported = b_imported && AssetFileLoadReflected(TestsSharedData(), (char*)paths[idx], GameType_Dialog, &dialogs[idx], error);
		PlatformDeleteFile((char*)paths[idx]);
	}
	REQUIRE_MESSAGE(b_imported, result.error);
	CHECK_EQ(result.asset_count, 2u);
	CHECK_EQ(types[0], (u32)GameType_Dialog);
	CHECK_EQ(types[1], (u32)GameType_Dialog);

	dialog_speaker_t speakers[] =
	{
		{ NameFromText(TestsLevelStrings(), (char*)"Rook"), { 1.0f, 176.0f / 255.0f, 64.0f / 255.0f, 1.0f } },
		{ NameFromText(TestsLevelStrings(), (char*)"Kira"), { 1.0f, 115.0f / 255.0f, 191.0f / 255.0f, 1.0f } },
	};
	static const tests_text_import_line_t k_lines[] =
	{
		{ "Rook", "You again." },
		{ "Kira", "I pay my debts." },
		{ "Rook", "Sure you do. And one day the rain of this block is going to fall up." },
		{ "Kira", "Then I will need a taller hat." },
	};
	static const tests_text_import_line_t k_after[] = { { "Rook", "Drink something or leave." } };
	TestsTextImportCheckAsset(&dialogs[0], TESTS_TEXT_IMPORT_BAR, speakers, 2, k_lines, ArrayCount(k_lines));
	TestsTextImportCheckAsset(&dialogs[1], TESTS_TEXT_IMPORT_BAR, speakers, 1, k_after, ArrayCount(k_after));

	// The file itself, whole.
	CHECK(after_file == "version 1\nasset Dialog\n{\n\tsource \"" TESTS_TEXT_IMPORT_BAR "\"\n\twidget \"\"\n\tspeakers\n\t{\n\t\t{\n\t\t\tname \"Rook\"\n"
	                    "\t\t\tcolor { r 1 g 0.6901961 b 0.2509804 a 1 }\n\t\t}\n\t}\n\tlines\n\t{\n\t\t{\n\t\t\tspeaker \"Rook\"\n"
	                    "\t\t\ttext \"Drink something or leave.\"\n\t\t}\n\t}\n}\n");
}

TEST_CASE_FIXTURE(tests_text_import_t, "letters that a file could break come back the same from the .asset: quotes, bars, braces, accents, the longest line")
{
	char longest[256];
	bytes_set(longest, 'x', 255);
	longest[255] = 0;
	string_t text = TestsFormat("Mu\xC3\xB1oz = #000000\n== hello\nMu\xC3\xB1oz: \"C:\\new\\table\" { lines } # 100%% \\\" == x: y\nMu\xC3\xB1oz: \xC2\xBFQu\xC3\xA9?\nMu\xC3\xB1oz: %s\n", longest);
	TestsWriteTextFile(TESTS_TEXT_IMPORT_BAR, text.to_cstr());
	REQUIRE_MESSAGE(Import(), result.error);
	dialog_speaker_t speaker = { NameFromText(TestsLevelStrings(), (char*)"Mu\xC3\xB1oz"), { 0.0f, 0.0f, 0.0f, 1.0f } };
	tests_text_import_line_t lines[] =
	{
		{ "Mu\xC3\xB1oz", "\"C:\\new\\table\" { lines } # 100% \\\" == x: y" },
		{ "Mu\xC3\xB1oz", "\xC2\xBFQu\xC3\xA9?" },
		{ "Mu\xC3\xB1oz", longest },
	};
	TestsTextImportCheckAsset(Read(TESTS_TEXT_IMPORT_HELLO), TESTS_TEXT_IMPORT_BAR, &speaker, 1, lines, ArrayCount(lines));

	// And imported again they are the same file.
	REQUIRE(Import());
	CHECK_EQ(result.written_count, 0u);
}

TEST_CASE_FIXTURE(tests_text_import_t, "the imported dialogs of the project say what their texts say; one that does not is found")
{
	// Here first, that it does find them: a draft is not looked at, one imported is right, one changed by hand or taken away is not.
	u32 checked = 0;
	CHECK_EQ(TestsTextImportCountStale((char*)TESTS_TEXT_IMPORT_ROOT, &checked), 0u);
	CHECK_EQ(checked, 0u);
	REQUIRE(Import());
	CHECK_EQ(TestsTextImportCountStale((char*)TESTS_TEXT_IMPORT_ROOT, &checked), 0u);
	CHECK_EQ(checked, 2u);
	Read(TESTS_TEXT_IMPORT_BYE);
	dialog.lines[0].text = NameFromText(TestsLevelStrings(), (char*)"By hand.");
	REQUIRE(AssetFileSaveReflected((char*)TESTS_TEXT_IMPORT_BYE, GameType_Dialog, &dialog));
	CHECK_EQ(TestsTextImportCountStale((char*)TESTS_TEXT_IMPORT_ROOT, &checked), 1u);
	PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_BYE);
	CHECK_EQ(TestsTextImportCountStale((char*)TESTS_TEXT_IMPORT_ROOT, &checked), 1u);

	// The project's.
	CHECK_EQ(TestsTextImportCountStale((char*)"../data/", &checked), 0u);
	u32 examples = 0;
	CHECK_EQ(TestsTextImportCountStale((char*)"../data/examples/", &examples), 0u);
	CHECK(examples >= 10);
	CHECK(checked + examples >= 50); // they were looked at
}

TEST_CASE_FIXTURE(tests_text_import_t, "a text in a folder of dialogs that is inside another one, as the examples: imported there; in a folder called otherwise, not")
{
	const char *folders[] = { TESTS_TEXT_IMPORT_ROOT "examples/", TESTS_TEXT_IMPORT_ROOT "examples/dialogs/", TESTS_TEXT_IMPORT_ROOT "examples/notes/" };
	const char *texts[] = { TESTS_TEXT_IMPORT_ROOT "examples/dialogs/one.txt", TESTS_TEXT_IMPORT_ROOT "examples/notes/two.txt" };
	const char *assets[] = { TESTS_TEXT_IMPORT_ROOT "examples/dialogs/one.asset", TESTS_TEXT_IMPORT_ROOT "examples/notes/two.asset" };
	for(u32 idx = 0;
		idx < ArrayCount(folders);
		++idx)
	{
		PlatformCreateDirectory((char*)folders[idx]);
	}
	TestsWriteTextFile((char*)texts[0], (char*)"Zed = #FFFFFF\n== one\nZed: Here.\n");
	TestsWriteTextFile((char*)texts[1], (char*)"Zed = #FFFFFF\n== two\nZed: Not here.\n");
	b32 b_imported = Import();
	b32 b_there[] = { PlatformFileExists((char*)assets[0]), PlatformFileExists((char*)assets[1]) };

	// Gone before anything is checked, or the folders would stay.
	for(u32 idx = 0;
		idx < ArrayCount(texts);
		++idx)
	{
		PlatformDeleteFile((char*)texts[idx]);
		PlatformDeleteFile((char*)assets[idx]);
	}
	TestsRemoveDirectory((char*)folders[1]);
	TestsRemoveDirectory((char*)folders[2]);
	TestsRemoveDirectory((char*)folders[0]);
	CHECK(b_imported);
	CHECK(b_there[0]);
	CHECK_FALSE(b_there[1]);
}

TEST_CASE_FIXTURE(tests_text_import_t, "a text in a folder inside: its dialogs go next to it, and it is read again by itself too")
{
	const char *folder = TESTS_TEXT_IMPORT_FOLDER "block/";
	const char *text = TESTS_TEXT_IMPORT_FOLDER "block/plaza.txt";
	const char *asset = TESTS_TEXT_IMPORT_FOLDER "block/hello.asset";
	PlatformCreateDirectory((char*)folder);
	TestsWriteTextFile((char*)text, (char*)"Zed = #FFFFFF\n== hello\nZed: Inside.\n");
	b32 b_imported = Import(); // bar.txt has a hello too: another folder, another file
	u32 written = result.written_count;
	b32 b_there = PlatformFileExists((char*)asset);
	dialog_asset_t first = {};
	dialog_asset_t second = {};
	char error[SERIALIZER_ERROR_MAX];
	b32 b_read = b_there && AssetFileLoadReflected(TestsSharedData(), (char*)asset, GameType_Dialog, &first, error);
	Write(text, "Zed = #FFFFFF\n== hello\nZed: Changed.\n");
	Import(true);
	b_read = b_read && AssetFileLoadReflected(TestsSharedData(), (char*)asset, GameType_Dialog, &second, error);
	PlatformDeleteFile((char*)text);
	PlatformDeleteFile((char*)asset);
	TestsRemoveDirectory((char*)folder);

	REQUIRE(b_imported);
	CHECK_EQ(written, 3u);
	REQUIRE(b_read);
	CHECK(TestsText(NameText(first.source)) == text);
	CHECK(TestsText(NameText(first.lines[0].text)) == "Inside.");
	CHECK(TestsText(NameText(second.lines[0].text)) == "Changed.");
	CHECK(TestsText(NameText(Read(TESTS_TEXT_IMPORT_HELLO)->lines[0].text)) == "Hi.");
}

#define TESTS_TEXT_IMPORT_SAID_FOLDER TESTS_DIALOG_ROOT "/dialogs/"
#define TESTS_TEXT_IMPORT_SAID_TEXT   TESTS_TEXT_IMPORT_SAID_FOLDER "bar.txt"
#define TESTS_TEXT_IMPORT_SAID_ASSET  TESTS_TEXT_IMPORT_SAID_FOLDER "hello.asset"

/* The dialog player of test_dialog.cpp, with a text imported in its folder. */
struct tests_text_import_said_t : tests_dialog_t
{
	tests_text_import_said_t()
	{
		PlatformCreateDirectory((char*)TESTS_TEXT_IMPORT_SAID_FOLDER);
		TestsWriteTextFile(TESTS_TEXT_IMPORT_SAID_TEXT, (char*)"Kira = #FF0000\nRook = #0000FF\n== hello\nKira: Hi.\nRook: You again.\n");
	}

	~tests_text_import_said_t()
	{
		PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_SAID_TEXT);
		PlatformDeleteFile((char*)TESTS_TEXT_IMPORT_SAID_ASSET);
		TestsRemoveDirectory((char*)TESTS_TEXT_IMPORT_SAID_FOLDER);
	}
};

TEST_CASE_FIXTURE(tests_text_import_said_t, "from the text to the screen: an imported dialog is said in the game, each one with their colour, to its end")
{
	static editor_text_import_t text_import;
	text_import = {};
	editor_text_import_result_t result;
	EditorTextImport(&text_import, &g_engine->shared_data, (char*)TESTS_DIALOG_ROOT "/", GameImportText_Generated, false, &result);
	REQUIRE_MESSAGE(result.failed_count == 0, result.error);
	REQUIRE(AssetRegistryScan(TestsDialogRegistry(), (char*)TESTS_DIALOG_ROOT, TestsSharedData()));

	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_TEXT_IMPORT_SAID_ASSET)));
	Frame(false, 10.0f);
	CHECK(Shown(TestsDialogBox_Speaker) == "Kira");
	CHECK(Box(TestsDialogBox_Speaker)->text_color == UI_COLOR(255, 0, 0, 255));
	CHECK(Shown(TestsDialogBox_Text) == "Hi.");
	Frame(true);
	Frame(false, 10.0f);
	CHECK(Shown(TestsDialogBox_Speaker) == "Rook");
	CHECK(Box(TestsDialogBox_Speaker)->text_color == UI_COLOR(0, 0, 255, 255));
	CHECK(Shown(TestsDialogBox_Text) == "You again.");
	Frame(true);
	CHECK_FALSE(DialogIsActive(&dialog_player));
}

TEST_SUITE_END();

#endif // WITH_EDITOR
