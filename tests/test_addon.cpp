/* addon_shape.h: what is painted, as strokes and as a mask. No GPU. How it looks is in the golden images. */

static string_t
TestsWriteValue(char *name, u32 meta_type, void *data); // test_serializer.cpp

TEST_SUITE_BEGIN("addon");

#define TESTS_ADDON_FOLDER "engine_tests_addons.tmp"

/** The shapes of the engine, for a test: their memory is the addons sandbox, given back at the end. */
struct tests_addon_shapes_t
{
	arena_t sandbox_before;
	addon_shapes_t addon_shapes;
	tests_subsystem_scope_t scope;

	tests_addon_shapes_t() :
		scope(Subsystem_AddonShapes, &addon_shapes)
	{
		sandbox_before = *EngineRequestMemory(enum_memory_sandbox_addon_shapes);
		REQUIRE(AddonShapesInit(&addon_shapes, EngineRequestMemory(enum_memory_sandbox_addon_shapes), &g_engine->shared_data));
	}

	~tests_addon_shapes_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_addon_shapes) = sandbox_before;
	}
};

struct tests_addon_fixture_t
{
	tests_addon_shapes_t all;
	addon_shapes_t *addon_shapes;
	addon_shape_t *shape; // an empty one, in a file of its own
	string_t *file;

	tests_addon_fixture_t()
	{
		addon_shapes = &all.addon_shapes;
		file = AddonShapesNew(addon_shapes, (char*)TESTS_ADDON_FOLDER, (char*)"wet", 0);
		REQUIRE(file != nullptr);
		shape = AddonShapesShapeOf(addon_shapes, AddonShapesGet(addon_shapes, file));
		REQUIRE(shape != nullptr);
	}

	~tests_addon_fixture_t()
	{
		PlatformDeleteFile((char*)TESTS_ADDON_FOLDER "/wet.asset");
		PlatformDeleteFile((char*)TESTS_ADDON_FOLDER "/wet_2.asset");
		TestsRemoveDirectory((char*)TESTS_ADDON_FOLDER);
	}

	addon_brush_t Brush(f32 radius, f32 hardness, f32 strength, bool b_erase)
	{
		addon_brush_t brush = {};
		brush.radius = radius;
		brush.hardness = hardness;
		brush.strength = strength;
		brush.b_erase = b_erase;
		return brush;
	}

	void Line(addon_brush_t brush, f32 x0, f32 z0, f32 x1, f32 z1)
	{
		REQUIRE(AddonShapeStrokeBegin(shape, &brush, { x0, z0 }));
		for(u32 step = 1;
			step <= 20;
			++step)
		{
			f32 at = (f32)step / 20.0f;
			REQUIRE(AddonShapeStrokePoint(shape, { x0 + (x1 - x0) * at, z0 + (z1 - z0) * at }));
		}
	}

	// If the mask, drawn piece by piece, is the one drawn from its strokes at once.
	bool MaskIsItsStrokes()
	{
		static u8 mask[ADDON_MASK_BYTES];
		bytes_copy(mask, shape->mask, ADDON_MASK_BYTES);
		AddonShapeDrawAll(shape);
		return bytes_compare(mask, shape->mask, ADDON_MASK_BYTES);
	}
};

TEST_CASE_FIXTURE(tests_addon_fixture_t, "a stroke is full in the middle, fades at its edge and leaves nothing further away")
{
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 0.0f), 0.0f);
	Line(Brush(1.0f, 0.5f, 1.0f, false), -2.0f, 1.0f, 2.0f, 1.0f);
	CHECK_EQ(shape->stroke_count, 1u);
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 1.0f), 1.0f);
	CHECK_EQ(AddonShapeSample(shape, 1.3f, 1.4f), 1.0f); // between its points too
	f32 edge = AddonShapeSample(shape, 0.0f, 1.75f);
	CHECK_GT(edge, 0.2f);
	CHECK_LT(edge, 0.8f);
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 2.1f), 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 3.1f, 1.0f), 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 500.0f, 1.0f), 0.0f); // out of the mask
	CHECK(MaskIsItsStrokes());
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "passing twice is passing once; erasing takes away, as strong as the brush")
{
	addon_brush_t weak = Brush(1.0f, 1.0f, 0.5f, false);
	Line(weak, -1.0f, 0.0f, 1.0f, 0.0f);
	Line(weak, -1.0f, 0.0f, 1.0f, 0.0f);
	CHECK(AddonShapeSample(shape, 0.0f, 0.0f) == doctest::Approx(0.5f).epsilon(0.01));

	Line(Brush(1.0f, 1.0f, 1.0f, false), -1.0f, 0.0f, 1.0f, 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 0.0f), 1.0f);
	Line(Brush(0.5f, 1.0f, 0.25f, true), 0.0f, 0.0f, 0.1f, 0.0f);
	CHECK(AddonShapeSample(shape, 0.0f, 0.0f) == doctest::Approx(0.75f).epsilon(0.01));
	Line(Brush(0.5f, 1.0f, 1.0f, true), 0.0f, 0.0f, 0.1f, 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 0.0f), 0.0f);
	CHECK_EQ(AddonShapeSample(shape, -1.0f, 0.0f), 1.0f);
	CHECK(MaskIsItsStrokes());
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "the mask grows with what is painted, and what was there stays in its place")
{
	addon_brush_t brush = Brush(0.5f, 1.0f, 1.0f, false);
	Line(brush, 0.0f, 0.0f, 0.2f, 0.0f);
	f32 small_size = shape->half_size;
	CHECK_LT(small_size, 2.0f); // sharp while it is small
	Line(brush, 10.0f, -3.0f, 11.0f, -3.0f);
	CHECK_GE(shape->half_size, 11.5f);
	CHECK_EQ(AddonShapeSample(shape, 0.0f, 0.0f), 1.0f);
	CHECK_EQ(AddonShapeSample(shape, 10.5f, -3.0f), 1.0f);
	CHECK_EQ(AddonShapeSample(shape, 5.0f, -1.0f), 0.0f);
	AddonShapeSetStrokeCount(shape, 1);
	CHECK_EQ(shape->half_size, small_size);
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "strokes are taken back and brought back; a new one drops the ones taken back")
{
	addon_brush_t brush = Brush(0.5f, 1.0f, 1.0f, false);
	Line(brush, 0.0f, 0.0f, 1.0f, 0.0f);
	Line(brush, 0.0f, 3.0f, 1.0f, 3.0f);
	static u8 both[ADDON_MASK_BYTES];
	bytes_copy(both, shape->mask, ADDON_MASK_BYTES);

	AddonShapeSetStrokeCount(shape, 1);
	CHECK_EQ(AddonShapeSample(shape, 0.5f, 3.0f), 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 0.5f, 0.0f), 1.0f);
	AddonShapeSetStrokeCount(shape, 2);
	CHECK(bytes_compare(both, shape->mask, ADDON_MASK_BYTES));

	AddonShapeSetStrokeCount(shape, 1);
	Line(brush, 0.0f, -3.0f, 1.0f, -3.0f);
	CHECK_EQ(shape->stroke_count, 2u);
	CHECK_EQ(AddonShapeSample(shape, 0.5f, 3.0f), 0.0f);
	CHECK_EQ(AddonShapeSample(shape, 0.5f, -3.0f), 1.0f);
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "a full shape paints no more, and what it has is right")
{
	addon_brush_t brush = Brush(ADDON_BRUSH_RADIUS_MIN, 1.0f, 1.0f, false);
	REQUIRE(AddonShapeStrokeBegin(shape, &brush, { 0.0f, 0.0f }));
	b32 b_room = true;
	u32 added = 1;
	while(b_room && (added < 10000))
	{
		b_room = AddonShapeStrokePoint(shape, { (added & 1) ? 1.0f : 0.0f, 0.0f });
		added += b_room ? 1 : 0;
	}
	CHECK_EQ(added, (u32)ADDON_SHAPE_MAX_POINTS);
	CHECK_FALSE(AddonShapeStrokeBegin(shape, &brush, { 0.0f, 0.0f }));
	CHECK_EQ(shape->stroke_count, 1u);

	// And it can be saved: the biggest file there is.
	REQUIRE(AddonShapesSave(addon_shapes));
	static addon_shape_t read;
	char error[SERIALIZER_ERROR_MAX];
	CHECK(AddonShapeAssetLoad(&g_memory.transient, file->to_cstr(), TestsLevelStrings(), &read, error));
	CHECK_EQ(read.strokes[0].point_count, (u32)ADDON_SHAPE_MAX_POINTS);
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "saved and read again it is the same, to the last byte of the mask")
{
	Line(Brush(0.7f, 0.3f, 0.9f, false), -1.2345f, 0.1f, 2.7183f, 1.5f);
	Line(Brush(0.4f, 0.6f, 1.0f, true), 0.0f, 0.0f, 1.0f, 1.0f);
	CHECK(shape->b_changed);
	REQUIRE(AddonShapesSave(addon_shapes));
	CHECK_FALSE(shape->b_changed);
	static u8 mask[ADDON_MASK_BYTES];
	bytes_copy(mask, shape->mask, ADDON_MASK_BYTES);

	// Painted ones stay for the undo; once the level goes they can be let go of.
	b32 used[ADDON_SHAPES_MAX + 1] = {};
	AddonShapesUnload(addon_shapes, used);
	CHECK(shape->file == file);
	AddonShapesForgetChanges(addon_shapes);
	AddonShapesUnload(addon_shapes, used);
	CHECK(shape->file == nullptr);

	shape = AddonShapesShapeOf(addon_shapes, AddonShapesGet(addon_shapes, file));
	REQUIRE(shape != nullptr);
	CHECK_EQ(shape->stroke_count, 2u);
	CHECK(shape->strokes[1].brush.b_erase);
	CHECK(bytes_compare(mask, shape->mask, ADDON_MASK_BYTES));
	CHECK_EQ(g_memory.transient.used, 0u);
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "changes that are not saved can be forgotten; a copy is another file")
{
	Line(Brush(1.0f, 1.0f, 1.0f, false), 0.0f, 0.0f, 1.0f, 0.0f);
	string_t *copy_file = AddonShapesNew(addon_shapes, (char*)TESTS_ADDON_FOLDER, (char*)"wet", shape);
	REQUIRE(copy_file != nullptr);
	CHECK(TestsText(copy_file->to_cstr()) == TESTS_ADDON_FOLDER "/wet_2.asset"); // never over another one
	u32 copy = AddonShapesGet(addon_shapes, copy_file);
	REQUIRE(copy != 0);
	CHECK_EQ(AddonShapeSample(AddonShapesShapeOf(addon_shapes, copy), 0.5f, 0.0f), 1.0f);

	AddonShapesForgetChanges(addon_shapes);
	shape = AddonShapesShapeOf(addon_shapes, AddonShapesGet(addon_shapes, file));
	REQUIRE(shape != nullptr);
	CHECK_EQ(shape->stroke_count, 0u); // as its file
	CHECK_EQ(AddonShapesShapeOf(addon_shapes, copy)->stroke_count, 1u);
}

TEST_CASE_FIXTURE(tests_addon_fixture_t, "what cannot be read is not a shape")
{
	struct { const char *text; const char *error; } cases[] =
	{
		{ "version 1 asset Texture { source \"a.png\" }", "it is not an addon shape" },
		{ "version 1 asset AddonShape { stroke { brush { radius 1 } } }", "a stroke without points" },
		{ "version 1 asset AddonShape { stroke { point { x nothing } } }", "nothing" },
		{ "version 1 asset AddonShape { stroke { point { x 1 z 1 }", "end of the text" },
	};
	string_t *path = StringTableRequestString(TestsLevelStrings(), (char*)TESTS_ADDON_FOLDER "/wet_2.asset");
	static addon_shape_t read;
	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		CAPTURE(idx);
		REQUIRE(PlatformWriteFile(path->to_cstr(), (void*)cases[idx].text, cstr_size(cases[idx].text)));
		char error[SERIALIZER_ERROR_MAX];
		CHECK_FALSE(AddonShapeAssetLoad(&g_memory.transient, path->to_cstr(), TestsLevelStrings(), &read, error));
		CHECK(TestsContains(error, (char*)cases[idx].error));
		CHECK_EQ(AddonShapesGet(addon_shapes, path), 0u);
	}
	CHECK_EQ(AddonShapesGet(addon_shapes, 0), 0u);
	CHECK(AddonShapesShapeOf(addon_shapes, 0) == nullptr);
	CHECK(AddonShapesShapeOf(addon_shapes, ADDON_SHAPES_MAX + 1) == nullptr);
}

TEST_CASE("the actor's axes: an addon moves and turns with it, and scaling it does not stretch what is painted")
{
	transform_t transform = TransformIdentity();
	transform.position = { 10.0f, 2.0f, -5.0f };
	transform.scale = { 4.0f, 0.1f, 4.0f };
	addon_point_t point = AddonActorPoint(&transform, { 11.0f, 7.0f, -3.0f });
	CHECK(point.x == doctest::Approx(1.0f));
	CHECK(point.z == doctest::Approx(2.0f));

	// Back to the world: the same rotation that draws the actor.
	transform.rotation = { 0.3f, 1.1f, -0.4f };
	light_t at_point = {};
	at_point.offset = { 1.5f, 0.0f, -2.5f };
	transform_t unscaled = transform;
	unscaled.scale = { 1.0f, 1.0f, 1.0f };
	point = AddonActorPoint(&transform, LightWorldPosition(&at_point, &unscaled));
	CHECK(point.x == doctest::Approx(1.5f));
	CHECK(point.z == doctest::Approx(-2.5f));
}

/** An actor with a mailbox (test_actors.cpp), a scene with room for 2 addons and a painted shape. */
struct tests_addon_actor_fixture_t : tests_actor_fixture_t
{
	tests_addon_fixture_t painted;
	tests_assets_scope_t assets;
	scene_t *previous_scene;
	scene_t scene;
	addon_proxy_t proxies[2];
	component_type_desc_t *type;

	tests_addon_actor_fixture_t()
	{
		previous_scene = g_scene;
		scene = {};
		bytes_set(proxies, 0xCD, sizeof(proxies)); // the renderer's arena is not clean either
		scene.addon_proxies = proxies;
		scene.max_addon_proxies = ArrayCount(proxies);
		g_scene = &scene;
		type = ComponentFindType(ComponentType_Addon);
		assets.Add(AssetType_AddonShape, painted.file->to_cstr(), "");
	}

	~tests_addon_actor_fixture_t()
	{
		g_scene = previous_scene;
	}
};

TEST_CASE_FIXTURE(tests_addon_actor_fixture_t, "an addon component gives the renderer its shape, its effect and where it is")
{
	addon_component_t component = AddonComponent();
	component.shape = painted.file;
	component.effect = AddonEffect_Blood;
	component.strength = 7.0f;
	actor.transform = TransformIdentity();

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	ActorManagerActorAttachComponent(&actor_manager, actor.handle, &component, sizeof(component), ComponentType_Addon, type->on_attached);
	transform_t moved = TransformIdentity();
	moved.position = { 3.0f, 0.0f, 4.0f };
	ActorManagerActorSetTransform(&actor_manager, actor.handle, &moved);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();

	addon_component_t *attached = (addon_component_t*)actor.components[0].component;
	REQUIRE(attached->proxy != nullptr);
	CHECK_EQ(scene.current_addon_proxies, 1u);
	CHECK_EQ(attached->proxy->shape, attached->shape_handle);
	CHECK_EQ(attached->proxy->effect, (u32)AddonEffect_Blood);
	CHECK_EQ(attached->proxy->strength, 1.0f); // brought to what can be
	CHECK_EQ(attached->proxy->entity_id, ActorEntityId(&actor));
	CHECK_EQ(attached->proxy->row_x[3], -3.0f);
	CHECK_EQ(attached->proxy->row_z[3], -4.0f);

	// A file that is not an asset: it is not drawn, and it can come back.
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	attached->shape = StringTableRequestString(TestsLevelStrings(), (char*)"../data/addons/none.asset");
	type->on_changed(&g_engine->shared_data, &actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK(attached->proxy == nullptr);
	CHECK_FALSE(proxies[0].b_in_use);

	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	attached->shape = painted.file;
	type->on_changed(&g_engine->shared_data, &actor, attached);
	type->on_destroy(&g_engine->shared_data, &actor, attached);
	RenderMailBoxReturnReserver(&reserver);
	RenderMailBoxProcessCommands();
	CHECK(attached->proxy == nullptr);
	CHECK_EQ(scene.current_addon_proxies, 1u);
	CHECK_FALSE(proxies[0].b_in_use);
}

TEST_CASE_FIXTURE(tests_addon_actor_fixture_t, "asking what is painted where something stands")
{
	arena_t actors_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
	actor_manager_t actor_manager;
	ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
	transform_t transform = TransformIdentity();
	transform.position = { 10.0f, 0.9f, 0.0f };
	transform.rotation = { 0.0f, 1.5707964f, 0.0f };
	transform.scale = { 4.0f, 0.1f, 2.0f };
	actor_t *floor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(floor != nullptr);

	// A floor with its top at y = 1, 8 x 4, a quarter turn around; painted at (3, 0) of its own axes.
	mesh_component_t mesh = {};
	mesh.min = { -1.0f, -1.0f, -1.0f };
	mesh.max = { 1.0f, 1.0f, 1.0f };
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(floor), &mesh, sizeof(mesh), ComponentType_Mesh, 0));
	painted.Line(painted.Brush(0.5f, 1.0f, 1.0f, false), 3.0f, 0.0f, 3.1f, 0.0f);
	painted.Line(painted.Brush(0.5f, 1.0f, 1.0f, false), 5.0f, 0.0f, 5.1f, 0.0f); // out of the floor: not seen
	addon_component_t addon = AddonComponent();
	addon.shape = painted.file;
	addon.shape_handle = AddonShapesGet(painted.addon_shapes, painted.file);
	addon.strength = 0.5f;
	REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(floor), &addon, sizeof(addon), ComponentType_Addon, 0));

	addon_surface_t surface;
	REQUIRE(AddonActorSurface(floor, &surface));
	CHECK(surface.x1 == doctest::Approx(4.0f));
	CHECK(surface.z1 == doctest::Approx(2.0f));
	CHECK(surface.y == doctest::Approx(1.0f));

	light_t on_floor = {};
	transform_t unscaled = transform;
	unscaled.scale = { 1.0f, 1.0f, 1.0f };
	on_floor.offset = { 3.0f, 0.2f, 0.0f };
	vec3_t wet = LightWorldPosition(&on_floor, &unscaled);
	CHECK(AddonAt(painted.addon_shapes, &actor_manager, wet, AddonEffect_Water) == doctest::Approx(0.5f));
	CHECK_EQ(AddonAt(painted.addon_shapes, &actor_manager, wet, AddonEffect_Blood), 0.0f);
	CHECK_EQ(AddonAt(painted.addon_shapes, &actor_manager, { wet.x, wet.y + 2.0f, wet.z }, AddonEffect_Water), 0.0f); // flying
	on_floor.offset = { 0.0f, 0.2f, 0.0f };
	CHECK_EQ(AddonAt(painted.addon_shapes, &actor_manager, LightWorldPosition(&on_floor, &unscaled), AddonEffect_Water), 0.0f);
	on_floor.offset = { 5.0f, 0.2f, 0.0f };
	CHECK_EQ(AddonAt(painted.addon_shapes, &actor_manager, LightWorldPosition(&on_floor, &unscaled), AddonEffect_Water), 0.0f);
	*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_before;
}

TEST_CASE("every addon effect has a name, and is in the level files by its own")
{
	for(u32 effect = 0;
		effect < AddonEffect_Num;
		++effect)
	{
		REQUIRE(AddonEffectDesc(effect) != nullptr);
		CHECK_EQ(AddonEffectDesc(effect)->effect, effect);
		CHECK_GT(cstr_size(AddonEffectDesc(effect)->name), 0u);
	}
	CHECK(AddonEffectDesc(AddonEffect_Num) == nullptr);

	string_t text = TestsWriteValue((char*)"effect", MetaType_enum_addon_effect, (void*)&k_addon_effects[AddonEffect_Blood].effect);
	CHECK(text == "effect AddonEffect_Blood\n");
}

TEST_SUITE_END();
