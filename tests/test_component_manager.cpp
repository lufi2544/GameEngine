/* component_manager.h: the callbacks of the game's components. In process, with a table made here over two of the engine's component types that
 * need no renderer; then with a DLL (test_game_components registers Stats'). */

TEST_SUITE_BEGIN("component_manager");

/* What was called, in order: "b" Begin, "u" Update, "e" End, with the actor's x: "b1 u1 e1 ". */
struct tests_component_calls_t
{
	char text[512];
	u32 length;
	b32 b_context_wrong;
	f32 dt;
	b32 b_destroy_in_begin;
	b32 b_destroy_in_update;
	b32 b_destroy_in_end;
	b32 b_create_in_update;
	b32 b_remove_in_end;
};
static tests_component_calls_t g_tests_component_calls;
static game_memory_t g_tests_component_memory;

static void
TestsComponentWrite(char *what, engine_context_t *context)
{
	tests_component_calls_t *calls = &g_tests_component_calls;
	calls->length += text_format(calls->text + calls->length, sizeof(calls->text) - calls->length, "%s%u ", what, (u32)context->owner->transform.position.x);
	if((context->memory != &g_tests_component_memory) || (context->shared_data != &g_engine->shared_data))
	{
		calls->b_context_wrong = true;
	}
}

static void
TestsComponentDestroyOwner(engine_context_t *context)
{
	ActorManagerDestroyActor(SUBSYSTEM(context->shared_data, ActorManager), ActorHandleOf(context->owner));
}

static void
TestsComponentOnBegin(engine_context_t *context, void *component)
{
	TestsComponentWrite((char*)"b", context);
	if(g_tests_component_calls.b_destroy_in_begin)
	{
		TestsComponentDestroyOwner(context);
	}
}

static void
TestsComponentOnUpdate(engine_context_t *context, void *component)
{
	TestsComponentWrite((char*)"u", context);
	g_tests_component_calls.dt = context->dt;
	if(g_tests_component_calls.b_create_in_update)
	{
		g_tests_component_calls.b_create_in_update = false;
		transform_t transform = TransformIdentity();
		transform.position.x = 9.0f;
		actor_manager_t *actor_manager = SUBSYSTEM(context->shared_data, ActorManager);
		ActorManagerActorAddComponent(actor_manager, ActorManagerCreateActor(actor_manager, &transform), ComponentType_Controllable, 0);
	}
	if(g_tests_component_calls.b_destroy_in_update)
	{
		TestsComponentDestroyOwner(context);
	}
}

static void
TestsComponentOnEnd(engine_context_t *context, void *component)
{
	TestsComponentWrite((char*)"e", context);
	if(g_tests_component_calls.b_destroy_in_end)
	{
		TestsComponentDestroyOwner(context);
	}
}

/* The other component: capitals. */
static void
TestsOtherOnBegin(engine_context_t *context, void *component)
{
	TestsComponentWrite((char*)"B", context);
}

static void
TestsOtherOnEnd(engine_context_t *context, void *component)
{
	TestsComponentWrite((char*)"E", context);
}

struct tests_component_manager_fixture_t : tests_actor_manager_fixture_t
{
	component_manager_t *component_manager;
	tests_subsystem_scope_t actor_scope;
	tests_subsystem_scope_t component_scope;

	tests_component_manager_fixture_t() :
		component_manager(TheManager()),
		actor_scope(Subsystem_ActorManager, &actor_manager),
		component_scope(Subsystem_ComponentManager, TheManager())
	{
		*component_manager = {};
		REQUIRE(ComponentManagerInit(component_manager, 0, &g_engine->shared_data));
		g_tests_component_calls = {};
	}

	static component_manager_t *TheManager()
	{
		static component_manager_t the_manager; // big: not on the stack
		return &the_manager;
	}

	void Register()
	{
		component_play_callbacks_t callbacks[] =
		{
			{ ComponentType_Controllable, TestsComponentOnBegin, TestsComponentOnUpdate, TestsComponentOnEnd },
			{ ComponentType_PlayerStart,  TestsOtherOnBegin,     0,                      TestsOtherOnEnd     },
			{ 200,                        TestsOtherOnBegin,     0,                      0                   }, // there is no such type
		};
		CHECK_EQ(ComponentManagerRegister(component_manager, callbacks, ArrayCount(callbacks), &g_tests_component_memory), 2u);
	}

	actor_handle_t With(f32 x, u8 type)
	{
		actor_handle_t actor = ActorHandleOf(Create(x));
		REQUIRE(ActorManagerActorAddComponent(&actor_manager, actor, type, 0));
		return actor;
	}

	/** What was called since the last time. */
	string_t Calls()
	{
		string_t calls = TestsFormat((char*)"%s", g_tests_component_calls.text);
		g_tests_component_calls.text[0] = 0;
		g_tests_component_calls.length = 0;
		CHECK_FALSE(g_tests_component_calls.b_context_wrong);
		return calls;
	}
};

TEST_CASE_FIXTURE(tests_component_manager_fixture_t, "Begin once, Update every frame, End when the actor goes; without a table (editing) nothing")
{
	actor_handle_t first = With(1.0f, ComponentType_Controllable);
	ComponentManagerBeginNew(component_manager);
	ComponentManagerUpdate(component_manager, 0.5f);
	CHECK_EQ(Calls(), "");

	Register();
	ComponentManagerBeginNew(component_manager);
	CHECK_EQ(Calls(), "b1 ");
	With(2.0f, ComponentType_Controllable);
	ComponentManagerUpdate(component_manager, 0.5f); // who is new begins before anybody is updated
	CHECK_EQ(Calls(), "b2 u1 u2 ");
	CHECK_EQ(g_tests_component_calls.dt, 0.5f);

	ActorManagerDestroyActor(&actor_manager, first);
	CHECK_EQ(Calls(), "e1 ");
	With(3.0f, ComponentType_Controllable);
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(TestsAliveActor(&actor_manager, 1))); // it never began: no End
	CHECK_EQ(Calls(), "");

	ComponentManagerClear(component_manager); // the game stops
	CHECK_EQ(Calls(), "e2 ");
	ComponentManagerUpdate(component_manager, 0.5f);
	CHECK_EQ(Calls(), "");
	Register(); // and starts again
	ComponentManagerUpdate(component_manager, 0.5f);
	CHECK_EQ(Calls(), "b2 u2 ");
}

TEST_CASE_FIXTURE(tests_component_manager_fixture_t, "a component added has its Begin, one removed its End, the others of its actor go on")
{
	Register();
	actor_handle_t actor = With(1.0f, ComponentType_PlayerStart);
	ComponentManagerUpdate(component_manager, 0.1f);
	CHECK_EQ(Calls(), "B1 ");
	REQUIRE(ActorManagerActorAddComponent(&actor_manager, actor, ComponentType_Controllable, 0));
	ComponentManagerUpdate(component_manager, 0.1f);
	CHECK_EQ(Calls(), "b1 u1 ");
	REQUIRE(ActorManagerActorRemoveComponent(&actor_manager, actor, 0));
	CHECK_EQ(Calls(), "E1 ");
	ComponentManagerUpdate(component_manager, 0.1f); // the one left moved in the list: it is still the same
	CHECK_EQ(Calls(), "u1 ");
}

TEST_CASE_FIXTURE(tests_component_manager_fixture_t, "any callback can destroy its own actor: one End, and nothing else of it is called")
{
	Register();
	actor_handle_t actor = With(1.0f, ComponentType_Controllable);
	With(2.0f, ComponentType_PlayerStart);

	SUBCASE("in Begin")
	{
		g_tests_component_calls.b_destroy_in_begin = true;
		ComponentManagerUpdate(component_manager, 0.1f);
		CHECK_EQ(Calls(), "b1 e1 B2 ");
	}
	SUBCASE("in Update")
	{
		g_tests_component_calls.b_destroy_in_update = true;
		ComponentManagerUpdate(component_manager, 0.1f);
		CHECK_EQ(Calls(), "b1 B2 u1 e1 ");
	}
	SUBCASE("in End")
	{
		g_tests_component_calls.b_destroy_in_end = true;
		ComponentManagerUpdate(component_manager, 0.1f);
		Calls();
		SUBCASE("destroyed")
		{
			ActorManagerDestroyActor(&actor_manager, actor);
		}
		SUBCASE("removed")
		{
			CHECK(ActorManagerActorRemoveComponent(&actor_manager, actor, 0));
		}
		CHECK_EQ(Calls(), "e1 ");
	}
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, actor));
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 1u);
}

TEST_CASE_FIXTURE(tests_component_manager_fixture_t, "an actor born in an Update begins in the next one")
{
	Register();
	With(1.0f, ComponentType_Controllable);
	g_tests_component_calls.b_create_in_update = true;
	ComponentManagerUpdate(component_manager, 0.1f);
	CHECK_EQ(Calls(), "b1 u1 ");
	ComponentManagerUpdate(component_manager, 0.1f);
	CHECK_EQ(Calls(), "b9 u1 u9 ");
}

/////////////
/// With a DLL: the game registers in GameInit, the game module does the rest

struct tests_component_module_fixture_t : tests_game_module_data_fixture_t
{
	tests_subsystem_scope_t component_scope;

	tests_component_module_fixture_t() :
		component_scope(Subsystem_ComponentManager, tests_component_manager_fixture_t::TheManager())
	{
		*tests_component_manager_fixture_t::TheManager() = {};
		ComponentManagerInit(tests_component_manager_fixture_t::TheManager(), 0, &g_engine->shared_data);
		Load(TESTS_LIBRARY("test_game_components"));
		transform_t transform = TransformIdentity();
		REQUIRE(ActorManagerActorAddComponent(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform), TEST_GAME_STATS_TYPE, 0));
	}

	~tests_component_module_fixture_t()
	{
		GameModuleStop(&game_module); // while its scope lives
	}
};

TEST_CASE_FIXTURE(tests_component_module_fixture_t, "the game's own: from its first frame until it stops, and again at the next start")
{
	Update();
	Update();
	CHECK_EQ(State()->component_begins, 1u);
	CHECK_EQ(State()->component_updates, 2u);
	CHECK_EQ(State()->component_ends, 0u);
	GameModuleStop(&game_module);
	CHECK_EQ(State()->component_ends, 1u); // before GameShutdown: its memory is still what it left
	CHECK_EQ(tests_component_manager_fixture_t::TheManager()->registered_count, 0u);

	Update();
	CHECK_EQ(State()->component_begins, 1u);
	CHECK_EQ(State()->component_updates, 1u);
}

TEST_CASE_FIXTURE(tests_component_module_fixture_t, "a hot reload: the old code ends them and none of its functions is left")
{
	Update();
	Build(TESTS_LIBRARY("test_game_components_b"));
	CHECK(GameModuleHotReload(&game_module));
	CHECK_EQ(State()->component_ends, 1u);
	CHECK_EQ(tests_component_manager_fixture_t::TheManager()->registered_count, 0u);
	CHECK(tests_component_manager_fixture_t::TheManager()->callbacks[TEST_GAME_STATS_TYPE].update == nullptr);
}

TEST_SUITE_END();
