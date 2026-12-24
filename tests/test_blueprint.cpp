/* blueprint.h: what a blueprint does, box by box. Each one is a file of its own and its way through is compared with an approved one, in
 * text ("1 OnBegin > 2 SpriteIsMirrored = No > 4 WaitSeconds"): it says which box went wrong. No GPU. */

TEST_SUITE_BEGIN("blueprint");

#define TESTS_BLUEPRINT_FILE "engine_tests_blueprint.tmp"

/** The boxes done since the start, in order, "" if none. */
static string_t
TestsBlueprintWay(blueprint_manager_t *blueprint_manager)
{
	string_t way = TestsText("");
	REQUIRE(blueprint_manager->visit_count <= BLUEPRINT_VISITS_MAX); // the ring has them all
	for(u32 idx = 0;
		idx < blueprint_manager->visit_count;
		++idx)
	{
		blueprint_visit_t *visit = &blueprint_manager->visits[idx];
		soft_asset_t soft = { visit->blueprint };
		blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(SUBSYSTEM(&g_engine->shared_data, AssetManager), soft, AssetType_Blueprint);
		blueprint_node_t *node = blueprint ? BlueprintFindNode(blueprint, visit->node) : 0;
		blueprint_function_desc_t *function = node ? BlueprintFunctionFind(NameText(node->function)) : 0;
		REQUIRE(function);
		const char *answer = "";
		if(function->kind == BlueprintFunction_Question)
		{
			answer = visit->output ? " = No" : " = Yes";
		}
		char values[BLUEPRINT_VALUE_TEXT_MAX]; // what came by its wires: "(amount = 20)"
		BlueprintVisitWriteValues(node, visit, values, sizeof(values));
		way = TestsFormat("%s%s%u %s%s%s%s", way.to_cstr(), idx ? " > " : "", visit->node, function->name, values[0] ? " " : "", values, answer);
	}
	return way;
}

/* One actor with a blueprint, a sprite, and its manager. */
struct tests_blueprint_fixture_t
{
	tests_assets_scope_t assets;
	tests_actor_fixture_t actor_fixture;
	tests_subsystem_scope_t actor_scope;
	blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t blueprint_scope;
	actor_manager_t *actor_manager;
	actor_handle_t actor;
	name_t path;

	tests_blueprint_fixture_t() :
		actor_scope(Subsystem_ActorManager, &actor_fixture.actor_manager),
		blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager)
	{
		actor_manager = &actor_fixture.actor_manager;
		actor = actor_fixture.actor.handle;
		arena_t memory = TestsReflectedAssetMemory(); // a copy: AssetManagerInit cuts what it takes
		REQUIRE(AssetManagerInit(assets.asset_manager, &memory, &g_engine->shared_data));
		BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
		path = assets.Add(AssetType_Blueprint, TESTS_BLUEPRINT_FILE, "");
	}

	~tests_blueprint_fixture_t()
	{
		AssetManagerClearReflected(assets.asset_manager);
		PlatformDeleteFile((char*)TESTS_BLUEPRINT_FILE);
	}

	// The file, and the actor with it.
	void Write(const char *nodes)
	{
		string_t text = TestsFormat("version 1\nasset Blueprint { nodes { %s } }", nodes);
		REQUIRE(PlatformWriteFile((char*)TESTS_BLUEPRINT_FILE, text.to_cstr(), cstr_size(text.to_cstr())));
	}

	void Attach(actor_handle_t handle)
	{
		blueprint_component_t component = { path };
		REQUIRE(ActorManagerActorAddComponent(actor_manager, handle, ComponentType_Blueprint, &component));
	}

	void Begin(const char *nodes)
	{
		Write(nodes);
		Attach(actor);
	}

	void AttachSprite(bool b_mirrored)
	{
		sprite_component_t sprite = SpriteComponent();
		sprite.b_mirrored = b_mirrored;
		REQUIRE(RenderMailBoxAsignReserver(&actor_fixture.reserver));
		REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Sprite, &sprite));
		RenderMailBoxReturnReserver(&actor_fixture.reserver);
	}

	void Update(f32 dt)
	{
		REQUIRE(RenderMailBoxAsignReserver(&actor_fixture.reserver));
		BlueprintManagerUpdate(&blueprint_manager, dt);
		RenderMailBoxReturnReserver(&actor_fixture.reserver);
		RenderMailBoxProcessCommands();
	}

	string_t Way()
	{
		return TestsBlueprintWay(&blueprint_manager);
	}
};

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "from box to box: the answer of a question says which way, and a wait stops it")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"SpriteIsMirrored\" next { 3 4 } }"
	      "{ id 3 function \"ActorDestroy\" }"
	      "{ id 4 function \"WaitSeconds\" next { 5 } values { { name \"seconds\" text \"1\" } } }"
	      "{ id 5 function \"SpriteSetMirrored\" next { 6 } values { { name \"b_mirrored\" text \"true\" } } }"
	      "{ id 6 function \"SpriteIsMirrored\" next { 3 4 } }");
	AttachSprite(false);

	Update(0.4f);
	CHECK_EQ(Way(), "1 OnBegin > 2 SpriteIsMirrored = No");
	Update(0.6f);
	CHECK_EQ(Way(), "1 OnBegin > 2 SpriteIsMirrored = No"); // the frame it was entered in does not count
	CHECK_EQ(blueprint_manager.run_count, 1u);
	Update(0.5f);
	CHECK_EQ(Way(), "1 OnBegin > 2 SpriteIsMirrored = No > 4 WaitSeconds > 5 SpriteSetMirrored > 6 SpriteIsMirrored = Yes > 3 ActorDestroy");
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, actor));
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "OnBegin is once for each actor, also one born later, and again when the game starts again")
{
	Begin("{ id 1 function \"OnBegin\" }");
	Update(0.1f);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin");

	transform_t transform = TransformIdentity();
	Attach(ActorManagerCreateActor(actor_manager, &transform));
	Update(0.1f);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 1 OnBegin");

	BlueprintManagerClear(&blueprint_manager);
	CHECK_EQ(Way(), "");
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 1 OnBegin");
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a box may be about another actor, by its name")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"ActorDestroy\" target \"crate\" next { 3 } }"
	      "{ id 3 function \"ActorDestroy\" target \"nobody\" next { 4 } } { id 4 function \"ActorDestroy\" }");
	transform_t transform = TransformIdentity();
	actor_handle_t crate = ActorManagerCreateActor(actor_manager, &transform);
	ActorManagerFindActor(actor_manager, crate)->name = NameFromText(TestsLevelStrings(), (char*)"crate");
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 2 ActorDestroy"); // the third says there is nobody called that, and it ends
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, crate));
	CHECK(ActorManagerActorIsAlive(actor_manager, actor));
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what cannot be done ends it there, and nothing else")
{
	const char *wrong[] =
	{
		"{ id 2 function \"NobodyWroteThis\" next { 3 } }",                                              // no such function
		"{ id 2 next { 3 } }",                                                                           // none at all
		"{ id 2 function \"SpriteIsMirrored\" next { 3 3 } }",                                           // the actor has no Sprite
		"{ id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"soon\" } } }",    // not a number
		"{ id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"1 2\" } } }",     // two
		"{ id 2 function \"WaitSeconds\" next { 3 } values { { name \"minutes\" text \"1\" } } }",       // no such parameter
		"{ id 7 function \"WaitSeconds\" }",                                                             // a wire to no box
		"{ id 2 function \"OnBegin\" next { 3 } }",                                                      // an event in the middle
	};
	Attach(actor);
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		CAPTURE(wrong[idx]);
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } %s { id 3 function \"ActorDestroy\" }", wrong[idx]).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		BlueprintManagerClear(&blueprint_manager);
		Update(0.1f);
		// The event in the middle begins one of its own, which is right: its actor goes.
		if(idx != ArrayCount(wrong) - 1)
		{
			CHECK_EQ(Way(), "1 OnBegin");
			CHECK(ActorManagerActorIsAlive(actor_manager, actor));
		}
		CHECK_EQ(blueprint_manager.run_count, 0u);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a wire that goes back without a wait is cut; with one, it goes on for ever")
{
	SUBCASE("without")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteIsMirrored\" next { 2 2 } }");
		AttachSprite(false);
		Update(0.1f);
		CHECK_EQ(blueprint_manager.visit_count, (u32)BLUEPRINT_BOXES_PER_FRAME);
		CHECK_EQ(blueprint_manager.run_count, 0u);
	}
	SUBCASE("with")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" next { 2 } values { { name \"seconds\" text \"0.1\" } } }");
		for(u32 frame = 0;
			frame < 10;
			++frame)
		{
			Update(0.1f);
		}
		CHECK_EQ(blueprint_manager.visit_count, 10u); // OnBegin, and nine waits
		CHECK_EQ(blueprint_manager.run_count, 1u);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "its actor goes while it waits: it ends with it, but not one that is nobody's")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"0.1\" } } }"
	      "{ id 3 function \"WaitSeconds\" }");
	Update(0.1f);
	blueprint_call_t call = {};
	call.shared_data = &g_engine->shared_data;
	call.blueprint.path = path;
	OnBegin(&call); // to the blueprint itself
	Update(0.0f);
	CHECK_EQ(blueprint_manager.run_count, 2u);
	OnBegin(&call); // while the last one goes on: not again
	CHECK_EQ(blueprint_manager.run_count, 2u);

	ActorManagerDestroyActor(actor_manager, actor);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 1 OnBegin > 2 WaitSeconds > 3 WaitSeconds");
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "its file changes while it waits: it goes on with the new boxes")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"9\" } } }"
	      "{ id 3 function \"ActorDestroy\" }");
	Update(0.1f);
	Write("{ id 1 function \"OnBegin\" } { id 2 function \"WaitSeconds\" next { 4 } } { id 4 function \"WaitSeconds\" }");
	AssetManagerClearReflected(assets.asset_manager); // what its reload does, without waiting for the clock of the files
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 2 WaitSeconds > 4 WaitSeconds");
	CHECK(ActorManagerActorIsAlive(actor_manager, actor));
}

/////////////
/// Values that come by a wire

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a value by a wire: calculated from the ones it needs, instead of the text")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"IsGreater\" next { 3 4 } values { { name \"a\" text \"1\" from 5 } { name \"b\" text \"41\" } } }"
	      "{ id 3 function \"WaitSeconds\" next { 4 } values { { name \"seconds\" from 7 } } }"
	      "{ id 4 function \"SpriteSetMirrored\" }"
	      "{ id 5 function \"Multiply\" values { { name \"a\" from 6 } { name \"b\" from 6 } } }"
	      "{ id 6 function \"Add\" values { { name \"a\" text \"4\" } { name \"b\" text \"3\" } } }"
	      "{ id 7 function \"ToFloat\" values { { name \"value\" text \"0\" } } }");
	AttachSprite(true);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 2 IsGreater (a = 49) = Yes > 3 WaitSeconds (seconds = 0) > 4 SpriteSetMirrored");
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a Wait takes its values when it is entered: a number at random is the same until it is over")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" from 4 } } }"
	      "{ id 3 function \"ActorDestroy\" } { id 4 function \"RandomRangeFloat\" values { { name \"from\" text \"1\" } { name \"to\" text \"2\" } } }");
	blueprint_manager.random = 1234;
	Update(0.1f);
	u32 random = blueprint_manager.random;
	CHECK_NE(random, 1234u);
	REQUIRE_EQ(blueprint_manager.run_count, 1u);
	f32 seconds = *(f32*)blueprint_manager.runs[0].parameters;
	CHECK((seconds >= 1.0f && seconds <= 2.0f));
	Update(0.5f);
	Update(0.4f);
	CHECK_EQ(blueprint_manager.random, random);
	CHECK_EQ(*(f32*)blueprint_manager.runs[0].parameters, seconds);
	Update(1.2f);
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK_EQ(blueprint_manager.visit_count, 3u);
}

TEST_CASE("numbers at random: always between the two, both included, in any order, and the same ones from the same start")
{
	blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t scope(Subsystem_BlueprintManager, &blueprint_manager);
	BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
	CHECK_NE(blueprint_manager.random, 0u);
	blueprint_manager.random = 99;
	blueprint_call_t call = {};
	call.shared_data = &g_engine->shared_data;
	u32 seen = 0;
	for(u32 idx = 0;
		idx < 200;
		++idx)
	{
		s32 number = (idx & 1) ? RandomRange(&call, -1, 2) : RandomRange(&call, 2, -1);
		REQUIRE((number >= -1 && number <= 2));
		seen |= 1u << (number + 1);
		f32 decimals = RandomRangeFloat(&call, 0.5f, 0.75f);
		REQUIRE((decimals >= 0.5f && decimals <= 0.75f));
	}
	CHECK_EQ(seen, 15u); // the four of them
	CHECK_EQ(RandomRange(&call, 7, 7), 7);
	RandomRange(&call, (s32)0x80000000, 0x7FFFFFFF); // the whole of it does not divide by zero
	blueprint_manager.random = 99;
	s32 first = RandomRange(&call, 0, 1000000);
	blueprint_manager.random = 99;
	CHECK_EQ(RandomRange(&call, 0, 1000000), first);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a value of a component, of this actor or of another one, and what cannot be calculated ends it")
{
	const char *wrong[] =
	{
		"{ id 4 function \"Multiply\" values { { name \"a\" from 4 } } }",                                                     // itself
		"{ id 4 function \"Multiply\" values { { name \"a\" from 5 } } } { id 5 function \"Add\" values { { name \"b\" from 4 } } }", // round
		"{ id 4 function \"ToFloat\" }",                                                                                   // another type
		"{ id 4 function \"SpriteIsMirrored\" }",                                                                          // a question gives none
		"{ id 4 function \"NobodyWroteThis\" }",
		"{ id 5 function \"Add\" }",                                                                                       // no box 4
		"{ id 4 function \"Add\" values { { name \"a\" text \"some\" } } }",                                               // its own is wrong
	};
	Attach(actor);
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		CAPTURE(wrong[idx]);
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsEqual\" next { 3 3 } values { { name \"a\" from 4 } } }"
		                  "{ id 3 function \"ActorDestroy\" } %s", wrong[idx]).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		BlueprintManagerClear(&blueprint_manager);
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin");
		CHECK_EQ(blueprint_manager.run_count, 0u);
		CHECK(ActorManagerActorIsAlive(actor_manager, actor));

		// Seen without running it too, in one box or the other.
		blueprint_asset_t *blueprint = BlueprintManagerAsset(&blueprint_manager, path);
		REQUIRE(blueprint);
		b32 b_problem = false;
		char problem[SERIALIZER_ERROR_MAX];
		for(u32 node = 0;
			node < 5;
			++node)
		{
			b_problem = b_problem || ((blueprint->nodes[node].id != 0) && BlueprintNodeProblem(blueprint, &blueprint->nodes[node], TestsLevelStrings(), problem));
		}
		CHECK(b_problem);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a value in the middle of the way is not a step, and one that doubles at each box is cut")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"Add\" next { 3 } } { id 3 function \"ActorDestroy\" }");
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin");

	// Ten boxes, each one twice the next: a thousand calls.
	string_t nodes = TestsText("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsEqual\" values { { name \"a\" from 10 } } }");
	for(u32 id = 10;
		id < 20;
		++id)
	{
		nodes = TestsFormat("%s { id %u function \"Add\" values { { name \"a\" from %u } { name \"b\" from %u } } }", nodes.to_cstr(), id, id + 1, id + 1);
	}
	Write(TestsFormat("%s { id 20 function \"Add\" }", nodes.to_cstr()).to_cstr());
	AssetManagerClearReflected(assets.asset_manager);
	BlueprintManagerClear(&blueprint_manager);
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin");
}

TEST_CASE("the wires of a box: kept when its texts are written, its text back when one goes, and written and read")
{
	string_table_t *strings = TestsLevelStrings();
	name_t a = NameFromText(strings, (char*)"a");
	name_t b = NameFromText(strings, (char*)"b");
	blueprint_node_t node = {};
	node.id = 1;
	node.function = NameFromText(strings, (char*)"Add");
	blueprint_function_desc_t *add = BlueprintFunctionFind((char*)"Add");
	function_Add_t numbers = { 0, 5 };
	BlueprintNodeWriteValues(strings, &node, add, &numbers);
	CHECK(BlueprintNodeWireValue(&node, a, 7, NAME_NONE));
	CHECK(BlueprintNodeWireValue(&node, b, 8, NameFromText(strings, (char*)"step")));
	numbers.b = 6;
	BlueprintNodeWriteValues(strings, &node, add, &numbers);
	REQUIRE(BlueprintFindValue(&node, (char*)"a"));
	CHECK_EQ(BlueprintFindValue(&node, (char*)"a")->from, 7u);
	CHECK_EQ(BlueprintFindValue(&node, (char*)"b")->from, 8u);
	CHECK(TestsText(NameText(BlueprintNodeValue(&node, (char*)"b"))) == "6");

	static blueprint_asset_t blueprint;
	static blueprint_asset_t read;
	blueprint = {};
	blueprint.nodes[0] = node;
	REQUIRE(AssetFileSaveReflected((char*)TESTS_BLUEPRINT_FILE, AssetType_Blueprint, &blueprint));
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 9;
	REQUIRE(AssetFileLoadReflected(TestsSharedData(), (char*)TESTS_BLUEPRINT_FILE, AssetType_Blueprint, &read, error, &warnings));
	CHECK(SerializerMembersEqual(MetaType_blueprint_asset_t, &blueprint, &read));
	PlatformDeleteFile((char*)TESTS_BLUEPRINT_FILE);

	// Without its wire: one with a text has it again, one without is not there.
	CHECK(BlueprintNodeWireValue(&node, a, 0, NAME_NONE));
	CHECK(BlueprintNodeWireValue(&node, b, 0, NAME_NONE));
	CHECK(BlueprintFindValue(&node, (char*)"a") == nullptr);
	CHECK(TestsText(NameText(node.values[0].name)) == "b");
	CHECK(TestsText(NameText(node.values[0].text)) == "6");
	CHECK_EQ(node.values[0].from, 0u);
	CHECK(BlueprintNodeWireValue(&node, a, 0, NAME_NONE)); // it had none
}

TEST_CASE("a blueprint is written and read back the same: arrays inside the structs of an array")
{
	tests_assets_scope_t assets;
	static blueprint_asset_t blueprint;
	static blueprint_asset_t read;
	bytes_set(&blueprint, 0, sizeof(blueprint));
	blueprint_node_t *node = &blueprint.nodes[0];
	node->id = 7;
	node->function = NameFromText(TestsLevelStrings(), (char*)"SpriteIsMirrored");
	node->target = NameFromText(TestsLevelStrings(), (char*)"the \"big\" crate");
	node->x = -120.5f;
	node->next[1] = 9; // only the "no": the first one is written too
	node->values[1].name = NameFromText(TestsLevelStrings(), (char*)"seconds");
	node->values[1].text = NameFromText(TestsLevelStrings(), (char*)"1.5");
	blueprint.nodes[BLUEPRINT_NODES_MAX - 1].id = 128;
	REQUIRE(AssetFileSaveReflected((char*)TESTS_BLUEPRINT_FILE, AssetType_Blueprint, &blueprint));

	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 9;
	REQUIRE(AssetFileLoadReflected(TestsSharedData(), (char*)TESTS_BLUEPRINT_FILE, AssetType_Blueprint, &read, error, &warnings));
	CHECK_EQ(warnings, 0u);
	CHECK(SerializerMembersEqual(MetaType_blueprint_asset_t, &blueprint, &read));

	// A scan only looks at its class: it is too big for what the registry keeps of an asset.
	asset_desc_t asset;
	REQUIRE(AssetFileLoad(TestsSharedData(), (char*)TESTS_BLUEPRINT_FILE, &asset, error));
	CHECK_EQ(asset.type, (u32)AssetType_Blueprint);
	PlatformDeleteFile((char*)TESTS_BLUEPRINT_FILE);
}

TEST_CASE("the values of a box and the struct of its function: there and back")
{
	blueprint_function_desc_t *wait = BlueprintFunctionFind((char*)"WaitSeconds");
	blueprint_function_desc_t *level_change = BlueprintFunctionFind((char*)"LevelChange");
	REQUIRE(wait);
	REQUIRE(level_change);
	char error[SERIALIZER_ERROR_MAX];
	blueprint_node_t node = {};

	function_WaitSeconds_t seconds = { 2.5f };
	BlueprintNodeWriteValues(TestsLevelStrings(), &node, wait, &seconds);
	CHECK(TestsText(NameText(BlueprintNodeValue(&node, (char*)"seconds"))) == "2.5");
	seconds.seconds = 0.0f;
	REQUIRE(BlueprintNodeReadValues(TestsLevelStrings(), &node, wait, &seconds, error));
	CHECK_EQ(seconds.seconds, 2.5f);

	seconds.seconds = 0.0f;
	BlueprintNodeWriteValues(TestsLevelStrings(), &node, wait, &seconds);
	CHECK(NameIsNone(node.values[0].name)); // zero is not written

	function_LevelChange_t level = { NameFromText(TestsLevelStrings(), (char*)"the drain") }; // a name with a space, without quotes
	BlueprintNodeWriteValues(TestsLevelStrings(), &node, level_change, &level);
	level.level = NAME_NONE;
	REQUIRE(BlueprintNodeReadValues(TestsLevelStrings(), &node, level_change, &level, error));
	CHECK(TestsText(NameText(level.level)) == "the drain");
}

TEST_SUITE_END();
