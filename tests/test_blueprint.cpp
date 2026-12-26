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
		char answer[32];
		BlueprintVisitWriteAnswer(function, visit, answer, sizeof(answer));
		char values[BLUEPRINT_VALUE_TEXT_MAX]; // what came by its wires: "(amount = 20)"
		BlueprintVisitWriteValues(node, visit, values, sizeof(values));
		way = TestsFormat("%s%s%u %s%s%s%s", way.to_cstr(), idx ? " > " : "", visit->node, function->name, values[0] ? " " : "", values, answer);
	}
	return way;
}

/* Functions of nobody that have to do with structs, added while it lives: TestsGiveVec3(f32 x) gives (x, 20, how many times it was called), and
 * the event TestsOnMoved says a whole transform. */
static u32 g_tests_struct_calls;

static b32
TestsGiveVec3Bridge(blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result)
{
	++g_tests_struct_calls;
	*(vec3_t*)result = { *(f32*)parameters, 20.0f, (f32)g_tests_struct_calls };
	return true;
}

struct tests_struct_functions_t
{
	blueprint_functions_added_t before;
	blueprint_function_desc_t rows[4];
	blueprint_function_code_t code[3];

	tests_struct_functions_t(blueprint_manager_t *blueprint_manager)
	{
		bytes_set(rows, 0, sizeof(rows));
		rows[0].kind = BlueprintFunction_Value;
		rows[0].name = (char*)"TestsGiveVec3";
		rows[0].help = (char*)"";
		rows[0].parameters = MetaType_vec3_t; // x, that it also gives, and two more
		rows[0].result = MetaType_vec3_t;
		rows[1].kind = BlueprintFunction_Event;
		rows[1].name = (char*)"TestsOnMoved";
		rows[1].help = (char*)"";
		rows[1].parameters = MetaType_transform_t;
		rows[2].kind = BlueprintFunction_Action;
		rows[2].name = (char*)"TestsTakeVec3";
		rows[2].help = (char*)"";
		rows[2].parameters = MetaType_transform_t; // three of them
		rows[3].kind = BlueprintFunction_Value;
		rows[3].name = (char*)"TestsGiveLists";
		rows[3].help = (char*)"";
		rows[3].result = MetaType_blueprint_node_t; // a struct with arrays: next, of numbers, and values, of structs
		code[2] = { (char*)"TestsGiveLists", [](blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result) -> b32
		{
			blueprint_node_t *node = (blueprint_node_t*)result;
			node->values[0].from = 1;
			node->values[2].from = 3; // the one before it is a zero in the middle: it counts
			return true;
		} };
		code[0] = { (char*)"TestsGiveVec3", TestsGiveVec3Bridge };
		code[1] = { (char*)"TestsTakeVec3", [](blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result) -> b32 { return true; } };
		g_tests_struct_calls = 0;
		before = g_blueprint_functions_added;
		BlueprintFunctionsAdd(rows, ArrayCount(rows));
		BlueprintManagerRegister(blueprint_manager, code, ArrayCount(code), 0);
	}

	~tests_struct_functions_t()
	{
		g_blueprint_functions_added = before; // the game's: other suites use them
	}
};

/* An event of a Data Asset ("TestsOnAsset", of InputAction), without the game: with its own row, whatever ran before. The rows there were are back after it. */
struct tests_asset_event_t
{
	blueprint_function_desc_t row;
	blueprint_functions_added_t before;

	tests_asset_event_t()
	{
		row = {};
		row.kind = BlueprintFunction_Event;
		row.name = (char*)"TestsOnAsset";
		row.help = (char*)"";
		row.asset_type = AssetType_InputAction;
		before = g_blueprint_functions_added;
		BlueprintFunctionsAdd(&row, 1);
	}

	~tests_asset_event_t()
	{
		g_blueprint_functions_added = before;
	}
};

/* One actor with a blueprint, a sprite, and its manager. */
struct tests_blueprint_fixture_t
{
	tests_assets_scope_t assets;
	tests_actor_fixture_t actor_fixture;
	tests_subsystem_scope_t actor_scope;
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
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

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what goes wrong is kept with its box, its actor and how many times; it outlives the game, and is forgotten when asked")
{
	ActorManagerFindActor(actor_manager, actor)->name = NameFromText(TestsLevelStrings(), (char*)"brick");
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteSetMirrored\" next { 3 } }"
	      "{ id 3 function \"WaitSeconds\" next { 2 } values { { name \"seconds\" text \"0.1\" } } }");
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, NAME_NONE, 0));
	Update(0.1f);
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, path, 2);
	REQUIRE(error);
	CHECK_EQ(blueprint_manager.error_count, 1u);
	CHECK_EQ(error->count, 1u);
	CHECK(TestsText(error->who) == "brick");
	CHECK(TestsContains(error->text, (char*)"\"Mirror the sprite\" is of Sprite")); // by its title, not as the code calls it
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, path, 1));

	// The same thing again adds to it.
	BlueprintManagerReportAt(&blueprint_manager, path, 2, actor, LogVerbosity_Error, "%s", error->text);
	CHECK_EQ(blueprint_manager.error_count, 1u);
	CHECK_EQ(error->count, 2u);

	// The game stops: they stay. The ones of another blueprint are not touched by this one's.
	BlueprintManagerClear(&blueprint_manager);
	CHECK_EQ(blueprint_manager.run_count, 0u);
	REQUIRE_EQ(blueprint_manager.error_count, 1u);
	name_t other = NameFromText(TestsLevelStrings(), (char*)"other.asset");
	BlueprintManagerReportAt(&blueprint_manager, other, 7, {}, LogVerbosity_Warning, "that");
	CHECK_EQ(BlueprintManagerLastError(&blueprint_manager, NAME_NONE, 0)->node, 7u); // the newest

	// One by one, in the order they happened; one that happens again does not come back.
	u32 more = 0;
	blueprint_error_t *next = BlueprintManagerErrorAfter(&blueprint_manager, 0, &more);
	REQUIRE(next);
	CHECK_EQ(next->node, 2u);
	CHECK_EQ(more, 1u);
	u32 first = next->first;
	BlueprintManagerReportAt(&blueprint_manager, path, 2, actor, LogVerbosity_Error, "%s", next->text);
	next = BlueprintManagerErrorAfter(&blueprint_manager, first, &more);
	REQUIRE(next);
	CHECK_EQ(next->node, 7u);
	CHECK_EQ(more, 0u);
	CHECK_FALSE(BlueprintManagerErrorAfter(&blueprint_manager, next->first, &more));
	BlueprintManagerForgetErrors(&blueprint_manager, path);
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, path, 0));
	CHECK(BlueprintManagerLastError(&blueprint_manager, other, 0));

	// Without room the new one takes the place of the oldest.
	for(u32 idx = 0;
		idx < BLUEPRINT_ERRORS_MAX;
		++idx)
	{
		BlueprintManagerReportAt(&blueprint_manager, path, idx + 1, {}, LogVerbosity_Warning, "that");
	}
	CHECK_EQ(blueprint_manager.error_count, (u32)BLUEPRINT_ERRORS_MAX);
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, other, 0));
	CHECK(BlueprintManagerLastError(&blueprint_manager, path, 1));
	BlueprintManagerForgetErrors(&blueprint_manager, NAME_NONE);
	CHECK_EQ(blueprint_manager.error_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what a function says is of its box, also of the one that only gives a value; out of a blueprint it is of nobody")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsGreater\" next { 3 4 } values { { name \"a\" from 5 } { name \"b\" text \"-1\" } } }"
	      "{ id 3 function \"WaitSeconds\" } { id 4 function \"WaitSeconds\" } { id 5 function \"Divide\" values { { name \"a\" text \"8\" } { name \"b\" from 6 } } } { id 6 function \"Add\" }");
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 2 IsGreater (a = 0) = Yes > 3 WaitSeconds"); // 0 is more than -1: it goes on
	blueprint_error_t *error = BlueprintManagerLastError(&blueprint_manager, path, 5);
	REQUIRE(error);
	CHECK(TestsContains(error->text, (char*)"divides by 0"));
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, path, 2));

	// One that cannot be called is said in it, not in the one that needs what it gives.
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsGreater\" values { { name \"a\" from 5 } } } { id 5 function \"Divide\" }");
	AssetManagerClearReflected(assets.asset_manager);
	BlueprintManagerForgetErrors(&blueprint_manager, NAME_NONE);
	BlueprintManagerClear(&blueprint_manager);
	Update(0.1f);
	CHECK(BlueprintManagerLastError(&blueprint_manager, path, 5));
	CHECK_FALSE(BlueprintManagerLastError(&blueprint_manager, path, 2));

	CHECK(NameIsNone(blueprint_manager.at.blueprint));
	BlueprintManagerReport(&blueprint_manager, LogVerbosity_Warning, "of nobody");
	CHECK_EQ(blueprint_manager.error_count, 1u);
}

TEST_CASE("the sums: by 0 it gives 0, and the lowest number between -1 does not fit in 32 bits")
{
	static blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t scope(Subsystem_BlueprintManager, &blueprint_manager);
	BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
	engine_shared_data_t *shared_data = &g_engine->shared_data;
	CHECK_EQ(Divide(shared_data, 7, 2), 3);
	CHECK_EQ(Divide(shared_data, 7, 0), 0);
	Divide(shared_data, (s32)0x80000000, -1); // it only has to come back
	CHECK_EQ(DivideFloat(shared_data, 7.0f, 2.0f), 3.5f);
	CHECK_EQ(DivideFloat(shared_data, 7.0f, 0.0f), 0.0f);
	CHECK_EQ(SubtractFloat(1.0f, 0.25f), 0.75f);
	CHECK(IsGreaterFloat(0.5f, 0.25f));
	CHECK_FALSE(IsLessFloat(0.5f, 0.25f));
	CHECK(BothYes(true, true));
	CHECK_FALSE(BothYes(true, false));
	CHECK(AnyYes(false, true));
	CHECK_FALSE(AnyYes(false, false));
	CHECK(Opposite(false));
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a comparison of nothing is wrong; with a number written or a wire, it is not")
{
	const char *cases[][2] =
	{
		{ "{ id 2 function \"IsGreater\" }", "compares nothing" },
		{ "{ id 2 function \"IsTrue\" }", "compares nothing" },
		{ "{ id 2 function \"IsLessFloat\" values { { name \"b\" text \"5\" } } }", "compares nothing" },
		{ "{ id 2 function \"IsGreater\" values { { name \"a\" text \"0\" } } }", "" },
		{ "{ id 2 function \"IsGreater\" values { { name \"b\" from 3 } } } { id 3 function \"Add\" }", "" },
		{ "{ id 2 function \"IsTrue\" values { { name \"b_value\" from 3 } } } { id 3 function \"BothYes\" }", "" },
	};
	soft_asset_t soft = { path };
	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } %s", (char*)cases[idx][0]).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		u32 node = 0;
		char problem[SERIALIZER_ERROR_MAX] = {};
		b32 b_wrong = BlueprintFindProblem((blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint), TestsLevelStrings(), &node, problem);
		CAPTURE(idx);
		CAPTURE(problem);
		CHECK_EQ(b_wrong != 0, cases[idx][1][0] != 0);
		CHECK(TestsContains(problem, (char*)cases[idx][1]));
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "Only once: the first time each box is done, for each actor; another box has its own")
{
	// Round and round: box 2 is done again and again, and box 4 only when 2 was done already.
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"OnlyOnce\" next { 3 4 } } { id 4 function \"OnlyOnce\" next { 3 5 } }"
	      "{ id 3 function \"WaitSeconds\" next { 2 } values { { name \"seconds\" text \"0.1\" } } } { id 5 function \"WaitSeconds\" }");
	for(u32 frame = 0;
		frame < 6;
		++frame)
	{
		Update(0.1f);
	}
	CHECK_EQ(Way(), "1 OnBegin > 2 OnlyOnce = Yes > 3 WaitSeconds > 2 OnlyOnce = No > 4 OnlyOnce = Yes > 3 WaitSeconds > 2 OnlyOnce = No > 4 OnlyOnce = No > 5 WaitSeconds");
	CHECK_EQ(blueprint_manager.error_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "its actor goes while it waits: it ends with it, but not one that is nobody's")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" next { 3 } values { { name \"seconds\" text \"0.1\" } } }"
	      "{ id 3 function \"WaitSeconds\" }");
	Update(0.1f);
	soft_asset_t blueprint = { path };
	BlueprintManagerSendEvent(&blueprint_manager, ACTOR_HANDLE_NONE, blueprint, (char*)"OnBegin", 0); // to the blueprint itself
	Update(0.0f);
	CHECK_EQ(blueprint_manager.run_count, 2u);
	BlueprintManagerSendEvent(&blueprint_manager, ACTOR_HANDLE_NONE, blueprint, (char*)"OnBegin", 0); // while the last one goes on: not again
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

/* What the function of the next test was given. */
static blueprint_given_t g_tests_blueprint_given;

static b32
TestsBlueprintBridge(blueprint_call_t *call, blueprint_given_t *given, void *parameters, void *result)
{
	g_tests_blueprint_given = *given;
	return true;
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what a function asks for by its pointers is found before it is called; without it, it is not")
{
	blueprint_function_desc_t function = {};
	function.kind = BlueprintFunction_Action;
	function.name = (char*)"TestsAsks";
	function.bridge = TestsBlueprintBridge;
	blueprint_run_t run = {};
	blueprint_node_t node = {};
	b32 answer = false;
	blueprint_extra_t extra = {};
	char error[SERIALIZER_ERROR_MAX] = {};

	// Its actor, and nobody.
	function.b_actor = true;
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"is about an actor, and there is none"));
	run.actor = actor;
	REQUIRE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(g_tests_blueprint_given.actor == ActorManagerFindActor(actor_manager, actor));

	// Its component.
	function.component = ComponentType_Sprite;
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"is of Sprite, and the actor has none"));
	AttachSprite(true);
	REQUIRE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(((sprite_component_t*)g_tests_blueprint_given.component)->b_mirrored);

	// The state of a game mode, only while it is the one in use.
	game_mode_manager_t game_mode_manager;
	tests_subsystem_scope_t scope(Subsystem_GameModeManager, &game_mode_manager);
	GameModeManagerInit(&game_mode_manager, 0, &g_engine->shared_data);
	u32 state[4] = {};
	game_mode_manager.registered.state_memory = (u8*)state;
	game_mode_manager.registered.modes[2].state_size = sizeof(state);
	game_mode_manager.registered.active = 1;
	function.game_mode = 2;
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"it is not the one in use"));
	game_mode_manager.registered.active = 2;
	REQUIRE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, 0, 0, &answer, error, &extra));
	CHECK(g_tests_blueprint_given.mode_state == (void*)state);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a Data Asset it asks for is read before it is called; none, or one that cannot be read, and it is not")
{
	blueprint_function_desc_t function = {};
	function.kind = BlueprintFunction_Action;
	function.name = (char*)"TestsAsksAsset";
	function.bridge = TestsBlueprintBridge;
	function.parameters = MetaType_blueprint_component_t; // a struct with an asset
	function.asset_types[0] = AssetType_Blueprint;
	function.loaded_count = 1;
	blueprint_run_t run = {};
	blueprint_node_t node = {};
	b32 answer = false;
	blueprint_extra_t extra = {};
	char error[SERIALIZER_ERROR_MAX] = {};
	soft_asset_t parameters = {};
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, &parameters, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"a Blueprint, and it has none"));

	Write("{ id 7 function \"OnBegin\" }");
	parameters.path = path;
	REQUIRE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, &parameters, 0, &answer, error, &extra));
	CHECK_EQ(((blueprint_asset_t*)g_tests_blueprint_given.assets[0])->nodes[0].id, 7u);

	parameters.path = NameFromText(TestsLevelStrings(), (char*)"engine_tests_not_there.tmp");
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, &function, &parameters, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"could not be read"));
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what it needs: the components of its boxes about itself, each one once, and who lacks them; said when the game begins")
{
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"SpriteSetMirrored\" next { 3 } }"
	      "{ id 3 function \"SpriteIsMirrored\" next { 4 } }"
	      "{ id 4 function \"AnimationSetState\" target \"crate\" }" // of another one
	      "{ id 5 function \"NotThere\" }");
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
	REQUIRE(blueprint);
	blueprint_needs_t needs;
	BlueprintNeeds(blueprint, &needs);
	REQUIRE_EQ(needs.component_count, 1u);
	CHECK_EQ(needs.components[0], (u32)ComponentType_Sprite);
	CHECK(needs.asset_event == nullptr);

	// Who lacks it, and the box about another one once it is about itself.
	char text[128];
	CHECK_EQ(BlueprintNeedsWriteMissing(&needs, ActorManagerFindActor(actor_manager, actor), text, sizeof(text)), 1u);
	CHECK(TestsText(text) == "Sprite");
	BlueprintFindNode(blueprint, 4)->target = NAME_NONE;
	BlueprintNeeds(blueprint, &needs);
	CHECK_EQ(BlueprintNeedsWriteMissing(&needs, 0, text, sizeof(text)), 2u);
	CHECK(TestsText(text) == "Sprite, Animation");

	// It is only a warning: it runs, up to the box that needs it.
	Update(0.1f);
	CHECK(TestsContains(Way().to_cstr(), (char*)"1 OnBegin"));
	AttachSprite(false);
	CHECK_EQ(BlueprintNeedsWriteMissing(&needs, ActorManagerFindActor(actor_manager, actor), text, sizeof(text)), 1u);
	CHECK(TestsText(text) == "Animation");
}

/////////////
/// Values that come by a wire

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "the bridges of the wires are only drawn: with them, also wrong ones, it goes the same way")
{
	AttachSprite(false);
	const char *nodes[] =
	{
		"{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteIsMirrored\" next { 0 3 } } { id 3 function \"SpriteSetMirrored\" }",
		"{ id 1 function \"OnBegin\" next { 2 } next_through { 1 } } { id 2 function \"SpriteIsMirrored\" next { 0 3 } next_through { 9 2 } } { id 3 function \"SpriteSetMirrored\" }"
		" } reroutes { { id 1 x 50 y 50 } { id 2 x 90 y 50 through 2 }",
	};
	string_t ways[ArrayCount(nodes)];
	for(u32 idx = 0;
		idx < ArrayCount(nodes);
		++idx)
	{
		BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
		AssetManagerClearReflected(assets.asset_manager);
		Write(nodes[idx]);
		if(idx == 0)
		{
			Attach(actor);
		}
		Update(0.1f);
		Update(0.1f);
		ways[idx] = Way();
	}
	CHECK(TestsContains(ways[0].to_cstr(), (char*)"SpriteSetMirrored"));
	CHECK(ways[0] == ways[1]);
}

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

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a struct is broken: a member, two of the same call, the whole of it, and one that is not there")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"IsGreater\" next { 3 3 } values { { name \"a\" text \"2\" } } }"
	      "{ id 3 function \"WaitSeconds\" next { 5 } values { { name \"seconds\" from 4 } } }"
	      "{ id 4 function \"AddFloat\" values { { name \"a\" from 9 output \"z\" } { name \"b\" from 9 output \"z\" } } }"
	      "{ id 5 function \"TestsTakeVec3\" values { { name \"position\" from 9 } } }"
	      "{ id 9 function \"TestsGiveVec3\" values { { name \"x\" text \"7\" } } }");
	Update(0.1f); // one call for the two wires: 1 + 1
	CHECK_EQ(g_tests_struct_calls, 1u);
	Update(5.0f);
	string_t way = Way();
	CAPTURE(way);
	CHECK(TestsContains(way.to_cstr(), (char*)"3 WaitSeconds (seconds = 2)"));
	CHECK(TestsContains(way.to_cstr(), (char*)"5 TestsTakeVec3 (position = "));
	vec3_t given = *(vec3_t*)blueprint_manager.visits[blueprint_manager.visit_count - 1].parameters;
	CHECK_EQ(given.x, 7.0f);
	CHECK_EQ(given.y, 20.0f);
	CHECK_EQ(given.z, 2.0f); // another box: another call

	// A member that is not there (any more): wrong before it runs, and when it does.
	Write("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"WaitSeconds\" values { { name \"seconds\" from 9 output \"health\" } } }"
	      "{ id 9 function \"TestsGiveVec3\" }");
	AssetManagerClearReflected(assets.asset_manager);
	BlueprintManagerClear(&blueprint_manager);
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
	char problem[SERIALIZER_ERROR_MAX];
	CHECK(BlueprintNodeProblem(blueprint, BlueprintFindNode(blueprint, 2), TestsLevelStrings(), problem));
	CHECK(TestsContains(problem, (char*)"box 9, that does not give it: health"));
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin");
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a list: an array of a struct, into what takes any; how many there are, none, and what is wrong")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"ListIsEmpty\" next { 3 } values { { name \"list\" from 9 output \"next\" } } }"
	      "{ id 3 function \"ListIsEmpty\" next { 0 4 } values { { name \"list\" from 9 output \"values\" } } }"
	      "{ id 4 function \"IsEqual\" values { { name \"a\" from 5 } { name \"b\" text \"3\" } } }"
	      "{ id 5 function \"ListCount\" values { { name \"list\" from 9 output \"values\" } } }"
	      "{ id 9 function \"TestsGiveLists\" }");
	Update(0.1f);
	CHECK_EQ(Way(), "1 OnBegin > 2 ListIsEmpty (list = 0 in it) = Yes > 3 ListIsEmpty (list = 3 in it) = No > 4 IsEqual (a = 3) = Yes");

	// What it is to a wire: a list, and of what.
	soft_asset_t soft = { path };
	blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
	blueprint_node_t *lists = BlueprintFindNode(blueprint, 9);
	name_t values = NameFromText(TestsLevelStrings(), (char*)"values");
	CHECK_EQ(BlueprintNodeOutputType(blueprint, lists, values), (u32)MetaType_blueprint_list_t);
	CHECK_EQ(BlueprintNodeOutputElementType(blueprint, lists, values), (u32)MetaType_blueprint_value_t);
	CHECK_EQ(BlueprintNodeOutputType(blueprint, lists, NameFromText(TestsLevelStrings(), (char*)"id")), (u32)MetaType_u32);

	// One where a number goes, a number where one goes, none, and one written.
	const char *wrong[][2] =
	{
		{ "{ id 2 function \"IsEqual\" values { { name \"a\" from 9 output \"next\" } } }", "Box 2: a is s32, and box 9 gives blueprint_list_t" },
		{ "{ id 2 function \"ListIsEmpty\" values { { name \"list\" from 9 output \"id\" } } }", "Box 2: list is blueprint_list_t, and box 9 gives u32" },
		{ "{ id 2 function \"ListIsEmpty\" }", "needs its list: pull a wire" },
		{ "{ id 2 function \"ListIsEmpty\" values { { name \"list\" text \"3\" } } }", "it cannot be written" },
	};
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } %s { id 9 function \"TestsGiveLists\" }", (char*)wrong[idx][0]).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
		u32 node = 0;
		char problem[SERIALIZER_ERROR_MAX];
		CHECK(BlueprintFindProblem(blueprint, TestsLevelStrings(), &node, problem));
		CAPTURE(problem);
		CHECK(TestsContains(problem, (char*)wrong[idx][1]));
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a loop: once for each, one inside another, by a number, and what is after it when it is done; empty, only that")
{
	tests_struct_functions_t functions(&blueprint_manager);
	SUBCASE("part 1")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"ForEach\" next { 3 4 } values { { name \"list\" from 9 output \"values\" } } }"
		      "{ id 3 function \"IsEqual\" values { { name \"a\" from 8 } { name \"b\" from 2 output \"index\" } } }"
		      "{ id 4 function \"ForEach\" next { 3 5 } values { { name \"list\" from 9 output \"next\" } } }"
		      "{ id 5 function \"IsEqual\" values { { name \"a\" text \"1\" } } }"
		      "{ id 8 function \"Add\" values { { name \"a\" from 2 output \"index\" } { name \"b\" text \"0\" } } }"
		      "{ id 9 function \"TestsGiveLists\" }");
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin > 2 ForEach (list = 3 in it) = 0 > 3 IsEqual (a = 0, b = 0) = Yes > 2 ForEach = 1 > 3 IsEqual (a = 1, b = 1) = Yes > "
		                "2 ForEach = 2 > 3 IsEqual (a = 2, b = 2) = Yes > 2 ForEach = Done > 4 ForEach (list = 0 in it) = Done > 5 IsEqual = No");
		CHECK_EQ(blueprint_manager.run_count, 0u);

	}
	SUBCASE("part 2")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 6 } values { { name \"times\" text \"2\" } } }"
		      "{ id 3 function \"Repeat\" next { 4 } values { { name \"times\" text \"2\" } } }"
		      "{ id 4 function \"IsGreater\" values { { name \"a\" from 2 output \"index\" } { name \"b\" from 3 output \"index\" } } }"
		      "{ id 6 function \"IsEqual\" }");
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin > 2 Repeat = 0 > 3 Repeat = 0 > 4 IsGreater (a = 0, b = 0) = No > 3 Repeat = 1 > 4 IsGreater (a = 0, b = 1) = No > 3 Repeat = Done > "
		                "2 Repeat = 1 > 3 Repeat = 0 > 4 IsGreater (a = 1, b = 0) = Yes > 3 Repeat = 1 > 4 IsGreater (a = 1, b = 1) = No > 3 Repeat = Done > 2 Repeat = Done > 6 IsEqual = Yes");
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "stopping a loop goes on after it, only the one it is in; and something that waits, in each turn")
{
	SUBCASE("part 1")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 6 } values { { name \"times\" text \"2\" } } }"
		      "{ id 3 function \"Repeat\" next { 4 } values { { name \"times\" text \"9\" } } }"
		      "{ id 4 function \"IsEqual\" next { 3 } b_next_stops { true } values { { name \"a\" from 3 output \"index\" } { name \"b\" text \"1\" } } }"
		      "{ id 6 function \"IsEqual\" }");
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin > 2 Repeat = 0 > 3 Repeat = 0 > 4 IsEqual (a = 0) = No > 3 Repeat = 1 > 4 IsEqual (a = 1) = Yes > 3 Repeat = Done > "
		                "2 Repeat = 1 > 3 Repeat = 0 > 4 IsEqual (a = 0) = No > 3 Repeat = 1 > 4 IsEqual (a = 1) = Yes > 3 Repeat = Done > 2 Repeat = Done > 6 IsEqual = Yes");
	}
	SUBCASE("part 2")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 } values { { name \"times\" text \"3\" } } }"
		      "{ id 3 function \"WaitSeconds\" values { { name \"seconds\" text \"1\" } } }");
		Update(0.5f);
		REQUIRE_EQ(blueprint_manager.run_count, 1u);
		CHECK_EQ(blueprint_manager.runs[0].loops[0].index, 0);
		Update(1.1f);
		REQUIRE_EQ(blueprint_manager.run_count, 1u);
		CHECK_EQ(blueprint_manager.runs[0].loops[0].index, 1);
		Update(1.1f);
		Update(1.1f);
		CHECK_EQ(blueprint_manager.run_count, 0u);
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "from a loop inside another, the one outside is stopped: both are over; one that is not in its turns is refused")
{
	SUBCASE("the one outside")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 6 } values { { name \"times\" text \"5\" } } }"
		      "{ id 3 function \"Repeat\" next { 4 } values { { name \"times\" text \"5\" } } }"
		      "{ id 4 function \"IsEqual\" next { 2 } b_next_stops { true } }"
		      "{ id 6 function \"IsEqual\" }");
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin > 2 Repeat = 0 > 3 Repeat = 0 > 4 IsEqual = Yes > 2 Repeat = Done > 6 IsEqual = Yes");
	}
	SUBCASE("not in it")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } b_next_stops { true } } { id 2 function \"Repeat\" next { 3 3 } values { { name \"times\" text \"5\" } } } { id 3 function \"IsEqual\" }");
		Update(0.1f);
		CHECK_EQ(Way(), "1 OnBegin");
	}
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a loop goes through a copy: destroying the actors in its turns skips none, and one that is gone has no turn")
{
	transform_t transform = TransformIdentity();
	actor_handle_t others[4];
	light_component_t light = {};
	for(u32 idx = 0;
		idx < ArrayCount(others);
		++idx)
	{
		others[idx] = ActorManagerCreateActor(actor_manager, &transform);
		REQUIRE(ActorManagerActorAddComponent(actor_manager, others[idx], ComponentType_Light, &light));
	}
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"ForEach\" next { 3 4 } values { { name \"list\" from 9 output \"actors\" } } }"
	      "{ id 3 function \"WaitSeconds\" next { 5 } values { { name \"seconds\" text \"1\" } } }"
	      "{ id 5 function \"ActorDestroy\" values { { name \"(actor)\" from 2 output \"element\" } } }"
	      "{ id 4 function \"IsEqual\" }"
	      "{ id 9 function \"ActorsWith\" values { { name \"component\" text \"Light\" } } }");
	Update(0.1f);
	ActorManagerDestroyActor(actor_manager, others[2]); // while the first one waits
	Update(1.1f);
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, others[0]));
	CHECK(ActorManagerActorIsAlive(actor_manager, others[1]));
	Update(1.1f);
	Update(1.1f);
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, others[1]));
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, others[3]));
	CHECK_EQ(blueprint_manager.run_count, 0u);
	CHECK(TestsContains(Way().to_cstr(), (char*)"2 ForEach = 1 > 3 WaitSeconds > 5 ActorDestroy > 2 ForEach = 3 > ")); // 2 was gone
	CHECK(TestsContains(Way().to_cstr(), (char*)"2 ForEach = Done > 4 IsEqual = Yes"));
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "the tags: the one that has it by a wire, all of them in a loop, the question, and put on and taken off")
{
	transform_t transform = TransformIdentity();
	actor_handle_t others[4];
	const char *tags[] = { "Enemy.Boss", "Enemy", "Player", "Enemy.Thug" };
	for(u32 idx = 0;
		idx < ArrayCount(others);
		++idx)
	{
		others[idx] = ActorManagerCreateActor(actor_manager, &transform);
		REQUIRE(ActorManagerActorAddTag(actor_manager, others[idx], NameFromText(TestsLevelStrings(), (char*)tags[idx])));
	}
	name_t hurt = NameFromText(TestsLevelStrings(), (char*)"Hurt");
	SUBCASE("one, by a wire, and the question")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"ActorTagIs\" next { 3 4 } values { { name \"(actor)\" from 9 } { name \"tag\" text \"Enemy\" } } }"
		      "{ id 3 function \"ActorDestroy\" values { { name \"(actor)\" from 9 } } }"
		      "{ id 4 function \"IsEqual\" }"
		      "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Enemy.Thug\" } } }");
		Update(0.1f);
		CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, others[3]));
		CHECK(ActorManagerActorIsAlive(actor_manager, others[0]));
	}
	SUBCASE("all of them")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"ForEach\" next { 3 5 } values { { name \"list\" from 9 output \"actors\" } } }"
		      "{ id 3 function \"ActorTagAdd\" next { 4 } values { { name \"(actor)\" from 2 output \"element\" } { name \"tag\" text \"Hurt\" } } }"
		      "{ id 4 function \"ActorTagTake\" values { { name \"(actor)\" from 2 output \"element\" } { name \"tag\" text \"Enemy\" } } }"
		      "{ id 5 function \"IsEqual\" }"
		      "{ id 9 function \"ActorsWithTag\" values { { name \"tag\" text \"Enemy\" } } }");
		Update(0.1f);
		for(u32 idx = 0;
			idx < ArrayCount(others);
			++idx)
		{
			CHECK_EQ(ActorHasTag(ActorManagerFindActor(actor_manager, others[idx]), hurt), (b32)(idx != 2));
			CHECK_FALSE(ActorHasTag(ActorManagerFindActor(actor_manager, others[idx]), NameFromText(TestsLevelStrings(), (char*)"Enemy")));
		}
	}
	SUBCASE("nobody has it: what it would be done to is not done")
	{
		Begin("{ id 1 function \"OnBegin\" next { 3 } }"
		      "{ id 3 function \"ActorDestroy\" values { { name \"(actor)\" from 9 } } }"
		      "{ id 9 function \"ActorWithTag\" values { { name \"tag\" text \"Door\" } } }");
		Update(0.1f);
		for(u32 idx = 0;
			idx < ArrayCount(others);
			++idx)
		{
			CHECK(ActorManagerActorIsAlive(actor_manager, others[idx]));
		}
	}
	CHECK_EQ(blueprint_manager.run_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a loop of many turns is spread over the frames; one turn that goes round without waiting ends, and more loops inside than there can be, too")
{
	SUBCASE("part 1")
	{
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 } values { { name \"times\" text \"1000\" } } }"
		      "{ id 3 function \"IsEqual\" }");
		Update(0.1f);
		REQUIRE_EQ(blueprint_manager.run_count, 1u);
		s32 turn = blueprint_manager.runs[0].loops[0].index;
		CHECK(turn > 400);
		CHECK(turn < 600);
		Update(0.1f);
		CHECK_EQ(blueprint_manager.run_count, 0u); // 2000 boxes: two frames
		blueprint_visit_t *last = &blueprint_manager.visits[(blueprint_manager.visit_count - 1) % BLUEPRINT_VISITS_MAX];
		CHECK_EQ(last->node, 2u);
		CHECK_EQ(last->output, 1u);
	}
	SUBCASE("part 2")
	{
		// 3 and 4 go round inside one turn.
		Begin("{ id 1 function \"OnBegin\" next { 2 } }"
		      "{ id 2 function \"Repeat\" next { 3 } values { { name \"times\" text \"5\" } } }"
		      "{ id 3 function \"IsEqual\" next { 4 4 } } { id 4 function \"IsEqual\" next { 3 3 } }");
		u32 before = blueprint_manager.visit_count;
		Update(0.1f);
		CHECK_EQ(blueprint_manager.run_count, 0u);
		CHECK(blueprint_manager.visit_count - before <= BLUEPRINT_BOXES_PER_FRAME + 1);
	}
	SUBCASE("part 3")
	{
		string_t nested = TestsFormat("{ id 1 function \"OnBegin\" next { 2 } }");
		for(u32 idx = 0;
			idx <= BLUEPRINT_LOOPS_MAX;
			++idx)
		{
			nested = TestsFormat("%s { id %u function \"Repeat\" next { %u } values { { name \"times\" text \"2\" } } }", nested.to_cstr(), idx + 2, idx + 3);
		}
		Begin(TestsFormat("%s { id %u function \"IsEqual\" }", nested.to_cstr(), BLUEPRINT_LOOPS_MAX + 3).to_cstr());
		Update(0.1f);
		CHECK_EQ(blueprint_manager.run_count, 0u);
		CHECK_FALSE(TestsContains(Way().to_cstr(), (char*)"IsEqual"));
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what is wrong with a loop is known before it is done: what is not in its turns, nothing to stop, a component there is not")
{
	const char *wrong[][2] =
	{
		{ "{ id 2 function \"Repeat\" next { 0 3 } values { { name \"times\" text \"2\" } } } { id 3 function \"IsEqual\" values { { name \"a\" from 2 output \"index\" } } }",
		  "It uses what box 2 goes through" },
		{ "{ id 2 function \"IsEqual\" next { 3 } b_next_stops { true } values { { name \"a\" text \"1\" } } } { id 3 function \"Repeat\" next { 4 } values { { name \"times\" text \"2\" } } } { id 4 function \"IsEqual\" }",
		  "It stops the loop of box 3, and it is not after" },
		{ "{ id 2 function \"IsEqual\" next { 3 } b_next_stops { true } values { { name \"a\" text \"1\" } } } { id 3 function \"IsEqual\" }", "It stops box 3, that is not a loop" },
		{ "{ id 2 function \"ForEach\" }", "needs its list" },
		{ "{ id 2 function \"ForEach\" next { 3 } values { { name \"list\" from 9 output \"actors\" } } } { id 3 function \"IsEqual\" values { { name \"a\" from 2 output \"element\" } } }"
		  "{ id 9 function \"ActorsWith\" values { { name \"component\" text \"Light\" } } }", "a is s32, and box 2 gives actor_handle_t" },
		{ "{ id 2 function \"ListIsEmpty\" values { { name \"list\" from 9 output \"actors\" } } } { id 9 function \"ActorsWith\" values { { name \"component\" text \"Wings\" } } }",
		  "there is no component Wings" },
		// Two loops that take their list one from the other: neither has one.
		{ "{ id 2 function \"ForEach\" next { 3 } values { { name \"list\" from 3 output \"element\" } } } { id 3 function \"ForEach\" values { { name \"list\" from 2 output \"element\" } } }", "Box " },
	};
	soft_asset_t soft = { path };
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } %s", (char*)wrong[idx][0]).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
		u32 node = 0;
		char problem[SERIALIZER_ERROR_MAX] = {};
		CHECK(BlueprintFindProblem(blueprint, TestsLevelStrings(), &node, problem));
		CAPTURE(problem);
		CHECK(TestsContains(problem, (char*)wrong[idx][1]));
	}
}

TEST_CASE("how many there are in a list: up to the last one that is not zero or, if it says so by its side, that many")
{
	struct tests_counted_t
	{
		s32 points[4];
		u32 points_count;
	};
	member_definition members[] =
	{
		{ (char*)"points", MetaType_s32, OFFSET_OF(tests_counted_t, points), MemberFlag_IsArray, 4 },
		{ (char*)"points_count", MetaType_u32, OFFSET_OF(tests_counted_t, points_count), 0, 0 },
	};
	type_definition type = {};
	type.name = (char*)"tests_counted_t";
	type.size = sizeof(tests_counted_t);
	type.members = members;
	type.flags = TypeFlag_IsStruct;
	tests_counted_t counted = { { 5, 0, 0, 0 }, 3 };

	type.member_count = 2;
	blueprint_list_t list = BlueprintListOfArray(&type, &members[0], &counted);
	CHECK_EQ(list.count, 3u);
	CHECK_EQ(list.element_type, (u32)MetaType_s32);
	CHECK(list.elements == counted.points);
	counted.points_count = 90; // more than there can be
	CHECK_EQ(BlueprintListOfArray(&type, &members[0], &counted).count, 4u);

	type.member_count = 1; // without it
	CHECK_EQ(BlueprintListOfArray(&type, &members[0], &counted).count, 1u);
}

TEST_CASE("a list is only there during the call: no function that waits takes one")
{
	for(u32 idx = 0;
		idx < BlueprintFunctionCount();
		++idx)
	{
		blueprint_function_desc_t *function = BlueprintFunctionAt(idx);
		type_definition *type = ReflectionFindType(function->parameters);
		for(u32 member = 0;
			type && (function->kind == BlueprintFunction_Latent) && (member < type->member_count);
			++member)
		{
			CHECK_MESSAGE(type->members[member].meta_type != MetaType_blueprint_list_t, function->name);
		}
	}
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a struct that an event says: one of its members, the whole of it, and as a filter")
{
	tests_struct_functions_t functions(&blueprint_manager);
	Begin("{ id 1 function \"TestsOnMoved\" next { 2 } }"
	      "{ id 2 function \"TestsTakeVec3\" next { 3 } values { { name \"scale\" from 1 output \"position\" } } }"
	      "{ id 3 function \"WaitSeconds\" values { { name \"seconds\" from 1 output \"position.y\" } } }"
	      "{ id 4 function \"TestsOnMoved\" values { { name \"scale\" text \"{ x 9 y 9 z 9 }\" } } }");
	transform_t moved = TransformIdentity();
	moved.position = { 1.0f, 0.5f, 3.0f };
	CHECK_EQ(BlueprintManagerSendEvent(&blueprint_manager, actor, SOFT_ASSET_NONE, (char*)"TestsOnMoved", &moved), 1u); // not the one of the other scale
	Update(0.1f);
	Update(1.0f);
	string_t way = Way();
	CAPTURE(way);
	CHECK(TestsContains(way.to_cstr(), (char*)"3 WaitSeconds (seconds = 0.5)"));
	vec3_t scale = ((transform_t*)blueprint_manager.visits[1].parameters)->scale;
	CHECK_EQ(scale.x, 1.0f);
	CHECK_EQ(scale.z, 3.0f);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "properties: the logic is shared, what each actor keeps is its own; they begin as the file says, and go with the actor")
{
	// Each time it begins, one more; the second actor starts apart.
	Write(TestsFormat("%s", "{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"PropertyAddNumber\" next { 3 } values { { name \"property\" text \"times\" } { name \"amount\" text \"2\" } } }"
	      "{ id 3 function \"PropertySetNumber\" next { 5 } values { { name \"property\" text \"last\" } { name \"value\" from 4 } } }"
	      "{ id 4 function \"PropertyGetNumber\" values { { name \"property\" text \"times\" } } }"
	      "{ id 5 function \"PropertySetActor\" next { 7 } values { { name \"property\" text \"who\" } { name \"value\" from 6 } } }"
	      "{ id 6 function \"Self\" }"
	      "{ id 7 function \"WaitSeconds\" values { { name \"seconds\" from 8 } } }"
	      "{ id 8 function \"PropertyGetDecimal\" values { { name \"property\" text \"pause\" } } } }"
	      "properties { { name \"times\" type BlueprintProperty_Number text \"5\" } { name \"last\" }"
	      "{ name \"who\" type BlueprintProperty_Actor } { name \"pause\" type BlueprintProperty_Decimal text \"100.5\" }"
	      "{ name \"sure\" type BlueprintProperty_YesNo text \"true\" }").to_cstr());
	AssetManagerClearReflected(assets.asset_manager);
	transform_t transform = TransformIdentity();
	actor_handle_t other = ActorManagerCreateActor(actor_manager, &transform);
	blueprint_component_t component = { path };
	REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Blueprint, &component));
	REQUIRE(ActorManagerActorAddComponent(actor_manager, other, ComponentType_Blueprint, &component));
	Update(0.1f);
	CHECK(TestsContains(Way().to_cstr(), (char*)"2 PropertyAddNumber (property = times)"));
	blueprint_memory_t *memory = BlueprintManagerFindMemory(&blueprint_manager, path, actor);
	blueprint_memory_t *other_memory = BlueprintManagerFindMemory(&blueprint_manager, path, other);
	REQUIRE(memory);
	REQUIRE(other_memory);
	CHECK(memory != other_memory);
	CHECK_EQ(PropertyGetNumber(memory, NameFromText(TestsLevelStrings(), (char*)"times")), 7);
	CHECK_EQ(PropertyGetNumber(memory, NameFromText(TestsLevelStrings(), (char*)"last")), 7);
	CHECK(ActorHandleEqual(PropertyGetActor(memory, NameFromText(TestsLevelStrings(), (char*)"who")), actor));
	CHECK(ActorHandleEqual(PropertyGetActor(other_memory, NameFromText(TestsLevelStrings(), (char*)"who")), other));
	CHECK_EQ(PropertyGetDecimal(memory, NameFromText(TestsLevelStrings(), (char*)"pause")), 100.5f);
	CHECK(PropertyGetYesNo(memory, NameFromText(TestsLevelStrings(), (char*)"sure")));

	// One changes: the other does not. It goes with its actor, and all of it when the game stops.
	PropertySetNumber(memory, NameFromText(TestsLevelStrings(), (char*)"times"), 50);
	CHECK_EQ(PropertyGetNumber(other_memory, NameFromText(TestsLevelStrings(), (char*)"times")), 7);
	ActorManagerDestroyActor(actor_manager, actor);
	Update(0.1f);
	CHECK(BlueprintManagerFindMemory(&blueprint_manager, path, actor) == nullptr);
	CHECK(BlueprintManagerFindMemory(&blueprint_manager, path, other) != nullptr);
	CHECK_EQ(blueprint_manager.memory_count, 1u);
	BlueprintManagerClear(&blueprint_manager);
	CHECK_EQ(blueprint_manager.memory_count, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a property that is a list: put in, asked, gone through and taken off by its boxes; each actor has its own")
{
	transform_t transform = TransformIdentity();
	actor_handle_t other = ActorManagerCreateActor(actor_manager, &transform);
	Write("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"Repeat\" next { 3 4 } values { { name \"times\" text \"3\" } } }"
	      "{ id 3 function \"PropertyListAddNumber\" values { { name \"property\" text \"seen\" } { name \"value\" from 2 output \"index\" } } }"
	      "{ id 4 function \"PropertyListHasNumber\" next { 5 } values { { name \"property\" text \"seen\" } { name \"value\" text \"2\" } } }"
	      "{ id 5 function \"PropertyListTakeNumber\" next { 6 } values { { name \"property\" text \"seen\" } { name \"value\" text \"1\" } } }"
	      "{ id 6 function \"ForEach\" next { 7 8 } values { { name \"list\" from 9 output \"numbers\" } } }"
	      "{ id 7 function \"IsEqual\" values { { name \"a\" from 6 output \"element\" } } }"
	      "{ id 8 function \"PropertyListAddActor\" next { 11 } values { { name \"property\" text \"met\" } { name \"value\" from 10 } } }"
	      "{ id 9 function \"PropertyGetNumbers\" values { { name \"property\" text \"seen\" } } }"
	      "{ id 10 function \"Self\" }"
	      "{ id 11 function \"PropertyListHasActor\" values { { name \"property\" text \"met\" } { name \"value\" from 10 } } } }"
	      "properties { { name \"seen\" type BlueprintProperty_Numbers } { name \"met\" type BlueprintProperty_Actors }");
	AssetManagerClearReflected(assets.asset_manager);
	blueprint_component_t component = { path };
	REQUIRE(ActorManagerActorAddComponent(actor_manager, actor, ComponentType_Blueprint, &component));
	Update(0.1f);
	CHECK(TestsContains(Way().to_cstr(), (char*)"4 PropertyListHasNumber (property = seen) = Yes"));
	CHECK(TestsContains(Way().to_cstr(), (char*)"6 ForEach (list = 2 in it) = 0 > 7 IsEqual (a = 0) = Yes > 6 ForEach = 1 > 7 IsEqual (a = 2) = No > 6 ForEach = Done"));
	CHECK(TestsContains(Way().to_cstr(), (char*)"= Yes"));
	blueprint_memory_t *memory = BlueprintManagerFindMemory(&blueprint_manager, path, actor);
	REQUIRE(memory);

	// The actors: each one once, nobody never, and one that goes from the level goes from it.
	engine_shared_data_t *shared_data = blueprint_manager.shared_data;
	name_t met = NameFromText(TestsLevelStrings(), (char*)"met");
	CHECK(PropertyListHasActor(memory, met, actor));
	PropertyListAddActor(shared_data, memory, met, actor);
	PropertyListAddActor(shared_data, memory, met, ACTOR_HANDLE_NONE);
	PropertyListAddActor(shared_data, memory, met, other);
	blueprint_actors_t actors = PropertyGetActors(shared_data, memory, met);
	CHECK(ActorHandleEqual(actors.actors[0], actor));
	CHECK(ActorHandleEqual(actors.actors[1], other));
	CHECK(ActorHandleEqual(actors.actors[2], ACTOR_HANDLE_NONE));
	ActorManagerDestroyActor(actor_manager, other);
	CHECK(ActorHandleEqual(PropertyGetActors(shared_data, memory, met).actors[1], ACTOR_HANDLE_NONE));
	PropertyListTakeActor(memory, met, actor);
	CHECK_FALSE(PropertyListHasActor(memory, met, actor));

	// As many as fit: one more is not in it, and nothing else is written. Emptied, there are none.
	name_t seen = NameFromText(TestsLevelStrings(), (char*)"seen");
	PropertyListEmptyNumbers(memory, seen);
	CHECK_EQ(PropertyGetNumbers(memory, seen).numbers_count, 0u);
	for(u32 idx = 0;
		idx <= BLUEPRINT_KEPT_MAX;
		++idx)
	{
		PropertyListAddNumber(memory, seen, (s32)idx);
	}
	blueprint_numbers_t numbers = PropertyGetNumbers(memory, seen);
	CHECK_EQ(numbers.numbers_count, (u32)BLUEPRINT_KEPT_MAX);
	CHECK_EQ(numbers.numbers[BLUEPRINT_KEPT_MAX - 1], BLUEPRINT_KEPT_MAX - 1);
	CHECK_FALSE(PropertyListHasNumber(memory, seen, BLUEPRINT_KEPT_MAX));
	CHECK(PropertyListHasNumber(memory, seen, 0));
	CHECK_EQ(PropertyGetActors(shared_data, memory, met).actors[0].value, 0u);
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "properties when the file changes while it plays: a new one begins, the same ones stay, one of another type begins again")
{
	static blueprint_asset_t blueprint;
	blueprint = {};
	string_table_t *strings = TestsLevelStrings();
	blueprint.properties[0] = { NameFromText(strings, (char*)"times"), BlueprintProperty_Number, NAME_NONE };
	blueprint.properties[1] = { NameFromText(strings, (char*)"sure"), BlueprintProperty_YesNo, NAME_NONE };
	blueprint_run_t run = {};
	run.blueprint = path;
	run.actor = actor;
	run.b_of_actor = true;
	blueprint_memory_t *memory = BlueprintManagerRunMemory(&blueprint_manager, &run, &blueprint);
	REQUIRE(memory);
	PropertySetNumber(memory, blueprint.properties[0].name, 3);
	PropertySetYesNo(memory, blueprint.properties[1].name, true);

	blueprint.properties[2] = blueprint.properties[0];
	blueprint.properties[0] = { NameFromText(strings, (char*)"extra"), BlueprintProperty_Number, NameFromText(strings, (char*)"9") };
	blueprint.properties[1].type = BlueprintProperty_Decimal;
	REQUIRE(BlueprintManagerRunMemory(&blueprint_manager, &run, &blueprint) == memory);
	CHECK_EQ(memory->value_count, 3u);
	CHECK_EQ(PropertyGetNumber(memory, blueprint.properties[0].name), 9);
	CHECK_EQ(PropertyGetDecimal(memory, blueprint.properties[1].name), 0.0f);
	CHECK_EQ(PropertyGetNumber(memory, blueprint.properties[2].name), 3);

	// Of an asset (a quest): only one, whoever it is about.
	run.b_of_actor = false;
	blueprint_memory_t *of_asset = BlueprintManagerRunMemory(&blueprint_manager, &run, &blueprint);
	CHECK(of_asset != memory);
	run.actor = ACTOR_HANDLE_NONE;
	CHECK(BlueprintManagerRunMemory(&blueprint_manager, &run, &blueprint) == of_asset);

	// No room for more: it is said, not written over another one.
	blueprint_manager.memory_count = BLUEPRINT_MEMORIES_MAX;
	run.blueprint = NameFromText(strings, (char*)"another");
	CHECK(BlueprintManagerRunMemory(&blueprint_manager, &run, &blueprint) == nullptr);
	blueprint_manager.memory_count = 0;

	// What is wrong with a box: no property, one that is not there, and one of another type.
	blueprint_node_t node = {};
	node.id = 1;
	node.function = NameFromText(strings, (char*)"PropertyGetNumber");
	char problem[SERIALIZER_ERROR_MAX];
	CHECK(BlueprintNodeProblem(&blueprint, &node, strings, problem));
	CHECK(TestsContains(problem, (char*)"which property"));
	node.values[0].name = NameFromText(strings, (char*)"property");
	node.values[0].text = NameFromText(strings, (char*)"gone");
	CHECK(BlueprintNodeProblem(&blueprint, &node, strings, problem));
	CHECK(TestsContains(problem, (char*)"no property gone"));
	node.values[0].text = blueprint.properties[1].name;
	CHECK(BlueprintNodeProblem(&blueprint, &node, strings, problem));
	CHECK(TestsContains(problem, (char*)"another type"));
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "whom a box is about comes by a wire: before its name, and nobody or somebody who is gone ends it there")
{
	// Self about the crate gives the crate; the box about it has another name written, that does not count.
	transform_t transform = TransformIdentity();
	actor_handle_t crate = ActorManagerCreateActor(actor_manager, &transform);
	ActorManagerFindActor(actor_manager, crate)->name = NameFromText(TestsLevelStrings(), (char*)"crate");
	Begin("{ id 1 function \"OnBegin\" next { 2 } }"
	      "{ id 2 function \"ActorDestroy\" target \"nobody\" next { 3 } values { { name \"(actor)\" from 9 } } }"
	      "{ id 3 function \"SpriteSetMirrored\" }"
	      "{ id 9 function \"Self\" target \"crate\" }");
	Update(0.1f);
	CHECK(TestsContains(Way().to_cstr(), (char*)"1 OnBegin > 2 ActorDestroy"));
	CHECK_FALSE(ActorManagerActorIsAlive(actor_manager, crate));
	CHECK(ActorManagerActorIsAlive(actor_manager, actor));

	// Without anybody, or with somebody who is gone, it is not called.
	blueprint_node_t node = {};
	name_t target = NameFromText(TestsLevelStrings(), (char*)BLUEPRINT_TARGET);
	REQUIRE(BlueprintNodeWireValue(&node, target, 9, NAME_NONE));
	CHECK(BlueprintNodeTargetIsWired(&node));
	blueprint_run_t run = {};
	run.actor = actor;
	b32 answer = false;
	blueprint_extra_t extra = {};
	char error[SERIALIZER_ERROR_MAX] = {};
	blueprint_function_desc_t *destroy = BlueprintFunctionFind((char*)"ActorDestroy");
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, destroy, 0, 0, &answer, error, &extra));
	CHECK(TestsContains(error, (char*)"it gives nobody"));
	CHECK_FALSE(BlueprintManagerCallFunction(&blueprint_manager, &run, &node, destroy, 0, 0, &answer, error, &(extra = { crate })));
	CHECK(TestsContains(error, (char*)"it is not there any more"));
	CHECK(ActorManagerActorIsAlive(actor_manager, actor));

	// Its texts are written again: the wire stays.
	node.function = NameFromText(TestsLevelStrings(), (char*)"SpriteSetMirrored");
	function_SpriteSetMirrored_t parameters = { true };
	BlueprintNodeWriteValues(TestsLevelStrings(), &node, BlueprintFunctionFind((char*)"SpriteSetMirrored"), &parameters);
	CHECK(BlueprintNodeTargetIsWired(&node));
	CHECK(TestsText(NameText(BlueprintNodeValue(&node, (char*)"b_mirrored"))) == "true");
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "what is wrong with an actor by a wire: written, to a box about nobody, not an actor; and it is not a need of its own")
{
	struct tests_wrong_t
	{
		const char *node;
		const char *says;
	};
	tests_wrong_t wrong[] =
	{
		{ "{ id 2 function \"ActorDestroy\" values { { name \"(actor)\" text \"crate\" } } }", "comes by a wire" },
		{ "{ id 2 function \"WaitSeconds\" values { { name \"(actor)\" from 9 } } }",          "(actor)" },
		{ "{ id 2 function \"ActorDestroy\" values { { name \"(actor)\" from 8 } } }",         "box 8" },
		{ "{ id 2 function \"SpriteSetMirrored\" values { { name \"(actor)\" from 9 } } }",    "" },
	};
	soft_asset_t soft = { path };
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		CAPTURE(wrong[idx].node);
		Write(TestsFormat("{ id 1 function \"OnBegin\" next { 2 } } %s { id 8 function \"Add\" } { id 9 function \"Self\" target \"crate\" }", wrong[idx].node).to_cstr());
		AssetManagerClearReflected(assets.asset_manager);
		blueprint_asset_t *blueprint = (blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint);
		REQUIRE(blueprint);
		char problem[SERIALIZER_ERROR_MAX];
		CHECK_EQ(BlueprintNodeProblem(blueprint, BlueprintFindNode(blueprint, 2), TestsLevelStrings(), problem) != 0, wrong[idx].says[0] != 0);
		CAPTURE(problem);
		CHECK(TestsContains(problem, (char*)wrong[idx].says));
	}
	blueprint_needs_t needs;
	BlueprintNeeds((blueprint_asset_t*)AssetManagerGet(assets.asset_manager, soft, AssetType_Blueprint), &needs);
	CHECK_EQ(needs.component_count, 0u); // the Sprite has to be the crate's
}

TEST_CASE_FIXTURE(tests_blueprint_fixture_t, "a Latent takes its values when it is entered: a number at random is the same until it is over")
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
	blueprint_manager_t &blueprint_manager = TestsBlueprintManager();
	tests_subsystem_scope_t scope(Subsystem_BlueprintManager, &blueprint_manager);
	BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
	CHECK_NE(blueprint_manager.random, 0u);
	blueprint_manager.random = 99;
	u32 seen = 0;
	for(u32 idx = 0;
		idx < 200;
		++idx)
	{
		s32 number = (idx & 1) ? RandomRange(&g_engine->shared_data, -1, 2) : RandomRange(&g_engine->shared_data, 2, -1);
		REQUIRE((number >= -1 && number <= 2));
		seen |= 1u << (number + 1);
		f32 decimals = RandomRangeFloat(&g_engine->shared_data, 0.5f, 0.75f);
		REQUIRE((decimals >= 0.5f && decimals <= 0.75f));
	}
	CHECK_EQ(seen, 15u); // the four of them
	CHECK_EQ(RandomRange(&g_engine->shared_data, 7, 7), 7);
	RandomRange(&g_engine->shared_data, (s32)0x80000000, 0x7FFFFFFF); // the whole of it does not divide by zero
	blueprint_manager.random = 99;
	s32 first = RandomRange(&g_engine->shared_data, 0, 1000000);
	blueprint_manager.random = 99;
	CHECK_EQ(RandomRange(&g_engine->shared_data, 0, 1000000), first);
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

	// Ten pairs of boxes, each box from the two of the next pair: a thousand calls (two wires from the same box would be only one).
	string_t nodes = TestsText("{ id 1 function \"OnBegin\" next { 2 } } { id 2 function \"IsEqual\" values { { name \"a\" from 10 } } }");
	for(u32 id = 10;
		id < 30;
		++id)
	{
		u32 next = id + 2 - (id & 1);
		nodes = TestsFormat("%s { id %u function \"Add\" values { { name \"a\" from %u } { name \"b\" from %u } } }", nodes.to_cstr(), id, next, next + 1);
	}
	Write(TestsFormat("%s { id 30 function \"Add\" } { id 31 function \"Add\" }", nodes.to_cstr()).to_cstr());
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

TEST_CASE("a text or an asset nobody wrote is a problem, and says which one; a number is 0, and an event asks for nothing")
{
	struct { const char *function; const char *name; const char *text; u32 from; const char *says; } boxes[] =
	{
		{ "LevelChange", "",      "",          0, "\"Go to another level\" needs its level: write it" },
		{ "LevelChange", "level", "",          0, "\"Go to another level\" needs its level: write it" },
		{ "LevelChange", "level", "the_drain", 0, "" },
		{ "LevelChange", "level", "",          3, "" }, // what comes by a wire is looked at with the wires
		{ "WaitSeconds", "",      "",          0, "" },
		{ "OnBegin",     "",      "",          0, "" },
	};
	for(u32 idx = 0;
		idx < ArrayCount(boxes);
		++idx)
	{
		INFO(idx);
		blueprint_node_t node = {};
		node.id = 1;
		node.function = NameFromText(TestsLevelStrings(), (char*)boxes[idx].function);
		if(boxes[idx].name[0])
		{
			node.values[0].name = NameFromText(TestsLevelStrings(), (char*)boxes[idx].name);
			node.values[0].text = boxes[idx].text[0] ? NameFromText(TestsLevelStrings(), (char*)boxes[idx].text) : NAME_NONE;
			node.values[0].from = boxes[idx].from;
		}
		blueprint_function_desc_t *function = BlueprintFunctionFind((char*)boxes[idx].function);
		REQUIRE(function != nullptr);
		char problem[SERIALIZER_ERROR_MAX] = {};
		CHECK_EQ(BlueprintNodeLacksValue(&node, function, problem) != 0, boxes[idx].says[0] != 0);
		CHECK(TestsText(problem) == boxes[idx].says);
	}
}


TEST_CASE("a number that cannot be zero (Required) is asked for, unless a wire brings it")
{
	struct { const char *amount; u32 from; b32 b_wrong; } boxes[] =
	{
		{ "",     0, true  },
		{ "0",    0, true  },
		{ "0.00", 0, true  },
		{ "",     3, false },
		{ "-1",   0, false },
		{ "10",   0, false },
	};
	for(u32 idx = 0;
		idx < ArrayCount(boxes);
		++idx)
	{
		INFO(idx);
		blueprint_node_t node = {};
		node.id = 1;
		node.values[0].name = NameFromText(TestsLevelStrings(), (char*)"property");
		node.values[0].text = NameFromText(TestsLevelStrings(), (char*)"times");
		node.values[1].name = NameFromText(TestsLevelStrings(), (char*)"amount");
		node.values[1].text = boxes[idx].amount[0] ? NameFromText(TestsLevelStrings(), (char*)boxes[idx].amount) : NAME_NONE;
		node.values[1].from = boxes[idx].from;
		char problem[SERIALIZER_ERROR_MAX] = {};
		CHECK_EQ(BlueprintNodeLacksValue(&node, BlueprintFunctionFind((char*)"PropertyAddNumber"), problem) != 0, boxes[idx].b_wrong != 0);
		CHECK(TestsText(problem) == (boxes[idx].b_wrong ? "\"Add to times\" needs its amount: a number that is not 0" : ""));
	}
}

TEST_CASE("comparing two numbers: greater, less and equal, and the same one is neither of the first two")
{
	CHECK(IsGreater(3, 2));
	CHECK_FALSE(IsGreater(2, 2));
	CHECK(IsLess(-1, 2));
	CHECK_FALSE(IsLess(2, 2));
	CHECK_FALSE(IsLess(3, 2));
	CHECK(IsEqual(2, 2));
}

TEST_SUITE_END();
