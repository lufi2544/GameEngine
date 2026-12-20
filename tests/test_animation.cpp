/* animation.h: the states, their file and what is seen at each moment. No GPU. */

TEST_SUITE_BEGIN("animation");

#define TESTS_ANIMATION_FILE "engine_tests_animation.tmp"

// Two states in a sheet of 12 cells of 16 x 16 (kira.png is 48 x 64): idle goes round, shoot ends and goes back to it.
#define TESTS_ANIMATION_IDLE "state { id 1 name \"idle\" texture \"tests_kira.asset\" cell_width 16 cell_height 16 frame_count 4 fps 4 }"
#define TESTS_ANIMATION_SHOOT "state { id 3 name \"shoot\" texture \"tests_kira.asset\" cell_width 16 cell_height 16 first_cell 4 frame_count 2 fps 10 b_loop false next 1 }"

struct tests_animation_fixture_t
{
	tests_assets_scope_t assets;
	arena_t sandbox_before;
	animations_manager_t animations_manager;
	tests_subsystem_scope_t scope;
	animation_t animation;
	animation_player_t player;

	tests_animation_fixture_t() :
		scope(Subsystem_AnimationsManager, &animations_manager)
	{
		sandbox_before = *EngineRequestMemory(enum_memory_sandbox_animations_manager);
		REQUIRE(AnimationsManagerInit(&animations_manager, EngineRequestMemory(enum_memory_sandbox_animations_manager), &g_engine->shared_data));
		assets.Add(AssetType_Texture, "tests_kira.asset", "../data/textures/kira.png");
		// Its sheet as if it was loaded already: taking an animation takes its drawings, and there is no GPU to load them.
		assets.AddLoadedTexture("../data/textures/kira.png");
	}

	~tests_animation_fixture_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_animations_manager) = sandbox_before;
		PlatformDeleteFile((char*)TESTS_ANIMATION_FILE);
	}

	string_t *Write(const char *block)
	{
		string_t text = TestsFormat("version 1 asset Animation { %s }", block);
		REQUIRE(PlatformWriteFile((char*)TESTS_ANIMATION_FILE, text.to_cstr(), cstr_size(text.to_cstr())));
		return StringTableRequestString(TestsLevelStrings(), (char*)TESTS_ANIMATION_FILE);
	}

	// What is wrong with it, "" if nothing is.
	string_t Error(const char *block)
	{
		char error[SERIALIZER_ERROR_MAX];
		if(!AnimationAssetLoad(&g_memory.transient, Write(block)->to_cstr(), TestsLevelStrings(), &animation, error) ||
		   !AnimationFindSheets(&animation, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), &g_memory.transient, error))
		{
			return TestsText(error);
		}
		return TestsText("");
	}

	void Load(const char *block)
	{
		string_t error = Error(block);
		CHECK(error == "");
		AnimationPlayerReset(&animation, &player);
	}
};

TEST_CASE_FIXTURE(tests_animation_fixture_t, "an animation is written and read back the same, and is an asset like the others")
{
	Load("initial 1 " TESTS_ANIMATION_IDLE " " TESTS_ANIMATION_SHOOT);
	animation.states[1].node = { 120.5f, -30.0f };
	static animation_t saved;
	saved = animation;
	REQUIRE(AnimationAssetSave(&g_memory.transient, (char*)TESTS_ANIMATION_FILE, &animation));

	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 9;
	REQUIRE(AnimationAssetLoad(&g_memory.transient, (char*)TESTS_ANIMATION_FILE, TestsLevelStrings(), &animation, error, &warnings));
	CHECK_EQ(warnings, 0u);
	CHECK_EQ(animation.initial, 1u);
	REQUIRE_EQ(animation.state_count, 2u);
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		CHECK(SerializerMembersEqual(MetaType_animation_state_t, &animation.states[idx], &saved.states[idx]));
	}
	CHECK_EQ(animation.states[1].node.x, 120.5f);

	asset_desc_t asset;
	REQUIRE(AssetFileLoad(&g_memory.transient, (char*)TESTS_ANIMATION_FILE, TestsLevelStrings(), &asset, error));
	CHECK_EQ(asset.type, (u32)AssetType_Animation);
	CHECK_FALSE(AnimationAssetLoad(&g_memory.transient, (char*)"../data/textures/crate.asset", TestsLevelStrings(), &animation, error));
	CHECK(TestsText(error) == "it is not an animation");
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "a full animation with long names fits in its file")
{
	Load("");
	string_t *name = StringTableRequestString(TestsLevelStrings(), TestsRepeat('n', 200).to_cstr());
	for(u32 idx = 0;
		idx < ANIMATION_MAX_STATES;
		++idx)
	{
		animation.states[idx] = AnimationStateDefault();
		animation.states[idx].id = idx + 1;
		animation.states[idx].name = name;
		animation.states[idx].texture = StringTableRequestString(TestsLevelStrings(), TestsRepeat('t', PLATFORM_MAX_PATH - 1).to_cstr());
	}
	animation.state_count = ANIMATION_MAX_STATES;
	animation.initial = 1;
	REQUIRE(AnimationAssetSave(&g_memory.transient, (char*)TESTS_ANIMATION_FILE, &animation));
	char error[SERIALIZER_ERROR_MAX];
	CHECK(AnimationAssetLoad(&g_memory.transient, (char*)TESTS_ANIMATION_FILE, TestsLevelStrings(), &animation, error));
	CHECK_EQ(animation.state_count, (u32)ANIMATION_MAX_STATES);
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "what is wrong in an animation is said, with its line")
{
	CHECK(Error("") == ""); // a new one
	CHECK(TestsContains(Error("initial 1 state { id 1 name \"a\" }\n state { id 1 name \"b\" }").to_cstr(), "line 2: states a and b have the same id, 1"));
	CHECK(TestsContains(Error("initial 1 state { id 1 name \"a\" b_loop false next 7 }").to_cstr(), "the next one, 7, does not exist"));
	CHECK(TestsContains(Error("initial 1 state { id 1 name \"a\" next 1 }").to_cstr(), "it never gets to the next one"));
	CHECK(TestsContains(Error("initial 2 state { id 1 name \"a\" }").to_cstr(), "the initial state, 2, does not exist"));
	CHECK(TestsContains(Error("initial 0 state { name \"a\" }").to_cstr(), "no id"));
	CHECK(TestsContains(Error("initial 1 state { id 1 cell_width 0 }").to_cstr(), "a cell of 0 x 64"));
	CHECK(TestsContains(Error("initial 1 state { id 1 frame_count 0 }").to_cstr(), "no drawings"));
	CHECK(TestsContains(Error("initial 1 state { id 1 fps 0 }").to_cstr(), "fps"));
	CHECK(TestsContains(Error("initial 1 state { id 1 fps nan }").to_cstr(), "fps"));
	CHECK(TestsContains(Error("initial 1 state { id 1 directions 8 }").to_cstr(), "only 1 direction"));
	CHECK(TestsContains(Error("type AnimationType_Num").to_cstr(), "unknown animation type"));

	// The drawings and their sheet.
#define TESTS_ANIMATION_CELLS "cell_width 16 cell_height 16 texture \"tests_kira.asset\" "
	CHECK(Error("initial 1 state { id 1 " TESTS_ANIMATION_CELLS "first_cell 10 frame_count 2 }") == "");
	CHECK(TestsContains(Error("initial 1 state { id 1 " TESTS_ANIMATION_CELLS "first_cell 10 frame_count 3 }").to_cstr(),
	                    "3 drawings from cell 10 do not fit in the 12 cells"));
	CHECK(TestsContains(Error("initial 1 state { id 1 " TESTS_ANIMATION_CELLS "first_cell 4294967295 frame_count 2 }").to_cstr(), "do not fit"));
	CHECK(TestsContains(Error("initial 1 state { id 1 cell_width 100 texture \"tests_kira.asset\" }").to_cstr(), "the 0 cells"));
	CHECK(TestsContains(Error("initial 1 state { id 1 texture \"tests_nobody.asset\" }").to_cstr(), "is not a texture"));
	assets.Add(AssetType_Texture, "tests_gone.asset", "tests_gone.png");
	CHECK(TestsContains(Error("initial 1 state { id 1 texture \"tests_gone.asset\" }").to_cstr(), "could not be read"));

	string_t many = TestsText("initial 1");
	for(u32 idx = 0;
		idx <= ANIMATION_MAX_STATES;
		++idx)
	{
		many = TestsFormat("%s state { id %u }", many.to_cstr(), idx + 1);
	}
	CHECK(TestsContains(Error(many.to_cstr()).to_cstr(), "too many states"));
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "the cells are counted from the top left, row by row")
{
	Load("initial 1 state { id 1 texture \"tests_kira.asset\" cell_width 16 cell_height 16 first_cell 2 frame_count 3 } state { id 2 }");
	animation_cell_t cell = AnimationCell(&animation.states[0], 0);
	CHECK_EQ(cell.x, 32u);
	CHECK_EQ(cell.y, 0u);
	cell = AnimationCell(&animation.states[0], 1);
	CHECK_EQ(cell.x, 0u);
	CHECK_EQ(cell.y, 16u);
	CHECK_EQ(cell.width, 16u);
	cell = AnimationCell(&animation.states[0], 99); // never out of the state
	CHECK_EQ(cell.x, 16u);
	CHECK_EQ(AnimationCell(&animation.states[1], 0).width, 0u); // without a sheet
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "a state that loops goes round, at its speed, whatever the frames last")
{
	Load("initial 1 " TESTS_ANIMATION_IDLE);
	CHECK_EQ(player.state, 1u);
	CHECK_FALSE(AnimationPlayerAdvance(&animation, &player, 0.125f));
	CHECK_EQ(player.frame, 0u);
	CHECK(AnimationPlayerAdvance(&animation, &player, 0.125f)); // 0.25 s a drawing
	CHECK_EQ(player.frame, 1u);
	CHECK(AnimationPlayerAdvance(&animation, &player, 0.75f));
	CHECK_EQ(player.frame, 0u); // round
	CHECK(AnimationPlayerAdvance(&animation, &player, 100.5f)); // a very long frame
	CHECK_EQ(player.frame, 2u);
	CHECK_FALSE(player.b_finished);
	CHECK_LT(player.time, 1.0f); // it never grows
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "a state that ends goes to the next one with the time left, or stays in its last drawing")
{
	Load("initial 1 " TESTS_ANIMATION_IDLE " " TESTS_ANIMATION_SHOOT);
	CHECK_FALSE(AnimationPlayerSet(&animation, &player, 2)); // there is none
	CHECK_EQ(player.state, 1u);
	REQUIRE(AnimationPlayerSet(&animation, &player, 3));
	CHECK(AnimationPlayerAdvance(&animation, &player, 0.15f));
	CHECK_EQ(player.frame, 1u);
	CHECK(AnimationPlayerAdvance(&animation, &player, 0.35f)); // 0.2 s of shoot, 0.3 s of idle
	CHECK_EQ(player.state, 1u);
	CHECK_EQ(player.frame, 1u);
	CHECK(player.time == doctest::Approx(0.3f));

	animation.states[1].next = 0;
	REQUIRE(AnimationPlayerSet(&animation, &player, 3));
	CHECK(AnimationPlayerAdvance(&animation, &player, 5.0f));
	CHECK_EQ(player.frame, 1u);
	CHECK(player.b_finished);
	CHECK_FALSE(AnimationPlayerAdvance(&animation, &player, 5.0f));

	// Two that go to each other: a frame longer than both does not hang.
	Load("initial 1 state { id 1 b_loop false next 2 } state { id 2 b_loop false next 1 }");
	AnimationPlayerAdvance(&animation, &player, 1000.0f);
	CHECK(((player.state == 1) || (player.state == 2)));
	CHECK_EQ(player.frame, 0u);

	// Nothing to play.
	Load("");
	CHECK_EQ(player.state, 0u);
	CHECK_FALSE(AnimationPlayerAdvance(&animation, &player, 1.0f));
}

TEST_CASE_FIXTURE(tests_animation_fixture_t, "every one that plays an animation shares it; a broken one is not kept, and is tried again")
{
	string_t *file = Write("initial 1 state { id 1 fps 0 }");
	CHECK_EQ(AnimationsManagerGet(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), file), 0u);
	Write("initial 1 " TESTS_ANIMATION_IDLE);
	u32 handle = AnimationsManagerGet(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), file);
	REQUIRE(handle != 0);
	CHECK_EQ(AnimationsManagerGet(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), file), handle);
	REQUIRE(AnimationsManagerAnimationOf(&animations_manager, handle) != nullptr);
	CHECK_EQ(AnimationsManagerAnimationOf(&animations_manager, handle)->states[0].columns, 3u);
	CHECK(AnimationsManagerAnimationOf(&animations_manager, 0) == nullptr);
	CHECK(AnimationsManagerAnimationOf(&animations_manager, handle + 1) == nullptr);
	CHECK(AnimationsManagerAnimationOf(&animations_manager, ANIMATIONS_MAX + 1) == nullptr);

	for(u32 idx = 1;
		idx <= ANIMATIONS_MAX;
		++idx)
	{
		animations_manager.animations[idx].file = (idx == handle) ? file : (string_t*)&animations_manager; // in use by others
	}
	CHECK_EQ(AnimationsManagerGet(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), StringTableRequestString(TestsLevelStrings(), (char*)"another")), 0u);
	CHECK_EQ(AnimationsManagerGet(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), file), handle);
}

/** An actor with a mailbox (test_actors.cpp) and a scene of its own with room for 2 sprites. The test plays the render
 * thread. */
struct tests_animated_fixture_t : tests_animation_fixture_t
{
	tests_actor_fixture_t actor_fixture;
	actor_manager_t *actor_manager; // the one actor is in: actor_fixture's, or another one
	actor_t *actor;
	scene_t *previous_scene;
	scene_t scene;
	sprite_proxy_t proxies[2];
	string_t *file;
	u32 sheet; // the handle of its picture
	u32 own;   // and of the sprite's own

	tests_animated_fixture_t()
	{
		actor_manager = &actor_fixture.actor_manager;
		actor = &actor_fixture.actor;
		previous_scene = g_scene;
		scene = {};
		bytes_set(proxies, 0xCD, sizeof(proxies));
		proxies[0].b_in_use = proxies[1].b_in_use = false;
		scene.sprite_proxies = proxies;
		scene.max_sprite_proxies = ArrayCount(proxies);
		g_scene = &scene;
		file = Write("initial 1 " TESTS_ANIMATION_IDLE " " TESTS_ANIMATION_SHOOT " state { id 4 name \"nothing yet\" }");
		assets.Add(AssetType_Animation, TESTS_ANIMATION_FILE, "");
		assets.Add(AssetType_Texture, "tests_jax.asset", "tests_jax.png");
		sheet = AssetManagerTextureFind(assets.asset_manager, StringTableRequestString(TestsLevelStrings(), (char*)"../data/textures/kira.png"));
		own = assets.AddLoadedTexture("tests_jax.png");
	}

	~tests_animated_fixture_t()
	{
		g_scene = previous_scene;
	}

	void Begin()
	{
		REQUIRE(RenderMailBoxAsignReserver(&actor_fixture.reserver));
	}

	// Returns how many commands were sent.
	u32 End()
	{
		u32 commands = g_render_mailbox->command_current[actor_fixture.reserver.id];
		RenderMailBoxReturnReserver(&actor_fixture.reserver);
		RenderMailBoxProcessCommands();
		return commands;
	}

	void AttachSprite(const char *texture)
	{
		sprite_component_t sprite = SpriteComponent();
		sprite.texture_name = texture ? StringTableRequestString(TestsLevelStrings(), (char*)texture) : 0;
		REQUIRE(ATTACH_COMPONENT(actor_manager, ActorHandleOf(actor), sprite_component_t, sprite, ComponentType_Sprite));
	}

	void AttachAnimation()
	{
		animation_component_t component = {};
		component.animation = file;
		REQUIRE(ATTACH_COMPONENT(actor_manager, ActorHandleOf(actor), animation_component_t, component, ComponentType_Animation));
	}
};

TEST_CASE_FIXTURE(tests_animated_fixture_t, "the sprite shows the drawing of its animation, whichever came first")
{
	SUBCASE("the sprite")
	{
		Begin();
		AttachSprite("tests_jax.asset");
		AttachAnimation();
		End();
	}
	SUBCASE("the animation")
	{
		Begin();
		AttachAnimation();
		AttachSprite("tests_jax.asset");
		End();
	}
	SUBCASE("a sprite without a texture of its own")
	{
		Begin();
		AttachSprite(0);
		AttachAnimation();
		End();
	}
	CHECK_EQ(scene.current_sprite_proxies, 1u);
	CHECK(proxies[0].b_in_use);
	CHECK_EQ(proxies[0].texture, sheet);
	CHECK_EQ(proxies[0].cell.width, 16u);
	CHECK_EQ(proxies[0].cell.x, 0u);

	Begin();
	CHECK(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), actor_manager, ActorHandleOf(actor), 3));
	CHECK_EQ(End(), 1u);
	CHECK_EQ(proxies[0].cell.x, 16u); // cell 4 of 3 columns
	CHECK_EQ(proxies[0].cell.y, 16u);

	animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
	component->player.time = 0.05f;
	Begin();
	CHECK(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), actor_manager, ActorHandleOf(actor), 3)); // it is in it: it goes on
	CHECK_FALSE(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), actor_manager, ActorHandleOf(actor), 2));
	CHECK_EQ(End(), 0u);
	CHECK_EQ(component->player.time, 0.05f);
}

TEST_CASE_FIXTURE(tests_animated_fixture_t, "a sprite goes back to its own texture without an animation, or in a state without drawings")
{
	Begin();
	AttachSprite("tests_jax.asset");
	AttachAnimation();
	CHECK(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), actor_manager, ActorHandleOf(actor), 4));
	End();
	CHECK_EQ(proxies[0].texture, own);
	CHECK_EQ(proxies[0].cell.width, 0u);

	Begin();
	CHECK(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), actor_manager, ActorHandleOf(actor), 1));
	End();
	CHECK_EQ(proxies[0].texture, sheet);

	// Editing the sprite does not bring its texture back.
	sprite_component_t *sprite = (sprite_component_t*)actor->components[0].component;
	sprite->height = 2.5f;
	Begin();
	ComponentFindType(ComponentType_Sprite)->on_changed(&g_engine->shared_data, actor, sprite);
	End();
	CHECK_EQ(proxies[0].height, 2.5f);
	CHECK_EQ(proxies[0].texture, sheet);

	Begin();
	ActorManagerActorRemoveComponent(actor_manager, ActorHandleOf(actor), 1);
	End();
	CHECK_EQ(proxies[0].texture, own);
	CHECK_EQ(proxies[0].cell.width, 0u);
}

TEST_CASE_FIXTURE(tests_animated_fixture_t, "an animation that leaves a sprite with nothing to show takes it away; one that cannot be played, too")
{
	Begin();
	AttachSprite(0);
	AttachAnimation();
	End();
	CHECK(proxies[0].b_in_use);
	animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
	component->animation = StringTableRequestString(TestsLevelStrings(), (char*)"tests_jax.asset"); // a texture
	Begin();
	ComponentFindType(ComponentType_Animation)->on_changed(&g_engine->shared_data, actor, component);
	End();
	CHECK_EQ(component->handle, 0u);
	CHECK_FALSE(proxies[0].b_in_use);
}

/** The level's actors: with the manager, as the engine has them. */
struct tests_animated_actors_fixture_t : tests_animated_fixture_t
{
	arena_t actors_sandbox_before;
	actor_manager_t level_actor_manager;
	tests_subsystem_scope_t actors_scope; // the engine's while it lives: what AssetManagerUnloadUnused looks at

	tests_animated_actors_fixture_t() :
		actors_scope(Subsystem_ActorManager, &level_actor_manager)
	{
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&level_actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
		transform_t transform = TransformIdentity();
		actor_manager = &level_actor_manager;
		actor = ActorManagerFindActor(&level_actor_manager, ActorManagerCreateActor(&level_actor_manager, &transform));
		Begin();
		AttachSprite("tests_jax.asset");
		AttachAnimation();
		End();
	}

	~tests_animated_actors_fixture_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
	}
};

TEST_CASE_FIXTURE(tests_animated_actors_fixture_t, "the renderer is told only when the drawing changes; restarting goes back to the first one")
{
	Begin();
	AnimationsManagerUpdate(&animations_manager, &level_actor_manager, 0.1f);
	CHECK_EQ(End(), 0u);
	Begin();
	AnimationsManagerUpdate(&animations_manager, &level_actor_manager, 0.2f);
	CHECK_EQ(End(), 1u);
	CHECK_EQ(proxies[0].cell.x, 16u);

	Begin();
	AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), &level_actor_manager, ActorHandleOf(actor), 3);
	AnimationsManagerRestart(&animations_manager, &level_actor_manager);
	End();
	CHECK_EQ(ACTOR_FIND_COMPONENT(actor, Animation)->player.state, 1u);
	CHECK_EQ(proxies[0].cell.x, 0u);
}

TEST_CASE_FIXTURE(tests_animated_actors_fixture_t, "destroying the actor takes its sprite away for good, and then nobody uses its animation nor its sheet")
{
	Begin();
	CHECK_EQ(AssetManagerUnloadUnused(&g_engine->shared_data), 0u); // all held
	CHECK_EQ(End(), 0u);
	u32 handle = ACTOR_FIND_COMPONENT(actor, Animation)->handle;
	CHECK(AnimationsManagerAnimationOf(&animations_manager, handle) != nullptr);
	CHECK(SUBSYSTEM(&g_engine->shared_data, AssetManager)->textures[sheet].file != nullptr);

	Begin();
	ActorManagerDestroyActor(&level_actor_manager, ActorHandleOf(actor));
	End();
	CHECK_FALSE(proxies[0].b_in_use);
	CHECK_FALSE(proxies[1].b_in_use);

	u32 unloaded = AssetManagerUnloadUnused(&g_engine->shared_data); // (its commands have nobody to run them)
	CHECK_EQ(unloaded, 3u); // its own texture, the sheet of its animation, and the animation
	CHECK(SUBSYSTEM(&g_engine->shared_data, AssetManager)->textures[sheet].file == nullptr);
	CHECK(AnimationsManagerAnimationOf(&animations_manager, handle) == nullptr);
}

TEST_CASE_FIXTURE(tests_animated_actors_fixture_t, "a copy of an actor starts its animation, whatever the other is doing")
{
	Begin();
	AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), &level_actor_manager, ActorHandleOf(actor), 3);
	actor_t *copy = ActorManagerFindActor(&level_actor_manager, ActorManagerDuplicateActor(&level_actor_manager, ActorHandleOf(actor)));
	End();
	REQUIRE(copy != nullptr);
	CHECK_EQ(ACTOR_FIND_COMPONENT(copy, Animation)->player.state, 1u);
	CHECK_EQ(proxies[1].cell.x, 0u);
	CHECK_EQ(proxies[0].cell.x, 16u);
}

TEST_CASE_FIXTURE(tests_animated_actors_fixture_t, "an animation written again is read again, and its actors go on with it; a broken one leaves the one there was")
{
	u32 failed = 9;
	CHECK_FALSE(AnimationsManagerChanged(&animations_manager));
	Begin();
	CHECK(AnimationsManagerActorSetState(SUBSYSTEM(&g_engine->shared_data, AnimationsManager), &level_actor_manager, ActorHandleOf(actor), 3));
	CHECK_EQ(AnimationsManagerReload(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), &level_actor_manager, &failed), 0u);
	CHECK_EQ(failed, 0u);
	End();

	// Its state is in other drawings now. The time of a file has steps: it is made to be another one.
	animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
	animation_t *loaded = AnimationsManagerAnimationOf(&animations_manager, component->handle);
	Write("initial 1 " TESTS_ANIMATION_IDLE " state { id 3 texture \"tests_kira.asset\" cell_width 16 cell_height 16 first_cell 8 }");
	loaded->write_time = 1;
	CHECK(AnimationsManagerChanged(&animations_manager));
	Begin();
	CHECK_EQ(AnimationsManagerReload(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), &level_actor_manager, &failed), 1u);
	End();
	CHECK_EQ(component->player.state, 3u);
	CHECK_EQ(proxies[0].cell.x, 32u);
	CHECK_EQ(proxies[0].cell.y, 32u);
	CHECK_FALSE(AnimationsManagerChanged(&animations_manager));

	Write("initial 1 state { id 2 }"); // the initial one is not there
	loaded->write_time = 1;
	Begin();
	CHECK_EQ(AnimationsManagerReload(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), &level_actor_manager, &failed), 0u);
	CHECK_EQ(End(), 0u);
	CHECK_EQ(failed, 1u);
	CHECK_EQ(loaded->state_count, 2u);
	CHECK_FALSE(AnimationsManagerChanged(&animations_manager)); // said once

	Write("initial 1 " TESTS_ANIMATION_IDLE);
	loaded->write_time = 1;
	Begin();
	CHECK_EQ(AnimationsManagerReload(&animations_manager, SUBSYSTEM(&g_engine->shared_data, AssetRegistry), &level_actor_manager, &failed), 1u);
	End();
	CHECK_EQ(component->player.state, 1u); // the one it was in is gone
	CHECK_EQ(proxies[0].cell.x, 0u);

	PlatformDeleteFile((char*)TESTS_ANIMATION_FILE);
	CHECK_FALSE(AnimationsManagerChanged(&animations_manager));
}

TEST_SUITE_END();
