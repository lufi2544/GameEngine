/* The quests (source/game/story/quest_manager.h): whoever talks, uses, defeats or enters only says it, and the quest manager counts it for
 * the quests that wait for that. The rules with quests written here; and the real one of Block 24 from start to end, walking through its
 * levels, with the boxes its blueprints do compared with the approved ones. Compiled here as they are. In process, without a GPU. */

TEST_SUITE_BEGIN("quest");

#define TESTS_QUEST_FIRST  "engine_tests_quest_first.tmp"
#define TESTS_QUEST_SECOND "engine_tests_quest_second.tmp"
#define TESTS_QUEST_BLUEPRINT "engine_tests_quest_blueprint.tmp"

/* Explore over the maps of Block 24, with their blueprints. */
struct tests_quest_t : tests_block24_explore_t
{
	blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t blueprint_scope;

	tests_quest_t() :
		blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager)
	{
		BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
		BlueprintManagerRegister(&blueprint_manager, (blueprint_function_code_t*)k_game_function_code, ArrayCount(k_game_function_code), &state);
	}

	~tests_quest_t()
	{
		PlatformDeleteFile((char*)TESTS_QUEST_FIRST);
		PlatformDeleteFile((char*)TESTS_QUEST_SECOND);
		PlatformDeleteFile((char*)TESTS_QUEST_BLUEPRINT);
	}

	soft_asset_t AddQuest(const char *path, const char *text)
	{
		TestsWriteTextFile((char*)path, TestsFormat("version 1 asset Quest { %s }", text).to_cstr());
		asset_t *asset = &TestsBlock24Registry()->assets[TestsBlock24Registry()->count++];
		*asset = {};
		asset->type = GameType_Quest;
		asset->path = NameFromText(TestsLevelStrings(), (char*)path);
		asset->name = NameText(asset->path);
		soft_asset_t quest = { asset->path };
		return quest;
	}

	void Start()
	{
		QuestManagerInit(&state.quest_manager, &g_engine->shared_data, &g_memory.transient);
	}

	b32 Happened(u32 what, const char *who)
	{
		return QuestManagerHappened(&state.quest_manager, &g_engine->shared_data, what, NameFromText(TestsLevelStrings(), (char*)who), ACTOR_HANDLE_NONE);
	}

	quest_progress_t *Progress(soft_asset_t quest)
	{
		quest_progress_t *progress = QuestManagerFind(&state.quest_manager, quest);
		REQUIRE(progress != nullptr);
		return progress;
	}

	string_t Step()
	{
		static char text[WIDGET_TEXT_MAX];
		return TestsText(QuestManagerWriteStep(&state.quest_manager, &g_engine->shared_data, text, sizeof(text)) ? text : (char*)"");
	}

	string_t Way()
	{
		return TestsBlueprintWay(&blueprint_manager);
	}
};

TEST_CASE_FIXTURE(tests_quest_t, "a step counts what it waits for, by what and by whom, and only its own; the player is told of it once it has begun")
{
	soft_asset_t quest = AddQuest(TESTS_QUEST_FIRST, "title \"Drones\" steps { { text \"Ask\" when Happened_Talked who \"Jax\" }"
	                              "{ text \"Break them\" when Happened_Defeated who \"Drone\" count 3 } { text \"Go home\" when Happened_Entered who \"plaza\" } }");
	Start();
	CHECK_EQ(Step(), "");
	Happened(Happened_Defeated, "Drone"); // too soon
	Happened(Happened_Talked, "Rook");    // not him
	Happened(Happened_Used, "Jax");       // not that
	CHECK_EQ(Progress(quest)->steps_done, 0u);

	CHECK_FALSE(Happened(Happened_Talked, "Jax")); // it has no blueprint: Jax says what he usually says
	CHECK_EQ(Progress(quest)->steps_done, 1u);
	CHECK_EQ(Step(), "Drones: Break them (0/3)");
	Happened(Happened_Defeated, "Drone");
	Happened(Happened_Defeated, "Thug");
	Happened(Happened_Defeated, "Drone");
	CHECK_EQ(Step(), "Drones: Break them (2/3)");
	Happened(Happened_Defeated, "Drone");
	Happened(Happened_Defeated, "Drone"); // one more: it is in another step
	CHECK_EQ(Step(), "Drones: Go home");
	Happened(Happened_Entered, "plaza");
	CHECK(Progress(quest)->b_finished);
	CHECK_EQ(Step(), "");
	Happened(Happened_Talked, "Jax"); // finished is finished
	CHECK_EQ(Progress(quest)->steps_done, 3u);

	QuestManagerHappened(&state.quest_manager, &g_engine->shared_data, Happened_Talked, NAME_NONE, ACTOR_HANDLE_NONE); // nobody: nothing
}

TEST_CASE_FIXTURE(tests_quest_t, "one that needs another waits until it is finished, and what finishes that one does not count for it")
{
	soft_asset_t first = AddQuest(TESTS_QUEST_FIRST, "title \"First\" steps { { when Happened_Talked who \"Jax\" } }");
	soft_asset_t second = AddQuest(TESTS_QUEST_SECOND, "title \"Second\" needs \"" TESTS_QUEST_FIRST "\" steps { { when Happened_Talked who \"Jax\" count 2 } }");
	Start();
	Happened(Happened_Talked, "Jax");
	CHECK(Progress(first)->b_finished);
	CHECK_EQ(Progress(second)->count, 0u);
	Happened(Happened_Talked, "Jax");
	CHECK_EQ(Progress(second)->count, 1u);
	CHECK_FALSE(Progress(second)->b_finished);
	Happened(Happened_Talked, "Jax");
	CHECK(Progress(second)->b_finished);
}

TEST_CASE_FIXTURE(tests_quest_t, "Pixel's chip, from start to end: what each one says, what is given, and every box its blueprints do")
{
	Start();
	u32 credits = state.progress.credits;

	// Before Pixel asks for it, there is no chip.
	Enter("the_drain");
	Tick();
	CHECK(Named("Score chip") == nullptr);
	CHECK_EQ(Way(), "1 OnBegin > 2 QuestIsAt = No > 3 ActorDestroy");
	Leave();
	BlueprintManagerClear(&blueprint_manager);
	BlueprintManagerRegister(&blueprint_manager, (blueprint_function_code_t*)k_game_function_code, ArrayCount(k_game_function_code), &state);

	Enter("block24_market");
	Interact("Pixel");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"quest_chip_ask")); // not what she usually says
	Listen();
	Tick();
	CHECK_EQ(Step(), "Pixel's chip: Look under the tables of The Drain");
	Interact("Pixel");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"market_pixel")); // now she does
	Listen();
	Leave();

	Enter("the_drain");
	Tick();
	REQUIRE(Named("Score chip") != nullptr);
	Interact("Score chip");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"quest_chip_found"));
	Listen();
	Tick();
	CHECK(Named("Score chip") == nullptr);
	Leave();

	Enter("block24_market");
	Interact("Pixel");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"quest_chip_thanks"));
	CHECK_EQ(state.progress.credits, credits); // when it has been said
	Listen();
	Tick();
	CHECK_EQ(state.progress.credits, credits + 50);
	CHECK_EQ(Step(), "");
	Leave();

	// The approved way through: if somebody changes a box and breaks it, it is seen here.
	CHECK_EQ(Way(), "1 OnQuestStep > 2 DialogSay > "
	                "1 OnBegin > 2 QuestIsAt = Yes > 4 OnInteract > 5 ActorDestroy > 3 OnQuestStep > 4 DialogSay > "
	                "5 OnQuestFinished > 6 DialogSay > 7 CreditsGive");
}

TEST_CASE_FIXTURE(tests_quest_t, "what an event says goes by a wire into the boxes after it, and only of the event it began with")
{
	TestsWriteTextFile((char*)TESTS_QUEST_BLUEPRINT, (char*)"version 1 asset Blueprint { nodes {"
	                   "{ id 1 function \"OnQuestStep\" next { 2 } }"
	                   "{ id 2 function \"CreditsGive\" values { { name \"amount\" from 3 } } }"
	                   "{ id 3 function \"Multiply\" values { { name \"a\" from 1 output \"step\" } { name \"b\" text \"10\" } } }"
	                   "{ id 4 function \"OnQuestFinished\" next { 5 } }"
	                   "{ id 5 function \"CreditsGive\" values { { name \"amount\" from 1 output \"step\" } } } } }");
	asset_t *asset = &TestsBlock24Registry()->assets[TestsBlock24Registry()->count++];
	*asset = {};
	asset->type = AssetType_Blueprint;
	asset->path = NameFromText(TestsLevelStrings(), (char*)TESTS_QUEST_BLUEPRINT);
	asset->name = NameText(asset->path);

	u32 credits = state.progress.credits;
	blueprint_call_t call = {};
	call.shared_data = &g_engine->shared_data;
	call.blueprint.path = asset->path;
	CHECK_EQ(OnQuestStep(&call, 3), 1u);
	BlueprintManagerUpdate(&blueprint_manager, 0.1f);
	CHECK_EQ(Way(), "1 OnQuestStep > 2 CreditsGive (amount = 30)");
	CHECK_EQ(state.progress.credits, credits + 30);

	// It began with the other one, that says no step: it ends there.
	CHECK_EQ(OnQuestFinished(&call), 1u);
	BlueprintManagerUpdate(&blueprint_manager, 0.1f);
	CHECK_EQ(Way(), "1 OnQuestStep > 2 CreditsGive (amount = 30) > 4 OnQuestFinished");
	CHECK_EQ(state.progress.credits, credits + 30);
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_quest_t, "the recycler of the example: two credits for each card, calculated by its boxes, and only once")
{
	Start();
	u32 credits = state.progress.credits;
	u32 cards = state.progress.deck.count;
	REQUIRE(cards > 0);
	Enter("blueprint_example");
	Interact("Recycler");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"example_recycler_pay"));
	Listen();
	Tick();
	CHECK_EQ(state.progress.credits, credits + cards * 2);
	Interact("Recycler");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"example_recycler_after"));
	Listen();
	Tick();
	CHECK_EQ(state.progress.credits, credits + cards * 2);

	// The approved way through, with what was calculated. Jax looks around by himself in the same level: his boxes are not looked at.
	CHECK(TestsContains(Way().to_cstr(), TestsFormat("5 CreditsGive (amount = %u)", cards * 2).to_cstr()));
	Leave();
}

TEST_CASE_FIXTURE(tests_quest_t, "every quest there is can be done: its steps wait for somebody, a thing or a level that exists, and its blueprint says it")
{
	u32 count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	name_t *paths = AssetRegistryAssetsOfType(temp_arena, TestsBlock24Registry(), GameType_Quest, &count);
	REQUIRE(count > 0);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		INFO(NameText(paths[idx]));
		soft_asset_t soft = { paths[idx] };
		quest_asset_t *quest = ASSET_GET(&g_engine->shared_data, soft, Quest);
		REQUIRE(quest != nullptr);
		CHECK_FALSE(NameIsNone(quest->title));
		CHECK(QuestStepCount(quest) > 0);
		CHECK((NameIsNone(quest->needs.path) || AssetRegistryIsOfType(TestsBlock24Registry(), quest->needs, GameType_Quest)));
		CHECK((NameIsNone(quest->blueprint.path) || AssetRegistryIsOfType(TestsBlock24Registry(), quest->blueprint, AssetType_Blueprint)));
		for(u32 step_idx = 0;
			step_idx < QuestStepCount(quest);
			++step_idx)
		{
			// Whoever it waits for is in one of the maps.
			quest_step_t *step = &quest->steps[step_idx];
			CAPTURE(step_idx);
			REQUIRE_FALSE(NameIsNone(step->who));
			b32 b_found = (step->when == Happened_Entered) && AssetRegistryFindByName(TestsBlock24Registry(), AssetType_Level, NameText(step->who));
			for(u32 map = 0;
				(map < ArrayCount(k_tests_block24_maps)) && !b_found;
				++map)
			{
				Load(k_tests_block24_maps[map]);
				b_found = (Named(NameText(step->who)) != 0);
			}
			CHECK(b_found);
		}
	}
}

TEST_CASE_FIXTURE(tests_quest_t, "every blueprint of data/: its boxes are functions there are, with values they take and wires to boxes that are there")
{
	u32 count = 0;
	SCRATCH_ARENA(&g_memory.transient);
	name_t *paths = AssetRegistryAssetsOfType(temp_arena, TestsBlock24Registry(), AssetType_Blueprint, &count);
	REQUIRE(count > 0);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		soft_asset_t soft = { paths[idx] };
		blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), soft, AssetType_Blueprint);
		REQUIRE(blueprint != nullptr);
		for(u32 node_idx = 0;
			node_idx < ArrayCount(blueprint->nodes);
			++node_idx)
		{
			blueprint_node_t *node = &blueprint->nodes[node_idx];
			char problem[SERIALIZER_ERROR_MAX];
			if(node->id != 0)
			{
				b32 b_problem = BlueprintNodeProblem(blueprint, node, TestsLevelStrings(), problem);
				CHECK_MESSAGE(!b_problem, NameText(paths[idx]) << ", box " << node->id << ": " << problem);
			}
		}
	}
}

TEST_CASE_FIXTURE(tests_quest_t, "the story, marks, cards and credits from a blueprint; what is taken never goes under zero")
{
	blueprint_call_t call = {};
	call.shared_data = &g_engine->shared_data;
	call.context = &state;
	call.b_first = true;
	state.progress.credits = 30;
	CHECK(CreditsHas(&call, 30));
	CHECK_FALSE(CreditsHas(&call, 31));
	CreditsGive(&call, 5);
	CreditsTake(&call, 15);
	CHECK_EQ(state.progress.credits, 20u);
	CreditsGive(&call, -5); // less than nothing gives nothing
	CreditsTake(&call, -5);
	CHECK_EQ(CreditsCount(&call), 20);
	CreditsTake(&call, 100);
	CHECK_EQ(state.progress.credits, 0u);

	CHECK_FALSE(StoryHasHappened(&call, Story_MetSable));
	StorySetHappened(&call, Story_MetSable);
	CHECK(StoryHasHappened(&call, Story_MetSable));

	name_t key = NameFromText(TestsLevelStrings(), (char*)"found_key");
	CHECK_FALSE(FlagHas(&call, key));
	FlagSet(&call, key);
	FlagSet(&call, key); // once
	CHECK(FlagHas(&call, key));
	CHECK_EQ(state.progress.flag_count, 1u);
	CHECK_FALSE(FlagHas(&call, NAME_NONE));

	u32 cards = state.progress.deck.count;
	CardGive(&call, Card_Hook);
	CHECK_EQ(state.progress.deck.count, cards + 1);

	soft_asset_t none = SOFT_ASSET_NONE;
	CHECK(DialogSay(&call, none)); // nothing to say: it is over, the blueprint goes on

	Enter("block24_market");
	ShopOpen(&call);
	Tick();
	CHECK(CardsScreenIsOpen(&explore.cards_screen));
	Leave();
}

TEST_SUITE_END();
