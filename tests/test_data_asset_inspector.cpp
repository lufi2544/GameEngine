/* data_asset_inspector.h: an asset of one of the game's classes edited with a simulated mouse and with its functions: opened, the elements
 * of its arrays added, duplicated, deleted and moved, undone, its fields drawn with the reflection (a soft asset as a dropdown of
 * every asset), saved and read back the same. The class is the Notes of test_game_assets.cpp. No GPU. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("data_asset_inspector");

#define TESTS_DATA_ASSET_INSPECTOR_ROOT  "engine_tests_data_asset_inspector.tmp"
#define TESTS_DATA_ASSET_INSPECTOR_FILE  TESTS_DATA_ASSET_INSPECTOR_ROOT "/notes.asset"
#define TESTS_DATA_ASSET_INSPECTOR_OTHER TESTS_DATA_ASSET_INSPECTOR_ROOT "/other.asset"

#define TESTS_DATA_ASSET_INSPECTOR_TEXT \
	"version 1 asset Notes { level 3 widget \"" TESTS_DATA_ASSET_INSPECTOR_ROOT "/other.asset\" " \
	"notes { { text \"first\" count 1 } { text \"second\" count 2 } } tags { { value 7 } } }"

struct tests_data_asset_inspector_t
{
	tests_game_asset_types_t types;
	tests_ui_t window;
	data_asset_inspector_t *tool;
	asset_registry_t *asset_registry;
	tests_subsystem_scope_t *registry_scope;

	tests_data_asset_inspector_t()
	{
		TestsInitEngineMemory();
		REQUIRE(types.Use());
		PlatformCreateDirectory((char*)TESTS_DATA_ASSET_INSPECTOR_ROOT);
		TestsWriteTextFile(TESTS_DATA_ASSET_INSPECTOR_FILE, TESTS_DATA_ASSET_INSPECTOR_TEXT);
		TestsWriteTextFile(TESTS_DATA_ASSET_INSPECTOR_OTHER, "version 1 asset Texture { source \"../data/a.png\" }");
		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_DATA_ASSET_INSPECTOR_ROOT, TestsSharedData()));
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);

		static data_asset_inspector_t static_tool;
		static u8 *memory_data = (u8*)push_size(&g_memory.permanent, DATA_ASSET_INSPECTOR_MEMORY + 64);
		arena_t memory = {};
		memory.data = memory_data;
		memory.size = DATA_ASSET_INSPECTOR_MEMORY + 64;
		tool = &static_tool;
		DataAssetInspectorInit(tool, &memory, TestsSharedData(), AssetTypeDesc(TESTS_GAME_ASSET_TYPE));
		window.input.window_width = 1600.0f;
		window.input.window_height = 900.0f;
		InputReleaseAll();
		InputBeginFrame();
		REQUIRE(DataAssetInspectorOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_DATA_ASSET_INSPECTOR_FILE)));
		Frame();
		Frame();
	}

	~tests_data_asset_inspector_t()
	{
		InputReleaseAll();
		InputBeginFrame();
		registry_scope->~tests_subsystem_scope_t();
		PlatformDeleteFile((char*)TESTS_DATA_ASSET_INSPECTOR_FILE);
		PlatformDeleteFile((char*)TESTS_DATA_ASSET_INSPECTOR_OTHER);
		TestsRemoveDirectory((char*)TESTS_DATA_ASSET_INSPECTOR_ROOT);
		TestsUseRealGameModuleData();
	}

	void Frame()
	{
		UIDrawClear(&g_tests_ui_draw);
		DataAssetInspectorUpdate(tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, &window.font, 0.016f);
		CHECK_FALSE(g_tests_ui_draw.b_full);
		window.input.b_left_pressed = false;
		window.input.b_left_released = false;
		window.input.text = 0;
		window.input.text_count = 0;
		window.input.b_enter_pressed = false;
		window.input.wheel = 0.0f;
		InputBeginFrame();
	}

	void Click(f32 x, f32 y)
	{
		window.MoveMouse(x, y);
		window.Press();
		Frame();
		window.Release();
		Frame();
	}

	/** The box showing this text (clickable ones only, if asked), clicked. */
	void ClickText(char *text, b32 b_clickable = true)
	{
		ui_box_t *box = TestsEditorFindUIBox(&window.ui, text, b_clickable);
		REQUIRE(box);
		Click(box->rect.x0 + 5.0f, box->rect.y0 + 4.0f);
	}

	tests_notes_asset_t *Asset()
	{
		return (tests_notes_asset_t*)tool->working;
	}

	tests_note_t *Note(u32 idx)
	{
		return (tests_note_t*)DataAssetInspectorElement(tool, 0, idx);
	}
};

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "open: its struct and its arrays, nothing to save, the arrays drawn as lists")
{
	REQUIRE(tool->asset_type_desc != nullptr);
	REQUIRE(tool->list_count == 2); // its arrays, from its reflection
	CHECK(TestsText(tool->lists[1].member->name) == "tags");
	CHECK(tool->lists[1].element_size == sizeof(tests_tag_t));
	CHECK(Asset()->level == 3);
	CHECK(DataAssetInspectorCount(tool, 0) == 2);
	CHECK(DataAssetInspectorCount(tool, 1) == 1);
	CHECK(TestsText(NameText(Note(1)->text)) == "second");
	CHECK(((tests_tag_t*)DataAssetInspectorElement(tool, 1, 0))->value == 7);
	CHECK_FALSE(DataAssetInspectorIsDirty(tool));
	CHECK(tool->selected_list == tool->list_count);

	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes (2/4)", false) != nullptr); // used / room
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   1. first", true) != nullptr); // its first name
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   1.", true) != nullptr);       // a tag has no name: its number
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "its elements: add with the mouse, pick one, duplicate, delete, up and down; undone and done again")
{
	// Add picks the first empty one: shown as new, counted once something is set in it.
	ClickText((char*)"Add to notes");
	CHECK(DataAssetInspectorCount(tool, 0) == 2);
	CHECK(tool->selected_list == 0);
	CHECK(tool->selected_element == 2);
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   3. (new)", true) != nullptr);
	Note(2)->count = 4;
	CHECK(DataAssetInspectorCount(tool, 0) == 3);
	Frame();
	CHECK(DataAssetInspectorIsDirty(tool));

	// Duplicate: a copy right after it, the ones after move down; with the array full, no more.
	ClickText((char*)"   2. second");
	CHECK(tool->selected_element == 1);
	ClickText((char*)"Duplicate");
	REQUIRE(DataAssetInspectorCount(tool, 0) == 4);
	CHECK(tool->selected_element == 2);
	CHECK(NameEquals(Note(2)->text, Note(1)->text));
	CHECK(Note(3)->count == 4); // the new one moved down
	CHECK_FALSE(DataAssetInspectorDuplicate(tool, 0, 0)); // 4 of 4
	CHECK_FALSE(DataAssetInspectorAdd(tool, 0));

	// Up, Delete (the ones after move up, the last one empty), and moving with the functions.
	ClickText((char*)"Up");
	CHECK(tool->selected_element == 1);
	ClickText((char*)"Delete");
	CHECK(DataAssetInspectorCount(tool, 0) == 3);
	CHECK(TestsText(NameText(Note(0)->text)) == "first");
	CHECK(TestsText(NameText(Note(1)->text)) == "second");
	CHECK(Note(3)->count == 0);
	CHECK(DataAssetInspectorMove(tool, 0, 0, false));
	CHECK(TestsText(NameText(Note(1)->text)) == "first");
	CHECK_FALSE(DataAssetInspectorMove(tool, 0, 2, false)); // the last one has none below
	Frame();

	u32 changes = tool->history.count;
	DataAssetInspectorUndo(tool);
	CHECK(TestsText(NameText(Note(0)->text)) == "first");
	DataAssetInspectorRedo(tool);
	CHECK(TestsText(NameText(Note(1)->text)) == "first");
	CHECK(tool->history.count == changes);
	while(tool->history.position > 0)
	{
		DataAssetInspectorUndo(tool);
	}
	CHECK(DataAssetInspectorCount(tool, 0) == 2);
	CHECK_FALSE(DataAssetInspectorIsDirty(tool)); // back to the file
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "its fields: the asset's and the picked element's, drawn with the reflection; a soft asset picks any asset")
{
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"3", false) != nullptr);      // level
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes 2", false) == nullptr); // no element picked
	ClickText((char*)"   2. second");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes 2", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"second", false) != nullptr); // its text
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"2", false) != nullptr);      // its count

	// The soft asset shows its file name; opened, every asset of the project (the game's class too), and (none).
	ClickText((char*)"other");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   notes", true) != nullptr);
	ClickText((char*)"(none)");
	CHECK(NameIsNone(Asset()->widget.path));
	CHECK(DataAssetInspectorIsDirty(tool));
	Frame();
	Frame(); // the closed list's boxes gone
	ClickText((char*)"(none)"); // the dropdown, which shows it now
	Frame();
	ClickText((char*)"   other");
	CHECK(TestsText(NameText(Asset()->widget.path)) == TESTS_DATA_ASSET_INSPECTOR_OTHER);
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "a list of assets: what is typed searches in it, Enter picks the first; with a class, it can be the name of a new one")
{
	ClickText((char*)"other");
	window.Type((char*)"NOT");
	Frame();
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   notes", true) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   other", true) == nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"+ New: NOT", true) == nullptr); // of any class: of which one?
	window.input.b_enter_pressed = true;
	Frame();
	CHECK(TestsText(NameText(Asset()->widget.path)) == TESTS_DATA_ASSET_INSPECTOR_FILE);
	CHECK_FALSE(UIWantsKeyboard(&window.ui));

	// One of a class, drawn alone: a new one goes where the others are.
	editor_property_context_t context = {};
	context.string_table = TestsLevelStrings();
	context.asset_registry = asset_registry;
	context.shared_data = TestsSharedData();
	context.soft_asset_type = TESTS_GAME_ASSET_TYPE;
	soft_asset_t slot = {};
	auto build = [&]()
	{
		window.Begin();
		UIPanelBegin(&window.ui, "p###p", { 0.0f, 0.0f, 500.0f, 500.0f });
		EditorDrawEditableValue(&window.ui, (char*)"asset", (char*)"asset", MetaType_soft_asset_t, &slot, &window.font, &context);
		UIPanelEnd(&window.ui);
		window.End();
	};
	auto click = [&](char *text)
	{
		ui_box_t *box = TestsEditorFindUIBox(&window.ui, text, true);
		REQUIRE(box);
		window.MoveMouse(box->rect.x0 + 5.0f, box->rect.y0 + 4.0f);
		window.Press();
		build();
		window.Release();
		build();
	};
	build();
	build();
	click((char*)"(none)");
	build();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes", true) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"other", true) == nullptr);
	window.Type((char*)"my new one");
	build();
	build();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"Nothing found", false) != nullptr);
	click((char*)"+ New: my new one");
	CHECK(TestsText(NameText(slot.path)) == TESTS_DATA_ASSET_INSPECTOR_ROOT "/my new one.asset");
	CHECK(PlatformFileExists((char*)TESTS_DATA_ASSET_INSPECTOR_ROOT "/my new one.asset"));
	PlatformDeleteFile((char*)TESTS_DATA_ASSET_INSPECTOR_ROOT "/my new one.asset");
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "save: written as it is and read back the same; asked to close with changes, it warns first")
{
	DataAssetInspectorAdd(tool, 1);
	((tests_tag_t*)DataAssetInspectorElement(tool, 1, 1))->value = 9;
	Asset()->level = 5;
	Frame();
	CHECK_FALSE(EditorNoticeMayClose(&tool->notice, DataAssetInspectorIsDirty(tool))); // unsaved: the first time it warns
	CHECK(EditorNoticeMayClose(&tool->notice, DataAssetInspectorIsDirty(tool)));
	REQUIRE(DataAssetInspectorSave(tool));
	CHECK_FALSE(DataAssetInspectorIsDirty(tool));

	tests_notes_asset_t read;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(AssetFileLoadReflected(TestsSharedData(), (char*)TESTS_DATA_ASSET_INSPECTOR_FILE, TESTS_GAME_ASSET_TYPE, &read, error));
	CHECK(read.level == 5);
	CHECK(TestsText(NameText(read.notes[1].text)) == "second");
	CHECK(NameIsNone(read.notes[2].text));
	CHECK(read.tags[1].value == 9);
	CHECK(NameEquals(read.widget.path, Asset()->widget.path));
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "a file with unknown keys is not saved over; one of another class is not opened")
{
	TestsWriteTextFile(TESTS_DATA_ASSET_INSPECTOR_FILE, "version 1 asset Notes { level 1 mystery 2 }");
	REQUIRE(DataAssetInspectorOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_DATA_ASSET_INSPECTOR_FILE)));
	CHECK(tool->b_unknown_keys);
	Asset()->level = 2;
	CHECK_FALSE(DataAssetInspectorSave(tool));

	name_t file = tool->file;
	CHECK_FALSE(DataAssetInspectorOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_DATA_ASSET_INSPECTOR_OTHER)));
	CHECK(NameEquals(tool->file, file)); // the one there was stays
	CHECK(Asset()->level == 2);
}

TEST_CASE_FIXTURE(tests_data_asset_inspector_t, "a class the game does not have: nothing to edit")
{
	static data_asset_inspector_t none;
	static u8 none_memory[64];
	arena_t memory = {};
	memory.data = none_memory;
	memory.size = sizeof(none_memory);
	DataAssetInspectorInit(&none, &memory, TestsSharedData(), 0);
	CHECK(none.asset_type_desc == nullptr);
	CHECK_FALSE(DataAssetInspectorOpen(&none, NameFromText(TestsLevelStrings(), (char*)TESTS_DATA_ASSET_INSPECTOR_FILE)));
	data_asset_inspector_t *kept = tool;
	tool = &none;
	Frame();
	tool = kept;
	CHECK(memory.used == 0);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
