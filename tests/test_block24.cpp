/* The game's concept, Block 24: the rules of the deck, the shop and what the player has done (source/game/deck/, source/game/story/),
 * walking around (walls, people, doors, whom an E talks to), and its content: every map can be walked, its doors lead somewhere, its
 * dialogs fit on the screen, and both fights can be won and lost. In process, without a GPU. */

TEST_SUITE_BEGIN("block24");

/////////////////////
//// Rules

TEST_CASE("the deck: 25 cards at most, 15 in use at most, never fewer than 5")
{
	deck_t deck;
	DeckStart(&deck);
	CHECK_EQ(deck.count, 10u);
	CHECK_EQ(DeckActiveCount(&deck), 10u);
	while(deck.count < DECK_CARDS_MAX)
	{
		REQUIRE(DeckAdd(&deck, Card_Strike));
	}
	CHECK_FALSE(DeckAdd(&deck, Card_Strike));
	CHECK_FALSE(DeckAdd(&deck, Card_None));
	CHECK_EQ(DeckActiveCount(&deck), (u32)DECK_ACTIVE_MAX); // the ones after are left out
	CHECK_FALSE(DeckToggle(&deck, DECK_CARDS_MAX - 1));     // one more: no
	CHECK(DeckToggle(&deck, 0));
	CHECK(DeckToggle(&deck, DECK_CARDS_MAX - 1));

	u32 cards[DECK_ACTIVE_MAX];
	CHECK_EQ(DeckActiveCards(&deck, cards), (u32)DECK_ACTIVE_MAX);
	CHECK_EQ(cards[0], deck.cards[1].card); // the first one is out

	u32 toggled = 0;
	for(u32 idx = 0;
		idx < deck.count;
		++idx)
	{
		if(deck.cards[idx].b_active && DeckToggle(&deck, idx))
		{
			++toggled;
		}
	}
	CHECK_EQ(toggled, 10u);
	CHECK_EQ(DeckActiveCount(&deck), (u32)DECK_ACTIVE_MIN);

	// Letting go: one that is out, yes; one in use, not with so few.
	u32 last = deck.count - 1;
	CHECK(deck.cards[last].b_active);
	CHECK_FALSE(DeckRemove(&deck, last));
	u32 second = deck.cards[1].card;
	CHECK(DeckRemove(&deck, 0));
	CHECK_EQ(deck.cards[0].card, second); // the rest close up
	CHECK_EQ(deck.count, 24u);
	CHECK_FALSE(DeckRemove(&deck, 24));
}

TEST_CASE("the shop: buys and sells at half, not without credits, room, nor Echo")
{
	progress_t progress;
	ProgressStart(&progress);
	u32 price = BattleCardDesc(Card_Hook)->price;
	progress.credits = price + 5;
	REQUIRE(ShopBuy(&progress, Card_Hook));
	CHECK_EQ(progress.credits, 5u);
	CHECK_EQ(progress.deck.count, 11u);
	CHECK_FALSE(ShopBuy(&progress, Card_Hook));
	CHECK_FALSE(ShopBuy(&progress, Card_Echo)); // not for sale
	REQUIRE(ShopSell(&progress, 10));
	CHECK_EQ(progress.credits, 5u + price / 2);
	CHECK_EQ(progress.deck.count, 10u);

	REQUIRE(DeckAdd(&progress.deck, Card_Echo));
	CHECK_FALSE(ShopSell(&progress, 10));
	CHECK_FALSE(ShopSell(&progress, 11));

	progress.credits = 1000;
	while(progress.deck.count < DECK_CARDS_MAX)
	{
		REQUIRE(ShopBuy(&progress, Card_Nova));
	}
	u32 credits = progress.credits;
	CHECK_FALSE(ShopBuy(&progress, Card_Nova)); // full: nothing is paid
	CHECK_EQ(progress.credits, credits);

	for(u32 idx = 0;
		idx < ShopCardCount();
		++idx)
	{
		card_desc_t *desc = BattleCardDesc(ShopCardAt(idx));
		REQUIRE(desc != nullptr);
		CHECK(desc->price > 0);
	}
}

TEST_CASE("what has happened: a bit per fact; a card won with the deck full waits for room")
{
	progress_t progress;
	ProgressStart(&progress);
	CHECK(StoryHas(&progress, Story_None));
	CHECK_FALSE(StoryHas(&progress, Story_MothDefeated));
	StorySet(&progress, Story_MothDefeated);
	StorySet(&progress, Story_None);
	CHECK(StoryHas(&progress, Story_MothDefeated));
	CHECK_FALSE(StoryHas(&progress, Story_MetSable));

	while(DeckAdd(&progress.deck, Card_Dash))
	{
	}
	ProgressWinCard(&progress, Card_Echo);
	CHECK_EQ(progress.card_waiting, (u32)Card_Echo);
	ProgressTakeWaitingCard(&progress);
	CHECK_EQ(progress.card_waiting, (u32)Card_Echo); // still no room
	REQUIRE(DeckRemove(&progress.deck, DECK_CARDS_MAX - 1));
	ProgressTakeWaitingCard(&progress);
	CHECK_EQ(progress.card_waiting, (u32)Card_None);
	CHECK_EQ(progress.deck.cards[DECK_CARDS_MAX - 1].card, (u32)Card_Echo);
}

TEST_CASE("walking: walls stop, a diagonal slides along them, nobody is walked through; out of a wall one can always go")
{
	static explore_floor_t floor;
	floor = {};
	floor.b_board = true;
	BattleBoardInit(&floor.board, 0, 0, 6, 6);
	floor.board.blocked[BattleBoardIndex(&floor.board, battle_tile_t{ 3, 2 })] = true;
	vec3_t at = { 2.2f, 0.0f, 2.0f };
	vec3_t to = ExploreFloorStep(&floor, at, 0.2f, 0.0f); // into the wall at x 2.5
	CHECK_VEC3(to, 2.2f, 0.0f, 2.0f);
	to = ExploreFloorStep(&floor, at, 0.2f, 0.1f);
	CHECK_VEC3(to, 2.2f, 0.0f, 2.1f); // along it
	to = ExploreFloorStep(&floor, vec3_t{ 0.0f, 0.0f, 0.0f }, -0.4f, 0.0f); // off the board
	CHECK_VEC3(to, 0.0f, 0.0f, 0.0f);
	to = ExploreFloorStep(&floor, vec3_t{ 3.0f, 0.0f, 2.0f }, 0.1f, 0.0f); // it is in the wall
	CHECK_VEC3(to, 3.1f, 0.0f, 2.0f);

	floor.people[0] = { 1.0f, 0.0f, 5.0f };
	floor.people_count = 1;
	to = ExploreFloorStep(&floor, vec3_t{ 1.8f, 0.0f, 5.0f }, -0.1f, 0.0f);
	CHECK_VEC3(to, 1.8f, 0.0f, 5.0f);
	to = ExploreFloorStep(&floor, vec3_t{ 1.8f, 0.0f, 5.0f }, 0.1f, 0.0f);
	CHECK_VEC3(to, 1.9f, 0.0f, 5.0f);
}

/////////////////////
//// Its maps

static const char *k_tests_block24_maps[] = { "block24_plaza", "the_drain", "block24_market", "second_hand", "the_archive" };

/* The game with a map of Block 24 loaded, and the assets of the project. */
struct tests_block24_t : tests_battle_mode_t
{
	tests_subsystem_scope_t registry_scope;
	tests_subsystem_scope_t asset_manager_scope;
	tests_subsystem_scope_t level_scope;
	level_t level;
	reserver_t no_buffer;          // there is no renderer: what the actors send to it is dropped (and logged)
	reserver_t *reserver_before;

	tests_block24_t() :
		registry_scope(Subsystem_AssetRegistry, TestsBlock24Registry()),
		asset_manager_scope(Subsystem_AssetManager, tests_dialog_t::TestsDialogAssetManager()),
		level_scope(Subsystem_Level, &level)
	{
		level = {};
		no_buffer = {};
		no_buffer.id = -1;
		reserver_before = g_engine_reserver;
		g_engine_reserver = &no_buffer;
		AssetRegistryInit(TestsBlock24Registry(), 0, 0);
		REQUIRE(AssetRegistryScan(TestsBlock24Registry(), (char*)"../data", TestsSharedData()));
		arena_t memory = TestsReflectedAssetMemory();
		REQUIRE(AssetManagerInit(tests_dialog_t::TestsDialogAssetManager(), &memory, &g_engine->shared_data));
		ProgressStart(&state.progress);
	}

	~tests_block24_t()
	{
		g_engine_reserver = reserver_before;
		AssetManagerClearReflected(tests_dialog_t::TestsDialogAssetManager());
	}

	/** The Begin of the components of the level that has just been loaded (StoryGate), as the engine does before its mode. */
	void BeginComponents()
	{
		component_manager_t *component_manager = SUBSYSTEM(&g_engine->shared_data, ComponentManager);
		ComponentManagerClear(component_manager);
		ComponentManagerRegister(component_manager, (component_play_callbacks_t*)k_game_component_callbacks, ArrayCount(k_game_component_callbacks),
		                         &memory);
		ComponentManagerBeginNew(component_manager);
		ComponentManagerClear(component_manager);
	}

	static asset_registry_t *TestsBlock24Registry()
	{
		static asset_registry_t registry; // big: not on the stack
		return &registry;
	}

	static asset_registry_t *EmptyRegistry()
	{
		static asset_registry_t registry; // big: not on the stack
		AssetRegistryInit(&registry, 0, 0);
		return &registry;
	}

	/** The actors of that level instead of the ones there are. */
	void Load(const char *name)
	{
		tests_subsystem_scope_t no_assets(Subsystem_AssetRegistry, EmptyRegistry()); // no renderer here: its meshes and textures are not found
		// A new actor manager: the slots of the destroyed ones wait some frames, and here there are none.
		arena_t *sandbox = EngineRequestMemory(enum_memory_sandbox_actor_manager);
		*sandbox = actors.sandbox_before;
		ActorManagerInit(&actors.actor_manager, sandbox, &g_engine->shared_data);
		char path[128];
		text_format(path, sizeof(path), (char*)"../data/levels/%s.level", name);
		if(!PlatformFileExists(path))
		{
			text_format(path, sizeof(path), (char*)"../data/examples/levels/%s.level", name); // one of the examples
		}
		level_desc_t *desc = TestsLevel(0);
		char error[SERIALIZER_ERROR_MAX];
		INFO(path);
		REQUIRE(LevelFileLoad(TestsLevelArena(), path, TestsSharedData(), desc, error));
		lighting_t lighting = {};
		name_t game_mode = {};
		REQUIRE(LevelInstantiate(desc, &actors.actor_manager, &camera, &lighting, &game_mode));
	}

	actor_handle_t *Alive(u32 *count)
	{
		static actor_handle_t handles[TESTS_MAX_ACTORS];
		SCRATCH_ARENA(&g_memory.transient);
		actor_handle_t *alive = ActorManagerAliveActors(temp_arena, &actors.actor_manager, count);
		for(u32 idx = 0;
			idx < *count;
			++idx)
		{
			handles[idx] = alive[idx];
		}
		return handles;
	}

	/** Kira where the player start of the map is. */
	actor_handle_t SpawnPlayer()
	{
		tests_subsystem_scope_t no_assets(Subsystem_AssetRegistry, EmptyRegistry()); // no renderer here: its meshes and textures are not found
		u32 count = 0;
		actor_handle_t *alive = Alive(&count);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			actor_t *actor = ActorManagerFindActor(&actors.actor_manager, alive[idx]);
			if(ACTOR_FIND_COMPONENT(actor, PlayerStart))
			{
				transform_t transform = actor->transform;
				actor_handle_t player = ActorManagerSpawnActor(&actors.actor_manager, (char*)"../data/actors/player_kira.asset", &transform);
				REQUIRE_FALSE(ActorHandleIsNone(player));
				return player;
			}
		}
		REQUIRE_MESSAGE(count == 0xFFFFFFFF, "the map has no player start");
		return ACTOR_HANDLE_NONE;
	}

	void CheckDialog(soft_asset_t dialog)
	{
		if(NameIsNone(dialog.path))
		{
			return;
		}
		INFO(NameText(dialog.path));
		dialog_asset_t *asset = ASSET_GET(&g_engine->shared_data, dialog, Dialog);
		REQUIRE(asset != nullptr);
		CHECK(DialogLineCount(asset) > 0);
		for(u32 idx = 0;
			idx < DialogLineCount(asset);
			++idx)
		{
			CHECK(NameSize(asset->lines[idx].text) < WIDGET_TEXT_MAX); // more would be cut
			CHECK(DialogFindSpeaker(asset, asset->lines[idx].speaker) != nullptr);
		}
	}
};

/** That tile, or one a player on it could stand in to reach that far from it, is walked to. */
static b32
TestsCanReachFrom(battle_board_t *board, battle_reach_t *reach, vec3_t point, f32 radius)
{
	for(u32 z = 0;
		z < board->depth;
		++z)
	{
		for(u32 x = 0;
			x < board->width;
			++x)
		{
			battle_tile_t tile = { (s32)x, (s32)z };
			vec3_t centre = BattleBoardTileCentre(board, tile);
			f32 dx = centre.x - point.x;
			f32 dz = centre.z - point.z;
			if((reach->steps[BattleBoardIndex(board, tile)] >= 0) && (dx * dx + dz * dz <= radius * radius))
			{
				return true;
			}
		}
	}
	return false;
}

TEST_CASE_FIXTURE(tests_block24_t, "the maps: from the player start, everybody and every door is reached; the doors lead to a door; the dialogs fit")
{
	for(u32 map = 0;
		map < ArrayCount(k_tests_block24_maps);
		++map)
	{
		INFO(k_tests_block24_maps[map]);
		Load(k_tests_block24_maps[map]);
		SpawnPlayer();
		static battle_board_t map_board;
		REQUIRE(BattleBoardReadLevel(&map_board, &g_engine->shared_data, &g_memory.transient));
		u32 count = 0;
		actor_handle_t *alive = Alive(&count);

		// Who stands somewhere takes their tile.
		vec3_t start = {};
		struct { u32 level_door; name_t level; } doors[8];
		u32 door_count = 0;
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			actor_t *actor = ActorManagerFindActor(&actors.actor_manager, alive[idx]);
			battle_tile_t tile = {};
			b32 b_on_board = BattleBoardTileAt(&map_board, actor->transform.position, &tile);
			if(ACTOR_FIND_COMPONENT(actor, PlayerStart))
			{
				start = actor->transform.position;
				CHECK(b_on_board);
				CHECK_FALSE(map_board.blocked[BattleBoardIndex(&map_board, tile)]);
			}
			else if(GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger) && b_on_board)
			{
				map_board.occupant[BattleBoardIndex(&map_board, tile)] = 0;
			}
		}
		battle_tile_t start_tile = {};
		REQUIRE(BattleBoardTileAt(&map_board, start, &start_tile));
		static battle_reach_t reach;
		BattleBoardReach(&map_board, start_tile, 200, &reach);

		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			actor_t *actor = ActorManagerFindActor(&actors.actor_manager, alive[idx]);
			dialog_trigger_component_t *trigger = GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger);
			door_component_t *door = GAME_ACTOR_FIND_COMPONENT(actor, Door);
			char *who = NameIsNone(actor->name) ? (char*)"(no name)" : NameText(actor->name);
			INFO(who);
			if(trigger)
			{
				CHECK(TestsCanReachFrom(&map_board, &reach, actor->transform.position, trigger->radius));
				CheckDialog(trigger->dialog);
				CheckDialog(trigger->dialog_after);
			}
			if(door)
			{
				CHECK(TestsCanReachFrom(&map_board, &reach, actor->transform.position, door->radius));
				battle_tile_t tile = {};
				REQUIRE(BattleBoardTileAt(&map_board, actor->transform.position, &tile));
				CHECK_FALSE(map_board.blocked[BattleBoardIndex(&map_board, tile)]); // whoever comes in by it stands there
				CheckDialog(door->locked_dialog);
				REQUIRE(door_count < ArrayCount(doors));
				doors[door_count].level = door->level;
				doors[door_count++].level_door = door->target_door;
			}
			battle_reward_component_t *reward = GAME_ACTOR_FIND_COMPONENT(actor, BattleReward);
			if(reward)
			{
				CheckDialog(reward->dialog);
				CHECK(AssetRegistryFindByName(TestsBlock24Registry(), AssetType_Level, NameText(reward->level)) != nullptr);
			}
		}
		CHECK(door_count > 0);
		for(u32 idx = 0;
			idx < door_count;
			++idx)
		{
			REQUIRE(AssetRegistryFindByName(TestsBlock24Registry(), AssetType_Level, NameText(doors[idx].level)) != nullptr);
			Load(NameText(doors[idx].level));
			CHECK_FALSE(ActorHandleIsNone(ExploreFindDoor(&g_engine->shared_data, &g_memory.transient, doors[idx].level_door)));
		}
	}
}

/* Explore over a map: what the player does is asked with the controls, as the actions do. */
struct tests_block24_explore_t : tests_block24_t
{
	explore_state_t explore;
	game_mode_frame_t explore_frame;
	actor_handle_t player;

	void Enter(const char *name)
	{
		explore = {};
		Load(name);
		BeginComponents();
		player = SpawnPlayer();
		REQUIRE(PlayerControllerPossess(&player_controller, &actors.actor_manager, player));
		explore_frame = frame;
		explore_frame.type = GameModeType_Explore;
		explore_frame.dt = 0.016f;
		ExploreModeOnBegin(&explore_frame, &explore);
	}

	void Leave()
	{
		ExploreModeOnEnd(&explore_frame, &explore);
		DialogStop(&g_engine->shared_data, &state.dialog_player);
		PlayerControllerUnpossess(&player_controller);
	}

	void Tick()
	{
		if(DialogIsActive(&state.dialog_player))
		{
			DialogUpdate(&g_engine->shared_data, &state.dialog_player, state.controls.b_advance, explore_frame.dt);
			GameControlsEndFrame(&state.controls);
		}
		ExploreModeOnUpdate(&explore_frame, &explore);
		BlueprintManagerUpdate(SUBSYSTEM(&g_engine->shared_data, BlueprintManager), explore_frame.dt); // after the mode, as the engine
	}

	actor_t *Named(const char *name)
	{
		u32 count = 0;
		actor_handle_t *alive = Alive(&count);
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			actor_t *actor = ActorManagerFindActor(&actors.actor_manager, alive[idx]);
			if(!NameIsNone(actor->name) && cstr_compare(NameText(actor->name), (char*)name))
			{
				return actor;
			}
		}
		return 0;
	}

	/** Next to whoever (or whatever door) has that name, and E. */
	void Interact(const char *name)
	{
		actor_t *actor = Named(name);
		INFO(name);
		REQUIRE(actor != nullptr);
		transform_t transform = ActorManagerFindActor(&actors.actor_manager, player)->transform;
		transform.position.x = actor->transform.position.x + 0.1f;
		transform.position.z = actor->transform.position.z;
		REQUIRE(ActorManagerActorSetTransform(&actors.actor_manager, player, &transform));
		state.controls.b_interact = true;
		Tick();
	}

	/** Presses until nobody talks. */
	void Listen()
	{
		REQUIRE(DialogIsActive(&state.dialog_player));
		for(u32 press = 0;
			(press < 200) && DialogIsActive(&state.dialog_player);
			++press)
		{
			state.controls.b_advance = true;
			Tick();
		}
		REQUIRE_FALSE(DialogIsActive(&state.dialog_player));
	}

	string_t Requested()
	{
		return TestsText(NameIsNone(level.change.requested) ? (char*)"" : NameText(level.change.requested));
	}
};

TEST_CASE_FIXTURE(tests_block24_explore_t, "the way in: the door is closed until Jax has been talked to; then it asks for the other map, and one arrives at its door")
{
	Enter("block24_plaza");
	Interact("The Drain");
	CHECK(DialogIsActive(&state.dialog_player)); // Rook, or the closed door: not in
	Listen();
	CHECK(Requested() == "");

	Interact("Jax");
	Listen();
	CHECK(StoryHas(&state.progress, Story_MetJax));
	// Rook is next to the door: a bit to its other side.
	actor_t *door = Named("The Drain");
	REQUIRE(door != nullptr);
	transform_t transform = ActorManagerFindActor(&actors.actor_manager, player)->transform;
	transform.position = door->transform.position;
	REQUIRE(ActorManagerActorSetTransform(&actors.actor_manager, player, &transform));
	state.controls.b_interact = true;
	Tick();
	CHECK(Requested() == "../data/levels/the_drain.level");
	CHECK_EQ(state.progress.arrive_door, 1u);
	Leave();

	Enter("the_drain");
	vec3_t arrived = Position(player);
	vec3_t way_out = Named("Way out")->transform.position;
	CHECK_VEC3(arrived, way_out.x, 0.0f, way_out.z);
	CHECK_EQ(state.progress.arrive_door, 0u);
	Leave();
}

TEST_CASE_FIXTURE(tests_block24_explore_t, "who is in the map depends on what has happened, and what they say too")
{
	Enter("the_drain");
	CHECK(Named("Big Moth") != nullptr);
	Leave();
	StorySet(&state.progress, Story_MothDefeated);
	Enter("the_drain");
	CHECK(Named("Big Moth") == nullptr);
	CHECK(Named("Bruiser") == nullptr);
	REQUIRE(Named("Barkeep") != nullptr);
	Interact("Barkeep");
	CHECK(TestsContains(NameText(state.dialog_player.dialog.path), (char*)"drain_barkeep_after"));
	Leave();
	Enter("block24_market");
	Interact("The Archive"); // open now
	CHECK(Requested() == "../data/levels/the_archive.level");
	Leave();
}

TEST_CASE_FIXTURE(tests_block24_explore_t, "the shop opens when Sable has spoken; the deck with its key; closed, one walks again; nothing opens in the air")
{
	Enter("second_hand");
	Interact("Sable");
	Listen();
	REQUIRE(CardsScreenIsOpen(&explore.cards_screen));
	CHECK_EQ(explore.cards_screen.page, (u32)CardsPage_Buy);
	Tick();
	REQUIRE_EQ(explore.cards_screen.shown_count, ShopCardCount());

	// The first one bought, with the widget manager's event as a click on it sends.
	state.progress.credits = 1000;
	widget_event_t clicked = { explore.cards_screen.cards[0], CardWidgetId_Frame, WidgetEvent_Clicked };
	EventManagerBroadcast(TestsWidgetEventManager(), WidgetManagerEvent(TestsWidgetManager()), &clicked);
	Tick();
	CHECK_EQ(state.progress.deck.count, 11u);
	CHECK_EQ(state.progress.deck.cards[10].card, ShopCardAt(0));

	state.controls.b_deck = true;
	Tick();
	CHECK_FALSE(CardsScreenIsOpen(&explore.cards_screen));
	state.controls.b_jump = true;
	Tick();
	CHECK(explore.player.jump_time > 0.0f);
	state.controls.b_deck = true;
	Tick();
	CHECK_FALSE(CardsScreenIsOpen(&explore.cards_screen));
	state.controls.b_interact = true;
	Tick();
	CHECK_FALSE(DialogIsActive(&state.dialog_player)); // nor does anybody talk
	for(u32 tick = 0;
		tick < 60;
		++tick)
	{
		Tick();
	}
	state.controls.b_deck = true;
	Tick();
	REQUIRE(CardsScreenIsOpen(&explore.cards_screen));
	Tick();
	CHECK_EQ(explore.cards_screen.shown_count, 11u);

	// A click leaves a card out.
	clicked.widget = explore.cards_screen.cards[2];
	EventManagerBroadcast(TestsWidgetEventManager(), WidgetManagerEvent(TestsWidgetManager()), &clicked);
	Tick();
	CHECK_FALSE(state.progress.deck.cards[2].b_active);
	Leave();
}

/////////////////////
//// Its fights

/* A fight by the rules, without waiting for anybody to walk: a player that hits what it can and plays the card that hurts or heals most.
 * It is not a good player: if it wins, a person can. */
struct tests_fight_t : tests_block24_t
{
	/** What playing it there is worth: damage done, healing needed, 0 = nothing. */
	s32 CardWorth(u32 user, u32 card, battle_tile_t tile)
	{
		card_desc_t *desc = BattleCardDesc(card);
		if(!desc || !BattleCardCanTarget(&battle.board, &battle.units, user, card, tile))
		{
			return 0;
		}
		battle_tile_t area[BATTLE_CARD_AREA_MAX];
		u32 count = BattleCardArea(&battle.board, card, tile, area);
		s32 worth = 0;
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			u32 there = BattleUnitsAt(&battle.units, &battle.board, area[idx]);
			if(there == BATTLE_NO_UNIT)
			{
				continue;
			}
			battle_unit_t *unit = &battle.units.units[there];
			if(unit->team == UnitTeam_Enemy)
			{
				worth += (desc->damage < unit->health) ? desc->damage : (unit->health + 3);
			}
			else
			{
				s32 missing = unit->max_health - unit->health;
				worth += (desc->heal < missing) ? desc->heal : missing;
			}
		}
		return worth;
	}

	void Falls(u32 fallen)
	{
		for(u32 idx = 0;
			idx < battle.units.count;
			++idx)
		{
			if(fallen & (1u << idx))
			{
				ActorManagerDestroyActor(&actors.actor_manager, battle.units.units[idx].actor);
			}
		}
	}

	void Hit(u32 unit)
	{
		battle_order_t move = BattleAiPickMove(&battle.board, &battle.units, unit);
		if(move.type == BattleOrder_Move)
		{
			BattleUnitsMove(&battle.units, &battle.board, unit, move.path[move.path_count - 1]);
		}
		u32 target = BattleAiPickTarget(&battle.units, unit);
		if(target != BATTLE_NO_UNIT)
		{
			battle_unit_t *it = &battle.units.units[unit];
			if(BattleUnitsDamage(&battle.units, &battle.board, target, it->attack_damage))
			{
				Falls(1u << target);
			}
			else if(it->attack_push > 0)
			{
				BattleUnitsPush(&battle.units, &battle.board, target, it->tile, (s32)it->attack_push);
			}
		}
	}

	void PlayCards()
	{
		for(;;)
		{
			s32 best = 0;
			u32 best_slot = 0;
			u32 best_user = 0;
			battle_tile_t best_tile = {};
			for(u32 slot = 0;
				slot < battle.hand.count;
				++slot)
			{
				if(!BattleHandCanPlay(&battle.hand, slot))
				{
					continue;
				}
				for(u32 user = 0;
					user < battle.units.count;
					++user)
				{
					if(battle.units.units[user].team != UnitTeam_Player)
					{
						continue;
					}
					for(u32 tile = 0;
						tile < battle.board.width * battle.board.depth;
						++tile)
					{
						battle_tile_t at = { (s32)(tile % battle.board.width), (s32)(tile / battle.board.width) };
						s32 worth = CardWorth(user, BattleHandCardPlayed(&battle.hand, slot), at);
						if(worth > best)
						{
							best = worth;
							best_slot = slot;
							best_user = user;
							best_tile = at;
						}
					}
				}
			}
			if(best == 0)
			{
				return;
			}
			u32 fallen = 0;
			u32 card = BattleHandCardPlayed(&battle.hand, best_slot);
			BattleHandPlay(&battle.hand, best_slot);
			BattleCardApply(&battle.board, &battle.units, best_user, card, best_tile, &fallen);
			Falls(fallen);
		}
	}

	/** Who wins it (BattlePhase_Victory, _Defeat), and in how many turns. b_play: false = the player only ends turns. */
	u32 Fight(const char *map, deck_t *deck, u32 seed, b32 b_play, u32 *turns)
	{
		tests_subsystem_scope_t no_assets(Subsystem_AssetRegistry, EmptyRegistry()); // no renderer here: its meshes and textures are not found
		Load(map);
		BeginComponents();
		SpawnPlayer();
		battle = {};
		REQUIRE(BattleUnitsReadLevel(&battle.units, &battle.board, &g_engine->shared_data, &g_memory.transient));
		u32 cards[BATTLE_DECK_MAX];
		REQUIRE_EQ(BattleHandUnitCards(&battle.units, cards), 0u); // the player's own deck
		u32 count = DeckActiveCards(deck, cards);
		BattleHandBegin(&battle.hand, cards, count, seed, k_game_config_default.battle.plays_per_turn);
		BattleTurnsBegin(&battle.turns, &battle.units);
		while(!BattleTurnsCheckEnd(&battle.turns, &battle.units) && (battle.turns.turn < 100))
		{
			u32 team = (battle.turns.phase == BattlePhase_PlayerTurn) ? UnitTeam_Player : UnitTeam_Enemy;
			if(team == UnitTeam_Player)
			{
				BattleHandBeginTurn(&battle.hand);
			}
			for(u32 unit = 0;
				(unit < battle.units.count) && ((team == UnitTeam_Enemy) || b_play);
				++unit)
			{
				battle_unit_t *it = &battle.units.units[unit];
				if(!it->b_alive || (it->team != team))
				{
					continue;
				}
				if(it->b_stunned)
				{
					it->b_stunned = false;
					continue;
				}
				++it->turns_acted;
				BattleAiSummon(&battle.board, &battle.units, unit, &g_engine->shared_data);
				Hit(unit);
			}
			if((team == UnitTeam_Player) && b_play)
			{
				PlayCards();
			}
			BattleTurnsEnd(&battle.turns, &battle.units);
		}
		*turns = battle.turns.turn / 2 + 1;
		u32 phase = battle.turns.phase;
		battle = {};
		return phase;
	}
};

TEST_CASE_FIXTURE(tests_fight_t, "both fights are won by a player that plays (not always), and lost by one that does nothing")
{
	static const char *maps[] = { "the_drain", "the_archive" };
	for(u32 map = 0;
		map < ArrayCount(maps);
		++map)
	{
		INFO(maps[map]);
		deck_t deck;
		DeckStart(&deck);
		if(map == 1)
		{
			// What one has by then: Echo, and what the first fight pays for.
			StorySet(&state.progress, Story_MothDefeated);
			REQUIRE(DeckAdd(&deck, Card_Echo));
			REQUIRE(DeckAdd(&deck, Card_Nova));
			REQUIRE(DeckAdd(&deck, Card_Hook));
		}
		u32 won = 0;
		u32 turns_sum = 0;
		u32 turns = 0;
		for(u32 seed = 1;
			seed <= 20;
			++seed)
		{
			won += (Fight(maps[map], &deck, seed * 7919, true, &turns) == BattlePhase_Victory) ? 1 : 0;
			turns_sum += turns;
		}
		MESSAGE(maps[map], ": ", won, " of 20 won, ", turns_sum / 20, " turns");
		CHECK(won >= 8);
		CHECK_EQ(Fight(maps[map], &deck, 7919, false, &turns), (u32)BattlePhase_Defeat);
	}
}

TEST_CASE_FIXTURE(tests_block24_t, "one who calls others: a new one next to it every so many turns, never more than its most, and it waits a turn")
{
	tests_subsystem_scope_t no_assets(Subsystem_AssetRegistry, EmptyRegistry()); // no renderer here
	Grid(6, 4);
	actor_handle_t boss = Unit(UnitTeam_Enemy, 2.0f, 1.0f, 30, 2, 1, 3);
	summon_component_t summon = { { NameFromText(TestsLevelStrings(), (char*)"../data/actors/enemy_warden.asset") }, 2, 1 };
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, boss, GameType_Summon, &summon));
	Unit(UnitTeam_Player, 5.0f, 3.0f, 50, 3, 1, 4);
	BattleModeOnBegin(&frame, &battle);
	REQUIRE(battle.b_ready);
	battle.units.units[0].turns_acted = 1;
	CHECK_FALSE(BattleAiSummon(&battle.board, &battle.units, 0, &g_engine->shared_data));
	battle.units.units[0].turns_acted = 2;
	REQUIRE(BattleAiSummon(&battle.board, &battle.units, 0, &g_engine->shared_data));
	REQUIRE_EQ(battle.units.count, 3u);
	CHECK(battle.units.units[2].b_stunned);
	CHECK_EQ(BattleTileDistance(battle.units.units[0].tile, battle.units.units[2].tile), 1u);
	battle.units.units[0].turns_acted = 4;
	CHECK_FALSE(BattleAiSummon(&battle.board, &battle.units, 0, &g_engine->shared_data)); // one already
	Update();
	CHECK(WidgetManagerIsAlive(TestsWidgetManager(), battle.hud.bars[2])); // with its health bar
}

TEST_CASE_FIXTURE(tests_battle_mode_t, "won, in a level with a reward: its screen, and closing it the credits, the card, the fact and what is said; lost, nothing")
{
	ProgressStart(&state.progress);
	Grid(6, 4);
	Unit(UnitTeam_Player, 1.0f, 1.0f, 10, 3, 1, 4);
	actor_handle_t enemy = Unit(UnitTeam_Enemy, 2.0f, 1.0f, 1, 2, 1, 3);
	battle_reward_component_t reward = {};
	reward.story = Story_MothDefeated;
	reward.credits = 80;
	reward.card = Card_Echo;
	REQUIRE(ActorManagerActorAddComponent(&actors.actor_manager, enemy, GameType_BattleReward, &reward)); // on one that falls
	BattleModeOnBegin(&frame, &battle);
	REQUIRE(battle.b_ready);
	CHECK(battle.result.b_reward);
	CHECK_EQ(battle.hand.count, 5u); // nobody brings cards: the player's deck

	SUBCASE("won")
	{
		Click(1, 1);
		Click(2, 1);
		Wait(1.0f);
		CHECK_EQ(battle.turns.phase, (u32)BattlePhase_Victory);
		CHECK(WidgetManagerIsAlive(TestsWidgetManager(), battle.result.widget));
		CHECK_FALSE(StoryHas(&state.progress, Story_MothDefeated));
		state.controls.b_end_turn = true;
		Update();
		state.controls.b_end_turn = true;
		Update(); // once only
		CHECK(StoryHas(&state.progress, Story_MothDefeated));
		CHECK_EQ(state.progress.credits, PROGRESS_START_CREDITS + 80u);
		CHECK_EQ(state.progress.deck.count, 11u);
		CHECK_EQ(state.progress.deck.cards[10].card, (u32)Card_Echo);
	}
	SUBCASE("lost")
	{
		BattleUnitsDamage(&battle.units, &battle.board, 0, 100);
		BattleTurnsCheckEnd(&battle.turns, &battle.units);
		Update(); // its blueprint is told
		CHECK_EQ(battle.result.widget.value, 0u);
		Update(); // and then its screen
		CHECK(battle.result.widget.value != 0u);
		state.controls.b_end_turn = true;
		Update();
		CHECK(battle.result.b_done);
		CHECK_FALSE(StoryHas(&state.progress, Story_MothDefeated));
		CHECK_EQ(state.progress.credits, (u32)PROGRESS_START_CREDITS);
		CHECK_EQ(state.progress.deck.count, 10u);
	}
}

TEST_CASE_FIXTURE(tests_battle_mode_t, "an order and End turn in the same frame: the order is carried out, the turn goes on")
{
	Grid(6, 4);
	Unit(UnitTeam_Player, 1.0f, 1.0f, 10, 3, 1, 4);
	Unit(UnitTeam_Enemy, 5.0f, 3.0f, 10, 2, 1, 3);
	BattleModeOnBegin(&frame, &battle);
	Click(1, 1);
	state.controls.b_end_turn = true;
	Click(2, 1);
	CHECK(battle.action.b_running);
	CHECK_EQ(battle.turns.phase, (u32)BattlePhase_PlayerTurn);
}

TEST_CASE("which way somebody looks: to the side of the screen it goes; straight up, down or nowhere it does not turn")
{
	// The isometric camera's: the screen's right goes against x and along z.
	vec3_t right = { -0.7071f, 0.0f, 0.7071f };
	CHECK_EQ(CharacterFacingSide({ 1.0f, 0.0f, 0.0f }, right), CharacterSide_Left);
	CHECK_EQ(CharacterFacingSide({ 0.0f, 0.0f, 5.0f }, right), CharacterSide_Right);
	CHECK_EQ(CharacterFacingSide({ 1.0f, 0.0f, 1.0f }, right), CharacterSide_Same);
	CHECK_EQ(CharacterFacingSide({ -3.0f, 0.0f, -3.1f }, right), CharacterSide_Same); // almost straight
	CHECK_EQ(CharacterFacingSide({}, right), CharacterSide_Same);
}

/** Which way it is drawn: mirrored = looking to the left. */
static b32
TestsBlock24LooksLeft(actor_t *actor)
{
	sprite_component_t *sprite = ACTOR_FIND_COMPONENT(actor, Sprite);
	REQUIRE(sprite != nullptr);
	return sprite->b_mirrored;
}

TEST_CASE_FIXTURE(tests_block24_explore_t, "who talks and who listens look at each other, from either side")
{
	Enter("block24_plaza");
	actor_t *jax = Named("Jax");
	REQUIRE(jax != nullptr);
	CameraGroundAxes(&camera, &player_controller.view_right, &player_controller.view_up);
	vec3_t right = player_controller.view_right;
	for(u32 side = 0;
		side < 2;
		++side)
	{
		CAPTURE(side);
		f32 way = (side == 0) ? 0.5f : -0.5f; // the player at his right, then at his left
		transform_t transform = ActorManagerFindActor(&actors.actor_manager, player)->transform;
		transform.position = { jax->transform.position.x + right.x * way, 0.0f, jax->transform.position.z + right.z * way };
		REQUIRE(ActorManagerActorSetTransform(&actors.actor_manager, player, &transform));
		state.controls.b_interact = true;
		Tick();
		CHECK_EQ(TestsBlock24LooksLeft(jax), side == 1);
		CHECK_EQ(TestsBlock24LooksLeft(ActorManagerFindActor(&actors.actor_manager, player)), side == 0);
		Listen();
	}
	Leave();
}

TEST_CASE_FIXTURE(tests_block24_t, "in a fight they look at the nearest foe, along the way they walk, and at whom they hit")
{
	Load("the_drain");
	SpawnPlayer();
	CameraGroundAxes(&camera, &player_controller.view_right, &player_controller.view_up);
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
	battle_unit_t *it = &units->units[foe];
	actor_t *actor = ActorManagerFindActor(&actors.actor_manager, it->actor);

	// One tile along x is to the left of the screen, one against it to the right.
	for(s32 way = -1;
		way <= 1;
		way += 2)
	{
		CAPTURE(way);
		battle_order_t walk = {};
		walk.type = BattleOrder_Move;
		walk.unit = foe;
		walk.path[0] = { it->tile.x + way, it->tile.z };
		walk.path_count = 1;
		battle_tile_t home = it->tile;
		BattleActionStart(&battle.action, &battle.board, units, &walk, &g_engine->shared_data);
		REQUIRE(BattleActionUpdate(&battle.action, &battle.board, units, &g_engine->shared_data, 0.05f));
		CHECK_EQ(TestsBlock24LooksLeft(actor), way > 0);
		BattleUnitsMove(units, &battle.board, foe, home);

		battle_order_t attack = {};
		attack.type = BattleOrder_Attack;
		attack.unit = foe;
		attack.target = hero;
		units->units[hero].tile = { it->tile.x - way, it->tile.z }; // behind it
		BattleActionStart(&battle.action, &battle.board, units, &attack, &g_engine->shared_data);
		CHECK_EQ(TestsBlock24LooksLeft(actor), way < 0);
	}
	battle = {};
}

TEST_CASE_FIXTURE(tests_block24_t, "who fights has a drawing to stand, to walk, to attack and to be hurt; the last two end, and go back to standing")
{
	u32 fighters = 0;
	for(u32 idx = 0;
		idx < TestsBlock24Registry()->count;
		++idx)
	{
		asset_t *asset = &TestsBlock24Registry()->assets[idx];
		if(asset->type != AssetType_Actor)
		{
			continue;
		}
		char *path = NameText(asset->path);
		INFO(path);
		level_actor_desc_t actor;
		char error[SERIALIZER_ERROR_MAX];
		REQUIRE(ActorAssetLoad(TestsSharedData(), path, &actor, error));
		b32 b_fights = false;
		animation_component_t *component = 0;
		for(u32 component_idx = 0;
			component_idx < actor.component_count;
			++component_idx)
		{
			b_fights = b_fights || (actor.components[component_idx].type == GameType_Unit);
			if(actor.components[component_idx].type == ComponentType_Animation)
			{
				component = (animation_component_t*)actor.components[component_idx].data;
			}
		}
		if(!b_fights)
		{
			continue;
		}
		++fighters;
		REQUIRE(component != nullptr);
		static animation_t animation; // big: not on the stack
		REQUIRE(AnimationAssetLoad(TestsSharedData(), NameText(component->animation), &animation, error));
		CHECK(AnimationFindSheets(&animation, TestsBlock24Registry(), error)); // its drawings fit in its sheet
		for(u32 state_id = CharacterState_Idle;
			state_id <= CharacterState_Hurt;
			++state_id)
		{
			CAPTURE(state_id);
			animation_state_t *state = AnimationFindState(&animation, state_id);
			REQUIRE(state != nullptr);
			b32 b_ends = (state_id == CharacterState_Shoot) || (state_id == CharacterState_Hurt);
			CHECK_EQ((b32)state->b_loop, !b_ends);
			CHECK_EQ(state->next, b_ends ? (u32)CharacterState_Idle : 0u);
			CHECK((!b_ends || ((f32)state->frame_count / state->fps <= BATTLE_ATTACK_SECONDS))); // seen whole
		}
	}
	CHECK(fighters >= 10);
}

TEST_SUITE_END();
