/* The dialog player (source/game/dialog/): a dialog asset (the real game's class Dialog) said in its widget, letter by letter; the
 * advance press ends the line and then goes on; after the last one it is over. Compiled here as it is: the game does not know about the
 * tests. In process, with its own registry, game asset manager, widgets and player; the widget is data/widgets/dialog_widget.asset. */


TEST_SUITE_BEGIN("dialog");

#define TESTS_DIALOG_ROOT  "engine_tests_dialog.tmp"
#define TESTS_DIALOG_FILE  TESTS_DIALOG_ROOT "/talk.asset"
#define TESTS_DIALOG_EMPTY TESTS_DIALOG_ROOT "/empty.asset"
#define TESTS_DIALOG_OTHER TESTS_DIALOG_ROOT "/other.asset"

#define TESTS_DIALOG_TEXT \
	"version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" " \
	"speakers { { name \"Kira\" color { r 1 g 0 b 0 a 1 } } } " \
	"lines { { speaker \"Kira\" text \"Hi.\" } " \
	"{ speaker \"Jax\" text \"Late again.\" } } }"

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
	tests_subsystem_scope_t asset_manager_scope;
	player_controller_t player_controller;
	tests_ui_t ui;
	camera_t camera;
	dialog_player_t dialog_player;

	tests_dialog_t() :
		event_scope(Subsystem_EventManager, TestsWidgetEventManager()),
		widget_scope(Subsystem_WidgetManager, TestsWidgetManager()),
		player_scope(Subsystem_PlayerController, &player_controller),
		registry_scope(Subsystem_AssetRegistry, TestsDialogRegistry()),
		asset_manager_scope(Subsystem_AssetManager, TestsDialogAssetManager())
	{
		REQUIRE(AssetTypeDesc(GameType_Dialog) != nullptr); // the real game's types (bin/game)
		*TestsWidgetEventManager() = {};
		REQUIRE(EventManagerInit(TestsWidgetEventManager(), 0, 0));
		REQUIRE(WidgetManagerInit(TestsWidgetManager(), TestsWidgetMemory(), &g_engine->shared_data));
		player_controller = {};
		CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
		ui.input.window_width = 1280.0f;
		ui.input.window_height = 720.0f;

		PlatformCreateDirectory((char*)TESTS_DIALOG_ROOT);
		TestsWriteTextFile(TESTS_DIALOG_FILE, TESTS_DIALOG_TEXT);
		TestsWriteTextFile(TESTS_DIALOG_EMPTY, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" }");
		TestsWriteTextFile(TESTS_DIALOG_OTHER, "version 1 asset Texture { source \"../data/a.png\" }");
		AssetRegistryInit(TestsDialogRegistry(), 0, 0);
		REQUIRE(AssetRegistryScan(TestsDialogRegistry(), (char*)TESTS_DIALOG_ROOT, TestsSharedData()));

		arena_t memory = TestsReflectedAssetMemory(); // a copy: AssetManagerInit cuts what it takes
		REQUIRE(AssetManagerInit(TestsDialogAssetManager(), &memory, &g_engine->shared_data));
		dialog_player = {};
	}

	~tests_dialog_t()
	{
		DialogStop(&g_engine->shared_data, &dialog_player);
		WidgetManagerClear(TestsWidgetManager());
		WidgetAssetUnloadUnused(&g_engine->shared_data);
		AssetManagerClearReflected(TestsDialogAssetManager());
		PlatformDeleteFile((char*)TESTS_DIALOG_FILE);
		PlatformDeleteFile((char*)TESTS_DIALOG_EMPTY);
		PlatformDeleteFile((char*)TESTS_DIALOG_OTHER);
		TestsRemoveDirectory((char*)TESTS_DIALOG_ROOT);
	}

	static asset_manager_t *TestsDialogAssetManager()
	{
		static asset_manager_t asset_manager; // big: not on the stack
		return &asset_manager;
	}

	static asset_registry_t *TestsDialogRegistry()
	{
		static asset_registry_t registry; // big: not on the stack
		return &registry;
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
		WidgetManagerProcess(TestsWidgetManager(), &ui.ui, &camera, 0, 1280, 720, 0.0f, dt);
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
	TestsWriteTextFile(TESTS_DIALOG_EMPTY, "version 1 asset Dialog { widget \"nothing.asset\" lines { { speaker \"A\" text \"b\" } } }");
	AssetManagerClearReflected(TestsDialogAssetManager()); // read again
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
	TestsWriteTextFile(TESTS_DIALOG_FILE, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" "
	                         "lines { { speaker \"Kira\" text \"A.\" } { speaker \"Kira\" text \"New.\" } } }");
	TestsDialogAssetManager()->reflected[0].write_time = 0; // whatever the clock of the file system says
	AssetManagerUpdate(TestsDialogAssetManager(), REFLECTED_ASSET_RELOAD_SECONDS);
	Frame(false, 10.0f);
	CHECK(Shown(TestsDialogBox_Text) == "New.");

	TestsWriteTextFile(TESTS_DIALOG_FILE, "version 1 asset Dialog { widget \"../data/widgets/dialog_widget.asset\" lines { { speaker \"K\" text \"x\" } } }");
	TestsDialogAssetManager()->reflected[0].write_time = 0;
	AssetManagerUpdate(TestsDialogAssetManager(), REFLECTED_ASSET_RELOAD_SECONDS);
	Frame();
	CHECK_FALSE(DialogIsActive(&dialog_player));
}

/* Explore in process: the possessed player, and Jax with a DialogTrigger of the test's dialog, 2 units of radius. */
struct tests_dialog_explore_t : tests_dialog_t
{
	tests_actor_manager_fixture_t actors;
	tests_subsystem_scope_t actor_scope;
	game_state_t state;
	explore_state_t explore;
	game_memory_t memory;
	game_mode_frame_t frame;
	actor_handle_t player;
	actor_handle_t jax;

	tests_dialog_explore_t() :
		actor_scope(Subsystem_ActorManager, &actors.actor_manager)
	{
		player = Actor(0.0f, 0.0f);
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, player, ComponentType_Controllable, 0));
		REQUIRE(PlayerControllerPossess(&player_controller, &actors.actor_manager, player));
		jax = Actor(0.0f, 3.0f);
		dialog_trigger_component_t trigger = { Soft((char*)TESTS_DIALOG_FILE), 2.0f };
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, jax, GameType_DialogTrigger, &trigger));
		state = {};
		explore = {};
		frame = {};
		frame.shared_data = &g_engine->shared_data;
		frame.type = GameModeType_Explore;
		memory = TestsGameMemory(&state);
		frame.memory = &memory;
		frame.camera = &camera;
		frame.dt = 0.016f;
	}

	~tests_dialog_explore_t()
	{
		ExploreModeOnEnd(&frame, &explore);
		DialogStop(&g_engine->shared_data, &state.dialog_player);
		PlayerControllerUnpossess(&player_controller);
	}

	actor_handle_t Actor(f32 x, f32 z)
	{
		transform_t transform = TransformIdentity();
		transform.position = { x, 0.0f, z };
		return ActorManagerCreateActor(&actors.actor_manager, &transform);
	}

	vec3_t Where(actor_handle_t actor)
	{
		return ActorManagerFindActor(&actors.actor_manager, actor)->transform.position;
	}

	/** A frame of the game as GameUpdate runs it: the dialog first (it takes the presses), then the mode. */
	void Tick()
	{
		if(DialogIsActive(&state.dialog_player))
		{
			DialogUpdate(&g_engine->shared_data, &state.dialog_player, state.controls.b_advance, frame.dt);
			GameControlsEndFrame(&state.controls);
		}
		ExploreModeOnUpdate(&frame, &explore);
	}
};

TEST_CASE_FIXTURE(tests_dialog_explore_t, "Explore: interact near someone with a DialogTrigger says its dialog; far, nothing; while said, the player is still")
{
	state.controls.b_interact = true;
	Tick();
	CHECK_FALSE(DialogIsActive(&state.dialog_player)); // 3 units away, the radius is 2

	transform_t near = ActorManagerFindActor(&actors.actor_manager, player)->transform;
	near.position.z = 1.5f;
	REQUIRE(ActorManagerActorSetTransform(&actors.actor_manager, player, &near));
	state.controls.b_interact = true;
	Tick();
	REQUIRE(DialogIsActive(&state.dialog_player));

	// While said, the axes do not move it, and the press that ends it is not a jump.
	state.controls.move_x = 1.0f;
	Tick();
	CHECK(Where(player).x == 0.0f);
	for(u32 press = 0;
		(press < 8) && DialogIsActive(&state.dialog_player);
		++press)
	{
		state.controls.b_advance = true;
		state.controls.b_jump = true; // Space is both
		Tick();
	}
	CHECK_FALSE(DialogIsActive(&state.dialog_player));
	CHECK(Where(player).y == 0.0f); // no jump
	state.controls.move_x = 0.0f;
}

TEST_CASE_FIXTURE(tests_dialog_explore_t, "the nearest trigger in reach, never the player's own")
{
	actor_handle_t closer = Actor(0.0f, 1.0f);
	dialog_trigger_component_t trigger = { Soft((char*)TESTS_DIALOG_EMPTY), 2.0f };
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, closer, GameType_DialogTrigger, &trigger));
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, player, GameType_DialogTrigger, &trigger));
	explore_near_t found = ExploreFindNear(&g_engine->shared_data, &g_memory.transient, vec3_t{ 0.0f, 0.0f, 0.2f }, player);
	CHECK(found.actor.value == closer.value);
	REQUIRE(found.trigger);
	CHECK(NameEquals(found.trigger->dialog.path, Soft((char*)TESTS_DIALOG_EMPTY).path));
	CHECK(ActorHandleIsNone(ExploreFindNear(&g_engine->shared_data, &g_memory.transient, vec3_t{ 10.0f, 0.0f, 10.0f }, player).actor));
}

TEST_CASE_FIXTURE(tests_dialog_t, "a dialog that says no widget is said in the usual one")
{
	TestsWriteTextFile(TESTS_DIALOG_EMPTY, "version 1 asset Dialog { lines { { speaker \"A\" text \"b\" } } }");
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_EMPTY)));
	Frame(false, 10.0f);
	CHECK(Shown(TestsDialogBox_Text) == "b");
}

TEST_CASE_FIXTURE(tests_dialog_t, "the longest line there can be is seen whole, in several; its words do not move as they are said")
{
	// 255 letters: what can be typed in the editor (UI_EDIT_MAX).
	string_t line = TestsFormat("");
	for(u32 idx = 0;
		idx < 51;
		++idx)
	{
		line = TestsFormat("%s%s", line.to_cstr(), (idx < 50) ? "word " : "last.");
	}
	REQUIRE(line.size == 255);
	TestsWriteTextFile(TESTS_DIALOG_EMPTY, TestsFormat("version 1 asset Dialog { lines { { speaker \"A\" text \"%s\" } } }", line.to_cstr()).to_cstr());
	REQUIRE(DialogStart(&g_engine->shared_data, &dialog_player, Soft((char*)TESTS_DIALOG_EMPTY)));
	Frame(false, 4.0f / DIALOG_LETTERS_PER_SECOND);
	REQUIRE(Box(TestsDialogBox_Text));
	ui_rect_t first = Box(TestsDialogBox_Text)->rect;
	CHECK(Shown(TestsDialogBox_Text) == "word");

	Frame(false, 100.0f);
	CHECK(Box(TestsDialogBox_Text)->rect.y0 == first.y0);
	string_t cut = Shown(TestsDialogBox_Text);
	CHECK(cut.size < 80); // it goes on below
	b32 b_last = false;
	for(ui_box_t *box = ui.ui.root;
		box;
		box = UIBoxAfter(box, ui.ui.root))
	{
		b_last = b_last || ((box->text_length >= 5) && bytes_compare(box->text + box->text_length - 5, (char*)"last.", 5));
	}
	CHECK(b_last);
}

TEST_CASE_FIXTURE(tests_dialog_explore_t, "a radius nobody wrote is the usual one")
{
	dialog_trigger_component_t *trigger = GAME_ACTOR_FIND_COMPONENT(ActorManagerFindActor(&actors.actor_manager, jax), DialogTrigger);
	REQUIRE(trigger != nullptr);
	trigger->radius = 0.0f;
	CHECK(ExploreFindNear(&g_engine->shared_data, &g_memory.transient, vec3_t{ 0.0f, 0.0f, 3.0f - INTERACT_RADIUS_DEFAULT + 0.1f }, player).actor.value == jax.value);
	CHECK(ActorHandleIsNone(ExploreFindNear(&g_engine->shared_data, &g_memory.transient, vec3_t{ 0.0f, 0.0f, 3.0f - INTERACT_RADIUS_DEFAULT - 0.1f }, player).actor));
}

TEST_CASE_FIXTURE(tests_dialog_explore_t, "one actor with a DialogTrigger, an Interactable and a blueprint: the action reaches all of them")
{
	static blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager);
	BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
	BlueprintManagerRegister(&blueprint_manager, (blueprint_function_code_t*)k_game_function_code, ArrayCount(k_game_function_code), &state);
	TestsWriteTextFile(TESTS_DIALOG_OTHER, "version 1 asset Blueprint { nodes { { id 1 function \"OnInteract\" next { 2 } } "
	                   "{ id 2 function \"CreditsGive\" values { { name \"amount\" text \"7\" } } } } }");
	AssetRegistryInit(TestsDialogRegistry(), 0, 0);
	REQUIRE(AssetRegistryScan(TestsDialogRegistry(), (char*)TESTS_DIALOG_ROOT, TestsSharedData()));
	interactable_component_t interactable = {};
	blueprint_component_t blueprint = { Soft((char*)TESTS_DIALOG_OTHER).path };
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, jax, GameType_Interactable, &interactable));
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, jax, ComponentType_Blueprint, &blueprint));

	transform_t near = ActorManagerFindActor(&actors.actor_manager, player)->transform;
	near.position.z = 1.5f;
	REQUIRE(ActorManagerActorSetTransform(&actors.actor_manager, player, &near));
	state.controls.b_interact = true;
	Tick();
	BlueprintManagerUpdate(&blueprint_manager, frame.dt);
	CHECK(DialogIsActive(&state.dialog_player)); // what he usually says...
	CHECK_EQ(state.progress.credits, 7u);        // ... and what his blueprint does
}

TEST_CASE_FIXTURE(tests_dialog_t, "a DialogSay with no dialog says it before it is played, and of which class it is")
{
	blueprint_node_t node = {};
	node.id = 1;
	node.function = NameFromText(TestsLevelStrings(), (char*)"DialogSay");
	char problem[SERIALIZER_ERROR_MAX] = {};
	REQUIRE(BlueprintFunctionFind((char*)"DialogSay") != nullptr);
	CHECK(BlueprintNodeLacksValue(&node, BlueprintFunctionFind((char*)"DialogSay"), problem));
	CHECK(TestsText(problem) == "\"Say a dialog\" needs its dialog: pick a Dialog");
}

TEST_CASE("who speaks is never invisible: with no colour set it is white, and one without its alpha is whole")
{
	dialog_speaker_t speaker = {};
	CHECK_EQ(DialogSpeakerColor(&speaker).r, 1.0f);
	CHECK_EQ(DialogSpeakerColor(&speaker).a, 1.0f);
	speaker.color.g = 0.5f;
	CHECK_EQ(DialogSpeakerColor(&speaker).r, 0.0f);
	CHECK_EQ(DialogSpeakerColor(&speaker).g, 0.5f);
	CHECK_EQ(DialogSpeakerColor(&speaker).a, 1.0f);
	speaker.color.a = 0.25f;
	CHECK_EQ(DialogSpeakerColor(&speaker).a, 0.25f); // what somebody set is as it is
	CHECK_EQ(DialogSpeakerColor(0).b, 1.0f);
}

#if WITH_EDITOR
TEST_CASE_FIXTURE(tests_dialog_t, "what is wrong in a dialog, by what its struct says: no lines, one without text, somebody who is not one of its speakers")
{
	u32 meta_type = AssetTypeDesc(GameType_Dialog)->meta_type;
	string_table_t *string_table = TestsLevelStrings();
	dialog_asset_t dialog = {};
	data_asset_problem_t problem;
	CHECK(DataAssetFindProblem(meta_type, &dialog, &problem));
	CHECK(TestsText(problem.text) == "Its list of lines is empty");
	CHECK(problem.list == nullptr);

	dialog.speakers[0].name = NameFromText(string_table, (char*)"Kira");
	dialog.lines[0].speaker = dialog.speakers[0].name;
	CHECK(DataAssetFindProblem(meta_type, &dialog, &problem));
	CHECK(TestsText(problem.text) == "lines 1 needs its text");

	dialog.lines[0].text = NameFromText(string_table, (char*)"Hi.");
	CHECK_FALSE(DataAssetFindProblem(meta_type, &dialog, &problem));
	CHECK(TestsText(problem.text) == "");

	// One of nobody is said all the same: it is not a mistake. One of somebody who is not there, is.
	dialog.lines[1].text = dialog.lines[0].text;
	CHECK_FALSE(DataAssetFindProblem(meta_type, &dialog, &problem));
	dialog.lines[1].speaker = NameFromText(string_table, (char*)"Jax");
	CHECK(DataAssetFindProblem(meta_type, &dialog, &problem));
	CHECK(TestsText(problem.text) == "lines 2: Jax is not in speakers");
	CHECK(TestsText(problem.list->name) == "lines");
	CHECK_EQ(problem.element, 1u);
}

TEST_CASE_FIXTURE(tests_dialog_t, "the dialogs and quests of the project have nothing wrong")
{
	asset_registry_t *asset_registry = TestsDialogRegistry();
	REQUIRE(AssetRegistryScan(asset_registry, (char*)"../data", TestsSharedData()));
	u32 checked = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if((asset->type != GameType_Dialog) && (asset->type != GameType_Quest))
		{
			continue;
		}
		SCRATCH_ARENA(&g_memory.transient);
		asset_type_desc_t *desc = AssetTypeDesc(asset->type);
		void *data = push_size_zeroed(temp_arena, ReflectionFindType(desc->meta_type)->size);
		char error[SERIALIZER_ERROR_MAX];
		u32 warning_count = 0;
		REQUIRE(AssetFileLoadReflected(&g_engine->shared_data, NameText(asset->path), asset->type, data, error, &warning_count));
		data_asset_problem_t problem;
		DataAssetFindProblem(desc->meta_type, data, &problem);
		CHECK_MESSAGE(TestsText(problem.text) == "", NameText(asset->path) << ": " << problem.text);
		++checked;
	}
	CHECK(checked > 50); // they were looked at
}
#endif

/* From a text (dialog_import.h): what it makes, and what is wrong with it. */
struct tests_dialog_import_t
{
	scratch_t scratch; // what it gives lives as long as the test
	dialog_import_t import;

	b32 Read(const char *text)
	{
		return DialogImportRead(scratch.arena, TestsLevelStrings(), (char*)text, cstr_size(text), &import);
	}

	string_t Said(u32 dialog, u32 line)
	{
		return TestsFormat("%s: %s", NameText(import.dialogs[dialog].dialog.lines[line].speaker), NameText(import.dialogs[dialog].dialog.lines[line].text));
	}
};

TEST_CASE_FIXTURE(tests_dialog_import_t, "the example of the dialogs in a text is right, and says what it says")
{
	buffer_t file = {};
	REQUIRE(PlatformReadFile(scratch.arena, (char*)"../source/game/examples/dialogs.txt", &file));
	REQUIRE_MESSAGE(DialogImportRead(scratch.arena, TestsLevelStrings(), (char*)file.data, (u32)file.size, &import), import.error_line << ": " << import.error);
	REQUIRE_EQ(import.count, 2u);
	CHECK_EQ(import.not_drawn_line, 0u);
	CHECK(TestsText(NameText(import.dialogs[0].name)) == "example_bar_rook");
	CHECK_EQ(DialogLineCount(&import.dialogs[0].dialog), 4u);
	CHECK(Said(0, 0) == "Rook: You again.");
	CHECK(Said(0, 2) == "Rook: Sure you do. And one day the rain of this block is going to fall up.");

	// The second one has only who speaks in it, with its colour.
	dialog_asset_t *after = &import.dialogs[1].dialog;
	CHECK_EQ(DialogLineCount(after), 1u);
	CHECK(TestsText(NameText(after->speakers[0].name)) == "Rook");
	CHECK_EQ(after->speakers[0].color.r, 1.0f);
	CHECK_EQ(after->speakers[0].color.g, 176.0f / 255.0f);
	CHECK_EQ(after->speakers[0].color.a, 1.0f);
	CHECK(NameIsNone(after->speakers[1].name));
	CHECK(NameIsNone(after->widget.path));
}

TEST_CASE_FIXTURE(tests_dialog_import_t, "a text as Word and Windows leave it: quotes, dots, dashes, tabs and ends of line; accents are kept, and told")
{
	REQUIRE(Read("\xEF\xBB\xBFKira = #ff73bf\r\n\r\n== a ==\r\nKira: \xE2\x80\x9CHi\xE2\x80\x9D\xE2\x80\xA6 it\xE2\x80\x99s me \xE2\x80\x94 Kira \r\n\tagain: yes\r\n"
	             "Kira: ni\xC3\xB1o"));
	CHECK(TestsText(NameText(import.dialogs[0].name)) == "a");
	CHECK(Said(0, 0) == "Kira: \"Hi\"... it's me - Kira again: yes");
	CHECK(cstr_compare(NameText(import.dialogs[0].dialog.lines[1].text), (char*)"ni\xC3\xB1o"));
	CHECK_EQ(import.not_drawn_line, 6u);
}

TEST_CASE_FIXTURE(tests_dialog_import_t, "who speaks can have accents: the same name every time")
{
	REQUIRE_MESSAGE(Read("Mu\xC3\xB1oz = #FF0000\n== a\nMu\xC3\xB1oz: x\nMu\xC3\xB1oz: y"), import.error);
	dialog_asset_t *dialog = &import.dialogs[0].dialog;
	CHECK(NameEquals(dialog->lines[0].speaker, dialog->lines[1].speaker));
	CHECK(NameIsNone(dialog->speakers[1].name));
}

TEST_CASE_FIXTURE(tests_dialog_import_t, "a text with something wrong gives no dialog, and says which line and why")
{
	string_t long_line = TestsFormat("K = #FFFFFF\n== a\nK: x\nK: ");
	for(u32 idx = 0;
		idx < 26;
		++idx)
	{
		long_line = TestsFormat("%s0123456789", long_line.to_cstr());
	}
	struct { const char *text; u32 line; const char *error; } wrong[] =
	{
		{ "",                                          0, "there is no dialog in it"         },
		{ "K = #FFFFFF",                               0, "there is no dialog in it"         },
		{ "# only a note",                             0, "there is no dialog in it"         },
		{ "K = red\n== a\nK: x",                       1, "a colour is # and six digits"     },
		{ "K = #FFFFFG\n== a\nK: x",                   1, "K = #FF73BF"                      },
		{ "K = #FFFFFF\nK = #000000",                  2, "K has a colour already"           },
		{ " = #FFFFFF",                                1, "a name goes before the ="         },
		{ "K = #FFFFFF\nK: x",                         2, "this is in no dialog"             },
		{ "K = #FFFFFF\n== the bar\nK: x",             2, "the name of a dialog goes after ==" },
		{ "K = #FFFFFF\n==\nK: x",                     2, "the name of a dialog goes after ==" },
		{ "K = #FFFFFF\n== ../a\nK: x",                2, "the name of a dialog goes after ==" },
		{ "K = #FFFFFF\n== a\nK: x\n== a\nK: x",       4, "there is a a already, in line 2"  },
		{ "K = #FFFFFF\n== a\n\n== b\nK: x",           2, "nobody says anything in a"        },
		{ "K = #FFFFFF\n== a\nK: x\n== b",             4, "nobody says anything in b"        },
		{ "K = #FFFFFF\n== a\nhello",                  3, "nobody says this"                 },
		{ "K = #FFFFFF\n== a\n: hello",                3, "nobody says this"                 },
		{ "K = #FFFFFF\n== a\nK:",                     3, "K says nothing"                   },
		{ "K = #FFFFFF\n== a\nRok: x",                 3, "Rok is not at the top"            },
		{ "K = #FFFFFF\n== a\nK: x\nJ = #FFFFFF",      4, "the colours go at the top"        },
		{ long_line.to_cstr(),                         4, "it is too long, 255 letters"      },
	};
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		INFO(idx);
		CHECK_FALSE(Read(wrong[idx].text));
		CHECK_EQ(import.count, 0u);
		CHECK_EQ(import.error_line, wrong[idx].line);
		CHECK_MESSAGE(TestsContains(import.error, (char*)wrong[idx].error), import.error);
	}
}

TEST_CASE_FIXTURE(tests_dialog_import_t, "a text as big as it can be, and one more: lines of a dialog, who speaks in it, names in the file, and no room")
{
	// One dialog with every line there is place for, by turns; then one more.
	string_t names = TestsFormat("== a\n");
	string_t text = TestsFormat("A = #FFFFFF\n");
	string_t lines = TestsFormat("");
	for(u32 idx = 0;
		idx < DIALOG_LINES_MAX;
		++idx)
	{
		lines = TestsFormat("%sA: %u\n", lines.to_cstr(), idx);
	}
	REQUIRE(Read(TestsFormat("%s%s%s", text.to_cstr(), names.to_cstr(), lines.to_cstr()).to_cstr()));
	CHECK_EQ(DialogLineCount(&import.dialogs[0].dialog), (u32)DIALOG_LINES_MAX);
	CHECK_FALSE(Read(TestsFormat("%s%s%sA: more", text.to_cstr(), names.to_cstr(), lines.to_cstr()).to_cstr()));
	CHECK(TestsContains(import.error, (char*)"a has more than"));

	// More names than in one dialog can be in the file, not in the dialog.
	string_t cast = TestsFormat("");
	string_t speech = TestsFormat("");
	for(u32 idx = 0;
		idx <= DIALOG_SPEAKERS_MAX;
		++idx)
	{
		cast = TestsFormat("%sN%u = #FFFFFF\n", cast.to_cstr(), idx);
		speech = TestsFormat("%sN%u: x\n", speech.to_cstr(), idx);
	}
	CHECK(Read(TestsFormat("%s== a\nN8: x", cast.to_cstr()).to_cstr()));
	CHECK_FALSE(Read(TestsFormat("%s== a\n%s", cast.to_cstr(), speech.to_cstr()).to_cstr()));
	CHECK(TestsContains(import.error, (char*)"speak in a"));

	// Without room for it, it says so: nothing is written past the end.
	u8 memory[512];
	arena_t small = {};
	small.data = memory;
	small.size = sizeof(memory);
	char *some = (char*)"K = #FFFFFF\n== a\nK: x";
	CHECK_FALSE(DialogImportRead(&small, TestsLevelStrings(), some, cstr_size(some), &import));
	CHECK(TestsContains(import.error, (char*)"it is too big"));
	CHECK_EQ(small.used, 0u);
}

TEST_SUITE_END();
