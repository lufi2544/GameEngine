/* Render tests: the real game (bin/engine.exe) renders a scene with WARP (D3D11 in software: the same image on every
 * PC) at a fixed size, and the image is compared with a golden image approved by a person.
 *
 *   scenes:  tests/data/render/scenes/<name>.scene
 *   goldens: tests/data/render/<platform>/<name>.png   (one set per platform: D3D11 and Metal never give the same pixels)
 *
 * A missing golden is written next to where it goes as <name>.candidate.png and the test fails: look at it, and if it
 * is right rename it to <name>.png (that is the approval). When a test fails, bin/render_failures/ gets the image
 * the game rendered (<name>_actual.png) and the differences (<name>_diff.png: the golden darkened, different pixels in
 * red). A change in the look on purpose means new goldens: delete the old one, run, review the candidate. */

TEST_SUITE_BEGIN("render");

#define TESTS_RENDER_PLATFORM      "windows" // the tests only run on Windows today; macos/ when Metal renders
#define TESTS_RENDER_DATA          "../tests/data/render/"
#define TESTS_RENDER_FAILURES      "render_failures"
#define TESTS_RENDER_SCREENSHOT    "engine_tests_render.tmp"
#define TESTS_RENDER_ARGUMENTS     "--device warp --width 1280 --height 720 --frames 5"

/* WARP gives the same bytes on one PC (checked by the functional tests). The tolerance is only for a different Windows
 * version rounding a little differently: tiny per channel, and very few pixels. A real bug changes far more. */
#define TESTS_RENDER_CHANNEL_TOLERANCE 2       // out of 255
#define TESTS_RENDER_MAX_DIFFERENT     0.0005f // fraction of the pixels (0.05%, ~460 pixels at 720p)

struct tests_image_t
{
	u32 width;
	u32 height;
	std::vector<u8> pixels; // RGBA 8 bit
};

struct tests_image_compare_t
{
	b32 b_same_size;
	u32 different_pixels;   // pixels with some channel further than TESTS_RENDER_CHANNEL_TOLERANCE
	u32 max_channel_diff;
	f32 different_fraction;
};

static arena_t*
TestsRenderArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		TestsInitEngineMemory();
		arena = push_arena(&g_memory.permanent, Megabyte(64)); // a 720p PNG decoded + its inflate buffers
		b_initialized = true;
	}
	reset_arena(&arena);
	return &arena;
}

static b32
TestsLoadPNG(const std::string &path, tests_image_t *image)
{
	arena_t *arena = TestsRenderArena();
	buffer_t file = {};
	if(!PlatformReadFile(arena, (char*)path.c_str(), &file))
	{
		return false;
	}

	upng_t *png = upng_new_from_bytes(arena, file.data, (unsigned long)file.size);
	if(!png || (upng_decode(arena, png) != UPNG_EOK) || (upng_get_format(png) != UPNG_RGBA8))
	{
		return false;
	}

	image->width = upng_get_width(png);
	image->height = upng_get_height(png);
	const u8 *pixels = upng_get_buffer(png);
	image->pixels.assign(pixels, pixels + (size_t)image->width * image->height * 4);
	return true;
}

static b32
TestsSavePNG(const std::string &path, tests_image_t *image)
{
	image_t out;
	out.width = image->width;
	out.height = image->height;
	out.pixels = image->pixels.data();
	return ImageWritePNG(TestsRenderArena(), &out, (char*)path.c_str());
}

static tests_image_compare_t
TestsCompareImages(tests_image_t *a, tests_image_t *b)
{
	tests_image_compare_t result = {};
	result.b_same_size = (a->width == b->width) && (a->height == b->height);
	if(!result.b_same_size)
	{
		return result;
	}

	u32 pixel_count = a->width * a->height;
	for(u32 pixel = 0;
		pixel < pixel_count;
		++pixel)
	{
		u32 pixel_max = 0;
		for(u32 channel = 0;
			channel < 4;
			++channel)
		{
			s32 diff = (s32)a->pixels[pixel * 4 + channel] - (s32)b->pixels[pixel * 4 + channel];
			u32 abs_diff = (u32)(diff < 0 ? -diff : diff);
			pixel_max = abs_diff > pixel_max ? abs_diff : pixel_max;
		}

		result.max_channel_diff = pixel_max > result.max_channel_diff ? pixel_max : result.max_channel_diff;
		if(pixel_max > TESTS_RENDER_CHANNEL_TOLERANCE)
		{
			result.different_pixels += 1;
		}
	}
	result.different_fraction = pixel_count ? (f32)result.different_pixels / (f32)pixel_count : 0.0f;
	return result;
}

static b32
TestsImagesMatch(tests_image_compare_t *compare)
{
	return compare->b_same_size && (compare->different_fraction <= TESTS_RENDER_MAX_DIFFERENT);
}

/** The golden darkened to a third, with the pixels that differ in red: where the change is, at a glance. */
static tests_image_t
TestsDiffImage(tests_image_t *golden, tests_image_t *actual)
{
	tests_image_t diff = *golden;
	u32 pixel_count = golden->width * golden->height;
	for(u32 pixel = 0;
		pixel < pixel_count;
		++pixel)
	{
		u8 *out = &diff.pixels[pixel * 4];
		b32 b_different = false;
		for(u32 channel = 0;
			channel < 4;
			++channel)
		{
			s32 d = (s32)golden->pixels[pixel * 4 + channel] - (s32)actual->pixels[pixel * 4 + channel];
			b_different = b_different || (d > TESTS_RENDER_CHANNEL_TOLERANCE) || (d < -TESTS_RENDER_CHANNEL_TOLERANCE);
		}

		if(b_different)
		{
			out[0] = 255;
			out[1] = 0;
			out[2] = 0;
		}
		else
		{
			out[0] = (u8)(out[0] / 3);
			out[1] = (u8)(out[1] / 3);
			out[2] = (u8)(out[2] / 3);
		}
		out[3] = 255;
	}
	return diff;
}

/** Renders tests/data/render/scenes/<scene_name>.scene with the game, with extra_arguments added to the command line,
 * and checks it against the golden <name>.png. */
static void
TestsRenderSceneWith(const std::string &name, const std::string &scene_name, const std::string &extra_arguments)
{
	std::string scene = TESTS_RENDER_DATA "scenes/" + scene_name + ".scene";
	std::string golden_path = TESTS_RENDER_DATA TESTS_RENDER_PLATFORM "/" + name + ".png";
	std::string candidate_path = TESTS_RENDER_DATA TESTS_RENDER_PLATFORM "/" + name + ".candidate.png";
	std::string actual_path = std::string(TESTS_RENDER_FAILURES "/") + name + "_actual.png";
	std::string diff_path = std::string(TESTS_RENDER_FAILURES "/") + name + "_diff.png";
	CAPTURE(name);

	REQUIRE_MESSAGE(PlatformFileExists(scene.c_str()), "missing scene " << scene);
	DeleteFileA(actual_path.c_str());
	DeleteFileA(diff_path.c_str());
	DeleteFileA(TESTS_RENDER_SCREENSHOT);

	s32 exit_code = TestsRunEngine("--scene " + scene + " " TESTS_RENDER_ARGUMENTS " --screenshot " TESTS_RENDER_SCREENSHOT " " + extra_arguments);
	REQUIRE(exit_code == EngineExitCode_Ok);

	tests_image_t actual;
	b32 b_actual_loaded = TestsLoadPNG(TESTS_RENDER_SCREENSHOT, &actual);
	DeleteFileA(TESTS_RENDER_SCREENSHOT);
	REQUIRE_MESSAGE(b_actual_loaded, "the game did not write a readable screenshot");

	if(!PlatformFileExists(golden_path.c_str()))
	{
		REQUIRE(TestsSavePNG(candidate_path, &actual));
		FAIL("no golden yet: review " << candidate_path << " and, if it is right, rename it to " << name << ".png");
	}

	tests_image_t golden;
	REQUIRE_MESSAGE(TestsLoadPNG(golden_path, &golden), "could not read the golden " << golden_path);

	tests_image_compare_t compare = TestsCompareImages(&golden, &actual);
	if(!TestsImagesMatch(&compare))
	{
		PlatformCreateDirectory(TESTS_RENDER_FAILURES);
		TestsSavePNG(actual_path, &actual);
		if(compare.b_same_size)
		{
			tests_image_t diff = TestsDiffImage(&golden, &actual);
			TestsSavePNG(diff_path, &diff);
		}
	}

	CHECK_MESSAGE(compare.b_same_size, "size " << actual.width << "x" << actual.height << ", golden " << golden.width << "x" << golden.height);
	CHECK_MESSAGE(TestsImagesMatch(&compare), compare.different_pixels << " pixels differ (" << compare.different_fraction * 100.0f
		<< "%, max channel difference " << compare.max_channel_diff << "): see bin/" << actual_path << " and bin/" << diff_path);
}

/** Renders tests/data/render/scenes/<name>.scene and checks it against the golden <name>.png. */
static void
TestsRenderScene(const std::string &name)
{
	TestsRenderSceneWith(name, name, "");
}

/////////////
/// Scenes. Each one checks something different; the scene file says what in its first line.

TEST_CASE("render: the test alley")
{
	TestsRenderScene("alley");
}

TEST_CASE("render: a single crate")
{
	TestsRenderScene("single_crate");
}

TEST_CASE("render: crates at different positions, heights and rotations")
{
	TestsRenderScene("scattered_crates");
}

TEST_CASE("render: the camera of the scene (target and zoom)")
{
	TestsRenderScene("camera_moved");
}

TEST_CASE("render: sprites stand on their actors, with their height and texture")
{
	TestsRenderScene("sprites");
}

TEST_CASE("render: the ID view of the alley (picking ID buffer: a flat colour per entity, sprites cut by alpha)")
{
	TestsRenderSceneWith("alley_ids", "alley", "--view ids");
}

TEST_CASE("render: an empty scene")
{
	TestsRenderScene("empty");
}

/////////////
/// The comparison itself, on small made up images.

static tests_image_t
TestsSolidImage(u32 width, u32 height, u8 value)
{
	tests_image_t image;
	image.width = width;
	image.height = height;
	image.pixels.assign((size_t)width * height * 4, value);
	return image;
}

TEST_CASE("compare: identical images match")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = a;
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK(compare.b_same_size);
	CHECK(compare.different_pixels == 0);
	CHECK(TestsImagesMatch(&compare));
}

TEST_CASE("compare: tiny differences in every pixel are within tolerance")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = TestsSolidImage(100, 100, 80 + TESTS_RENDER_CHANNEL_TOLERANCE);
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK(compare.different_pixels == 0);
	CHECK(compare.max_channel_diff == TESTS_RENDER_CHANNEL_TOLERANCE);
	CHECK(TestsImagesMatch(&compare));
}

TEST_CASE("compare: a few different pixels pass, a visible change fails")
{
	tests_image_t golden = TestsSolidImage(100, 100, 80); // 10000 pixels: the limit is 5
	tests_image_t actual = golden;
	for(u32 pixel = 0;
		pixel < 5;
		++pixel)
	{
		actual.pixels[pixel * 4] = 200;
	}
	tests_image_compare_t compare = TestsCompareImages(&golden, &actual);
	CHECK(compare.different_pixels == 5);
	CHECK(TestsImagesMatch(&compare));

	// A 10x10 square somewhere else: a moved or missing object.
	for(u32 y = 40;
		y < 50;
		++y)
	{
		for(u32 x = 40;
			x < 50;
			++x)
		{
			actual.pixels[(y * 100 + x) * 4 + 1] = 0;
		}
	}
	compare = TestsCompareImages(&golden, &actual);
	CHECK(compare.different_pixels == 105);
	CHECK_FALSE(TestsImagesMatch(&compare));

	tests_image_t diff = TestsDiffImage(&golden, &actual);
	CHECK(diff.pixels[(45 * 100 + 45) * 4 + 0] == 255); // red where it changed
	CHECK(diff.pixels[(45 * 100 + 45) * 4 + 1] == 0);
	CHECK(diff.pixels[(90 * 100 + 90) * 4 + 0] == 80 / 3); // the golden darkened elsewhere
}

TEST_CASE("compare: a different size never matches")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = TestsSolidImage(100, 99, 80);
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK_FALSE(compare.b_same_size);
	CHECK_FALSE(TestsImagesMatch(&compare));
}

TEST_CASE("compare: an image survives our PNG writer and upng exactly")
{
	tests_image_t image = TestsSolidImage(37, 23, 0);
	for(size_t idx = 0;
		idx < image.pixels.size();
		++idx)
	{
		image.pixels[idx] = (u8)(idx * 7 + 3);
	}
	REQUIRE(TestsSavePNG("engine_tests_render_png.tmp", &image));
	tests_image_t read;
	b32 b_loaded = TestsLoadPNG("engine_tests_render_png.tmp", &read);
	DeleteFileA("engine_tests_render_png.tmp");
	REQUIRE(b_loaded);
	CHECK(read.width == 37);
	CHECK(read.height == 23);
	CHECK(read.pixels == image.pixels);
}

TEST_SUITE_END();
