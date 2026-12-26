/* actor.h: ActorSetTransform moves what the render thread draws. No GPU: the test attaches components without their
 * real on_attached (that would import meshes / load textures), points them at proxies of its own, and plays the
 * render thread by processing the mailbox. */

TEST_SUITE_BEGIN("actors");


// on_attached that does nothing: the test sets the proxies itself.
static void
TestsComponentAttachedNothing(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
}

static asset_manager_t*
TestsAssetManagerNew()
{
	TestsInitEngineMemory();
	static asset_manager_t asset_manager; // big: not on the stack
	AssetManagerInit(&asset_manager, 0, &g_engine->shared_data);
	return &asset_manager;
}

static asset_registry_t*
TestsAssetRegistryNew()
{
	static asset_registry_t asset_registry; // big: not on the stack
	AssetRegistryInit(&asset_registry, 0, 0);
	return &asset_registry;
}

/** The manager of the blueprints of the test that runs: about 1 MB, all the stack there is on Windows. BlueprintManagerInit leaves it at zero. */
static blueprint_manager_t&
TestsBlueprintManager()
{
	static blueprint_manager_t blueprint_manager;
	return blueprint_manager;
}

/** Assets for the components, without scanning any folder: while it lives, the AssetRegistry and AssetManager of g_engine
 * are its own. */
struct tests_assets_scope_t
{
	tests_subsystem_scope_t manager_scope;
	tests_subsystem_scope_t registry_scope;
	asset_manager_t *asset_manager;
	asset_registry_t *asset_registry;

	tests_assets_scope_t() :
		manager_scope(Subsystem_AssetManager, TestsAssetManagerNew()),
		registry_scope(Subsystem_AssetRegistry, TestsAssetRegistryNew())
	{
		asset_manager = SUBSYSTEM(&g_engine->shared_data, AssetManager);
		asset_registry = SUBSYSTEM(&g_engine->shared_data, AssetRegistry);
	}

	// As if it was loaded already: no command for the GPU (there is none in the tests). Returns its handle.
	u32 AddLoadedTexture(const char *file)
	{
		u32 handle = SUBSYSTEM(&g_engine->shared_data, AssetManager)->texture_count++;
		SUBSYSTEM(&g_engine->shared_data, AssetManager)->textures[handle].file = NameFromText(TestsLevelStrings(), (char*)file);
		return handle;
	}

	// Returns the asset's path, what a component holds.
	name_t Add(u32 type, const char *path, const char *source)
	{
		asset_t *asset = &SUBSYSTEM(&g_engine->shared_data, AssetRegistry)->assets[SUBSYSTEM(&g_engine->shared_data, AssetRegistry)->count++];
		*asset = {};
		asset->type = type;
		asset->path = NameFromText(TestsLevelStrings(), (char*)path);
		asset->name = NameText(asset->path);
		asset->desc.type = type;
		asset->desc.texture.source = NameFromText(TestsLevelStrings(), (char*)source);
		return asset->path;
	}
};

/** An actor manager of its own, its memory from the actors sandbox (given back at the end), whose components' callbacks get the
 * tests' shared_data; and one actor in it. */
struct tests_one_actor_t
{
	arena_t sandbox_before;
	actor_manager_t actor_manager;
	actor_t *actor;

	tests_one_actor_t()
	{
		TestsInitEngineMemory();
		sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
		transform_t transform = TransformIdentity();
		actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	}

	~tests_one_actor_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = sandbox_before;
	}
};

struct tests_actor_fixture_t
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox, g_render_mailbox restored at the end
	reserver_t *previous_reserver;
	reserver_t reserver;

	tests_one_actor_t one;
	actor_manager_t &actor_manager;
	actor_t &actor;

	tests_actor_fixture_t() :
		actor_manager(one.actor_manager),
		actor(*one.actor)
	{
		// The renderer commands go through g_engine_reserver, like on the engine thread.
		previous_reserver = g_engine_reserver;
		reserver.id = -1;
		g_engine_reserver = &reserver;
	}

	~tests_actor_fixture_t()
	{
		g_engine_reserver = previous_reserver;
	}

	// Engine side of a frame: owns the mailbox while it moves the actor, then hands it over.
	void SetTransform(transform_t transform)
	{
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		ActorManagerActorSetTransform(&actor_manager, actor.handle, &transform);
		RenderMailBoxReturnReserver(&reserver);
	}
};

static transform_t
TestsTransform(f32 x, f32 y, f32 z)
{
	transform_t result = TransformIdentity();
	result.position = { x, y, z };
	result.rotation = { 0.0f, 45.0f, 0.0f };
	result.scale = { 2.0f, 2.0f, 2.0f };
	return result;
}

// An actor manager of its own; the memory it takes from the actors sandbox is given back at the end.
struct tests_actor_manager_fixture_t
{
	arena_t sandbox_before;
	actor_manager_t actor_manager;

	tests_actor_manager_fixture_t()
	{
		TestsInitEngineMemory();
		sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
	}

	~tests_actor_manager_fixture_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = sandbox_before;
	}

	actor_t *Create(f32 x)
	{
		transform_t transform = TransformIdentity();
		transform.position = { x, 0.0f, 0.0f };
		return ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	}
};

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "destroying an actor keeps the creation order of the rest")
{
	actor_t *a = Create(1.0f);
	actor_t *b = Create(2.0f);
	actor_t *c = Create(3.0f);
	REQUIRE(a != nullptr);
	REQUIRE(b != nullptr);
	REQUIRE(c != nullptr);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(b));
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(b)));
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2u);
	CHECK(TestsAliveActor(&actor_manager, 0) == a);
	CHECK(TestsAliveActor(&actor_manager, 1) == c);

	// What is saved: the two that are alive, in order.
	camera_t camera = {};
	lighting_t lighting = LightingDefault();
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	REQUIRE_EQ(captured->actor_count, 2u);
	CHECK_EQ(captured->actors[0].transform.position.x, 1.0f);
	CHECK_EQ(captured->actors[1].transform.position.x, 3.0f);

	// A new one goes at the end.
	actor_t *d = Create(4.0f);
	REQUIRE(d != nullptr);
	CHECK(TestsAliveActor(&actor_manager, 2) == d);

	// Destroying what is not alive does nothing.
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(b));
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "a destroyed id is reused only after ACTOR_REUSE_DELAY_FRAMES frames")
{
	actor_t *actors[TESTS_MAX_ACTORS];
	for(u32 idx = 0;
		idx < TESTS_MAX_ACTORS;
		++idx)
	{
		actors[idx] = Create((f32)idx);
		REQUIRE(actors[idx] != nullptr);
	}
	CHECK(Create(0.0f) == nullptr); // full

	u32 destroyed_id = actors[5]->id;
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(actors[5]));
	CHECK(Create(0.0f) == nullptr); // the same frame: still waiting
	for(u32 frame = 1;
		frame < ACTOR_REUSE_DELAY_FRAMES;
		++frame)
	{
		ActorManagerBeginFrame(&actor_manager);
		CHECK(Create(0.0f) == nullptr);
	}
	ActorManagerBeginFrame(&actor_manager);
	actor_t *reused = Create(9.0f);
	REQUIRE(reused != nullptr);
	CHECK_EQ(reused->id, destroyed_id);
	CHECK(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(reused)));
	CHECK_EQ(reused->components_num, 0u);
}

static void
TestsComponentAttachedCount(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	++*(u32*)component; // the test's component is a counter
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "creating and destroying forever never runs out: each id reuses its own memory")
{
	for(u32 round = 0;
		round < 1000;
		++round)
	{
		actor_t *actor = Create((f32)round);
		REQUIRE(actor != nullptr);
		u32 counter = round;
		ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &counter, sizeof(counter), ComponentType_None, TestsComponentAttachedCount);
		ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &counter, sizeof(counter), ComponentType_None, TestsComponentAttachedCount);
		CHECK_EQ(*(u32*)actor->components[1].component, round + 1);
		ActorManagerDestroyActor(&actor_manager, ActorHandleOf(actor));
		ActorManagerBeginFrame(&actor_manager);
	}
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 0u);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "entity id: never ENTITY_ID_NONE, one per actor, its handle")
{
	actor_t *first = Create(0.0f);
	actor_t *other = Create(1.0f);
	REQUIRE_EQ(first->id, 0u); // the first slot: still not ENTITY_ID_NONE
	CHECK_NE(ActorEntityId(first), (u32)ENTITY_ID_NONE);
	CHECK_NE(ActorEntityId(first), ActorEntityId(other));
	CHECK_EQ(ActorEntityId(first), ActorHandleOf(first).value);
}

/** Destroys it and lets the frames go by until its slot is free again. */
static void
TestsActorsDestroyAndWait(actor_manager_t *actor_manager, actor_handle_t handle)
{
	ActorManagerDestroyActor(actor_manager, handle);
	for(u32 frame = 0;
		frame < ACTOR_REUSE_DELAY_FRAMES;
		++frame)
	{
		ActorManagerBeginFrame(actor_manager);
	}
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "handle: a new actor in the slot of a destroyed one is not named by the old handle")
{
	actor_handle_t old = ActorHandleOf(Create(1.0f));
	actor_handle_t keep = ActorHandleOf(Create(2.0f)); // so the world is not emptied (that sorts the free ids again)
	REQUIRE_NE(ActorManagerFindActor(&actor_manager, old), nullptr);
	CHECK_EQ(ActorHandleKind(old), (u32)HandleKind_Actor);

	TestsActorsDestroyAndWait(&actor_manager, old);
	actor_t *reused = Create(3.0f);
	REQUIRE_NE(reused, nullptr);
	REQUIRE_EQ(reused->id, ActorHandleSlot(old)); // the same slot...
	actor_handle_t now = ActorHandleOf(reused);
	CHECK_FALSE(ActorHandleEqual(old, now)); // ...another handle

	CHECK_EQ(ActorManagerFindActor(&actor_manager, old), nullptr);
	CHECK_EQ(ActorManagerActorFlags(&actor_manager, old), 0u); // never the flags of the new one
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, old));
	CHECK_EQ(ActorManagerFindActor(&actor_manager, now), reused);
	CHECK_EQ(ActorManagerActorFlags(&actor_manager, now), (u32)ActorFlag_Alive);
	CHECK_NE(ActorManagerFindActor(&actor_manager, keep), nullptr);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "handle: it names nobody from the moment it is destroyed, also while its slot waits")
{
	actor_handle_t handle = ActorHandleOf(Create(1.0f));
	ActorManagerDestroyActor(&actor_manager, handle);
	CHECK_EQ(ActorManagerFindActor(&actor_manager, handle), nullptr);
	CHECK_EQ(ActorManagerActorFlags(&actor_manager, handle), 0u);
	// The slot knows it waits.
	CHECK_EQ(actor_manager.slots[ActorHandleSlot(handle)].flags, (u32)ActorFlag_Quarantined);

	ActorManagerDestroyActor(&actor_manager, handle); // again: logged, nothing
	CHECK_EQ(actor_manager.quarantine_count, 1u);
	ActorManagerBeginFrame(&actor_manager);
	ActorManagerBeginFrame(&actor_manager);
	CHECK_EQ(actor_manager.slots[ActorHandleSlot(handle)].flags, 0u); // free
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "handle: after the last version the slot goes back to 1, never 0")
{
	actor_handle_t keep = ActorHandleOf(Create(0.0f));
	u32 slot = actor_manager.free_actors[actor_manager.current_free_actors - 1]; // the next one to be taken
	actor_manager.slots[slot].version = ACTOR_HANDLE_VERSION_MAX; // as if it had been reused that many times
	actor_t *actor = Create(1.0f);
	REQUIRE_EQ(actor->id, slot);
	CHECK_EQ(ActorHandleVersion(ActorHandleOf(actor)), ACTOR_HANDLE_VERSION_MAX);
	TestsActorsDestroyAndWait(&actor_manager, ActorHandleOf(actor));
	CHECK_EQ(actor_manager.slots[slot].version, 1u);
	actor_t *next = Create(2.0f);
	REQUIRE_EQ(next->id, slot);
	CHECK_EQ(ActorHandleVersion(ActorHandleOf(next)), 1u);
	CHECK_NE(ActorManagerFindActor(&actor_manager, keep), nullptr);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "handle: 0 names nobody, nor a handle of another kind with the same slot and version")
{
	actor_t *actor = Create(1.0f);
	CHECK_EQ(ActorManagerFindActor(&actor_manager, ACTOR_HANDLE_NONE), nullptr);
	CHECK_EQ(ActorManagerActorFlags(&actor_manager, ACTOR_HANDLE_NONE), 0u);
	CHECK(ActorHandleIsNone(ActorHandleOf(0)));

	actor_handle_t handle = ActorHandleOf(actor);
	actor_handle_t pick = ActorHandleMake(HandleKind_EditorPick, ActorHandleVersion(handle), ActorHandleSlot(handle));
	CHECK_EQ(ActorManagerFindActor(&actor_manager, pick), nullptr);
	actor_handle_t out_of_range = ActorHandleMake(HandleKind_Actor, 1, TESTS_MAX_ACTORS);
	CHECK_EQ(ActorManagerFindActor(&actor_manager, out_of_range), nullptr);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "handle: destroying and duplicating take a handle; one that names nobody does nothing")
{
	actor_t *source = Create(1.0f);
	actor_handle_t source_handle = ActorHandleOf(source);
	actor_t *copy = ActorManagerFindActor(&actor_manager, ActorManagerDuplicateActor(&actor_manager, source_handle));
	REQUIRE_NE(copy, nullptr);
	CHECK_NE(copy, source);

	ActorManagerDestroyActor(&actor_manager, source_handle);
	CHECK(ActorHandleIsNone(ActorManagerDuplicateActor(&actor_manager, source_handle)));
	u32 live = ActorManagerLiveCount(&actor_manager);
	ActorManagerDestroyActor(&actor_manager, source_handle);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), live);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "assets: taking counts who holds them, and only what nobody holds is unloaded")
{
	tests_assets_scope_t assets;
	name_t file = NameFromText(TestsLevelStrings(), (char*)"tests_counted.png");
	u32 handle = assets.AddLoadedTexture("tests_counted.png"); // loaded, nobody holds it yet
	engine_shared_data_t *shared_data = &g_engine->shared_data;

	CHECK_EQ(AssetManagerTexture(assets.asset_manager, file), handle);
	CHECK_EQ(AssetManagerTexture(assets.asset_manager, file), handle);
	CHECK_EQ(assets.asset_manager->textures[handle].ref_count, 2u);
	CHECK_EQ(AssetManagerTextureFind(assets.asset_manager, file), handle);
	CHECK_EQ(assets.asset_manager->textures[handle].ref_count, 2u); // finding is not taking

	AssetManagerRelease(shared_data, AssetType_Texture, handle);
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	CHECK_EQ(AssetManagerUnloadUnused(shared_data), 0u); // somebody still holds it
	CHECK(NameEquals(assets.asset_manager->textures[handle].file, file));

	AssetManagerRelease(shared_data, AssetType_Texture, handle);
	AssetManagerRelease(shared_data, AssetType_Texture, handle); // once too many: logged, nothing
	CHECK_EQ(assets.asset_manager->textures[handle].ref_count, 0u);
	AssetManagerRelease(shared_data, AssetType_Texture, 0);       // nothing taken: nothing
	CHECK_EQ(AssetManagerUnloadUnused(shared_data), 1u);
	CHECK(NameIsNone(assets.asset_manager->textures[handle].file));
	RenderMailBoxReturnReserver(&reserver); // its commands stay in the test's mailbox: there is no renderer to run them
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "assets: a sprite holds its texture from attached to removed, and lets go of the old one when it changes")
{
	tests_assets_scope_t assets;
	name_t first = assets.Add(AssetType_Texture, "tests_first.asset", "tests_first.png");
	name_t second = assets.Add(AssetType_Texture, "tests_second.asset", "tests_second.png");
	u32 first_texture = assets.AddLoadedTexture("tests_first.png");
	u32 second_texture = assets.AddLoadedTexture("tests_second.png");
	component_type_desc_t *type = ComponentFindType(ComponentType_Sprite);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = first;
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, type->on_attached));
	sprite_component_t *attached = ACTOR_FIND_COMPONENT(&actor, Sprite);
	CHECK_EQ(attached->texture_handle, first_texture);
	CHECK_EQ(assets.asset_manager->textures[first_texture].ref_count, 1u);

	attached->texture_name = second;
	type->on_changed(&g_engine->shared_data, &actor, attached);
	CHECK_EQ(assets.asset_manager->textures[first_texture].ref_count, 0u);
	CHECK_EQ(assets.asset_manager->textures[second_texture].ref_count, 1u);

	REQUIRE(ActorManagerActorRemoveComponent(&actor_manager, actor.handle, 0));
	CHECK_EQ(assets.asset_manager->textures[second_texture].ref_count, 0u);
	RenderMailBoxReturnReserver(&reserver); // its commands stay in the test's mailbox: there is no renderer to run them
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "moving the actor moves its mesh proxy and its sprite")
{
	mesh_component_t mesh = MeshComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	sprite_component_t sprite = SpriteComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);

	// The components were copied into the actor: those copies are the ones the proxies belong to.
	scene_proxy_t mesh_proxy = {};
	mesh_proxy.transform = TransformIdentity();
	sprite_proxy_t sprite_proxy = {};
	((mesh_component_t*)actor.components[0].component)->scene_proxy = &mesh_proxy;
	((sprite_component_t*)actor.components[1].component)->proxy = &sprite_proxy;

	transform_t moved = TestsTransform(3.0f, 0.5f, -2.0f);
	SetTransform(moved);

	// The actor moves at once; the proxies only when the render thread runs the commands.
	CHECK_VEC3(actor.transform.position, moved.position.x, moved.position.y, moved.position.z);
	CHECK_EQ(mesh_proxy.transform.position.x, 0.0f);

	RenderMailBoxProcessCommands();
	CHECK_VEC3(mesh_proxy.transform.position, moved.position.x, moved.position.y, moved.position.z);
	CHECK_VEC3(mesh_proxy.transform.rotation, moved.rotation.x, moved.rotation.y, moved.rotation.z);
	CHECK_VEC3(mesh_proxy.transform.scale, moved.scale.x, moved.scale.y, moved.scale.z);
	CHECK_VEC3(sprite_proxy.feet, moved.position.x, moved.position.y, moved.position.z);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a sprite is mirrored when it is asked, the renderer hears of it once, and it is not saved")
{
	tests_assets_scope_t assets;
	component_type_desc_t *type = ComponentFindType(ComponentType_Sprite);
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = assets.Add(AssetType_Texture, "tests_first.asset", "tests_first.png");
	assets.AddLoadedTexture("tests_first.png");
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	CHECK_FALSE(SpriteActorSetMirrored(&actor_manager, actor.handle, true)); // it has no sprite yet
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing));
	sprite_component_t *attached = ACTOR_FIND_COMPONENT(&actor, Sprite);
	sprite_proxy_t proxy = {};
	attached->proxy = &proxy;
	type->on_changed(&g_engine->shared_data, &actor, attached); // it takes its texture
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK_FALSE(proxy.b_mirrored);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	CHECK(SpriteActorSetMirrored(&actor_manager, actor.handle, true));
	RenderMailBoxReturnReserver(&reserver);
	CHECK_FALSE(proxy.b_mirrored); // when the render thread runs it
	RenderMailBoxProcessCommands();
	CHECK(proxy.b_mirrored);

	// The same again sends nothing: the proxy keeps what the test writes in it.
	proxy.height = 77.0f;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	CHECK(SpriteActorSetMirrored(&actor_manager, actor.handle, 2)); // true too
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK_EQ(proxy.height, 77.0f);

	// What a level keeps of it (Stop, duplicate) is not mirrored.
	SCRATCH_ARENA(&g_memory.transient);
	level_actor_desc_t *desc = push_struct_zeroed(temp_arena, level_actor_desc_t);
	REQUIRE(LevelActorCapture(&actor, desc));
	CHECK_FALSE(((sprite_component_t*)desc->components[0].data)->b_mirrored);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	CHECK(SpriteActorSetMirrored(&actor_manager, actor.handle, false));
	CHECK_FALSE(SpriteActorSetMirrored(&actor_manager, ACTOR_HANDLE_NONE, true));
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK_FALSE(proxy.b_mirrored);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a component that never got a proxy is skipped without crashing")
{
	// Out of proxies when it was created: scene_proxy / proxy stay 0.
	mesh_component_t mesh = MeshComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	sprite_component_t sprite = SpriteComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);

	SetTransform(TestsTransform(1.0f, 0.0f, 1.0f));
	RenderMailBoxProcessCommands();
	CHECK_EQ(actor.transform.position.x, 1.0f);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "several moves in one frame: the last one wins")
{
	sprite_component_t sprite = SpriteComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_proxy_t sprite_proxy = {};
	((sprite_component_t*)actor.components[0].component)->proxy = &sprite_proxy;

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	transform_t first = TestsTransform(1.0f, 0.0f, 0.0f);
	transform_t second = TestsTransform(5.0f, 0.0f, 0.0f);
	ActorManagerActorSetTransform(&actor_manager, actor.handle, &first);
	ActorManagerActorSetTransform(&actor_manager, actor.handle, &second);
	RenderMailBoxReturnReserver(&reserver);

	RenderMailBoxProcessCommands();
	CHECK_EQ(sprite_proxy.feet.x, 5.0f);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "removing a component: the rest keep their order and data; its slot waits before it is used again")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	u32 values[3] = { 11, 22, 33 };
	for(u32 idx = 0; idx < 3; ++idx)
	{
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &values[idx], sizeof(u32), ComponentType_None, 0));
	}
	void *second_data = actor->components[1].component;
	void *third_data = actor->components[2].component;

	ActorManagerActorRemoveComponent(&actor_manager, ActorHandleOf(actor), 0);
	REQUIRE_EQ(actor->components_num, 2u);
	CHECK(actor->components[0].component == second_data); // the data did not move
	CHECK(actor->components[1].component == third_data);
	CHECK_EQ(*(u32*)actor->components[0].component, 22u);
	CHECK_EQ(*(u32*)actor->components[1].component, 33u);

	// A new one right away does not take the removed slot (the render thread may still read it)...
	u32 value = 44;
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_None, 0));
	u8 *removed_slot = actor->component_slots; // slot 0 was the first component's
	CHECK((u8*)actor->components[2].component != removed_slot);

	// ... after ACTOR_REUSE_DELAY_FRAMES it is free again.
	for(u32 frame = 0; frame < ACTOR_REUSE_DELAY_FRAMES; ++frame)
	{
		ActorManagerBeginFrame(&actor_manager);
	}
	CHECK_EQ(actor->component_slot_state[0], (u8)ACTOR_COMPONENT_SLOT_FREE);
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_None, 0));
	CHECK((u8*)actor->components[3].component == removed_slot);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "ActorFindComponent: the first one of its type, 0 if the actor has none")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	CHECK(ActorFindComponent(actor, ComponentType_Light) == nullptr); // no components at all

	// Plain numbers as data: nothing is attached (no callback) nor destroyed, only looked for.
	u32 values[4] = { 11, 22, 33, 44 };
	u8 types[4] = { ComponentType_None, ComponentType_Light, ComponentType_Addon, ComponentType_Light };
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &values[idx], sizeof(u32), types[idx], 0));
	}

	u32 *light = (u32*)ActorFindComponent(actor, ComponentType_Light);
	REQUIRE(light != nullptr);
	CHECK_EQ(*light, 22u);                       // the first Light, not the second
	CHECK(light == actor->components[1].component); // its data, not a copy
	CHECK_EQ(*(u32*)ActorFindComponent(actor, ComponentType_Addon), 33u);
	CHECK(ActorFindComponent(actor, ComponentType_Mesh) == nullptr);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "ActorFindComponents: every one of a type in order, exactly that many in the arena")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	u32 values[5] = { 11, 22, 33, 44, 55 };
	u8 types[5] = { ComponentType_Light, ComponentType_None, ComponentType_Light, ComponentType_None, ComponentType_Light };
	for(u32 idx = 0;
		idx < 5;
		++idx)
	{
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &values[idx], sizeof(u32), types[idx], 0));
	}

	SCRATCH_ARENA(&g_memory.transient);
	u64 used_before = temp_arena->used;
	u32 count = 7;
	void **lights = ActorFindComponents(temp_arena, actor, ComponentType_Light, &count);
	REQUIRE_EQ(count, 3u);
	REQUIRE(lights != nullptr);
	CHECK_EQ(*(u32*)lights[0], 11u);
	CHECK_EQ(*(u32*)lights[1], 33u);
	CHECK_EQ(*(u32*)lights[2], 55u);
	CHECK_EQ(temp_arena->used - used_before, (u64)(3 * sizeof(void*))); // the exact size, nothing more

	// None of that type: 0, count 0, nothing pushed.
	used_before = temp_arena->used;
	count = 7;
	CHECK(ActorFindComponents(temp_arena, actor, ComponentType_Mesh, &count) == nullptr);
	CHECK_EQ(count, 0u);
	CHECK_EQ(temp_arena->used, used_before);

	// The array is a picture of them: removing one does not move the others' data, the pointers still hold.
	ActorManagerActorRemoveComponent(&actor_manager, ActorHandleOf(actor), 1); // a None one
	CHECK_EQ(*(u32*)lights[1], 33u);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "ActorFindComponents with an arena without room: 0 and count 0, nothing pushed (no assert)")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	u32 value = 1;
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_Light, 0));
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_Light, 0));

	u8 bytes[sizeof(void*)] = {}; // room for one pointer, there are two
	arena_t small = {};
	small.data = bytes;
	small.size = sizeof(bytes);
	u32 count = 7;
	CHECK(ActorFindComponents(&small, actor, ComponentType_Light, &count) == nullptr);
	CHECK_EQ(count, 0u);
	CHECK_EQ(small.used, 0u);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "adding and removing components over and over never runs out; a full actor says no")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	u32 value = 7;
	for(u32 round = 0; round < 1000; ++round)
	{
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_None, 0));
		ActorManagerActorRemoveComponent(&actor_manager, ActorHandleOf(actor), 0);
		ActorManagerBeginFrame(&actor_manager);
	}
	CHECK_EQ(actor->components_num, 0u);

	for(u32 frame = 0; frame < ACTOR_REUSE_DELAY_FRAMES; ++frame)
	{
		ActorManagerBeginFrame(&actor_manager);
	}
	for(u32 idx = 0; idx < MAX_COMPONENTS_PER_ACTOR; ++idx)
	{
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_None, 0));
	}
	CHECK_FALSE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &value, sizeof(u32), ComponentType_None, 0));
	CHECK_EQ(actor->components_num, (u32)MAX_COMPONENTS_PER_ACTOR);
	u8 big[MAX_COMPONENT_SIZE + 1] = {};
	ActorManagerActorRemoveComponent(&actor_manager, ActorHandleOf(actor), 0);
	CHECK_FALSE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), big, sizeof(big), ComponentType_None, 0)); // too big
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "the live actors as handles: in creation order, the destroyed ones out, in the arena given")
{
	actor_t *a = Create(0.0f);
	actor_t *b = Create(1.0f);
	actor_t *c = Create(2.0f);
	REQUIRE(a);
	REQUIRE(b);
	REQUIRE(c);
	actor_handle_t b_handle = ActorHandleOf(b);
	ActorManagerDestroyActor(&actor_manager, b_handle);

	static u8 memory[sizeof(actor_handle_t) * 4];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	u32 count = 99;
	actor_handle_t *alive = ActorManagerAliveActors(&arena, &actor_manager, &count);
	REQUIRE_EQ(count, 2u);
	CHECK_EQ(alive[0].value, ActorHandleOf(a).value);
	CHECK_EQ(alive[1].value, ActorHandleOf(c).value);
	CHECK_EQ(arena.used, 2u * sizeof(actor_handle_t)); // exactly what it needs

	// No room: nothing, and nothing taken.
	arena.used = arena.size - sizeof(actor_handle_t);
	CHECK(ActorManagerAliveActors(&arena, &actor_manager, &count) == nullptr);
	CHECK_EQ(count, 0u);
	CHECK_EQ(arena.used, arena.size - sizeof(actor_handle_t));

	// None alive, or no manager: nothing.
	arena.used = 0;
	CHECK(ActorManagerAliveActors(&arena, 0, &count) == nullptr);
	CHECK_EQ(count, 0u);
}

TEST_CASE("each component_<Type>_t is the struct of its enum: the size its generated row has for that type")
{
	// What ACTOR_FIND_COMPONENT casts to has to be what is really in the slot.
	CHECK_EQ(ComponentFindType(ComponentType_Mesh)->size, (u32)sizeof(component_Mesh_t));
	CHECK_EQ(ComponentFindType(ComponentType_Sprite)->size, (u32)sizeof(component_Sprite_t));
	CHECK_EQ(ComponentFindType(ComponentType_Light)->size, (u32)sizeof(component_Light_t));
	CHECK_EQ(ComponentFindType(ComponentType_Addon)->size, (u32)sizeof(component_Addon_t));
	CHECK_EQ(ComponentFindType(ComponentType_Animation)->size, (u32)sizeof(component_Animation_t));
	CHECK_EQ(ComponentFindType(ComponentType_Controllable)->size, (u32)sizeof(component_Controllable_t));
	CHECK_EQ(ComponentFindType(ComponentType_PlayerStart)->size, (u32)sizeof(component_PlayerStart_t));
	CHECK_EQ(ComponentFindType(ComponentType_Blueprint)->size, (u32)sizeof(component_Blueprint_t));
	CHECK_EQ(ComponentFindType(ComponentType_Tags)->size, (u32)sizeof(component_Tags_t));
	CHECK_EQ(ComponentFindType(ComponentType_Camera)->size, (u32)sizeof(component_Camera_t));
	CHECK_EQ((u32)ComponentType_Num, 12u); // a new component (MY_STRUCT(Component=...)): its line here
}

TEST_CASE("every engine component type, put together: its generated row and its own row of callbacks")
{
	// Its callbacks are those it asks for in its struct. All of them ask for Changed: without it the editor does not let them be edited.
	for(u32 type = ComponentType_None + 1;
		type < ComponentType_Num;
		++type)
	{
		component_type_desc_t *component_type = ComponentFindType((u8)type);
		REQUIRE(component_type);
		CAPTURE(component_type->name);
		CHECK_EQ((u32)component_type->type, type);
		CHECK(component_type->on_changed != nullptr);
		CHECK(ReflectionFindType(component_type->meta_type)->size == component_type->size);
	}
	component_type_desc_t *mesh = ComponentFindType(ComponentType_Mesh);
	CHECK(mesh->init != nullptr);
	CHECK(mesh->on_attached != nullptr);
	CHECK(mesh->on_transform != nullptr);
	CHECK(mesh->on_destroy != nullptr);
	CHECK(ComponentFindType(ComponentType_PlayerStart)->init == nullptr); // it does not ask for it: all zero
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "ACTOR_FIND_COMPONENT / ACTOR_FIND_COMPONENTS give the components as their own type")
{
	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	light_component_t lights[2] = {};
	lights[0].light.radius = 3.0f;
	lights[1].light.radius = 5.0f;
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &lights[0], sizeof(light_component_t), ComponentType_Light, 0));
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &lights[1], sizeof(light_component_t), ComponentType_Light, 0));

	light_component_t *first = ACTOR_FIND_COMPONENT(actor, Light);
	REQUIRE(first != nullptr);
	CHECK_EQ(first->light.radius, 3.0f);
	CHECK(ACTOR_FIND_COMPONENT(actor, Addon) == nullptr);

	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	light_component_t **found = ACTOR_FIND_COMPONENTS(temp_arena, actor, Light, &count);
	REQUIRE_EQ(count, 2u);
	CHECK_EQ(found[0]->light.radius + found[1]->light.radius, 8.0f);
	CHECK(ACTOR_FIND_COMPONENTS(temp_arena, actor, Addon, &count) == nullptr);
}

TEST_CASE("every component type that is drawn somewhere follows its actor")
{
	// A new drawn component without on_transform would stay behind when its actor moves.
	CHECK_NE(ComponentFindType(ComponentType_Mesh)->on_transform, nullptr);
	CHECK_NE(ComponentFindType(ComponentType_Sprite)->on_transform, nullptr);
}

TEST_CASE("components the editor edits have on_changed: Sprite, and Mesh (imported again)")
{
	CHECK_NE(ComponentFindType(ComponentType_Sprite)->on_changed, nullptr);
	CHECK_NE(ComponentFindType(ComponentType_Mesh)->on_changed, nullptr);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a mesh changed to a file that does not exist: the old one goes, nothing is imported")
{
	tests_assets_scope_t assets;
	mesh_component_t mesh = MeshComponent();
	mesh.file_name = assets.Add(AssetType_Mesh, "tests_mesh.asset", "../data/engine_tests_no_such_mesh.obj");
	mesh.texture_name = assets.Add(AssetType_Texture, "tests_texture.asset", "../data/textures/crate.png");
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	mesh_component_t *attached = (mesh_component_t*)actor.components[0].component;

	// Only the destroy goes to the renderer: importing a missing file used to send an empty mesh and leave the
	// import counter at -1. (A file that exists needs the engine's geometry memory: checked by hand in the editor.)
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Mesh)->on_changed(&g_engine->shared_data, &actor, attached);
	u32 commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(commands, 1u);
	RenderMailBoxProcessCommands();
	CHECK(attached->scene_proxy == nullptr);

	// Something that is not an asset (the .obj itself), neither.
	attached->file_name = NameFromText(TestsLevelStrings(), (char*)"../data/meshes/cube_simple_uv.obj");
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Mesh)->on_changed(&g_engine->shared_data, &actor, attached);
	commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(commands, 1u);
	RenderMailBoxProcessCommands();

	// Without a texture name, neither.
	attached->texture_name = NAME_NONE;
	attached->file_name = NameFromText(TestsLevelStrings(), (char*)"../data/meshes/cube_simple_uv.asset");
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Mesh)->on_changed(&g_engine->shared_data, &actor, attached);
	commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(commands, 1u);
	RenderMailBoxProcessCommands();
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "an edited sprite updates its own proxy (no new one)")
{
	sprite_component_t sprite = SpriteComponent();
	tests_assets_scope_t assets;
	sprite.texture_name = assets.Add(AssetType_Texture, "tests_sprite_a.asset", "tests_sprite_a.png");
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_component_t *attached = (sprite_component_t*)actor.components[0].component;

	// As if the renderer had made it, with another texture before.
	sprite_proxy_t sprite_proxy = {};
	sprite_proxy.texture = assets.AddLoadedTexture("tests_sprite_old.png");
	u32 texture = assets.AddLoadedTexture("tests_sprite_a.png");
	attached->proxy = &sprite_proxy;
	u32 proxies_before = g_scene ? g_scene->current_sprite_proxies : 0;

	attached->height = 3.5f;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Sprite)->on_changed(&g_engine->shared_data, &actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();

	CHECK_EQ(sprite_proxy.height, 3.5f);
	CHECK_EQ(sprite_proxy.texture, texture);
	CHECK_EQ(sprite_proxy.entity_id, ActorEntityId(&actor));
	CHECK(attached->proxy == &sprite_proxy);
	CHECK_EQ(g_scene ? g_scene->current_sprite_proxies : 0, proxies_before);
}

TEST_CASE("every component type that is drawn lets go of it when its actor is destroyed")
{
	// A drawn component (it follows its actor) without on_destroy would leave its proxy drawn after the actor is gone.
	for(u32 type = 1;
		type < ComponentType_Num;
		++type)
	{
		component_type_desc_t *desc = ComponentFindType((u8)type);
		CAPTURE(TestsText(desc->name));
		if(desc->on_transform)
		{
			CHECK_NE(desc->on_destroy, nullptr);
		}
	}
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a destroyed sprite frees its proxy slot")
{
	sprite_component_t sprite = SpriteComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_component_t *attached = (sprite_component_t*)actor.components[0].component;
	sprite_proxy_t sprite_proxy = {};
	sprite_proxy.b_in_use = true;
	attached->proxy = &sprite_proxy;

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Sprite)->on_destroy(&g_engine->shared_data, &actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	CHECK(sprite_proxy.b_in_use); // only when the render thread runs it
	RenderMailBoxProcessCommands();

	CHECK_FALSE(sprite_proxy.b_in_use);
	CHECK(attached->proxy == nullptr);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a destroyed mesh frees its proxy and the next one takes it; the GPU mesh stays for the others")
{
	// A scene of its own, no GPU.
	scene_t *previous_scene = g_scene;
	scene_t scene = {};
	scene_proxy_t proxies[4] = {};
	scene.scene_proxies = proxies;
	scene.max_scene_proxies = ArrayCount(proxies);
	g_scene = &scene;
	gpu_mesh_t previous_mesh = g_renderer.meshes[1];

	scene_proxy_t *first = RendererCreateSceneProxy();
	scene_proxy_t *second = RendererCreateSceneProxy();
	REQUIRE(first == &proxies[0]);
	REQUIRE(second == &proxies[1]);
	g_renderer.meshes[1].indexes_count = 36;
	first->mesh = 1;
	second->mesh = 1;

	mesh_component_t mesh = MeshComponent();
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	mesh_component_t *attached = (mesh_component_t*)actor.components[0].component;
	attached->scene_proxy = second;

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Mesh)->on_destroy(&g_engine->shared_data, &actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();

	CHECK_FALSE(second->b_in_use);
	CHECK(first->b_in_use);
	CHECK(attached->scene_proxy == nullptr);
	CHECK_EQ(g_renderer.meshes[1].indexes_count, 36u); // first draws it

	// The free slot is taken before a new one: nothing grows.
	CHECK(RendererCreateSceneProxy() == second);
	CHECK_EQ(scene.current_scene_proxies, 2u);

	g_renderer.meshes[1] = previous_mesh;
	g_scene = previous_scene;
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "a full level of crates imports one mesh and loads one texture")
{
	tests_mailbox_fixture_t mailbox_fixture;
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	arena_t *geometry = EngineRequestMemory(enum_memory_sandbox_geometry);
	u64 geometry_used = geometry->used;

	tests_assets_scope_t assets;
	mesh_component_t mesh = MeshComponent();
	mesh.file_name = assets.Add(AssetType_Mesh, "tests_crate_mesh.asset", "../data/meshes/cube_simple_uv.obj");
	mesh.texture_name = assets.Add(AssetType_Texture, "tests_crate.asset", "../data/textures/crate.png");
	component_type_desc_t *type = ComponentFindType(ComponentType_Mesh);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	u64 geometry_after_first = 0;
	for(u32 idx = 0;
		idx < TESTS_MAX_ACTORS;
		++idx)
	{
		actor_t *actor = Create((f32)idx);
		REQUIRE(actor != nullptr);
		ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &mesh, type->size, type->type, type->on_attached);
		CHECK_EQ(((mesh_component_t*)actor->components[0].component)->face_num, 12u);
		if(idx == 0)
		{
			geometry_after_first = geometry->used;
		}
	}
	u32 commands = g_render_mailbox->command_current[reserver.id]; // not run: they need the GPU

	CHECK_EQ(commands, TESTS_MAX_ACTORS + 2u); // each one's proxy + one mesh + one texture
	CHECK_EQ(SUBSYSTEM(&g_engine->shared_data, AssetManager)->mesh_count, 2u); // entry 0 is "none"
	CHECK_EQ(SUBSYSTEM(&g_engine->shared_data, AssetManager)->texture_count, 2u);
	CHECK_EQ((s32)SUBSYSTEM(&g_engine->shared_data, AssetManager)->shared_data->mesh_import_data.pending_importing_meshes, 1);
	CHECK(geometry_after_first > geometry_used);
	CHECK_EQ(geometry->used, geometry_after_first);

	SUBSYSTEM(&g_engine->shared_data, AssetManager)->shared_data->mesh_import_data.pending_importing_meshes = 0;
	geometry->used = geometry_used;
	g_engine_reserver = previous_reserver;
}

TEST_CASE("the geometry arena starts again as soon as no import is in flight, however short it was")
{
	TestsInitEngineMemory();
	arena_t *geometry = EngineRequestMemory(enum_memory_sandbox_geometry);
	engine_shared_data_t shared_data = {};
		push_size(geometry, 64);

	shared_data.mesh_import_data.pending_importing_meshes = 1;
	MeshImporterTryFreeGeometryMemory(&shared_data);
	CHECK(geometry->used >= 64); // the render thread still reads it

	shared_data.mesh_import_data.pending_importing_meshes = 0;
	MeshImporterTryFreeGeometryMemory(&shared_data);
	CHECK_EQ(geometry->used, 0u);

	// Started and finished between two frames: never seen in flight, reset all the same.
	push_size(geometry, 64);
	MeshImporterTryFreeGeometryMemory(&shared_data);
	CHECK_EQ(geometry->used, 0u);
}

TEST_CASE("the asset manager says no when it is full, and 0 is never a handle")
{
	tests_assets_scope_t assets;
	SUBSYSTEM(&g_engine->shared_data, AssetManager)->mesh_count = ASSET_MANAGER_MAX_MESHES;
	SUBSYSTEM(&g_engine->shared_data, AssetManager)->texture_count = ASSET_MANAGER_MAX_TEXTURES;
	name_t other = NameFromText(TestsLevelStrings(), (char*)"tests_other");
	for(u32 idx = 1;
		idx < ASSET_MANAGER_MAX_MESHES;
		++idx)
	{
		SUBSYSTEM(&g_engine->shared_data, AssetManager)->meshes[idx].file = other; // without a file they would be free
	}
	for(u32 idx = 1;
		idx < ASSET_MANAGER_MAX_TEXTURES;
		++idx)
	{
		SUBSYSTEM(&g_engine->shared_data, AssetManager)->textures[idx].file = other;
	}
	name_t file = NameFromText(TestsLevelStrings(), (char*)"../data/meshes/cube_simple_uv.obj");
	CHECK_EQ(AssetManagerMesh(SUBSYSTEM(&g_engine->shared_data, AssetManager), file), 0u);
	CHECK_EQ(AssetManagerTexture(SUBSYSTEM(&g_engine->shared_data, AssetManager), file), 0u);
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "destroying an actor destroys what its components made")
{
	tests_mailbox_fixture_t mailbox_fixture;
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;

	actor_t *actor = Create(0.0f);
	REQUIRE(actor != nullptr);
	sprite_component_t sprite = SpriteComponent();
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_proxy_t sprite_proxy = {};
	sprite_proxy.b_in_use = true;
	((sprite_component_t*)actor->components[0].component)->proxy = &sprite_proxy;

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(actor));
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK_FALSE(sprite_proxy.b_in_use);

	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "duplicating copies what is saved, never the renderer's proxies")
{
	tests_mailbox_fixture_t mailbox_fixture;
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;

	actor_t *source = Create(2.0f);
	REQUIRE(source != nullptr);
	sprite_component_t sprite = SpriteComponent();
	tests_assets_scope_t assets;
	sprite.texture_name = assets.Add(AssetType_Texture, "tests_dup.asset", "tests_dup.png");
	assets.AddLoadedTexture("tests_dup.png");
	sprite.height = 2.25f;
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(source), &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_proxy_t source_proxy = {};
	((sprite_component_t*)source->components[0].component)->proxy = &source_proxy;

	// The copy is attached with the real on_attached: it asks the renderer for a sprite of its own (not run here).
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	actor_t *copy = ActorManagerFindActor(&actor_manager, ActorManagerDuplicateActor(&actor_manager, ActorHandleOf(source)));
	u32 commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);

	REQUIRE(copy != nullptr);
	CHECK(copy != source);
	CHECK(TestsAliveActor(&actor_manager, 1) == copy);
	CHECK_VEC3(copy->transform.position, 2.0f, 0.0f, 0.0f);
	REQUIRE_EQ(copy->components_num, 1u);
	sprite_component_t *copied = (sprite_component_t*)copy->components[0].component;
	CHECK(copied != (sprite_component_t*)source->components[0].component);
	CHECK(NameEquals(copied->texture_name, sprite.texture_name));
	CHECK_EQ(copied->height, 2.25f);
	CHECK(copied->proxy == nullptr);
	CHECK_EQ(commands, 1u);

	// The level snapshot neither: a capture never carries the live proxies.
	camera_t camera = {};
	lighting_t lighting = LightingDefault();
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	CHECK(((sprite_component_t*)captured->actors[0].components[0].data)->proxy == nullptr);
	CHECK_EQ(((sprite_component_t*)captured->actors[0].components[0].data)->height, 2.25f);

	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_actor_manager_fixture_t, "the wetness of a mesh stays between dry and all water")
{
	tests_mailbox_fixture_t mailbox_fixture;
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	tests_assets_scope_t assets;
	component_type_desc_t *type = ComponentFindType(ComponentType_Mesh);
	actor_t *actor = Create(0.0f);
	mesh_component_t mesh = MeshComponent();
	CHECK_EQ(mesh.wetness, 0.0f);
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &mesh, type->size, type->type, TestsComponentAttachedNothing);
	mesh_component_t *attached = (mesh_component_t*)actor->components[0].component;

	f32 written[] = { -1.0f, 0.0f, 0.4f, 1.0f, 7.0f };
	f32 expected[] = { 0.0f, 0.0f, 0.4f, 1.0f, 1.0f };
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	for(u32 idx = 0;
		idx < ArrayCount(written);
		++idx)
	{
		attached->wetness = written[idx];
		type->on_changed(&g_engine->shared_data, actor, attached);
		CHECK_EQ(attached->wetness, expected[idx]);
	}
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	g_engine_reserver = previous_reserver;
}

TEST_SUITE_END();
