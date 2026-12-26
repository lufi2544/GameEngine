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
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
	tests_subsystem_scope_t blueprint_scope;
	object_manager_t object_manager;
	tests_subsystem_scope_t object_scope;

	/** Way(), without what the widgets do meanwhile (the animation of the dialog's): its boxes are all called ...Widget... */
	string_t WayWithoutWidgets()
	{
		string_t whole = Way();
		string_t rest = TestsText("");
		char step[256];
		u32 size = 0;
		for(char *at = whole.to_cstr();
			;
			++at)
		{
			b32 b_end = (*at == 0) || ((at[0] == ' ') && (at[1] == '>'));
			if(!b_end)
			{
				REQUIRE(size + 1 < sizeof(step));
				step[size++] = *at;
				continue;
			}
			step[size] = 0;
			if(!TestsContains(step, (char*)"Widget"))
			{
				rest = TestsFormat("%s%s%s", rest.to_cstr(), cstr_size(rest.to_cstr()) ? " > " : "", step);
			}
			size = 0;
			if(*at == 0)
			{
				return rest;
			}
			at += 2; // " > "
		}
	}

	tests_quest_t() :
		blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager),
		object_scope(Subsystem_ObjectManager, &object_manager)
	{
		ObjectManagerInit(&object_manager, 0, &g_engine->shared_data);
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
	CHECK_EQ(WayWithoutWidgets(), "1 OnQuestStep > 2 DialogSay > "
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
	quest_asset_t quest = {};
	CHECK_EQ(OnQuestStep(&g_engine->shared_data, 0, &quest, 3), 0u); // it has no blueprint: nobody hears it
	quest.blueprint.path = asset->path;
	CHECK_EQ(OnQuestStep(&g_engine->shared_data, 0, &quest, 3), 1u);
	BlueprintManagerUpdate(&blueprint_manager, 0.1f);
	CHECK_EQ(Way(), "1 OnQuestStep > 2 CreditsGive (amount = 30)");
	CHECK_EQ(state.progress.credits, credits + 30);

	// It began with the other one, that says no step: it ends there.
	CHECK_EQ(OnQuestFinished(&g_engine->shared_data, 0, &quest), 1u);
	BlueprintManagerUpdate(&blueprint_manager, 0.1f);
	CHECK_EQ(Way(), "1 OnQuestStep > 2 CreditsGive (amount = 30) > 4 OnQuestFinished");
	CHECK_EQ(state.progress.credits, credits + 30);
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_quest_t, "a hit in a fight: whoever is still alive is told how much, and its blueprint hears it; who has no Unit, nothing")
{
	Load("the_drain");
	SpawnPlayer();
	battle_units_t *units = &battle.units;
	REQUIRE(BattleUnitsReadLevel(units, &battle.board, &g_engine->shared_data, &g_memory.transient));
	u32 hero = BATTLE_NO_UNIT;
	u32 foe = BATTLE_NO_UNIT;
	for(u32 idx = 0;
		idx < units->count;
		++idx)
	{
		u32 *whose = (units->units[idx].team == UnitTeam_Player) ? &hero : &foe;
		*whose = (*whose == BATTLE_NO_UNIT) ? idx : *whose;
	}
	REQUIRE(hero != BATTLE_NO_UNIT);
	REQUIRE(foe != BATTLE_NO_UNIT);

	// The foe gives as many credits as it is hurt, and whoever did it goes.
	TestsWriteTextFile((char*)TESTS_QUEST_BLUEPRINT, (char*)"version 1 asset Blueprint { nodes { { id 1 function \"OnHit\" next { 2 } }"
	                   "{ id 2 function \"CreditsGive\" next { 3 } values { { name \"amount\" from 1 output \"damage\" } } }"
	                   "{ id 3 function \"ActorDestroy\" values { { name \"(actor)\" from 1 output \"attacker\" } } } } }");
	asset_t *asset = &TestsBlock24Registry()->assets[TestsBlock24Registry()->count++];
	*asset = {};
	asset->type = AssetType_Blueprint;
	asset->path = NameFromText(TestsLevelStrings(), (char*)TESTS_QUEST_BLUEPRINT);
	asset->name = NameText(asset->path);
	blueprint_component_t blueprint = { asset->path };
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, units->units[foe].actor, ComponentType_Blueprint, &blueprint));

	battle_order_t attack = {};
	attack.type = BattleOrder_Attack;
	attack.unit = hero;
	attack.target = foe;
	attack.damage = 1;
	units->units[foe].health = 2;
	u32 credits = state.progress.credits;
	BattleActionStart(&battle.action, &battle.board, units, &attack, &g_engine->shared_data);
	REQUIRE(BattleActionUpdate(&battle.action, &battle.board, units, &g_engine->shared_data, BATTLE_ATTACK_HIT_SECONDS));

	// Its blueprint, with the next frame. (That its code goes before: test_reflection.cpp, the body the tool writes.)
	CHECK_EQ(state.progress.credits, credits);
	BlueprintManagerUpdate(&blueprint_manager, 0.1f);
	CHECK(TestsContains(Way().to_cstr(), (char*)"1 OnHit > 2 CreditsGive (amount = 1)")); // and what the others of the level do
	CHECK_EQ(state.progress.credits, credits + 1);
	CHECK_FALSE(ActorManagerActorIsAlive(&actors.actor_manager, units->units[hero].actor));
	CHECK(ActorManagerActorIsAlive(&actors.actor_manager, units->units[foe].actor));

	// Nobody, and somebody who does not fight, even with a blueprint that waits for it.
	CHECK_EQ(OnHit(&g_engine->shared_data, 0, 1, ACTOR_HANDLE_NONE), 0u);
	actor_t *actor = ActorManagerFindActor(&actors.actor_manager, units->units[foe].actor);
	for(u32 idx = 0;
		idx < actor->components_num;
		++idx)
	{
		if(actor->components[idx].type == GameType_Unit)
		{
			REQUIRE(ActorManagerActorRemoveComponent(&actors.actor_manager, actor->handle, idx));
			break;
		}
	}
	CHECK_EQ(OnHit(&g_engine->shared_data, actor, 1, ACTOR_HANDLE_NONE), 0u);
	battle = {};
}

/* The example of a fight with a blueprint, in the Battle mode as the engine ticks it. */
struct tests_battle_blueprint_t : tests_quest_t
{
	game_mode_manager_t game_mode_manager;
	tests_subsystem_scope_t game_mode_scope;
	game_mode_frame_t battle_frame;

	tests_battle_blueprint_t() :
		game_mode_scope(Subsystem_GameModeManager, &game_mode_manager)
	{
		game_mode_manager = {};
		game_mode_manager.registered.modes[GameModeType_Battle].state_size = sizeof(battle);
		game_mode_manager.registered.state_memory = (u8*)&battle;
		game_mode_manager.registered.active = GameModeType_Battle;
		Load("battle_blueprint_example");
	}

	~tests_battle_blueprint_t()
	{
		DialogStop(&g_engine->shared_data, &state.dialog_player);
		battle = {};
	}

	void BeginBattle()
	{
		battle = {};
		battle_frame = frame;
		battle_frame.type = GameModeType_Battle;
		battle_frame.dt = 0.05f;
		BattleModeOnBegin(&battle_frame, &battle);
		REQUIRE(battle.b_ready);
	}

	void EndBattle()
	{
		BattleModeOnEnd(&battle_frame, &battle);
	}

	void Tick(u32 frames = 1)
	{
		for(u32 idx = 0;
			idx < frames;
			++idx)
		{
			if(DialogIsActive(&state.dialog_player))
			{
				DialogUpdate(&g_engine->shared_data, &state.dialog_player, state.controls.b_advance, battle_frame.dt);
				GameControlsEndFrame(&state.controls);
			}
			BattleModeOnUpdate(&battle_frame, &battle);
			BlueprintManagerUpdate(&blueprint_manager, battle_frame.dt);
		}
	}

	/** The first unit alive of a team. */
	u32 First(u32 team)
	{
		for(u32 idx = 0;
			idx < battle.units.count;
			++idx)
		{
			if(battle.units.units[idx].b_alive && (battle.units.units[idx].team == team))
			{
				return idx;
			}
		}
		return BATTLE_NO_UNIT;
	}

	void Attack(u32 unit, u32 target, s32 damage)
	{
		battle_order_t attack = {};
		attack.type = BattleOrder_Attack;
		attack.unit = unit;
		attack.target = target;
		attack.damage = damage;
		BattleActionStart(&battle.action, &battle.board, &battle.units, &attack, &g_engine->shared_data);
	}

	/** This blueprint, in the file of the test, on the actor of a unit. */
	void Give(u32 unit, const char *nodes)
	{
		TestsWriteTextFile((char*)TESTS_QUEST_BLUEPRINT, TestsFormat("version 1 asset Blueprint { nodes { %s } }", nodes).to_cstr());
		asset_t *asset = &TestsBlock24Registry()->assets[TestsBlock24Registry()->count++];
		*asset = {};
		asset->type = AssetType_Blueprint;
		asset->path = NameFromText(TestsLevelStrings(), (char*)TESTS_QUEST_BLUEPRINT);
		asset->name = NameText(asset->path);
		blueprint_component_t blueprint = { asset->path };
		REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, battle.units.units[unit].actor, ComponentType_Blueprint, &blueprint));
	}
};

TEST_CASE_FIXTURE(tests_battle_blueprint_t, "the example of a fight: the first time it is hit below half its health it talks, while the fight waits, and stuns who hit it; it pays when it falls")
{
	BeginBattle();
	u32 hero = First(UnitTeam_Player);
	u32 brick = First(UnitTeam_Enemy);
	battle_unit_t *units = battle.units.units;
	Attack(hero, brick, 3); // 5 of 8: over half
	Tick(20);
	CHECK_EQ(units[brick].health, 5);
	CHECK_FALSE(DialogIsActive(&state.dialog_player));

	Attack(hero, brick, 2); // 3 of 8
	Tick(20);
	REQUIRE(DialogIsActive(&state.dialog_player));
	CHECK_FALSE(units[hero].b_stunned);
	state.controls.b_end_turn = true; // taken by who talks: the turn stays
	Tick();
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
	for(u32 press = 0;
		(press < 20) && DialogIsActive(&state.dialog_player);
		++press)
	{
		state.controls.b_advance = true;
		Tick();
	}
	Tick(2);
	CHECK(units[hero].b_stunned);

	// Only the first time: it keeps that it talked.
	units[hero].b_stunned = false;
	Attack(hero, brick, 1);
	Tick(20);
	CHECK_FALSE(DialogIsActive(&state.dialog_player));
	CHECK_FALSE(units[hero].b_stunned);

	// It falls: it pays, and leaves.
	u32 credits = state.progress.credits;
	actor_handle_t actor = units[brick].actor;
	Attack(hero, brick, 3);
	Tick(20);
	CHECK_FALSE(units[brick].b_alive);
	CHECK_EQ(state.progress.credits, credits + 5);
	CHECK_FALSE(ActorManagerActorIsAlive(&actors.actor_manager, actor));
	EndBattle();
}

TEST_CASE_FIXTURE(tests_battle_blueprint_t, "the example of a loop: when the second thug falls, each one of its side gets health back, and then it pays; the heroes nothing")
{
	BeginBattle();
	battle_unit_t *units = battle.units.units;
	u32 hero = First(UnitTeam_Player);
	u32 brick = First(UnitTeam_Enemy);
	u32 boss = brick + 1;
	u32 drone = brick + 2;
	REQUIRE_EQ(units[boss].team, (u32)UnitTeam_Enemy);
	REQUIRE_EQ(units[drone].team, (u32)UnitTeam_Enemy);
	units[hero].health = 1;
	units[brick].health = 2;
	units[drone].health = 4;
	u32 credits = state.progress.credits;
	Attack(hero, boss, 100);
	Tick(20);
	CHECK_FALSE(units[boss].b_alive);
	CHECK_EQ(units[brick].health, 5);
	CHECK_EQ(units[drone].health, 5); // its most
	CHECK_EQ(units[hero].health, 1);
	CHECK_EQ(state.progress.credits, credits + 10);

	// The lists of the game.
	unit_list_t enemies = UnitsAll(&battle, true);
	CHECK(ActorHandleEqual(enemies.units[0], units[brick].actor));
	CHECK(ActorHandleEqual(enemies.units[1], units[drone].actor));
	CHECK(ActorHandleEqual(enemies.units[2], ACTOR_HANDLE_NONE));
	CHECK(ActorHandleEqual(UnitsAll(&battle, false).units[0], units[hero].actor));
	card_list_t cards = DeckCards(&state);
	for(u32 idx = 0;
		idx < ArrayCount(cards.cards);
		++idx)
	{
		CHECK_EQ((u32)cards.cards[idx], (idx < state.progress.deck.count) ? state.progress.deck.cards[idx].card : (u32)Card_None);
	}
	CHECK(CardIs(Card_Strike, Card_Strike));
	CHECK_FALSE(CardIs(Card_Strike, Card_Snipe));
	EndBattle();
}

TEST_CASE_FIXTURE(tests_battle_blueprint_t, "the turns are told to the side whose turn it is; a fallen one waits for its blueprint, and a blueprint can end the fight")
{
	// The hero's: on the second turn, it is hurt so much that it falls, and takes a while to leave.
	BeginBattle();
	EndBattle();
	battle = {};
	BattleUnitsReadLevel(&battle.units, &battle.board, &g_engine->shared_data, &g_memory.transient);
	u32 hero = First(UnitTeam_Player);
	Give(hero, "{ id 1 function \"OnTurnStart\" next { 2 } values { { name \"turn\" text \"2\" } } } { id 2 function \"UnitDamage\" values { { name \"amount\" text \"100\" } } }"
	           "{ id 3 function \"OnDied\" next { 4 } } { id 4 function \"WaitSeconds\" values { { name \"seconds\" text \"1\" } } }");
	BeginBattle();
	Tick(2);
	CHECK(battle.units.units[hero].b_alive); // the first turn is not the second
	for(u32 idx = 0;
		idx < battle.units.count;
		++idx)
	{
		battle.units.units[idx].attack_damage = 0; // only the blueprint hurts
		battle.units.units[idx].b_stunned = (battle.units.units[idx].team == UnitTeam_Enemy);
		if((battle.units.units[idx].team == UnitTeam_Player) && (idx != hero))
		{
			BattleUnitsDamage(&battle.units, &battle.board, idx, 100);
		}
	}
	state.controls.b_end_turn = true;
	Tick();
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_EnemyTurn);
	for(u32 frame_idx = 0;
		(frame_idx < 200) && battle.units.units[hero].b_alive;
		++frame_idx)
	{
		Tick();
	}
	CHECK_FALSE(battle.units.units[hero].b_alive);
	CHECK_EQ(BattleTurn(&battle), 2);
	Tick(5);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_Defeat); // nobody gave an order: it is over all the same
	CHECK(ActorManagerActorIsAlive(&actors.actor_manager, battle.units.units[hero].actor));
	Tick(20);
	CHECK_FALSE(ActorManagerActorIsAlive(&actors.actor_manager, battle.units.units[hero].actor));
	EndBattle();
}

/* The same fight, by its GameMode asset: the blueprint of the mode hears it. */
struct tests_battle_mode_blueprint_t : tests_battle_blueprint_t
{
	tests_battle_mode_blueprint_t()
	{
		game_mode_manager.shared_data = &g_engine->shared_data;
		game_mode_manager.registered.active_asset.path = NameFromText(TestsLevelStrings(), (char*)"../data/examples/game_modes/battle_example.asset");
	}

	b32 Says(const char *dialog)
	{
		return DialogIsActive(&state.dialog_player) && TestsContains(NameText(state.dialog_player.dialog.path), (char*)dialog);
	}

	/** Goes on until nobody talks. */
	void Listen()
	{
		for(u32 press = 0;
			(press < 40) && DialogIsActive(&state.dialog_player);
			++press)
		{
			state.controls.b_advance = true;
			Tick();
		}
		CHECK_FALSE(DialogIsActive(&state.dialog_player));
	}

	/** Every unit of a side falls. */
	void Fell(u32 team)
	{
		for(u32 idx = 0;
			idx < battle.units.count;
			++idx)
		{
			if(battle.units.units[idx].b_alive && (battle.units.units[idx].team == team))
			{
				BattleUnitsDamage(&battle.units, &battle.board, idx, 1000);
			}
		}
	}
};

TEST_CASE_FIXTURE(tests_battle_mode_blueprint_t, "the example of a mode's blueprint: it talks when the fight starts, heals the heroes on the player's second turn, and won, it pays before the reward's screen")
{
	BeginBattle();
	battle_unit_t *units = battle.units.units;
	u32 hero = First(UnitTeam_Player);
	u32 enemy = First(UnitTeam_Enemy);
	Tick();
	CHECK(Says("example_fight_start"));
	Listen();
	Tick(5);
	CHECK_FALSE(DialogIsActive(&state.dialog_player)); // the first turn is not the second

	// The enemies' turn does nothing, and is not the player's: nobody talks until the second one is the player's.
	for(u32 idx = 0;
		idx < battle.units.count;
		++idx)
	{
		units[idx].attack_damage = 0;
		units[idx].b_stunned = (units[idx].team == UnitTeam_Enemy);
	}
	units[hero].health = 1;
	units[enemy].health = 1;
	state.controls.b_end_turn = true;
	Tick();
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_EnemyTurn);
	CHECK_FALSE(DialogIsActive(&state.dialog_player));
	for(u32 frame_idx = 0;
		(frame_idx < 200) && !DialogIsActive(&state.dialog_player);
		++frame_idx)
	{
		Tick();
	}
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
	CHECK(Says("example_fight_turn"));
	CHECK_EQ(units[hero].health, 1); // after it is said
	Listen();
	Tick(2);
	CHECK_EQ(units[hero].health, 3);
	CHECK_EQ(units[enemy].health, 1);

	// Won, in a level with a reward: what the blueprint says goes first, and its screen comes when that is over.
	battle.result.b_reward = true;
	u32 credits = state.progress.credits;
	Fell(UnitTeam_Enemy);
	Tick();
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_Victory);
	CHECK(Says("example_fight_won"));
	Tick(5);
	CHECK_EQ(battle.result.widget.value, 0u);
	CHECK_EQ(state.progress.credits, credits);
	Listen();
	Tick(2);
	CHECK(battle.result.widget.value != 0u);
	CHECK_EQ(state.progress.credits, credits + 20);

	// Only once.
	Tick(10);
	CHECK_FALSE(DialogIsActive(&state.dialog_player));
	CHECK_EQ(state.progress.credits, credits + 20);
	EndBattle();
}

TEST_CASE_FIXTURE(tests_battle_mode_blueprint_t, "the example of a mode's blueprint: lost, it says so and asks for the level again; what the last one to fall says is heard before")
{
	BeginBattle();
	Tick();
	Listen();

	// The last hero falls while somebody talks: the end waits for it.
	soft_asset_t last_words = { NameFromText(TestsLevelStrings(), (char*)"../data/examples/dialogs/example_thug.asset") };
	REQUIRE(DialogStart(&g_engine->shared_data, &state.dialog_player, last_words));
	Fell(UnitTeam_Player);
	Tick(5);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_Defeat);
	CHECK(Says("example_thug"));
	for(u32 press = 0;
		(press < 40) && Says("example_thug");
		++press)
	{
		state.controls.b_advance = true;
		Tick();
	}
	Tick();
	CHECK(Says("example_fight_lost"));
	CHECK(Requested() == "");
	Listen();
	Tick(2);
	CHECK(TestsContains(Requested().to_cstr(), "battle_blueprint_example.level"));
	EndBattle();
}

TEST_CASE_FIXTURE(tests_battle_blueprint_t, "how a unit is, healing and stunning it from a blueprint; somebody who does not fight changes nothing")
{
	BeginBattle();
	u32 enemy = First(UnitTeam_Enemy);
	battle_unit_t *unit = &battle.units.units[enemy];
	actor_t *actor = ActorManagerFindActor(&actors.actor_manager, unit->actor);
	unit->health = 2;
	unit_info_t info = UnitInfo(&battle, actor, 0);
	CHECK_EQ(info.health, 2);
	CHECK_EQ(info.max_health, 8);
	CHECK_EQ(info.health_percent, 25);
	CHECK(info.b_enemy);
	CHECK_FALSE(info.b_stunned);
	UnitHeal(&battle, actor, 0, 3);
	UnitStun(&battle, actor, 0);
	CHECK_EQ(unit->health, 5);
	CHECK(UnitInfo(&battle, actor, 0).b_stunned);
	UnitDamage(&g_engine->shared_data, &battle, actor, 0, -4);
	CHECK_EQ(unit->health, 5);

	transform_t transform = TransformIdentity();
	actor_t *nobody = ActorManagerFindActor(&actors.actor_manager, ActorManagerCreateActor(&actors.actor_manager, &transform));
	CHECK_EQ(UnitInfo(&battle, nobody, 0).max_health, 0);
	UnitHeal(&battle, nobody, 0, 3);
	UnitDamage(&g_engine->shared_data, &battle, nobody, 0, 3);
	UnitStun(&battle, nobody, 0);
	EndBattle();
	battle = {};
	CHECK_EQ(BattleTurn(&battle), 0);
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

TEST_CASE_FIXTURE(tests_quest_t, "the terminal of the example: once it has sold what it had, the third time it is used it says something else")
{
	Start();
	ProgressSetFlag(&state.progress, NameFromText(TestsLevelStrings(), (char*)"bought_memory"));
	Enter("blueprint_example");
	const char *said[] = { "example_terminal_after", "example_terminal_after", "example_terminal_again", "example_terminal_again" };
	for(u32 idx = 0;
		idx < ArrayCount(said);
		++idx)
	{
		CAPTURE(idx);
		Interact("Terminal");
		CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)said[idx]));
		Listen();
		Tick();
	}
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

TEST_CASE_FIXTURE(tests_quest_t, "the actors of the levels have what their blueprints need")
{
	const char *levels[] = { "block24_plaza", "the_drain", "block24_market", "second_hand", "the_archive", "blueprint_example", "battle_blueprint_example" };
	u32 checked = 0;
	for(u32 level_idx = 0;
		level_idx < ArrayCount(levels);
		++level_idx)
	{
		Load(levels[level_idx]);
		u32 count = 0;
		actor_handle_t *alive = Alive(&count);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			actor_t *actor = ActorManagerFindActor(&actors.actor_manager, alive[idx]);
			blueprint_component_t *component = (blueprint_component_t*)ACTOR_FIND_COMPONENT(actor, Blueprint);
			if(!component || NameIsNone(component->blueprint))
			{
				continue;
			}
			soft_asset_t soft = { component->blueprint };
			blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), soft, AssetType_Blueprint);
			REQUIRE(blueprint);
			blueprint_needs_t needs;
			BlueprintNeeds(blueprint, &needs);
			char missing[128];
			BlueprintNeedsWriteMissing(&needs, actor, missing, sizeof(missing));
			CHECK_MESSAGE(TestsText(missing) == "", levels[level_idx] << ", " << NameText(component->blueprint) << " needs " << missing);
			CHECK(needs.asset_event == nullptr);
			++checked;
		}
	}
	CHECK(checked > 0);

	// The one of a quest is not an actor's.
	soft_asset_t quest = { NameFromText(TestsLevelStrings(), (char*)"../data/blueprints/quest_pixel_chip.asset") };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), quest, AssetType_Blueprint);
	REQUIRE(blueprint);
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint, &needs);
	CHECK_EQ(needs.asset_type, (u32)GameType_Quest);
	CHECK(needs.asset_event != nullptr);
}

TEST_CASE_FIXTURE(tests_quest_t, "the first level is the main menu: empty, with its mode, and Play goes to a level there is")
{
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t config = {};
	REQUIRE(PlatformReadFile(temp_arena, (char*)"../data/engine.config", &config));
	CHECK(TestsContains((char*)config.data, (char*)"start_level \"main_menu.level\""));
	Load("main_menu");
	u32 count = 0;
	Alive(&count);
	CHECK_EQ(count, 0u);

	soft_asset_t soft = { NameFromText(TestsLevelStrings(), (char*)"../data/widgets/main_menu_blueprint.asset") };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), soft, AssetType_Blueprint);
	REQUIRE(blueprint);
	u32 trips = 0;
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		if((node->id != 0) && cstr_compare(NameText(node->function), (char*)"LevelChange"))
		{
			++trips;
			CHECK(AssetRegistryFindByName(TestsBlock24Registry(), AssetType_Level, NameText(BlueprintFindValue(node, (char*)"level")->text)) != nullptr);
		}
	}
	CHECK_EQ(trips, 1u);

	// What its mode makes is taken away by it too: the menu, that has its background and its rain inside.
	soft = { NameFromText(TestsLevelStrings(), (char*)"../data/blueprints/menu_mode.asset") };
	blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), soft, AssetType_Blueprint);
	REQUIRE(blueprint);
	u32 made = 0;
	u32 destroyed = 0;
	for(u32 idx = 0;
		idx < ArrayCount(blueprint->nodes);
		++idx)
	{
		blueprint_node_t *node = &blueprint->nodes[idx];
		made += ((node->id != 0) && cstr_compare(NameText(node->function), (char*)"WidgetCreate")) ? 1 : 0;
		destroyed += ((node->id != 0) && cstr_compare(NameText(node->function), (char*)"WidgetDestroy")) ? 1 : 0;
	}
	CHECK_EQ(made, 1u);
	CHECK_EQ(destroyed, 1u);
	static widget_asset_t menu;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(&g_engine->shared_data, (char*)"../data/widgets/main_menu.asset", &menu, error));
	REQUIRE_GT(menu.element_count, 2u);
	CHECK(cstr_compare(NameText(menu.elements[0].widget.path), (char*)"../data/widgets/menu_background.asset")); // the first ones: under the rest
	CHECK(cstr_compare(NameText(menu.elements[1].widget.path), (char*)"../data/widgets/menu_rain.asset"));
}

TEST_CASE_FIXTURE(tests_quest_t, "the background of the main menu begins again without a jump: every track ends as it began, but what leaves the screen and the rain")
{
	static widget_asset_t widget;
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(WidgetAssetLoad(&g_engine->shared_data, (char*)"../data/widgets/menu_background.asset", &widget, error));
	REQUIRE_EQ(widget.timeline_count, 1u);
	CHECK(widget.timelines[0].b_loop);
	for(u32 idx = 0;
		idx < widget.track_count;
		++idx)
	{
		widget_track_t *track = &widget.tracks[idx];
		widget_key_t *last = &track->keys[track->key_count - 1];
		CHECK_EQ(track->keys[0].time, 0.0f);
		CHECK_EQ(last->time, widget.timelines[0].seconds);
		if(track->what == WidgetAnimated_X)
		{
			CHECK_GT(F32Abs(last->value - track->keys[0].value), 1279.0f); // a car: from out of the widest screen to out of it
			continue;
		}
		CHECK_EQ(last->value, track->keys[0].value);
	}

	// The rain goes down 4 for each 1 aside, as its drops are drawn, and what repeats of each picture (180 and 360) goes in one turn.
	REQUIRE(WidgetAssetLoad(&g_engine->shared_data, (char*)"../data/widgets/menu_rain.asset", &widget, error));
	CHECK(widget.timelines[0].b_loop);
	REQUIRE_EQ(widget.track_count, 4u);
	CHECK_EQ(widget.tracks[0].keys[1].value, -45.0f);
	CHECK_EQ(widget.tracks[1].keys[1].value, 180.0f);
	CHECK_EQ(widget.tracks[2].keys[1].value, -90.0f);
	CHECK_EQ(widget.tracks[3].keys[1].value, 360.0f);
}

TEST_CASE_FIXTURE(tests_quest_t, "the story, marks, cards and credits from a blueprint; what is taken never goes under zero")
{
	blueprint_call_t call = {};
	call.shared_data = &g_engine->shared_data;
	call.b_first = true;
	state.progress.credits = 30;
	CHECK(CreditsHas(&state, 30));
	CHECK_FALSE(CreditsHas(&state, 31));
	CreditsGive(&state, 5);
	CreditsTake(&state, 15);
	CHECK_EQ(state.progress.credits, 20u);
	CreditsGive(&state, -5); // less than nothing gives nothing
	CreditsTake(&state, -5);
	CHECK_EQ(CreditsCount(&state), 20);
	CreditsTake(&state, 100);
	CHECK_EQ(state.progress.credits, 0u);

	CHECK_FALSE(StoryHasHappened(&state, Story_MetSable));
	StorySetHappened(&state, Story_MetSable);
	CHECK(StoryHasHappened(&state, Story_MetSable));

	name_t key = NameFromText(TestsLevelStrings(), (char*)"found_key");
	CHECK_FALSE(FlagHas(&state, key));
	FlagSet(&state, key);
	FlagSet(&state, key); // once
	CHECK(FlagHas(&state, key));
	CHECK_EQ(state.progress.flag_count, 1u);
	CHECK_FALSE(FlagHas(&state, NAME_NONE));

	u32 cards = state.progress.deck.count;
	CardGive(&state, Card_Hook);
	CHECK_EQ(state.progress.deck.count, cards + 1);

	soft_asset_t none = SOFT_ASSET_NONE;
	CHECK(DialogSay(&call, &state, none)); // nothing to say: it is over, the blueprint goes on

	Enter("block24_market");
	ShopOpen(&state);
	Tick();
	CHECK(CardsScreenIsOpen(&explore.cards_screen));
	Leave();
}

TEST_SUITE_END();
