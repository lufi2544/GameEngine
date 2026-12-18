/* actor.h: ActorSetTransform moves what the render thread draws. No GPU: the test attaches components without their
 * real on_attached (that would import meshes / load textures), points them at proxies of its own, and plays the
 * render thread by processing the mailbox. */

TEST_SUITE_BEGIN("actors");

static string_table_t* TestsLevelStrings(); // test_level_file.cpp: the strings every test shares

// on_attached that does nothing: the test sets the proxies itself.
static void
TestsComponentAttachedNothing(actor_t *actor, void *component)
{
}

struct tests_actor_fixture_t
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox, g_render_mailbox restored at the end
	reserver_t *previous_reserver;
	reserver_t reserver;

	arena_t arena;
	component_memory_t slots[4];
	actor_t actor;

	tests_actor_fixture_t()
	{
		// The renderer commands go through g_engine_reserver, like on the engine thread.
		previous_reserver = g_engine_reserver;
		reserver.id = -1;
		g_engine_reserver = &reserver;

		arena = push_arena(&g_memory.permanent, Kilobyte(4));
		actor = {};
		actor.id = 6;
		actor.transform = TransformIdentity();
		actor.components = slots;
		actor.components_num = 0;
		actor.components_max = ArrayCount(slots);
		actor.components_memory = arena;
	}

	~tests_actor_fixture_t()
	{
		g_engine_reserver = previous_reserver;
	}

	// Engine side of a frame: owns the mailbox while it moves the actor, then hands it over.
	void SetTransform(transform_t transform)
	{
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		ActorSetTransform(&actor, &transform);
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

TEST_CASE("entity id: never ENTITY_ID_NONE, one per actor")
{
	actor_t first = {};
	first.id = 0;
	actor_t other = {};
	other.id = 7;
	CHECK_NE(ActorEntityId(&first), (u32)ENTITY_ID_NONE);
	CHECK_NE(ActorEntityId(&first), ActorEntityId(&other));
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "moving the actor moves its mesh proxy and its sprite")
{
	mesh_component_t mesh = MeshComponent();
	ActorAttachComponent(&actor, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	sprite_component_t sprite = SpriteComponent();
	ActorAttachComponent(&actor, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);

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

TEST_CASE_FIXTURE(tests_actor_fixture_t, "a component that never got a proxy is skipped without crashing")
{
	// Out of proxies when it was created: scene_proxy / proxy stay 0.
	mesh_component_t mesh = MeshComponent();
	ActorAttachComponent(&actor, &mesh, sizeof(mesh), ComponentType_Mesh, TestsComponentAttachedNothing);
	sprite_component_t sprite = SpriteComponent();
	ActorAttachComponent(&actor, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);

	SetTransform(TestsTransform(1.0f, 0.0f, 1.0f));
	RenderMailBoxProcessCommands();
	CHECK_EQ(actor.transform.position.x, 1.0f);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "several moves in one frame: the last one wins")
{
	sprite_component_t sprite = SpriteComponent();
	ActorAttachComponent(&actor, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_proxy_t sprite_proxy = {};
	((sprite_component_t*)actor.components[0].component)->proxy = &sprite_proxy;

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	transform_t first = TestsTransform(1.0f, 0.0f, 0.0f);
	transform_t second = TestsTransform(5.0f, 0.0f, 0.0f);
	ActorSetTransform(&actor, &first);
	ActorSetTransform(&actor, &second);
	RenderMailBoxReturnReserver(&reserver);

	RenderMailBoxProcessCommands();
	CHECK_EQ(sprite_proxy.feet.x, 5.0f);
}

TEST_CASE("every component type that is drawn somewhere follows its actor")
{
	// A new drawn component without on_transform would stay behind when its actor moves.
	CHECK_NE(ComponentFindType(ComponentType_Mesh)->on_transform, nullptr);
	CHECK_NE(ComponentFindType(ComponentType_Sprite)->on_transform, nullptr);
}

TEST_CASE("components the editor can edit have on_changed; Mesh is read only until meshes can be imported again")
{
	CHECK_NE(ComponentFindType(ComponentType_Sprite)->on_changed, nullptr);
	CHECK_EQ(ComponentFindType(ComponentType_Mesh)->on_changed, nullptr);
}

TEST_CASE_FIXTURE(tests_actor_fixture_t, "an edited sprite updates its own proxy (no new one), its texture only when it changes")
{
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = StringTableRequestString(TestsLevelStrings(), (char*)"../data/tests_sprite_a.png");
	ActorAttachComponent(&actor, &sprite, sizeof(sprite), ComponentType_Sprite, TestsComponentAttachedNothing);
	sprite_component_t *attached = (sprite_component_t*)actor.components[0].component;

	// As if the renderer had made it: proxy with texture 0 = this texture (no GPU: the cache entry is faked and put
	// back after).
	sprite_proxy_t sprite_proxy = {};
	sprite_proxy.texture = 0;
	attached->proxy = &sprite_proxy;
	string_t *previous_name = g_renderer.sprite_textures[0].name;
	g_renderer.sprite_textures[0].name = attached->texture_name;
	u32 proxies_before = g_scene ? g_scene->current_sprite_proxies : 0;

	attached->height = 3.5f;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ComponentFindType(ComponentType_Sprite)->on_changed(&actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();

	CHECK_EQ(sprite_proxy.height, 3.5f);
	CHECK_EQ(sprite_proxy.texture, 0u);
	CHECK_EQ(sprite_proxy.entity_id, ActorEntityId(&actor));
	CHECK(attached->proxy == &sprite_proxy);
	CHECK_EQ(g_scene ? g_scene->current_sprite_proxies : 0, proxies_before);

	g_renderer.sprite_textures[0].name = previous_name;
}

TEST_SUITE_END();
