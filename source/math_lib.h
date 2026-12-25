/* date = January 25th 2026 11:53 am */

#define PI 3.14159f
// The square root instruction, from the compiler (no math.h). It depends on the CPU: SSE on x64, the builtin elsewhere (on
// ARM it is one instruction too). context/engine.md, "Al portar".
#if defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#define MATH_SQRT_F32(value) _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(value)))
#else
#define MATH_SQRT_F32(value) __builtin_sqrtf(value)
#endif

////////////////////
/// Functions (no math.h)
///////////////////

/* The bits of a f32, to look at its sign. */
union f32_bits_t
{
	f32 value;
	u32 bits;
};

#define F32_SIGN_BIT 0x80000000u

global_f f32
F32Abs(f32 value)
{
	f32_bits_t result;
	result.value = value;
	result.bits &= ~F32_SIGN_BIT;
	return result.value;
}

/** The CPU has it as one instruction, exact. */
global_f f32
F32Sqrt(f32 value)
{
	return MATH_SQRT_F32(value);
}

global_f f32
F32Floor(f32 value)
{
	// From 2^23 on a f32 has no decimals (and may not fit in a s32). Also NaN, which is not < than anything.
	if(!(F32Abs(value) < 8388608.0f))
	{
		return value;
	}
	f32 towards_zero = (f32)(s32)value;
	if(towards_zero == value)
	{
		return value; // the same one: keeps -0
	}
	return (towards_zero > value) ? (towards_zero - 1.0f) : towards_zero;
}

/** To the nearest whole number; halves go up. */
global_f f32
F32Round(f32 value)
{
	return F32Floor(value + 0.5f);
}

/** Inside min..max; what is not a number is min. */
global_f f32
F32Clamp(f32 value, f32 min, f32 max)
{
	if(!(value > min))
	{
		return min;
	}
	return (value < max) ? value : max;
}

/* Sine and cosine: every angle is a number of quarter turns plus a rest of at most 45 degrees to either side. For the
 * rest, a few terms of the series (x - x^3/3! + x^5/5! ...) are enough; the quarter says which of the two it is and
 * its sign. In f64, so that only the last step, to f32, rounds. */

#define F32_ANGLE_MAX 268435456.0f // 2^28: there two f32 in a row are 5 turns apart, the angle means nothing

struct f32_sin_cos_t
{
	f64 sin;
	f64 cos;
};

/** Radians. Angles past F32_ANGLE_MAX, infinite or NaN count as 0. */
internal_f f32_sin_cos_t
F32SinCos(f32 angle)
{
	f64 x = (F32Abs(angle) < F32_ANGLE_MAX) ? angle : 0.0;

	// Pi/2 in two pieces: the first has few enough digits that multiplying it by quarters is exact.
	f64 turns = x * 0.63661977236758134; // 2 / pi
	s32 quarters = (s32)(turns + ((turns < 0.0) ? -0.5 : 0.5));
	f64 r = (x - quarters * 1.5707963109016418) - quarters * 1.5893254773528197e-8;

	f64 z = r * r;
	f64 sin = r * (1.0 + z * (-1.0 / 6.0 + z * (1.0 / 120.0 + z * (-1.0 / 5040.0 + z * (1.0 / 362880.0 +
		z * (-1.0 / 39916800.0 + z * (1.0 / 6227020800.0)))))));
	f64 cos = 1.0 + z * (-1.0 / 2.0 + z * (1.0 / 24.0 + z * (-1.0 / 720.0 + z * (1.0 / 40320.0 +
		z * (-1.0 / 3628800.0 + z * (1.0 / 479001600.0 + z * (-1.0 / 87178291200.0)))))));

	// Each quarter turn: the sine becomes the cosine, and the cosine minus the sine.
	f32_sin_cos_t result = { sin, cos };
	if(quarters & 1)
	{
		result.sin = cos;
		result.cos = -sin;
	}
	if(quarters & 2)
	{
		result.sin = -result.sin;
		result.cos = -result.cos;
	}
	return result;
}

global_f f32
F32Sin(f32 angle)
{
	return (f32)F32SinCos(angle).sin;
}

global_f f32
F32Cos(f32 angle)
{
	return (f32)F32SinCos(angle).cos;
}

global_f f32
F32Tan(f32 angle)
{
	f32_sin_cos_t result = F32SinCos(angle);
	return (f32)(result.sin / result.cos);
}

/** The angle of the vector (x, y), from -pi to pi. Of (0, 0), 0. Not for infinite values. */
global_f f32
F32Atan2(f32 y, f32 x)
{
	// As if both were positive and the angle at most 45 degrees (the small one over the big one); turned back after.
	f64 up = F32Abs(y);
	f64 side = F32Abs(x);
	b32 b_steep = up > side;
	f64 big = b_steep ? up : side;
	f64 small_one = b_steep ? side : up;
	f64 t = (big > 0.0) ? (small_one / big) : 0.0;

	// The series t - t^3/3 + t^5/5 ... is slow near 1: past 22.5 degrees it goes by the difference with 45.
	b32 b_from_45 = t > 0.41421356237309505;
	if(b_from_45)
	{
		t = (t - 1.0) / (t + 1.0);
	}
	f64 z = t * t;
	f64 sum = 0.0;
	for(s32 power = 25;
		power > 0;
		power -= 2)
	{
		sum = 1.0 / power - z * sum;
	}
	f64 angle = t * sum;
	if(b_from_45)
	{
		angle += 0.78539816339744831;
	}
	if(b_steep)
	{
		angle = 1.5707963267948966 - angle;
	}

	f32_bits_t x_bits;
	f32_bits_t y_bits;
	x_bits.value = x;
	y_bits.value = y;
	if(x_bits.bits & F32_SIGN_BIT)
	{
		angle = 3.1415926535897931 - angle;
	}
	if(y_bits.bits & F32_SIGN_BIT)
	{
		angle = -angle;
	}
	return (f32)angle;
}

MY_STRUCT()
struct vec3_t
{
	MY_PROPERTY()
	f32 x, y, z;
};

/* A colour as it is seen (sRGB, what a colour picker or a screenshot says), each channel 0..1, with its opacity. Whoever draws it turns it
 * into what the GPU wants (the UI: ui_color_t bytes; the shaders: linear). */
MY_STRUCT()
struct color_t
{
	MY_PROPERTY()
	f32 r, g, b, a;
};

MY_STRUCT()
struct transform_t
{
	MY_PROPERTY()
	vec3_t position;
	
	MY_PROPERTY()
	vec3_t rotation;
	
	MY_PROPERTY()
	vec3_t scale;
};

forward_f vec3_t Vec3Identity();

global_f transform_t
TransformIdentity()
{
	transform_t result;
	
	result.position = Vec3Identity();
	result.rotation = Vec3Identity();
	result.scale.x = 1.0f;
	result.scale.y = 1.0f;
	result.scale.z = 1.0f;

	
	return result;
}

global_f vec3_t Vec3Identity()
{
	vec3_t result;
		
	result.x = 0.0f;
	result.y = 0.0f;
	result.z = 0.0f;
	
	return result;
}

global_f vec3_t
Vec3Sub(vec3_t a, vec3_t b)
{
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

global_f float
Vec3Dot(vec3_t a, vec3_t b)
{
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

global_f vec3_t
Vec3Cross(vec3_t a, vec3_t b)
{
    return {
        a.y*b.z - a.z*b.y,
        a.z*b.x - a.x*b.z,
        a.x*b.y - a.y*b.x
    };
}

global_f vec3_t
Vec3Normalize(vec3_t v)
{
    float len = F32Sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
    return { v.x/len, v.y/len, v.z/len };
}


global_f void
Vec3Add(vec3_t a, vec3_t b, vec3_t *out)
{
	out->x = a.x + b.x;
	out->y = a.y + b.y;
	out->z = a.z + b.z;
}

global_f void
Vec3MultiplyF32(vec3_t *a, f32 b)
{
	(*a).x *= b;
	(*a).y *= b;
	(*a).z *= b;
}


////////////////////
/// Matrix 
///////////////////

/**
 * The matrices are in column major form, so when multiplied for begin applied to a vec3
 * we have to do it the opposite way.
 * 
 * Column Major: 
 * View * Proj * Translation * Rotation * Scale * Vertex -> opeartions have to be done in the opposite way
 * 
 * Row Major : 
 * Vertex * Scale * Rotation * Translation * Proj * View -> this is a more "common" equation way. 
 * 
*/

struct mat4_t;

global_f void
Mat4Identity(mat4_t *m);

struct mat4_t
{
	mat4_t()
	{
		Mat4Identity(this);
	}	
	
	f32 d[16];
};

global_f void
Mat4Identity(mat4_t *m)
{
	bytes_set(m->d, 0, sizeof(float) * 16);
	
    m->d[0]  = 1.0f;
    m->d[5]  = 1.0f;
    m->d[10] = 1.0f;
    m->d[15] = 1.0f;
}


/** out = a * b. out can be one of them. */
global_f void
Mat4Mul(mat4_t *out, mat4_t *a, mat4_t *b)
{
	// Into a copy: writing to out while a and b are read, the compiler has to read them again after each number.
	mat4_t result;
	for(u32 col = 0;
		col < 4;
		++col)
	{
		f32 x = b->d[0 + col * 4];
		f32 y = b->d[1 + col * 4];
		f32 z = b->d[2 + col * 4];
		f32 w = b->d[3 + col * 4];
		for(u32 row = 0;
			row < 4;
			++row)
		{
			result.d[row + col * 4] = a->d[row] * x + a->d[row + 4] * y + a->d[row + 8] * z + a->d[row + 12] * w;
		}
	}
	*out = result;
}


global_f void
Mat4PerspectiveLH(mat4_t* m, float fovY, float aspect, float zn, float zf)
{
    float yScale = 1.0f / F32Tan(fovY * 0.5f);
    float xScale = yScale / aspect;		
	
    m->d[0]  = xScale;
    m->d[5]  = yScale;
    m->d[10] = zf / (zf - zn);
    m->d[11] = 1.0f;
    m->d[14] = -zn * zf / (zf - zn);
    m->d[15] = 0.0f; // w is the depth alone (a mat4_t starts as the identity)
}


global_f void
Mat4LookAtLH(mat4_t* out, vec3_t eye, vec3_t at, vec3_t up)
{
	// the camera coordinate system axis.
    vec3_t zaxis = Vec3Normalize(Vec3Sub(at, eye));
    vec3_t xaxis = Vec3Normalize(Vec3Cross(up, zaxis));
    vec3_t yaxis = Vec3Cross(zaxis, xaxis);
	
	
	// Axes stored as rows so that mul(M, v) computes dot(xaxis, v), dot(yaxis, v), dot(zaxis, v)
    out->d[0] = xaxis.x;
	out->d[4] = xaxis.y;
	out->d[8]  = xaxis.z;
	
    out->d[1] = yaxis.x;
	out->d[5] = yaxis.y;
	out->d[9]  = yaxis.z;
	
    out->d[2] = zaxis.x; 
	out->d[6] = zaxis.y;
	out->d[10] = zaxis.z;
	
	
	// Choose the translation so that the camera position maps to the origin in camera space:
	// For P = eye:
	// x_camera = dot(P, xaxis) + tx = 0  =>  tx = -dot(xaxis, eye)
    out->d[12] = -Vec3Dot(xaxis, eye);
    out->d[13] = -Vec3Dot(yaxis, eye);
    out->d[14] = -Vec3Dot(zaxis, eye);
}

global_f void
Mat4OrthographicLH(mat4_t* m, float width, float height, float zn, float zf)
{
    m->d[0]  = 2.0f / width;
    m->d[5]  = 2.0f / height;
    m->d[10] = 1.0f / (zf - zn);
    m->d[14] = -zn / (zf - zn);
    m->d[15] = 1.0f;
}

global_f void
Mat4RotationX(mat4_t *m, float angle)
{	
    float c = F32Cos(angle);
    float s = F32Sin(angle);
	
    m->d[5]  = c;
    m->d[6]  = s;
    m->d[9]  = -s;
    m->d[10] = c;
}

global_f void
Mat4RotationY(mat4_t *m, float angle)
{	
    float c = F32Cos(angle);
    float s = F32Sin(angle);
	
    m->d[0]  = c;
    m->d[2]  = -s;
    m->d[8]  = s;
    m->d[10] = c;
}

global_f void
Mat4RotationZ(mat4_t* m, float angle)
{	
    float c = F32Cos(angle);
    float s = F32Sin(angle);
	
    m->d[0] = c;
    m->d[1] = s;
    m->d[4] = -s;
    m->d[5] = c;
}


global_f void
Mat4Scale(mat4_t* out, vec3_t s)
{
    Mat4Identity(out);
    out->d[0]  = s.x;
    out->d[5]  = s.y;
    out->d[10] = s.z;
}

global_f void
Mat4Translation(mat4_t* out, vec3_t p)
{
    out->d[12] = p.x;
    out->d[13] = p.y;
    out->d[14] = p.z;
}

global_f void
Mat4Inverse(mat4_t *out, const mat4_t *m)
{
    const float *M = m->d;
    float inv[16];

    inv[0]  =  M[5]*M[10]*M[15] - M[5]*M[11]*M[14] - M[9]*M[6]*M[15] + M[9]*M[7]*M[14] + M[13]*M[6]*M[11] - M[13]*M[7]*M[10];
    inv[1]  = -M[1]*M[10]*M[15] + M[1]*M[11]*M[14] + M[9]*M[2]*M[15] - M[9]*M[3]*M[14] - M[13]*M[2]*M[11] + M[13]*M[3]*M[10];
    inv[2]  =  M[1]*M[6]*M[15]  - M[1]*M[7]*M[14]  - M[5]*M[2]*M[15] + M[5]*M[3]*M[14] + M[13]*M[2]*M[7]  - M[13]*M[3]*M[6];
    inv[3]  = -M[1]*M[6]*M[11]  + M[1]*M[7]*M[10]  + M[5]*M[2]*M[11] - M[5]*M[3]*M[10] - M[9]*M[2]*M[7]   + M[9]*M[3]*M[6];
    inv[4]  = -M[4]*M[10]*M[15] + M[4]*M[11]*M[14] + M[8]*M[6]*M[15] - M[8]*M[7]*M[14] - M[12]*M[6]*M[11] + M[12]*M[7]*M[10];
    inv[5]  =  M[0]*M[10]*M[15] - M[0]*M[11]*M[14] - M[8]*M[2]*M[15] + M[8]*M[3]*M[14] + M[12]*M[2]*M[11] - M[12]*M[3]*M[10];
    inv[6]  = -M[0]*M[6]*M[15]  + M[0]*M[7]*M[14]  + M[4]*M[2]*M[15] - M[4]*M[3]*M[14] - M[12]*M[2]*M[7]  + M[12]*M[3]*M[6];
    inv[7]  =  M[0]*M[6]*M[11]  - M[0]*M[7]*M[10]  - M[4]*M[2]*M[11] + M[4]*M[3]*M[10] + M[8]*M[2]*M[7]   - M[8]*M[3]*M[6];
    inv[8]  =  M[4]*M[9]*M[15]  - M[4]*M[11]*M[13] - M[8]*M[5]*M[15] + M[8]*M[7]*M[13] + M[12]*M[5]*M[11] - M[12]*M[7]*M[9];
    inv[9]  = -M[0]*M[9]*M[15]  + M[0]*M[11]*M[13] + M[8]*M[1]*M[15] - M[8]*M[3]*M[13] - M[12]*M[1]*M[11] + M[12]*M[3]*M[9];
    inv[10] =  M[0]*M[5]*M[15]  - M[0]*M[7]*M[13]  - M[4]*M[1]*M[15] + M[4]*M[3]*M[13] + M[12]*M[1]*M[7]  - M[12]*M[3]*M[5];
    inv[11] = -M[0]*M[5]*M[11]  + M[0]*M[7]*M[9]   + M[4]*M[1]*M[11] - M[4]*M[3]*M[9]  - M[8]*M[1]*M[7]   + M[8]*M[3]*M[5];
    inv[12] = -M[4]*M[9]*M[14]  + M[4]*M[10]*M[13] + M[8]*M[5]*M[14] - M[8]*M[6]*M[13] - M[12]*M[5]*M[10] + M[12]*M[6]*M[9];
    inv[13] =  M[0]*M[9]*M[14]  - M[0]*M[10]*M[13] - M[8]*M[1]*M[14] + M[8]*M[2]*M[13] + M[12]*M[1]*M[10] - M[12]*M[2]*M[9];
    inv[14] = -M[0]*M[5]*M[14]  + M[0]*M[6]*M[13]  + M[4]*M[1]*M[14] - M[4]*M[2]*M[13] - M[12]*M[1]*M[6]  + M[12]*M[2]*M[5];
    inv[15] =  M[0]*M[5]*M[10]  - M[0]*M[6]*M[9]   - M[4]*M[1]*M[10] + M[4]*M[2]*M[9]  + M[8]*M[1]*M[6]   - M[8]*M[2]*M[5];

    float det = M[0]*inv[0] + M[1]*inv[4] + M[2]*inv[8] + M[3]*inv[12];
    if (F32Abs(det) < 1e-6f) { Mat4Identity(out); return; }

    det = 1.0f / det;
    for (int i = 0; i < 16; i++) out->d[i] = inv[i] * det;
}

/** The world matrix: T * Rz * Ry * Rx * S, written out. It is done for every mesh of every frame, and as products of matrices most of it was
 * multiplying by zero. */
global_f void
TransformToMatrix(mat4_t *out, transform_t t)
{
	// Most things are only turned round one axis, or none.
	f32 sin_x = (t.rotation.x != 0.0f) ? F32Sin(t.rotation.x) : 0.0f;
	f32 cos_x = (t.rotation.x != 0.0f) ? F32Cos(t.rotation.x) : 1.0f;
	f32 sin_y = (t.rotation.y != 0.0f) ? F32Sin(t.rotation.y) : 0.0f;
	f32 cos_y = (t.rotation.y != 0.0f) ? F32Cos(t.rotation.y) : 1.0f;
	f32 sin_z = (t.rotation.z != 0.0f) ? F32Sin(t.rotation.z) : 0.0f;
	f32 cos_z = (t.rotation.z != 0.0f) ? F32Cos(t.rotation.z) : 1.0f;

	// Where the x axis goes, as long as the scale says.
	out->d[0] = cos_z * cos_y * t.scale.x;
	out->d[1] = sin_z * cos_y * t.scale.x;
	out->d[2] = -sin_y * t.scale.x;
	out->d[3] = 0.0f;

	// The y axis.
	out->d[4] = (cos_z * sin_y * sin_x - sin_z * cos_x) * t.scale.y;
	out->d[5] = (sin_z * sin_y * sin_x + cos_z * cos_x) * t.scale.y;
	out->d[6] = cos_y * sin_x * t.scale.y;
	out->d[7] = 0.0f;

	// The z axis.
	out->d[8] = (cos_z * sin_y * cos_x + sin_z * sin_x) * t.scale.z;
	out->d[9] = (sin_z * sin_y * cos_x - cos_z * sin_x) * t.scale.z;
	out->d[10] = cos_y * cos_x * t.scale.z;
	out->d[11] = 0.0f;

	// And where it is.
	out->d[12] = t.position.x;
	out->d[13] = t.position.y;
	out->d[14] = t.position.z;
	out->d[15] = 1.0f;
}

/** The point of the world of this one of the matrix's space. */
global_f vec3_t
Mat4TransformPoint(mat4_t *matrix, vec3_t point)
{
	vec3_t result;
	result.x = matrix->d[0] * point.x + matrix->d[4] * point.y + matrix->d[8] * point.z + matrix->d[12];
	result.y = matrix->d[1] * point.x + matrix->d[5] * point.y + matrix->d[9] * point.z + matrix->d[13];
	result.z = matrix->d[2] * point.x + matrix->d[6] * point.y + matrix->d[10] * point.z + matrix->d[14];
	return result;
}
