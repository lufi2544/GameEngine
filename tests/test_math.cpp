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

TEST_CASE("a transform is the product of its matrices: T * Rz * Ry * Rx * S")
{
	static const transform_t k_transforms[] =
	{
		{ { 1.0f, 2.0f, 3.0f }, { 0.0f, 0.0f, 0.0f },   { 1.0f, 1.0f, 1.0f } },
		{ { 1.0f, 2.0f, 3.0f }, { 0.0f, 0.7f, 0.0f },   { 2.0f, 1.0f, 0.5f } },
		{ { -4.0f, 0.0f, 9.0f }, { 0.3f, -1.2f, 2.5f }, { 2.0f, -3.0f, 0.5f } },
		{ { 0.0f, 0.0f, 0.0f }, { -2.9f, 0.0f, 1.1f },  { 1.0f, 4.0f, 1.0f } },
	};
	for(u32 idx = 0;
		idx < ArrayCount(k_transforms);
		++idx)
	{
		transform_t t = k_transforms[idx];
		mat4_t position, rotation_x, rotation_y, rotation_z, scale;
		Mat4Translation(&position, t.position);
		Mat4RotationX(&rotation_x, t.rotation.x);
		Mat4RotationY(&rotation_y, t.rotation.y);
		Mat4RotationZ(&rotation_z, t.rotation.z);
		Mat4Scale(&scale, t.scale);

		// Into itself too: out can be one of the two.
		mat4_t expected = position;
		Mat4Mul(&expected, &expected, &rotation_z);
		Mat4Mul(&expected, &expected, &rotation_y);
		Mat4Mul(&expected, &expected, &rotation_x);
		Mat4Mul(&expected, &expected, &scale);
		mat4_t m;
		TransformToMatrix(&m, t);
		for(u32 at = 0;
			at < 16;
			++at)
		{
			INFO(idx);
			INFO(at);
			CHECK(F32Abs(m.d[at] - expected.d[at]) < 1e-5f);
		}
		vec3_t point = { 1.5f, -2.0f, 0.25f };
		vec3_t there = Mat4TransformPoint(&m, point);
		vec3_t other = TestsTransformPoint(&expected, point);
		CHECK_VEC3(there, other.x, other.y, other.z);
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
	// A camera: yaw 45, pitch 25, distance 50, looking at the origin.
	f32 yaw = 45.0f * PI / 180.0f;
	f32 pitch = 25.0f * PI / 180.0f;
	vec3_t eye = { F32Cos(pitch) * F32Cos(yaw) * 50.0f, F32Sin(pitch) * 50.0f, F32Cos(pitch) * F32Sin(yaw) * 50.0f };
	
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

/** How many f32 there are between the two (1 = the next one). */
static u32
TestsF32Steps(f32 a, u32 b_bits)
{
	u32 a_bits = TestsF32Bits(a);
	s64 from = (a_bits & F32_SIGN_BIT) ? -(s64)(a_bits & ~F32_SIGN_BIT) : (s64)a_bits;
	s64 to = (b_bits & F32_SIGN_BIT) ? -(s64)(b_bits & ~F32_SIGN_BIT) : (s64)b_bits;
	return (u32)((from > to) ? (from - to) : (to - from));
}

// As bits, calculated in f64 by Python: the angle, its sine, cosine and tangent.
static const u32 k_tests_angles[][4] =
{
	{ 0x00000000, 0x00000000, 0x3F800000, 0x00000000 }, // 0
	{ 0x1E3CE508, 0x1E3CE508, 0x3F800000, 0x1E3CE508 }, // 9.99999968e-21
	{ 0x38D1B717, 0x38D1B717, 0x3F800000, 0x38D1B717 }, // 9.99999975e-05
	{ 0x3DCCCCCD, 0x3DCC7577, 0x3F7EB898, 0x3DCD7C44 }, // 0.100000001
	{ 0x3E99999A, 0x3E974E6D, 0x3F7490EF, 0x3E9E6153 }, // 0.300000012
	{ 0x3F000000, 0x3EF57744, 0x3F60A940, 0x3F0BDA7B }, // 0.5
	{ 0x3F490FDA, 0x3F3504F3, 0x3F3504F4, 0x3F7FFFFF }, // 0.785398126
	{ 0x3F490FDB, 0x3F3504F3, 0x3F3504F3, 0x3F800000 }, // 0.785398185
	{ 0x3F800000, 0x3F576AA4, 0x3F0A5140, 0x3FC75923 }, // 1
	{ 0x3F8CCCCD, 0x3F64262B, 0x3EE83DBF, 0x3FFB7D40 }, // 1.10000002
	{ 0x3FC90FDA, 0x3F800000, 0x33A22169, 0x4B4A1BDA }, // 1.57079625
	{ 0x3FC90FDB, 0x3F800000, 0xB33BBD2E, 0xCBAE8A4A }, // 1.57079637
	{ 0x40000000, 0x3F68C7B7, 0xBED51133, 0xC00BD7B1 }, // 2
	{ 0x4016CBE4, 0x3F3504F3, 0xBF3504F3, 0xBF800000 }, // 2.3561945
	{ 0x40400000, 0x3E1081C3, 0xBF7D7026, 0xBE11F7B9 }, // 3
	{ 0x40490FDA, 0x34222169, 0xBF800000, 0xB4222169 }, // 3.1415925
	{ 0x40490FDB, 0xB3BBBD2E, 0xBF800000, 0x33BBBD2E }, // 3.14159274
	{ 0x40800000, 0xBF41BDCF, 0xBF275530, 0x3F94337D }, // 4
	{ 0x4096CBE4, 0xBF800000, 0x324CDE2E, 0xCC9FF26D }, // 4.71238899
	{ 0x40A00000, 0xBF757C10, 0x3E913C2C, 0xC0585A5C }, // 5
	{ 0x40C90FDB, 0x343BBD2E, 0x3F800000, 0x343BBD2E }, // 6.28318548
	{ 0x40F00000, 0x3F7020C4, 0x3EB17A2F, 0x402D2F55 }, // 7.5
	{ 0x41200000, 0xBF0B44F8, 0xBF56CD64, 0x3F25FAFA }, // 10
	{ 0x42053333, 0x3F738A4C, 0xBE9DC967, 0xC04590AA }, // 33.2999992
	{ 0x42C80000, 0xBF01A12E, 0x3F5CC0EE, 0xBF1653A7 }, // 100
	{ 0x43B18000, 0xB7FCDE82, 0xBF800000, 0x37FCDE82 }, // 355
	{ 0x447A2000, 0x3F7ECA46, 0x3DC6DFFC, 0x4123FCF9 }, // 1000.5
	{ 0x4640E6B6, 0xBF344B08, 0x3F35BE20, 0xBF7DF549 }, // 12345.6777
	{ 0x47C35000, 0x3D126D55, 0xBF7FD61C, 0xBD12854F }, // 100000
	{ 0x4996B43F, 0xBEF65816, 0xBF606BB3, 0x3F0C8111 }, // 1234567.88
	{ 0x4B189680, 0x3ED7520A, 0xBF6842DF, 0xBEED53EA }, // 10000000
	{ 0x4D3EBC20, 0xBF2D559B, 0xBF3C641C, 0x3F6B8A35 }, // 200000000
	{ 0xB8D1B717, 0xB8D1B717, 0x3F800000, 0xB8D1B717 }, // -9.99999975e-05
	{ 0xBDCCCCCD, 0xBDCC7577, 0x3F7EB898, 0xBDCD7C44 }, // -0.100000001
	{ 0xBE99999A, 0xBE974E6D, 0x3F7490EF, 0xBE9E6153 }, // -0.300000012
	{ 0xBF000000, 0xBEF57744, 0x3F60A940, 0xBF0BDA7B }, // -0.5
	{ 0xBF490FDA, 0xBF3504F3, 0x3F3504F4, 0xBF7FFFFF }, // -0.785398126
	{ 0xBF490FDB, 0xBF3504F3, 0x3F3504F3, 0xBF800000 }, // -0.785398185
	{ 0xBF800000, 0xBF576AA4, 0x3F0A5140, 0xBFC75923 }, // -1
	{ 0xBF8CCCCD, 0xBF64262B, 0x3EE83DBF, 0xBFFB7D40 }, // -1.10000002
	{ 0xBFC90FDA, 0xBF800000, 0x33A22169, 0xCB4A1BDA }, // -1.57079625
	{ 0xBFC90FDB, 0xBF800000, 0xB33BBD2E, 0x4BAE8A4A }, // -1.57079637
	{ 0xC0000000, 0xBF68C7B7, 0xBED51133, 0x400BD7B1 }, // -2
	{ 0xC016CBE4, 0xBF3504F3, 0xBF3504F3, 0x3F800000 }, // -2.3561945
	{ 0xC0400000, 0xBE1081C3, 0xBF7D7026, 0x3E11F7B9 }, // -3
	{ 0xC0490FDA, 0xB4222169, 0xBF800000, 0x34222169 }, // -3.1415925
	{ 0xC0490FDB, 0x33BBBD2E, 0xBF800000, 0xB3BBBD2E }, // -3.14159274
	{ 0xC0800000, 0x3F41BDCF, 0xBF275530, 0xBF94337D }, // -4
	{ 0xC096CBE4, 0x3F800000, 0x324CDE2E, 0x4C9FF26D }, // -4.71238899
	{ 0xC0A00000, 0x3F757C10, 0x3E913C2C, 0x40585A5C }, // -5
};

// y, x, atan2.
static const u32 k_tests_atan2[][3] =
{
	{ 0x00000000, 0x3F800000, 0x00000000 }, // 0, 1
	{ 0x00000000, 0xBF800000, 0x40490FDB }, // 0, -1
	{ 0x80000000, 0x3F800000, 0x80000000 }, // -0, 1
	{ 0x80000000, 0xBF800000, 0xC0490FDB }, // -0, -1
	{ 0x3F800000, 0x00000000, 0x3FC90FDB }, // 1, 0
	{ 0xBF800000, 0x00000000, 0xBFC90FDB }, // -1, 0
	{ 0x00000000, 0x00000000, 0x00000000 }, // 0, 0
	{ 0x3F800000, 0x3F800000, 0x3F490FDB }, // 1, 1
	{ 0x3F800000, 0xBF800000, 0x4016CBE4 }, // 1, -1
	{ 0xBF800000, 0xBF800000, 0xC016CBE4 }, // -1, -1
	{ 0xBF800000, 0x3F800000, 0xBF490FDB }, // -1, 1
	{ 0x3ED41206, 0x3F800000, 0x3EC90E56 }, // 0.414200008, 1
	{ 0x3ED41893, 0x3F800000, 0x3EC913EE }, // 0.414249986, 1
	{ 0x3F800000, 0x3E99999A, 0x3FA3C166 }, // 1, 0.300000012
	{ 0xC0400000, 0x3A83126F, 0xBFC904EE }, // -3, 0.00100000005
	{ 0x1E3CE508, 0x40A00000, 0x1D171DA0 }, // 9.99999968e-21, 5
	{ 0x1E3CE508, 0xC0A00000, 0x40490FDB }, // 9.99999968e-21, -5
	{ 0x40200000, 0xC0E00000, 0x40331BC0 }, // 2.5, -7
	{ 0xBE4CCCCD, 0xBF666666, 0xC03B112F }, // -0.200000003, -0.899999976
	{ 0x501502F9, 0x40400000, 0x3FC90FDB }, // 1e+10, 3
	{ 0x42F60000, 0x43E40000, 0x3E86E516 }, // 123, 456
	{ 0x0DA24260, 0x0DA24260, 0x3F490FDB }, // 1e-30, 1e-30
};

TEST_CASE("sine, cosine and tangent are the closest f32 or the one next to it")
{
	for(auto &item : k_tests_angles)
	{
		f32 angle = TestsF32FromBits(item[0]);
		CAPTURE(angle);
		CHECK(TestsF32Steps(F32Sin(angle), item[1]) <= 1);
		CHECK(TestsF32Steps(F32Cos(angle), item[2]) <= 1);
		CHECK(TestsF32Steps(F32Tan(angle), item[3]) <= 1);
	}
}

TEST_CASE("atan2 is the closest f32 or the one next to it, in every quadrant")
{
	for(auto &item : k_tests_atan2)
	{
		f32 y = TestsF32FromBits(item[0]);
		f32 x = TestsF32FromBits(item[1]);
		CAPTURE(y);
		CAPTURE(x);
		f32 angle = F32Atan2(y, x);
		CHECK(TestsF32Steps(angle, item[2]) <= 1);
		CHECK_EQ(angle < 0.0f, TestsF32FromBits(item[2]) < 0.0f);
	}
}

TEST_CASE("angles that mean nothing count as 0")
{
	u32 bits[] = { 0x7F800000, 0xFF800000, 0x7FC00000, 0x7F7FFFFF }; // inf, -inf, NaN, the biggest
	for(u32 item : bits)
	{
		CHECK_EQ(F32Sin(TestsF32FromBits(item)), 0.0f);
		CHECK_EQ(F32Cos(TestsF32FromBits(item)), 1.0f);
	}
}

TEST_CASE("sqrt, abs and floor are exact")
{
	CHECK_EQ(F32Sqrt(0.0f), 0.0f);
	CHECK_EQ(F32Sqrt(9.0f), 3.0f);
	CHECK_EQ(TestsF32Steps(F32Sqrt(2.0f), 0x3FB504F3), 0u);

	CHECK_EQ(F32Abs(-2.5f), 2.5f);
	CHECK_EQ(F32Abs(2.5f), 2.5f);
	CHECK_EQ(TestsF32Bits(F32Abs(-0.0f)), 0u);

	CHECK_EQ(F32Floor(2.7f), 2.0f);
	CHECK_EQ(F32Floor(2.0f), 2.0f);
	CHECK_EQ(F32Floor(-2.0f), -2.0f);
	CHECK_EQ(F32Floor(-2.1f), -3.0f);
	CHECK_EQ(F32Floor(-0.5f), -1.0f);
	CHECK_EQ(F32Floor(0.5f), 0.0f);
	CHECK_EQ(F32Floor(8388607.5f), 8388607.0f);
	CHECK_EQ(F32Floor(3e9f), 3e9f); // does not fit in a s32
	CHECK_EQ(F32Floor(-3e9f), -3e9f);
}

TEST_SUITE_END();
