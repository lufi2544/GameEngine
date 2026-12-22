/* game_asset_tool.h: an asset of one of the game's classes edited with a simulated mouse and with its functions: opened into its rooms,
 * its lists' elements added, duplicated, deleted and moved, undone, its fields drawn with the reflection (a soft asset as a dropdown of
 * every asset), saved and read back the same. The class is the Notes of test_game_assets.cpp. No GPU. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("game_asset_tool");

#define TESTS_GAME_ASSET_TOOL_ROOT  "engine_tests_game_asset_tool.tmp"
#define TESTS_GAME_ASSET_TOOL_FILE  TESTS_GAME_ASSET_TOOL_ROOT "/notes.asset"
#define TESTS_GAME_ASSET_TOOL_OTHER TESTS_GAME_ASSET_TOOL_ROOT "/other.asset"

#define TESTS_GAME_ASSET_TOOL_TEXT \
	"version 1 asset Notes { level 3 widget \"" TESTS_GAME_ASSET_TOOL_ROOT "/other.asset\" " \
	"notes { { text \"first\" count 1 } { text \"second\" count 2 } } tags { { value 7 } } }"

struct tests_game_asset_tool_t
{
	tests_game_asset_types_t types;
	tests_ui_t window;
	game_asset_tool_t *tool;
	asset_registry_t *asset_registry;
	tests_subsystem_scope_t *registry_scope;

	tests_game_asset_tool_t()
	{
		TestsInitEngineMemory();
		REQUIRE(types.Use());
		PlatformCreateDirectory((char*)TESTS_GAME_ASSET_TOOL_ROOT);
		Write(TESTS_GAME_ASSET_TOOL_FILE, TESTS_GAME_ASSET_TOOL_TEXT);
		Write(TESTS_GAME_ASSET_TOOL_OTHER, "version 1 asset Texture { source \"../data/a.png\" }");
		static asset_registry_t static_registry; // big: not on the stack
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_GAME_ASSET_TOOL_ROOT, TestsLevelStrings(), &g_memory.transient));
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);

		static game_asset_tool_t static_tool;
		static u8 *memory_data = (u8*)push_size(&g_memory.permanent, GAME_ASSET_TOOL_MEMORY + 64);
		arena_t memory = {};
		memory.data = memory_data;
		memory.size = GAME_ASSET_TOOL_MEMORY + 64;
		tool = &static_tool;
		GameAssetToolInit(tool, &memory, asset_registry, TestsLevelStrings(), &g_memory.transient,
		                  GameModuleDataFindAssetType(TESTS_GAME_ASSET_TYPE), (char*)"Notes");
		window.input.window_width = 1600.0f;
		window.input.window_height = 900.0f;
		InputReleaseAll();
		InputBeginFrame();
		REQUIRE(GameAssetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_ASSET_TOOL_FILE)));
		Frame();
		Frame();
	}

	~tests_game_asset_tool_t()
	{
		InputReleaseAll();
		InputBeginFrame();
		registry_scope->~tests_subsystem_scope_t();
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_TOOL_FILE);
		PlatformDeleteFile((char*)TESTS_GAME_ASSET_TOOL_OTHER);
		TestsRemoveDirectory((char*)TESTS_GAME_ASSET_TOOL_ROOT);
		TestsUseRealGameModuleData();
	}

	void Write(char *path, char *text)
	{
		REQUIRE(PlatformWriteFile(path, text, cstr_size(text)));
	}

	void Frame()
	{
		UIDrawClear(&g_tests_ui_draw);
		GameAssetToolUpdate(tool, &window.ui, &window.input, &g_tests_ui_draw, &window.font, &window.font, 0.016f);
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
		return (tests_note_t*)GameAssetToolElement(tool, 0, idx);
	}
};

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "open: its struct and its lists in their rooms, nothing to save, the lists drawn")
{
	REQUIRE(tool->asset_type_desc != nullptr);
	REQUIRE(tool->list_count == 2); // its MY_PROPERTY(count=...) members, from its reflection
	CHECK(TestsText(tool->lists[1].member->name) == "tags");
	CHECK(tool->lists[1].element_size == sizeof(tests_tag_t));
	CHECK(Asset()->level == 3);
	CHECK(GameAssetToolCount(tool, 0) == 2);
	CHECK(GameAssetToolCount(tool, 1) == 1);
	CHECK((u8*)Asset()->notes == tool->working + GAME_ASSET_TOOL_STRUCT_MAX); // its room, not where it was read
	CHECK(TestsText(NameText(Note(1)->text)) == "second");
	CHECK(((tests_tag_t*)GameAssetToolElement(tool, 1, 0))->value == 7);
	CHECK_FALSE(GameAssetToolIsDirty(tool));
	CHECK(tool->selected_list == tool->list_count);

	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes (2)", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   1. first", true) != nullptr); // its first name
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   1.", true) != nullptr);       // a tag has no name: its number
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "its elements: add with the mouse, pick one, duplicate, delete, up and down; undone and done again")
{
	ClickText((char*)"Add to notes");
	REQUIRE(GameAssetToolCount(tool, 0) == 3);
	CHECK(tool->selected_list == 0);
	CHECK(tool->selected_element == 2);
	CHECK(NameIsNone(Note(2)->text)); // a new one is zeroed
	CHECK(GameAssetToolIsDirty(tool));
	CHECK(tool->history_count == 2);

	ClickText((char*)"   2. second");
	CHECK(tool->selected_element == 1);
	ClickText((char*)"Duplicate");
	REQUIRE(GameAssetToolCount(tool, 0) == 4);
	CHECK(tool->selected_element == 2);
	CHECK(NameEquals(Note(2)->text, Note(1)->text));
	CHECK(NameIsNone(Note(3)->text)); // the new one moved down

	ClickText((char*)"Up");
	CHECK(tool->selected_element == 1);
	ClickText((char*)"Delete");
	CHECK(GameAssetToolCount(tool, 0) == 3);
	CHECK(TestsText(NameText(Note(0)->text)) == "first");
	CHECK(TestsText(NameText(Note(1)->text)) == "second");
	CHECK(GameAssetToolMove(tool, 0, 0, false));
	CHECK(TestsText(NameText(Note(1)->text)) == "first");
	CHECK_FALSE(GameAssetToolMove(tool, 0, 2, false)); // the last one has none below
	Frame();

	u32 changes = tool->history_count;
	GameAssetToolUndo(tool);
	CHECK(TestsText(NameText(Note(0)->text)) == "first");
	GameAssetToolRedo(tool);
	CHECK(TestsText(NameText(Note(1)->text)) == "first");
	CHECK(tool->history_count == changes);
	while(tool->history_position > 0)
	{
		GameAssetToolUndo(tool);
	}
	CHECK(GameAssetToolCount(tool, 0) == 2);
	CHECK_FALSE(GameAssetToolIsDirty(tool)); // back to the file
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "its fields: the asset's and the picked element's, drawn with the reflection; a soft asset picks any asset")
{
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"3", false) != nullptr);      // level
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes 2", false) == nullptr); // no element picked
	ClickText((char*)"   2. second");
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"notes 2", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"second", false) != nullptr); // its text
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"2", false) != nullptr);      // its count

	// The soft asset shows its file name; opened, every asset of the project (the game's class too), and (none).
	ClickText((char*)"other.asset");
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"   notes.asset", true) != nullptr);
	ClickText((char*)"(none)");
	CHECK(NameIsNone(Asset()->widget.path));
	CHECK(GameAssetToolIsDirty(tool));
	Frame();
	Frame(); // the closed list's boxes gone
	ClickText((char*)"(none)"); // the dropdown, which shows it now
	Frame();
	ClickText((char*)"   other.asset");
	CHECK(TestsText(NameText(Asset()->widget.path)) == TESTS_GAME_ASSET_TOOL_OTHER);
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "save: written as it is and read back the same; asked to close with changes, it warns first")
{
	GameAssetToolAdd(tool, 1);
	((tests_tag_t*)GameAssetToolElement(tool, 1, 1))->value = 9;
	Asset()->level = 5;
	Frame();
	CHECK_FALSE(GameAssetToolMayClose(tool)); // unsaved: the first time it warns
	CHECK(GameAssetToolMayClose(tool));
	REQUIRE(GameAssetToolSave(tool));
	CHECK_FALSE(GameAssetToolIsDirty(tool));

	static u8 memory[Kilobyte(4)];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	tests_notes_asset_t read;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(AssetFileLoadReflected(&g_memory.transient, (char*)TESTS_GAME_ASSET_TOOL_FILE, TestsLevelStrings(), TESTS_GAME_ASSET_TYPE, &read,
	                      &arena, error));
	CHECK(read.level == 5);
	CHECK(read.note_count == 2);
	REQUIRE(read.tag_count == 2);
	CHECK(read.tags[1].value == 9);
	CHECK(NameEquals(read.widget.path, Asset()->widget.path));
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "a file with unknown keys is not saved over; one of another class is not opened")
{
	Write(TESTS_GAME_ASSET_TOOL_FILE, "version 1 asset Notes { level 1 mystery 2 }");
	REQUIRE(GameAssetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_ASSET_TOOL_FILE)));
	CHECK(tool->b_unknown_keys);
	Asset()->level = 2;
	CHECK_FALSE(GameAssetToolSave(tool));

	name_t file = tool->file;
	CHECK_FALSE(GameAssetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_ASSET_TOOL_OTHER)));
	CHECK(NameEquals(tool->file, file)); // the one there was stays
	CHECK(Asset()->level == 2);
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "a class the game does not have: nothing to edit, and it says so")
{
	static game_asset_tool_t none;
	static u8 none_memory[64];
	arena_t memory = {};
	memory.data = none_memory;
	memory.size = sizeof(none_memory);
	GameAssetToolInit(&none, &memory, asset_registry, TestsLevelStrings(), &g_memory.transient, 0, (char*)"Quest");
	CHECK(none.asset_type_desc == nullptr);
	CHECK_FALSE(GameAssetToolOpen(&none, NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_ASSET_TOOL_FILE)));
	game_asset_tool_t *kept = tool;
	tool = &none;
	Frame();
	tool = kept;
	CHECK(memory.used == 0);
}

TEST_CASE_FIXTURE(tests_game_asset_tool_t, "a new one: at a path under the game's assets, its folder made, with its class's default values")
{
	// The field starts with the folder of the one open, under GameAssetDir().
	PathsSetGameDir((char*)TESTS_GAME_ASSET_TOOL_ROOT);
	REQUIRE(GameAssetToolOpen(tool, NameFromText(TestsLevelStrings(), (char*)TESTS_GAME_ASSET_TOOL_FILE)));
	CHECK(TestsText(tool->new_name) == "");

	// Default values of its class: the struct's, its lists empty.
	tests_notes_asset_t defaults = {};
	defaults.level = 6;
	tests_game_asset_types_t with_defaults;
	with_defaults.game_types[0].defaults = &defaults;
	REQUIRE(with_defaults.Use());
	tool->asset_type_desc = GameModuleDataFindAssetType(TESTS_GAME_ASSET_TYPE);

	REQUIRE(GameAssetToolNew(tool, (char*)"made/fresh"));
	CHECK(TestsText(NameText(tool->file)) == TESTS_GAME_ASSET_TOOL_ROOT "/made/fresh.asset");
	CHECK(Asset()->level == 6);
	CHECK(GameAssetToolCount(tool, 0) == 0);
	CHECK(TestsText(tool->new_name) == "made/"); // the next one goes there too
	CHECK_FALSE(GameAssetToolNew(tool, (char*)"made/")); // no name

	PlatformDeleteFile((char*)TESTS_GAME_ASSET_TOOL_ROOT "/made/fresh.asset");
	TestsRemoveDirectory((char*)TESTS_GAME_ASSET_TOOL_ROOT "/made");
	PathsSetGameDir((char*)"../data/");
}

TEST_SUITE_END();

#endif // WITH_EDITOR
