/* debug_draw.h: the triangles the engine sends to the render thread. Only CPU: the GPU side is checked by the editor
 * golden image. */

TEST_SUITE_BEGIN("debug_draw");

static debug_draw_list_t*
TestsDebugDrawList()
{
	// Too big for the stack (~120 KB), one for every test.
	static debug_draw_list_t list;
	DebugDrawClear(&list);
	return &list;
}

static camera_t
TestsDebugDrawCamera()
{
	camera_t camera;
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	return camera;
}

static vec3_t
TestsVertexPosition(debug_draw_list_t *list, u32 idx)
{
	return { list->vertices[idx].x, list->vertices[idx].y, list->vertices[idx].z };
}

TEST_CASE("colour: bytes R, G, B, A in memory order")
{
	debug_color_t color = DebugColor(0x11, 0x22, 0x33, 0x44);
	u8 *bytes = (u8*)&color;
	CHECK_EQ(bytes[0], 0x11);
	CHECK_EQ(bytes[1], 0x22);
	CHECK_EQ(bytes[2], 0x33);
	CHECK_EQ(bytes[3], 0x44);
}

TEST_CASE("triangle: three vertices with its colour and pick id")
{
	debug_draw_list_t *list = TestsDebugDrawList();
	REQUIRE(DebugDrawTriangle(list, { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, DebugColor(1, 2, 3, 4), 77));
	REQUIRE_EQ(list->vertex_count, 3);
	CHECK_VEC3(TestsVertexPosition(list, 2), 7.0f, 8.0f, 9.0f);
	CHECK_EQ(list->vertices[1].color, DebugColor(1, 2, 3, 4));
	CHECK_EQ(list->vertices[1].pick_id, 77);
}

TEST_CASE("line: a quad as thick as asked, facing the camera")
{
	debug_draw_list_t *list = TestsDebugDrawList();
	camera_t camera = TestsDebugDrawCamera();

	vec3_t a = { 0.0f, 0.0f, 0.0f };
	vec3_t b = { 0.0f, 2.0f, 0.0f };
	f32 thickness = 0.2f;
	DebugDrawLine(list, &camera, a, b, thickness, DebugColor(255, 0, 0, 255), 5);
	REQUIRE_EQ(list->vertex_count, 6);

	// Every corner sits half the thickness away from the segment, sideways: perpendicular to the line and to the view
	// (moved along the view it would be invisible in an orthographic camera).
	vec3_t view = CameraViewDirection(&camera);
	for(u32 idx = 0;
		idx < list->vertex_count;
		++idx)
	{
		vec3_t p = TestsVertexPosition(list, idx);
		vec3_t offset = { p.x, 0.0f, p.z }; // the line is the y axis: the offset is the horizontal part
		CHECK(F32Sqrt(Vec3Dot(offset, offset)) == doctest::Approx(thickness * 0.5f).epsilon(1e-4));
		CHECK(Vec3Dot(offset, view) == doctest::Approx(0.0f).epsilon(1e-4));
		CHECK(((p.y == doctest::Approx(0.0f)) || (p.y == doctest::Approx(2.0f))));
	}
}

TEST_CASE("line pointing straight at the camera: nothing drawn")
{
	debug_draw_list_t *list = TestsDebugDrawList();
	camera_t camera = TestsDebugDrawCamera();

	vec3_t a = { 0.0f, 0.0f, 0.0f };
	vec3_t b = CameraViewDirection(&camera);
	DebugDrawLine(list, &camera, a, b, 0.1f, DebugColor(255, 0, 0, 255), 0);
	CHECK_EQ(list->vertex_count, 0);
}

TEST_CASE("arrow: shaft + head, the tip at origin + length")
{
	debug_draw_list_t *list = TestsDebugDrawList();
	camera_t camera = TestsDebugDrawCamera();

	DebugDrawArrow(list, &camera, { 1.0f, 0.0f, 0.0f }, { 3.0f, 0.0f, 0.0f }, 2.0f, 0.05f, DebugColor(0, 255, 0, 255), 9);
	REQUIRE_EQ(list->vertex_count, 9); // 2 triangles of shaft, 1 of head

	// The head's tip is the last vertex, 2 units along +x from the origin (the direction is normalized).
	CHECK_VEC3(TestsVertexPosition(list, 8), 3.0f, 0.0f, 0.0f);

	// Nothing goes past the tip.
	for(u32 idx = 0;
		idx < list->vertex_count;
		++idx)
	{
		CHECK(list->vertices[idx].x <= 3.0f + 1e-4f);
		CHECK_EQ(list->vertices[idx].pick_id, 9);
	}
}

TEST_CASE("box: 12 edges")
{
	debug_draw_list_t *list = TestsDebugDrawList();
	camera_t camera = TestsDebugDrawCamera();

	DebugDrawBox(list, &camera, { 0, 0, 0 }, { 1, 1, 1 }, 0.02f, DebugColor(255, 140, 0, 255), 0);
	CHECK_EQ(list->vertex_count, 12 * 6);
}

TEST_CASE("full list: what does not fit is dropped, never written past the end")
{
	debug_draw_list_t *list = TestsDebugDrawList();

	u32 fitting = DEBUG_DRAW_MAX_VERTICES / 3;
	for(u32 idx = 0;
		idx < fitting;
		++idx)
	{
		REQUIRE(DebugDrawTriangle(list, { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, 0, 0));
	}
	CHECK_FALSE(list->b_full);

	CHECK_FALSE(DebugDrawTriangle(list, { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, 0, 0));
	CHECK(list->b_full);
	CHECK_EQ(list->vertex_count, fitting * 3);

	// The next frame starts empty again.
	DebugDrawClear(list);
	CHECK_EQ(list->vertex_count, 0);
	CHECK_FALSE(list->b_full);
}

TEST_SUITE_END();
