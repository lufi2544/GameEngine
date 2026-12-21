/* The dialog player (source/game/dialog/): a dialog asset (the real game's class Dialog) said in its widget, letter by letter; the
 * advance press ends the line and then goes on; after the last one it is over. Compiled here as it is: the game does not know about the
 * tests. In process, with its own registry, game asset manager, widgets and player; the widget is data/widgets/dialog_widget.asset. */

#include "game/dialog/dialog_player.cpp"

TEST_SUITE_BEGIN("dialog");

#define TESTS_DIALOG_ROOT  "engine_tests_dialog.tmp"
#define TESTS_DIALOG_FILE  TESTS_DIALOG_ROOT "/talk.asset"
#define TESTS_DIALOG_EMPTY TESTS_DIALOG_ROOT "/empty.asset"
#define TESTS_DIALOG_OTHER TESTS_DIALOG_ROOT "/other.asset"

#define TESTS_DIALOG_TEXT \
	"version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" " \
	"speaker { name \"Kira\" color { r 1 g 0 b 0 a 1 } } " \
	"line { speaker \"Kira\" text \"Hi.\" } " \
	"line { speaker \"Jax\" text \"Late again.\" } }"

// The elements of dialog_widget.asset, in its order: what Box() is given.
enum enum_tests_dialog_box
{
	TestsDialogBox_Box,
	TestsDialogBox_Speaker,
	TestsDialogBox_Text,
	TestsDialogBox_Next,
};

struct tests_dialog_t
{
	tests_subsystem_scope_t event_scope;
	tests_subsystem_scope_t widget_scope;
	tests_subsystem_scope_t player_scope;
	tests_subsystem_scope_t registry_scope;
	tests_subsystem_scope_t game_asset_scope;
	player_controller_t player_controller;
	game_asset_manager_t game_asset_manager;
	arena_t sandbox_before;
	tests_ui_t ui;
	camera_t camera;
	dialog_player_t dialog_player;

	tests_dialog_t() :
		event_scope(Subsystem_EventManager, TestsWidgetEventManager()),
		widget_scope(Subsystem_WidgetManager, TestsWidgetManager()),
		player_scope(Subsystem_PlayerController, &player_controller),
		registry_scope(Subsystem_AssetRegistry, TestsDialogRegistry()),
		game_asset_scope(Subsystem_GameAssetManager, &game_asset_manager)
	{
		REQUIRE(GameTypesFindAssetType(GameAssetType_Dialog) != nullptr); // the real game's types (bin/game)
		*TestsWidgetEventManager() = {};
		REQUIRE(EventManagerInit(TestsWidgetEventManager(), 0, 0));
		REQUIRE(WidgetManagerInit(TestsWidgetManager(), TestsWidgetMemory(), &g_engine->shared_data));
		player_controller = {};
		CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
		ui.input.window_width = 1280.0f;
		ui.input.window_height = 720.0f;

		PlatformCreateDirectory((char*)TESTS_DIALOG_ROOT);
		Write(TESTS_DIALOG_FILE, TESTS_DIALOG_TEXT);
		Write(TESTS_DIALOG_EMPTY, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" }");
		Write(TESTS_DIALOG_OTHER, "version 1 asset Texture { source \"../data/a.png\" }");
		AssetRegistryInit(TestsDialogRegistry(), 0, 0);
		REQUIRE(AssetRegistryScan(TestsDialogRegistry(), (char*)TESTS_DIALOG_ROOT, TestsLevelStrings(), &g_memory.transient));

		arena_t *sandbox = EngineRequestMemory(enum_memory_sandbox_game_asset_manager);
		sandbox_before = *sandbox;
		REQUIRE(GameAssetManagerInit(&game_asset_manager, sandbox, &g_engine->shared_data));
		dialog_player = {};
	}

	~tests_dialog_t()
	{
		DialogStop(&g_engine->shared_data, &dialog_player);
		WidgetManagerClear(TestsWidgetManager());
		WidgetAssetUnloadUnused(&g_engine->shared_data);
		GameAssetManagerClear(&game_asset_manager);
		*EngineRequestMemory(enum_memory_sandbox_game_asset_manager) = sandbox_before;
		PlatformDeleteFile((char*)TESTS_DIALOG_FILE);
		PlatformDeleteFile((char*)TESTS_DIALOG_EMPTY);
		PlatformDeleteFile((char*)TESTS_DIALOG_OTHER);
		TestsRemoveDirectory((char*)TESTS_DIALOG_ROOT);
	}

	static asset_registry_t *TestsDialogRegistry()
	{
		static asset_registry_t registry; // big: not on the stack
		return &registry;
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

	/** A frame of the game: the dialog, then its widget drawn. */
	void Frame(b32 b_advance = false, f32 dt = 0.016f)
	{
		DialogUpdate(&g_engine->shared_data, &dialog_player, b_advance, dt);
		ui.Begin();
		WidgetManagerProcess(TestsWidgetManager(), &ui.ui, &camera, 0, 1280, 720, dt);
		ui.End();
	}

	/** The box of an element of the dialog's widget this frame (0 if it was not built: hidden, or no widget). */
	ui_box_t *Box(u32 element)
	{
		char text[48];
		text_format(text, sizeof(text), (char*)"###widget_%u_%u", dialog_player.widget.value & 0xFFFF, element);
		u64 key = UIKeyFromString(UIKeyFromString(0, "###ui_root"), text);
		for(u32 idx = 0;
			idx < UI_MAX_BOXES;
			++idx)
		{
			ui_box_t *box = &ui.ui.boxes[idx];
			if(box->b_in_use && (box->key == key) && (box->last_frame_touched == ui.ui.frame_index))
			{
				return box;
			}
		}
		return 0;
	}

	string_t Shown(u32 element)
	{
		ui_box_t *box = Box(element);
		return box ? TestsText(box->text, box->text_length) : TestsText((char*)"(not built)");
	}
};

TEST_CASE_FIXTURE(tests_dialog_t, "it starts in its widget: who speaks, of their colour, and none of the line yet")
{
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_FILE)));
	CHECK(DialogIsActive(&dialog_player));
	CHECK(WidgetManagerIsAlive(TestsWidgetManager(), dialog_player.widget));
	Frame(false, 0.0f);
	CHECK(Shown(TestsDialogBox_Speaker) == "Kira");
	CHECK(Box(TestsDialogBox_Speaker)->text_color == UI_COLOR(255, 0, 0, 255));
	CHECK(Shown(TestsDialogBox_Text) == "");
	CHECK(Box(TestsDialogBox_Next) == nullptr); // the line is not whole
}

TEST_CASE_FIXTURE(tests_dialog_t, "letters come with time; a press ends the line, the next goes on; after the last it is over")
{
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_FILE)));
	Frame(false, 2.0f / DIALOG_LETTERS_PER_SECOND); // two letters' time
	CHECK(Shown(TestsDialogBox_Text) == "Hi");
	Frame(false, 10.0f); // and much more: the whole line, never past it
	CHECK(Shown(TestsDialogBox_Text) == "Hi.");
	CHECK(Box(TestsDialogBox_Next) != nullptr);

	Frame(true); // whole: the next line
	CHECK(dialog_player.line == 1);
	CHECK(Shown(TestsDialogBox_Speaker) == "Jax");
	CHECK(Box(TestsDialogBox_Speaker)->text_color == UI_COLOR(255, 255, 255, 255)); // not one of its speakers: white
	CHECK(Shown(TestsDialogBox_Text) == "");

	Frame(false, 1.0f / DIALOG_LETTERS_PER_SECOND);
	Frame(true); // not whole: the first press ends it
	CHECK(dialog_player.line == 1);
	CHECK(Shown(TestsDialogBox_Text) == "Late again.");
	CHECK(Box(TestsDialogBox_Next) != nullptr);

	widget_handle_t widget = dialog_player.widget;
	Frame(true); // after the last line: over
	CHECK_FALSE(DialogIsActive(&dialog_player));
	CHECK_FALSE(WidgetManagerIsAlive(TestsWidgetManager(), widget));
	Frame(true); // nothing being said: nothing happens
	CHECK_FALSE(DialogIsActive(&dialog_player));
}

TEST_CASE_FIXTURE(tests_dialog_t, "what cannot be said is not: another class, no lines, nothing named, a widget that is not there")
{
	CHECK_FALSE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_OTHER)));
	CHECK_FALSE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_EMPTY)));
	CHECK_FALSE(DialogStart(&g_engine->shared_data, &dialog_player, SOFT_ASSET_NONE));
	Write(TESTS_DIALOG_EMPTY, "version 1 asset Dialog { widget \"nothing.asset\" line { speaker \"A\" text \"b\" } }");
	GameAssetManagerClear(&game_asset_manager); // read again
	CHECK_FALSE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_EMPTY)));
	CHECK_FALSE(DialogIsActive(&dialog_player));
	CHECK(dialog_player.widget.value == 0);
}

TEST_CASE_FIXTURE(tests_dialog_t, "another one started while one is said: the first stops, its widget goes")
{
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_FILE)));
	Frame(true, 10.0f);
	widget_handle_t first = dialog_player.widget;
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_FILE)));
	CHECK_FALSE(WidgetManagerIsAlive(TestsWidgetManager(), first));
	CHECK(dialog_player.line == 0);
	CHECK(dialog_player.letters == 0.0f);
}

TEST_CASE_FIXTURE(tests_dialog_t, "its file changes while it is said: its lines are the new ones; fewer than where it was, it is over")
{
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_FILE)));
	Frame(false, 10.0f);
	Frame(true); // line 1
	Write(TESTS_DIALOG_FILE, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" "
	                         "line { speaker \"Kira\" text \"A.\" } line { speaker \"Kira\" text \"New.\" } }");
	game_asset_manager.slots[0].write_time = 0; // whatever the clock of the file system says
	GameAssetManagerUpdate(&game_asset_manager, GAME_ASSET_RELOAD_SECONDS);
	Frame(false, 10.0f);
	CHECK(Shown(TestsDialogBox_Text) == "New.");

	Write(TESTS_DIALOG_FILE, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" line { speaker \"K\" text \"x\" } }");
	game_asset_manager.slots[0].write_time = 0;
	GameAssetManagerUpdate(&game_asset_manager, GAME_ASSET_RELOAD_SECONDS);
	Frame();
	CHECK_FALSE(DialogIsActive(&dialog_player));
}

TEST_SUITE_END();
