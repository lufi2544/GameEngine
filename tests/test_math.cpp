/* math_lib.h: vectors and column-major matrices (d[row + col * 4]). */

static vec3_t
TestsTransformPoint(const mat4_t *m, vec3_t p)
{
	f32 v[4] = { p.x, p.y, p.z, 1.0f };
	f32 r[4] = {};
	for(int row = 0; row < 4; ++row)
	{
		for(int col = 0; col < 4; ++col)
		{
			r[row] += m->d[row + col * 4] * v[col];
		}
	}
	return { r[0] / r[3], r[1] / r[3], r[2] / r[3] };
}

#define CHECK_VEC3(v, ex, ey, ez) \
	CHECK((v).x == doctest::Approx(ex).epsilon(1e-4)); \
	CHECK((v).y == doctest::Approx(ey).epsilon(1e-4)); \
	CHECK((v).z == doctest::Approx(ez).epsilon(1e-4))

TEST_SUITE_BEGIN("math");

TEST_CASE("vec3 basic operations")
{
	vec3_t a = { 1, 2, 3 };
	vec3_t b = { 4, 5, 6 };
	
	CHECK_EQ(Vec3Dot(a, b), doctest::Approx(32.0f));
	
	vec3_t sub = Vec3Sub(b, a);
	CHECK_VEC3(sub, 3, 3, 3);
	
	vec3_t sum;
	Vec3Add(a, b, &sum);
	CHECK_VEC3(sum, 5, 7, 9);
	
	vec3_t x = { 1, 0, 0 };
	vec3_t y = { 0, 1, 0 };
	vec3_t z = Vec3Cross(x, y);
	CHECK_VEC3(z, 0, 0, 1);
	
	vec3_t n = Vec3Normalize({ 3, 0, 4 });
	CHECK_VEC3(n, 0.6f, 0, 0.8f);
	
	Vec3MultiplyF32(&a, 2.0f);
	CHECK_VEC3(a, 2, 4, 6);
}

TEST_CASE("identity times a matrix is the same matrix")
{
	mat4_t identity;
	mat4_t m;
	for(int i = 0; i < 16; ++i)
	{
		m.d[i] = (f32)(i + 1);
	}
	
	mat4_t out;
	Mat4Mul(&out, &identity, &m);
	for(int i = 0; i < 16; ++i)
	{
		CHECK_EQ(out.d[i], m.d[i]);
	}
}

TEST_CASE("inverse of a transform gives back the identity")
{
	transform_t t = TransformIdentity();
	t.position = { 3, -2, 5 };
	t.rotation = { 0.3f, 1.1f, -0.4f };
	t.scale = { 2, 2, 2 };
	
	mat4_t m, inv, out;
	TransformToMatrix(&m, t);
	Mat4Inverse(&inv, &m);
	Mat4Mul(&out, &m, &inv);
	
	for(int i = 0; i < 16; ++i)
	{
		f32 expected = (i % 5 == 0) ? 1.0f : 0.0f;
		CHECK(out.d[i] == doctest::Approx(expected).epsilon(1e-4));
	}
}

TEST_CASE("translation-only transform moves the origin to the position")
{
	transform_t t = TransformIdentity();
	t.position = { 7, 8, 9 };
	
	mat4_t m;
	TransformToMatrix(&m, t);
	vec3_t p = TestsTransformPoint(&m, { 0, 0, 0 });
	CHECK_VEC3(p, 7, 8, 9);
}

TEST_CASE("LookAtLH puts the target straight ahead of the camera")
{
	mat4_t view;
	Mat4LookAtLH(&view, { 0, 0, -10 }, { 0, 0, 0 }, { 0, 1, 0 });
	
	// Left handed: +z goes away from the camera, +x right, +y up.
	vec3_t target = TestsTransformPoint(&view, { 0, 0, 0 });
	CHECK_VEC3(target, 0, 0, 10);
	
	vec3_t p = TestsTransformPoint(&view, { 1, 2, 0 });
	CHECK_VEC3(p, 1, 2, 10);
}

TEST_CASE("OrthographicLH maps the view box to clip space [-1,1] x [-1,1] x [0,1]")
{
	mat4_t proj;
	Mat4OrthographicLH(&proj, 20.0f, 10.0f, 0.1f, 100.0f);
	
	vec3_t corner = TestsTransformPoint(&proj, { 10, 5, 100 });
	CHECK_VEC3(corner, 1, 1, 1);
	
	vec3_t near_center = TestsTransformPoint(&proj, { 0, 0, 0.1f });
	CHECK_VEC3(near_center, 0, 0, 0);
}

TEST_CASE("isometric camera: the target projects to the center of the screen")
{
	// Same setup as application.cpp: yaw 45, pitch 25, distance 50, looking at the origin.
	f32 yaw = 45.0f * PI / 180.0f;
	f32 pitch = 25.0f * PI / 180.0f;
	vec3_t eye = { cosf(pitch) * cosf(yaw) * 50.0f, sinf(pitch) * 50.0f, cosf(pitch) * sinf(yaw) * 50.0f };
	
	mat4_t view, proj, view_proj;
	Mat4LookAtLH(&view, eye, { 0, 0, 0 }, { 0, 1, 0 });
	Mat4OrthographicLH(&proj, 30.0f * (16.0f / 9.0f), 30.0f, 0.1f, 100.0f);
	Mat4Mul(&view_proj, &proj, &view);
	
	vec3_t center = TestsTransformPoint(&view_proj, { 0, 0, 0 });
	CHECK(center.x == doctest::Approx(0.0f).epsilon(1e-4));
	CHECK(center.y == doctest::Approx(0.0f).epsilon(1e-4));
	
	// A point above the target is drawn higher on screen.
	vec3_t above = TestsTransformPoint(&view_proj, { 0, 1, 0 });
	CHECK(above.y > center.y);
}

TEST_SUITE_END();
