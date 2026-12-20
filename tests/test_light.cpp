/* light.h: the maths of a light, its component and what the renderer knows of it. No GPU: the test plays the render thread
 * with a scene of its own. How it looks is in the golden images (test_render.cpp). */

TEST_SUITE_BEGIN("light");

TEST_CASE("a light fades smoothly from 1 to exactly 0 at its radius")
{
	CHECK_EQ(LightFalloff(0.0f, 5.0f), 1.0f);
	CHECK_EQ(LightFalloff(5.0f, 5.0f), 0.0f);
	CHECK_EQ(LightFalloff(50.0f, 5.0f), 0.0f);
	f32 previous = 1.0f;
	for(u32 step = 1;
		step <= 10;
		++step)
	{
		f32 falloff = LightFalloff((f32)step * 0.5f, 5.0f);
		CHECK_LT(falloff, previous);
		previous = falloff;
	}
}

TEST_CASE("a light's colour: white and black stay exact, the middle goes from sRGB to linear")
{
	vec3_t color = LightColorLinear({ 1.0f, 0.0f, 0.5f });
	CHECK_EQ(color.x, 1.0f); // full ambient must not change a single pixel
	CHECK_EQ(color.y, 0.0f);
	CHECK(color.z == doctest::Approx(0.2140f).epsilon(0.01));
}

TEST_CASE("values that cannot be are brought to the nearest that can")
{
	light_t light = { { 2.0f, -1.0f, 0.5f }, -3.0f, 0.0f, { 0.0f, 0.0f, 0.0f } };
	LightClamp(&light);
	CHECK_EQ(light.color.r, 1.0f);
	CHECK_EQ(light.color.g, 0.0f);
	CHECK_EQ(light.color.b, 0.5f);
	CHECK_EQ(light.intensity, 0.0f);
	CHECK_EQ(light.radius, LIGHT_RADIUS_MIN); // the shader divides by it

	f32 zero = 0.0f;
	light.radius = zero / zero;
	LightClamp(&light);
	CHECK_EQ(light.radius, LIGHT_RADIUS_MIN);
}

TEST_CASE("the offset of a light turns and scales with its actor")
{
	light_t light = LightComponent().light;
	light.offset = { 1.0f, 2.0f, 0.0f };
	transform_t transform = TransformIdentity();
	transform.position = { 10.0f, 0.0f, 5.0f };
	CHECK_VEC3(LightWorldPosition(&light, &transform), 11.0f, 2.0f, 5.0f);

	transform.scale = { 2.0f, 2.0f, 2.0f };
	CHECK_VEC3(LightWorldPosition(&light, &transform), 12.0f, 4.0f, 5.0f);

	// Half a turn around y: to the other side.
	transform.scale = { 1.0f, 1.0f, 1.0f };
	transform.rotation.y = 3.14159265f;
	vec3_t turned = LightWorldPosition(&light, &transform);
	CHECK(turned.x == doctest::Approx(9.0f));
	CHECK(turned.y == doctest::Approx(2.0f));
	CHECK(turned.z == doctest::Approx(5.0f));
}

TEST_CASE("the shadows of a light look everywhere around it: each thing is in the face it is in front of")
{
	vec3_t light = { 1.0f, 2.0f, 3.0f };
	for(u32 face = 0;
		face < LIGHT_SHADOW_FACES;
		++face)
	{
		vec3_t forward = {};
		vec3_t up = {};
		LightShadowFace(face, &forward, &up);
		CHECK_EQ(Vec3Dot(forward, up), 0.0f);

		// Something small straight ahead: only there.
		vec3_t ahead = forward;
		Vec3MultiplyF32(&ahead, 4.0f);
		Vec3Add(light, ahead, &ahead);
		for(u32 other = 0;
			other < LIGHT_SHADOW_FACES;
			++other)
		{
			CHECK_EQ((LightShadowFaceSees(other, light, 5.0f, ahead, 0.1f) != 0), (other == face));
		}

		// On the light, or so big that it is all around: in every one.
		CHECK(LightShadowFaceSees(face, light, 5.0f, light, 0.1f));
		CHECK(LightShadowFaceSees(face, light, 5.0f, ahead, 20.0f));
		// Out of reach, and when a part of it gets within reach.
		ahead = forward;
		Vec3MultiplyF32(&ahead, 7.0f);
		Vec3Add(light, ahead, &ahead);
		CHECK_FALSE(LightShadowFaceSees(face, light, 5.0f, ahead, 1.0f));
		CHECK(LightShadowFaceSees(face, light, 5.0f, ahead, 2.5f));
	}

	// On the edge between two faces: in both.
	vec3_t corner = { 4.0f, 2.0f, 6.0f };
	CHECK(LightShadowFaceSees(0, light, 5.0f, corner, 0.1f));
	CHECK(LightShadowFaceSees(4, light, 5.0f, corner, 0.1f));
	CHECK_FALSE(LightShadowFaceSees(1, light, 5.0f, corner, 0.1f));
}

TEST_CASE("a sprite gets the same light from any side, and none out of reach")
{
	light_t light = LightComponent().light;
	light.color = { 1.0f, 0.0f, 0.0f };
	light.intensity = 2.0f;
	light.radius = 4.0f;
	vec3_t here = LightOnSprite(&light, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
	CHECK(here.x == doctest::Approx(2.0f * LIGHT_SPRITE_SHARE));
	CHECK_EQ(here.y, 0.0f);
	vec3_t front = LightOnSprite(&light, { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
	vec3_t behind = LightOnSprite(&light, { -2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
	CHECK_EQ(front.x, behind.x);
	CHECK_GT(front.x, 0.0f);
	CHECK_EQ(LightOnSprite(&light, { 4.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }).x, 0.0f);
}

/** An actor with a mailbox (test_actors.cpp) and a scene with room for 2 lights. */
struct tests_light_fixture_t : tests_actor_fixture_t
{
	scene_t *previous_scene;
	scene_t scene;
	light_proxy_t proxies[2];
	component_type_desc_t *type;

	tests_light_fixture_t()
	{
		previous_scene = g_scene;
		scene = {};
		bytes_set(proxies, 0xCD, sizeof(proxies)); // the renderer's arena is not clean either
		scene.light_proxies = proxies;
		scene.max_light_proxies = ArrayCount(proxies);
		g_scene = &scene;
		type = ComponentFindType(ComponentType_Light);
	}

	~tests_light_fixture_t()
	{
		g_scene = previous_scene;
	}

	light_component_t *Attach()
	{
		light_component_t light = LightComponent();
		light.light.offset = { 0.0f, 3.0f, 0.0f };
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, actor.handle, &light, sizeof(light), ComponentType_Light, type->on_attached));
		Run();
		return (light_component_t*)actor.components[actor.components_num - 1].component;
	}

	// The render thread runs what was sent.
	void Run()
	{
		RenderMailBoxReturnReserver(&reserver);
		RenderMailBoxProcessCommands();
	}
};

TEST_CASE_FIXTURE(tests_light_fixture_t, "a light component lights the scene, moves with its actor, changes and goes off")
{
	actor.transform.position = { 1.0f, 0.0f, 2.0f };
	light_component_t *light = Attach();
	REQUIRE(light->proxy == &proxies[0]);
	CHECK(proxies[0].b_in_use);
	CHECK_EQ(proxies[0].entity_id, ActorEntityId(&actor));
	CHECK_EQ(proxies[0].light.radius, LIGHT_DEFAULT_RADIUS);
	CHECK_VEC3(proxies[0].position, 1.0f, 3.0f, 2.0f);

	transform_t moved = actor.transform;
	moved.position = { 5.0f, 1.0f, 2.0f };
	SetTransform(moved);
	RenderMailBoxProcessCommands();
	CHECK_VEC3(proxies[0].position, 5.0f, 4.0f, 2.0f);

	light->light.color = { 1.0f, 0.2f, 0.6f };
	light->light.intensity = -1.0f; // typed in the editor: cannot be
	light->light.offset.y = 0.0f;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	type->on_changed(&g_engine->shared_data, &actor, light);
	Run();
	CHECK(light->proxy == &proxies[0]); // the same one
	CHECK_EQ(proxies[0].light.color.g, 0.2f);
	CHECK_EQ(proxies[0].light.intensity, 0.0f);
	CHECK_VEC3(proxies[0].position, 5.0f, 1.0f, 2.0f);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	type->on_destroy(&g_engine->shared_data, &actor, light);
	Run();
	CHECK_FALSE(proxies[0].b_in_use);
	CHECK(light->proxy == nullptr);
}

TEST_CASE_FIXTURE(tests_light_fixture_t, "more lights than fit: the last one lights nothing; the slot of one that goes is taken again")
{
	light_component_t *first = Attach();
	light_component_t *second = Attach();
	light_component_t *third = Attach();
	CHECK(second->proxy == &proxies[1]);
	CHECK(third->proxy == nullptr);

	// It moves, changes and goes without a proxy.
	SetTransform(actor.transform);
	RenderMailBoxProcessCommands();
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	type->on_destroy(&g_engine->shared_data, &actor, third);
	type->on_destroy(&g_engine->shared_data, &actor, first);
	Run();

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	type->on_changed(&g_engine->shared_data, &actor, third);
	Run();
	CHECK(third->proxy == &proxies[0]);
	CHECK_EQ(scene.current_light_proxies, 2u);
}

TEST_SUITE_END();
